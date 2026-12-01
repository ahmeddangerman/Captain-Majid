#!/usr/bin/env python3
"""Host a development Practice Match for two app windows."""

import argparse
import ipaddress
import os
import socket
import socketserver
import subprocess
import threading
from collections import deque
from pathlib import Path

from check_replica_sync import receive_line


STREAM_BUFFER = 8
MATCH_BUTTONS = 0xcf
MAX_TICK = (1 << 64) - 1


class PlayerConnection(socketserver.BaseRequestHandler):
    def reply(self, value):
        self.request.sendall((value + "\n").encode("ascii"))

    def recent_inputs(self, first_text, count_text):
        if not first_text.isdecimal() or not count_text.isdecimal():
            return "error malformed"
        first, count = int(first_text), int(count_text)
        # Keep the whole response below the client framing limit of 1,024 bytes.
        if not 1 <= count <= 32 or not 1 <= first <= (1 << 64) - count:
            return "error malformed"
        replies = []
        with self.server.lock:
            for tick in range(first, first + count):
                result = self.server.send(f"history {tick}")
                if result == "error history-unavailable":
                    return result
                fields = result.split(" ", 2)
                if len(fields) != 3 or fields[:2] != ["history", str(tick)] or not fields[2]:
                    raise RuntimeError("The match lab lost the confirmed inputs")
                replies.append(fields[2])
        return f"recent {first} {count} " + " ".join(replies)

    def confirmed_reply(self, state):
        _, tick, checkpoint = state.split(" ", 2)
        history = self.server.send(f"history {tick}").split(" ", 2)
        if len(history) != 3 or history[:2] != ["history", tick]:
            raise RuntimeError("The match lab lost the confirmed inputs")
        return f"confirmed {tick} {history[2]} {checkpoint}"

    def handle(self):
        reply = self.reply
        joined = None
        try:
            self.request.settimeout(5)
            line = receive_line(self.request)
            if not line:
                return
            message = line.decode("ascii").split()
            if (len(message) < 3 or message[0] != "join" or message[1] not in ("home", "away") or
                    message[3:] not in ([], ["report"], ["report", "stream1"])):
                reply("error malformed")
                return
            _, side, configuration = message[:3]
            wants_report = len(message) >= 4
            if (len(message) == 5) != self.server.buffered:
                reply("error mode")
                return
            if self.server.buffered:
                self.request.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            state_command = "full-state" if wants_report else "state"
            input_command = "input-report" if wants_report else "input"
            with self.server.lock:
                if configuration != self.server.configuration:
                    reply("error configuration")
                    return
                if side in self.server.players:
                    reply("error role-in-use")
                    return
                self.server.players[side] = self
                joined = side
                state = self.server.send(state_command)
            reply(state)
            while line := receive_line(self.request):
                message = line.decode("ascii").split()
                if self.server.buffered and message == ["ping"]:
                    with self.server.lock:
                        reply("pong")
                    continue
                if message and message[0] == "sample":
                    with self.server.lock:
                        result = self.server.submit_sample(side, message) if self.server.buffered else "error mode"
                        if result is not None:
                            reply(result)
                    continue
                sample = len(message) == 4 and (message[0] == "input" or
                                                (wants_report and message[0] == "input-confirm"))
                combined = sample and message[0] == "input-confirm"
                if wants_report and len(message) == 3 and message[0] == "recent":
                    reply(self.recent_inputs(message[1], message[2]))
                    continue
                if message == ["state"]:
                    command = state_command
                elif len(message) == 2 and message[0] == "history":
                    command = f"history {message[1]}"
                elif sample:
                    if self.server.buffered:
                        reply("error mode")
                        continue
                    _, tick, held, pressed = message
                    command = f"{input_command} {tick} {side} {held} {pressed}"
                else:
                    reply("error malformed")
                    continue
                with self.server.committed:
                    state = self.server.send(command)
                    if sample and state.startswith("ok "):
                        self.server.committed.notify_all()
                    if combined and state.startswith("waiting "):
                        # Give the other seat time to submit without polling back from the window.
                        waiting_tick = state.split()[1]
                        if self.server.committed.wait(timeout=0.2):
                            current = self.server.send(state_command)
                            if current.startswith(f"ok {waiting_tick} "):
                                state = current
                    if combined and state.startswith("ok "):
                        state = self.confirmed_reply(state)
                reply(state)
        except RuntimeError:
            try:
                reply("error host-failed")
            except OSError:
                pass
        except (OSError, ValueError):
            return
        finally:
            if joined is not None:
                with self.server.lock:
                    del self.server.players[joined]
                    self.server.samples[joined].clear()


class PracticeRelay(socketserver.ThreadingTCPServer):
    daemon_threads = True
    allow_reuse_address = os.name == "posix"
    client_drain_timeout = 5.0

    def __init__(self, send=None, port=0, bind_address="127.0.0.1", buffered=False):
        self.players = {}
        self.lock = threading.Lock()
        self.committed = threading.Condition(self.lock)
        self._clients_closed = threading.Condition()
        self._clients = set()
        self._closing = False
        self.buffered = buffered
        self.samples = {"home": deque(), "away": deque()}
        super().__init__((bind_address, port), PlayerConnection)
        if send is not None:
            try:
                self.attach_match(send)
            except BaseException:
                self.server_close()
                raise

    def process_request(self, request, client_address):
        # Register before dispatch so even an accepted, not-yet-joined client is owned.
        with self._clients_closed:
            closing = self._closing
            if not closing:
                self._clients.add(request)
        if closing:
            self.shutdown_request(request)
            return
        try:
            super().process_request(request, client_address)
        except BaseException:
            self._client_finished(request)
            raise

    def process_request_thread(self, request, client_address):
        try:
            super().process_request_thread(request, client_address)
        finally:
            self._client_finished(request)

    def _client_finished(self, request):
        with self._clients_closed:
            self._clients.discard(request)
            self._clients_closed.notify_all()

    def _close_clients(self):
        with self._clients_closed:
            self._closing = True
            clients = tuple(self._clients)
        for client in clients:
            try:
                client.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass  # A peer or handler may already have closed the connection.
            client.close()
        # Keep the upstream match alive until all in-flight commands and seat cleanup finish.
        with self._clients_closed:
            if not self._clients_closed.wait_for(lambda: not self._clients, timeout=self.client_drain_timeout):
                raise TimeoutError("Relay clients did not finish; cancel outstanding match commands")

    def shutdown(self):
        super().shutdown()
        self._close_clients()

    def server_close(self):
        try:
            self._close_clients()
        finally:
            super().server_close()

    def attach_match(self, send):
        response = send("configuration").split()
        if len(response) != 2 or response[0] != "configuration":
            raise RuntimeError("The match lab did not return a configuration")
        self.configuration = response[1]
        self.send = send
        if self.buffered:
            state = self.send("full-state").split(" ", 2)
            if len(state) != 3 or state[0] != "ok" or not state[1].isdecimal():
                raise RuntimeError("The match lab did not return a checkpoint")
            self.next_tick = int(state[1]) + 1

    def submit_sample(self, side, message):
        if len(message) != 4 or not all(field.isdecimal() for field in message[1:]):
            return "error malformed"
        number, held, pressed = map(int, message[1:])
        if not 1 <= number <= MAX_TICK or held & ~MATCH_BUTTONS or pressed & ~held:
            return "error malformed"
        pending = self.samples[side]
        expected = self.next_tick + len(pending)
        if number != expected:
            return f"error sequence {expected}"
        if len(pending) >= STREAM_BUFFER:
            return "error buffer-full"
        pending.append((held, pressed))
        if not (self.samples["home"] and self.samples["away"]):
            return None

        tick = self.next_tick
        buttons = " ".join(map(str, self.samples["home"][0] + self.samples["away"][0]))
        result = self.send(f"step {tick} {buttons}")
        if result == "error recording":
            return result
        if not result.startswith(f"ok {tick} "):
            raise RuntimeError("The match lab rejected a buffered step")
        state = self.send("full-state").split(" ", 2)
        if len(state) != 3 or state[:2] != ["ok", str(tick)]:
            raise RuntimeError("The match lab returned an unexpected tick")
        for queue in self.samples.values():
            queue.popleft()
        self.next_tick += 1
        response = f"confirmed {tick} {buttons} {state[2]}"
        for seat, player in self.players.items():
            try:
                player.reply(response)
            except OSError:
                self.samples[seat].clear()
                try:
                    player.request.shutdown(socket.SHUT_RDWR)
                except OSError:
                    pass
        return None


def private_ipv4_address(text):
    try:
        address = ipaddress.IPv4Address(text)
    except ValueError:
        raise argparse.ArgumentTypeError("Use a private IPv4 address") from None
    first, second, _, _ = address.packed
    private = first in (10, 127) or (first == 172 and 16 <= second <= 31) or (first, second) == (192, 168)
    if private and str(address) == text:
        return text
    raise argparse.ArgumentTypeError("Use a private IPv4 address")


def starting_tick(text):
    if text == "latest":
        return text
    try:
        tick = int(text)
    except ValueError:
        raise argparse.ArgumentTypeError("Use a nonnegative tick or latest") from None
    if tick < 0:
        raise argparse.ArgumentTypeError("Use a nonnegative tick or latest")
    return tick


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("recording", type=Path, help="Local Versus recording to start from")
    parser.add_argument("--lab", type=Path, required=True, help="Path to captain-match-lab")
    parser.add_argument("--port", type=int, default=0, help="Match port, or 0 to choose one")
    parser.add_argument("--bind-address", type=private_ipv4_address, default="127.0.0.1",
                        help="Private IPv4 address of the host computer")
    parser.add_argument("--at-tick", type=starting_tick, default=0)
    parser.add_argument("--input-log", type=Path, help="New file for committed match inputs")
    parser.add_argument("--buffered", action="store_true", help="Receive new input while confirmations are in flight")
    options = parser.parse_args()
    if not 0 <= options.port <= 65535:
        parser.error("Use a port from 0 to 65535")

    arguments = [options.lab.resolve(), "--practice-replica", options.recording.resolve(),
                 "--at-tick", str(options.at_tick)]
    if options.input_log is not None:
        arguments.extend(("--input-log", options.input_log.resolve()))

    # Reserve the endpoint before the match lab creates its exclusive recording.
    try:
        relay = PracticeRelay(port=options.port, bind_address=options.bind_address, buffered=options.buffered)
    except OSError as error:
        parser.error(f"Cannot listen on {options.bind_address}:{options.port}. {error}")

    with relay:
        try:
            engine = subprocess.Popen(arguments, stdin=subprocess.PIPE, stdout=subprocess.PIPE)
        except OSError as error:
            parser.exit(1, f"Cannot launch the match lab at {options.lab}. {error}\n")

        with engine:
            def send(command):
                engine.stdin.write((command + "\n").encode("ascii"))
                engine.stdin.flush()
                response = engine.stdout.readline(1025)
                if not response.endswith(b"\n") or len(response) > 1024:
                    raise RuntimeError("The match lab stopped replying")
                return response.decode("ascii").rstrip("\r\n")

            try:
                try:
                    relay.attach_match(send)
                except (OSError, RuntimeError, UnicodeError) as error:
                    parser.exit(1, f"Cannot start the shared match. {error}\n")
                print(f"Local practice host listening on {options.bind_address}:{relay.server_address[1]}", flush=True)
                relay.timeout = 0.25
                while engine.poll() is None:
                    relay.handle_request()
                return engine.returncode or 1
            except KeyboardInterrupt:
                return 0
            finally:
                try:
                    relay.server_close()
                finally:
                    # Closing downstream sockets cannot interrupt stdout.readline().
                    # A timed-out drain must still cancel the owned upstream process.
                    if engine.poll() is None:
                        engine.terminate()


if __name__ == "__main__":
    raise SystemExit(main())
