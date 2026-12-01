#!/usr/bin/env python3
"""Check two copies of a complete Local Versus match over loopback."""
import argparse
import socket
import subprocess
import sys
import tempfile
import threading
import time
from contextlib import contextmanager
from pathlib import Path

from check_replica_sync import Adapter, exchange, receive_line
from practice_loopback_host import PlayerConnection, PracticeRelay


@contextmanager
def connect(binary, recording, delay=0, tick=None, record_to=None):
    arguments = ["--practice-replica", str(recording)]
    if tick is not None:
        arguments += ["--at-tick", str(tick)]
    if record_to is not None:
        arguments += ["--input-log", str(record_to)]
    adapter = Adapter(binary, delay, arguments)
    try:
        with socket.create_connection(adapter.address, timeout=5) as connection:
            yield connection
    finally:
        adapter.close()


def agree(first, second, command):
    responses = [exchange(connection, command) for connection in (first, second)]
    if responses[0] != responses[1]:
        raise AssertionError(f"Replicas disagreed after {command!r}: {responses}")
    return responses[0]


@contextmanager
def relay_session(engine, **options):
    with PracticeRelay(lambda command: exchange(engine, command), **options) as relay:
        worker = threading.Thread(target=relay.serve_forever, args=(0.05,), daemon=True)
        worker.start()
        try:
            yield relay.server_address
        finally:
            relay.shutdown()
            worker.join(timeout=5)


def check_player_connections(binary, seed, configuration, ticks, halftime):
    code = configuration.split()[1]
    with connect(binary, seed) as engine, connect(binary, seed) as rejoining, relay_session(engine) as address:
        def attach(side):
            deadline = time.monotonic() + 5
            while time.monotonic() < deadline:
                connection = socket.create_connection(address, timeout=5)
                reply = exchange(connection, f"join {side} {code}")
                if reply.startswith("ok "):
                    return connection, reply
                connection.close()
                assert reply == "error role-in-use"
                time.sleep(0.02)
            raise AssertionError(f"Seat {side} did not become available")

        with socket.create_connection(address, timeout=5) as incompatible:
            assert exchange(incompatible, "join away 0") == "error configuration"
        first, initial = attach("home")
        second, away_initial = attach("away")
        try:
            assert initial == away_initial
            assert exchange(first, "history 1") == "error history-unavailable"
            with socket.create_connection(address, timeout=5) as occupied:
                assert exchange(occupied, f"join home {code}") == "error role-in-use"
            assert exchange(first, "input 1 away 128 128") == "error malformed"
            before = initial
            for number, row in enumerate(ticks, start=1):
                home, home_press, away, away_press, checkpoint = row.decode("ascii").strip().split(" ", 4)
                home_input = f"input {number} {home} {home_press}"
                away_input = f"input {number} {away} {away_press}"
                assert exchange(second, away_input) == f"waiting {number}"
                if number == halftime + 1:
                    assert exchange(first, "state") == before
                    assert exchange(first, f"history {number}") == "error history-unavailable"
                    second.close()
                    second, resumed = attach("away")
                    assert resumed == before
                    for past in range(1, number):
                        replayed = exchange(second, f"history {past}")
                        assert replayed.startswith(f"history {past} ")
                        result = exchange(rejoining, "step " + replayed.partition(" ")[2])
                        past_checkpoint = ticks[past - 1].decode("ascii").strip().split(" ", 4)[4]
                        assert result == f"ok {past} {past_checkpoint}"
                    assert exchange(rejoining, "state") == resumed
                    assert exchange(second, away_input) == f"waiting {number}"
                before = f"ok {number} {checkpoint}"
                assert exchange(first, home_input) == before
                if number > halftime:
                    replayed = exchange(second, f"history {number}")
                    assert replayed == f"history {number} {home} {home_press} {away} {away_press}"
                    assert exchange(rejoining, "step " + replayed.partition(" ")[2]) == before
            assert exchange(second, "state") == before
        finally:
            first.close()
            second.close()


def check_combined_confirmation(binary, seed):
    with connect(binary, seed) as engine, relay_session(engine) as address:
        code = exchange(engine, "configuration").split()[1]
        with socket.create_connection(address, timeout=5) as buffered:
            assert exchange(buffered, f"join home {code} report stream1") == "error mode"
        with socket.create_connection(address, timeout=5) as home, \
             socket.create_connection(address, timeout=5) as away:
            initial = exchange(home, f"join home {code} report")
            assert initial.startswith("ok 0 ") and " | " in initial
            assert exchange(away, f"join away {code} report") == initial
            home.sendall(b"input-confirm 1 128 128\n")
            away_result = exchange(away, "input-confirm 1 0 0")
            assert away_result.startswith("confirmed 1 128 128 0 0 1 ")
            assert receive_line(home).decode("ascii").strip() == away_result
            assert exchange(home, "input-confirm 2 0 0") == "waiting 2"
            # Older input requests still get their original reply.
            legacy_result = exchange(away, "input 2 2 0")
            assert legacy_result.startswith("ok 2 ")
            assert exchange(home, "state") == legacy_result
            assert exchange(home, "history 2") == "history 2 0 0 2 0"


def check_history_window(binary, seed):
    with connect(binary, seed) as engine:
        start = exchange(engine, "state")
        for request in ("history", "history 0", "history 1 x", "history -1", "history 18446744073709551616"):
            assert exchange(engine, request) == "error malformed"
        assert exchange(engine, "state") == start
        for number in range(1, 258):
            assert exchange(engine, f"step {number} 0 0 0 0").startswith(f"ok {number} ")
        assert exchange(engine, "history 1") == "error history-unavailable"
        assert exchange(engine, "history 2") == "history 2 0 0 0 0"
        assert exchange(engine, "history 257") == "history 257 0 0 0 0"
        assert exchange(engine, "history 258") == "error history-unavailable"


def check_stream_confirmation(binary, seed):
    with connect(binary, seed) as engine, connect(binary, seed) as reference, \
         relay_session(engine, buffered=True) as address:
        code = exchange(reference, "configuration").split()[1]
        with socket.create_connection(address, timeout=5) as legacy:
            assert exchange(legacy, f"join home {code} report") == "error mode"
        with socket.create_connection(address, timeout=5) as home, \
             socket.create_connection(address, timeout=5) as away:
            initial = exchange(reference, "full-state")
            assert exchange(home, f"join home {code} report stream1") == initial
            assert exchange(away, f"join away {code} report stream1") == initial
            for invalid in ("sample 1 0 128", "sample 1 16 0", "sample -1 0 0", "sample 1 0 0 0"):
                assert exchange(home, invalid) == "error malformed"
            assert exchange(home, "input 1 0 0") == "error mode"
            assert exchange(home, "sample 2 0 0") == "error sequence 1"
            home.sendall(b"sample 1 128 128\nsample 2 0 0\nsample 3 4 4\n")
            assert exchange(home, "ping") == "pong"
            assert exchange(home, "sample 2 4 4") == "error sequence 4"
            assert exchange(home, "state") == initial
            away.sendall(b"sample 1 2 0\nsample 2 0 0\nsample 3 8 8\n")
            for tick, samples in enumerate(("128 128 2 0", "0 0 0 0", "4 4 8 8"), 1):
                assert exchange(reference, f"step {tick} {samples}").startswith(f"ok {tick} ")
                checkpoint = exchange(reference, "full-state").split(" ", 2)[2]
                expected = f"confirmed {tick} {samples} {checkpoint}".encode()
                assert receive_line(home).strip() == receive_line(away).strip() == expected
            away.sendall(b"sample 4 1 1\nsample 5 8 8\n")
            assert exchange(away, "ping") == "pong"
            home.close()
            for _ in range(20):
                reopened = socket.create_connection(address, timeout=5)
                result = exchange(reopened, f"join home {code} report stream1")
                if result.startswith("ok 3 "):
                    break
                assert result == "error role-in-use"
                reopened.close()
                time.sleep(0.02)
            else:
                raise AssertionError("Could not rejoin the home seat")
            with reopened:
                for tick in (4, 5):
                    reopened.sendall(f"sample {tick} 0 0\n".encode())
                    buttons = 1 if tick == 4 else 8
                    expected = f"confirmed {tick} 0 0 {buttons} {buttons} ".encode()
                    response = receive_line(reopened)
                    assert response.startswith(expected)
                    assert receive_line(away) == response
                for tick in range(6, 14):
                    reopened.sendall(f"sample {tick} 0 0\n".encode())
                assert exchange(reopened, "sample 14 0 0") == "error buffer-full"
                assert exchange(reopened, "ping") == "pong"


def check_recent_inputs(binary, seed):
    with connect(binary, seed) as engine, relay_session(engine) as address:
        code = exchange(engine, "configuration").split()[1]
        expected = []
        for tick in range(1, 258):
            values = f"{tick % 8} 0 {tick % 4} 0"
            assert exchange(engine, f"step {tick} {values}").startswith(f"ok {tick} ")
            expected.append(values)
        with socket.create_connection(address, timeout=5) as player:
            assert exchange(player, f"join home {code} report").startswith("ok 257 ")
            for invalid in ("recent 2 0", "recent 2 33", "recent 0 1", "recent +2 4",
                            "recent 18446744073709551615 2", "recent 2 2 x"):
                assert exchange(player, invalid) == "error malformed"
            assert exchange(player, "recent 1 32") == "error history-unavailable"
            assert exchange(player, "recent 2 32") == "recent 2 32 " + " ".join(expected[1:33])
            assert exchange(player, "recent 254 4") == "recent 254 4 " + " ".join(expected[253:257])
            assert exchange(player, "recent 255 4") == "error history-unavailable"
            assert exchange(player, "state").startswith("ok 257 ")


def check_host_port_restart():
    def configuration(command):
        assert command == "configuration"
        return "configuration 1"

    with PracticeRelay(configuration) as relay:
        port = relay.server_address[1]
        try:
            duplicate = PracticeRelay(configuration, port)
        except OSError:
            pass
        else:
            duplicate.server_close()
            raise AssertionError("Two hosts bound the same active port")
        with socket.create_connection(relay.server_address, timeout=5) as client:
            connection, _ = relay.get_request()
            with connection:
                connection.settimeout(5)
                connection.shutdown(socket.SHUT_WR)
                assert client.recv(1) == b""
                client.shutdown(socket.SHUT_WR)
                assert connection.recv(1) == b""
    with PracticeRelay(configuration, port) as restarted:
        assert restarted.server_address[1] == port


def check_host_active_client_teardown(binary, seed):
    # Both shutdown() and context-manager close must drain joined and pre-join clients.
    for close_method in ("shutdown", "server_close"):
        finished = threading.Event()
        entered = threading.Event()
        finished_requests = []
        handler_errors = []
        lifecycle_lock = threading.Lock()

        class TrackedConnection(PlayerConnection):
            def setup(self):
                entered.set()

            def finish(self):
                with lifecycle_lock:
                    finished_requests.append(self.request)
                    if len(finished_requests) == 3:
                        finished.set()

        class CheckedRelay(PracticeRelay):
            def handle_error(self, request, client_address):
                handler_errors.append(sys.exc_info()[1])

        with connect(binary, seed) as engine:
            relay = CheckedRelay(lambda command: exchange(engine, command), buffered=True)
            relay.RequestHandlerClass = TrackedConnection
            clients = []
            # handle_request() also exercises the CLI host, which has no serve_forever loop.
            def accept_three_clients():
                for _ in range(3):
                    relay.handle_request()

            target = relay.serve_forever if close_method == "shutdown" else accept_three_clients
            worker = threading.Thread(target=target, daemon=True)
            worker.start()
            try:
                code = exchange(engine, "configuration").split()[1]
                for side in ("home", "away", None):
                    entered.clear()
                    client = socket.create_connection(relay.server_address, timeout=5)
                    clients.append(client)
                    assert entered.wait(timeout=5), "Relay did not accept the test client"
                    if side is not None:
                        assert exchange(client, f"join {side} {code} report stream1").startswith("ok 0 ")
                # Leave one buffered input pending; teardown must also clear its seat queue.
                clients[0].sendall(b"sample 1 128 128\n")
                assert exchange(clients[0], "ping") == "pong"
                assert exchange(clients[1], "invalid-command") == "error malformed"
                if close_method == "server_close":
                    worker.join(timeout=5)
                    assert not worker.is_alive(), "CLI-style request loop did not finish"
                getattr(relay, close_method)()
                assert finished.is_set(), f"{close_method} left active relay handlers running"
                assert not relay.players and not any(relay.samples.values())
                for client in clients:
                    assert receive_line(client) == b"", "Relay teardown did not close its client socket"
                assert not handler_errors, handler_errors
                # The upstream adapter is still usable after every handler has gone.
                assert exchange(engine, "state").startswith("ok 0 ")
            finally:
                for client in clients:
                    client.close()
                if close_method == "shutdown":
                    relay.shutdown()
                worker.join(timeout=5)
                relay.server_close()


def check_host_blocked_upstream_teardown():
    entered, release = threading.Event(), threading.Event()
    blocking = False

    def send(command):
        if command == "configuration":
            return "configuration teardown-fixture"
        assert command == "state", command
        if blocking:
            entered.set()
            release.wait(timeout=8)
        return "ok 0 checkpoint"

    relay = PracticeRelay(send)
    relay.client_drain_timeout = 0.05
    worker = threading.Thread(target=relay.handle_request, daemon=True)
    errors = []

    def close():
        try:
            relay.server_close()
        except BaseException as error:
            errors.append(error)

    closer = threading.Thread(target=close, daemon=True)
    worker.start()
    client = socket.create_connection(relay.server_address, timeout=5)
    try:
        assert exchange(client, "join home teardown-fixture") == "ok 0 checkpoint"
        blocking = True
        client.sendall(b"state\n")
        assert entered.wait(timeout=5), "Upstream command did not enter"
        closer.start()
        closer.join(timeout=1)
        hung = closer.is_alive()
        listener_closed = relay.socket.fileno() == -1
    finally:
        # Simulate the owner's upstream cancellation and prove its handler can finish.
        release.set()
        client.close()
        if closer.ident is not None:
            closer.join(timeout=5)
        worker.join(timeout=5)
        relay.server_close()
    assert not hung, "Hung upstream prevented bounded relay teardown"
    assert listener_closed, "Failed teardown left the listening endpoint open"
    assert len(errors) == 1 and isinstance(errors[0], TimeoutError), errors
    assert not relay._clients and not relay.players, "Cancelled upstream left active handlers"


def check_recorded_restart(binary, seed, ticks, halftime):
    saved = seed.with_name("host-حفظ.txt")
    continued = seed.with_name("host-continued.txt")
    first_half = seed.read_bytes() + b"".join(ticks[:halftime])
    last_half_input = " ".join(ticks[halftime - 1].decode("ascii").split()[:4])

    def advance(engine, number):
        home, home_press, away, away_press, checkpoint = ticks[number - 1].decode("ascii").strip().split(" ", 4)
        state = f"ok {number} {checkpoint}"
        assert exchange(engine, f"input {number} away {away} {away_press}") == f"waiting {number}"
        assert exchange(engine, f"input {number} home {home} {home_press}") == state
        return state

    with connect(binary, seed, record_to=saved) as engine:
        for number in range(1, halftime + 1):
            before = advance(engine, number)
        assert saved.read_bytes() == first_half
        _, _, away, away_press, _ = ticks[halftime].decode("ascii").split(" ", 4)
        assert exchange(engine, f"input {halftime + 1} away {away} {away_press}") == f"waiting {halftime + 1}"
        assert saved.read_bytes() == first_half

    with connect(binary, saved, tick=halftime, record_to=continued) as engine:
        assert exchange(engine, "state") == before
        assert continued.read_bytes() == first_half
        assert exchange(engine, f"history {halftime}") == f"history {halftime} {last_half_input}"
        for number in range(halftime + 1, len(ticks) + 1):
            advance(engine, number)
        report = exchange(engine, "full-state").rsplit(" | ", 1)
        assert report[0] == exchange(engine, "state")
        stats = list(map(int, report[1].split()))
        assert len(stats) == 12 and stats[0] == stats[6] == 1
    assert saved.read_bytes() == first_half
    complete = seed.read_bytes() + b"".join(ticks)
    assert continued.read_bytes() == complete
    interrupted = seed.with_name("host-interrupted.txt")
    interrupted.write_bytes(first_half + b"128 ")
    latest = seed.with_name("host-latest.txt")
    with connect(binary, interrupted, tick="latest", record_to=latest) as engine:
        assert exchange(engine, "state") == before
        assert exchange(engine, f"history {halftime}") == f"history {halftime} {last_half_input}"
        assert latest.read_bytes() == first_half
    assert interrupted.read_bytes() == first_half + b"128 "
    failed = subprocess.run(
        [binary, "--practice-replica", seed, "--input-log", continued],
        input=b"state\n", capture_output=True, timeout=8,
    )
    assert failed.returncode == 1 and not failed.stdout and continued.read_bytes() == complete
    if sys.platform.startswith("linux"):
        import resource
        import signal

        truncated = seed.with_name("host-full-disk.txt")
        expected = seed.read_bytes() + ticks[0]

        def restrict_file_size():
            signal.signal(signal.SIGXFSZ, signal.SIG_IGN)
            ceiling = len(expected) + 1
            resource.setrlimit(resource.RLIMIT_FSIZE, (ceiling, ceiling))

        commands = [b"step " + str(i).encode("ascii") + b" " + b" ".join(row.split()[:4]) + b"\n"
                    for i, row in enumerate(ticks[:2], start=1)]
        failed = subprocess.run(
            [binary, "--practice-replica", seed, "--input-log", truncated],
            input=b"".join(commands), capture_output=True, timeout=8, preexec_fn=restrict_file_size,
        )
        first, error = failed.stdout.splitlines()
        assert failed.returncode == 1 and first.startswith(b"ok 1 ") and error == b"error recording"
        assert truncated.read_bytes() == expected

        with connect(binary, seed) as engine:
            configuration = exchange(engine, "configuration").split()[1]
        relay_log = seed.with_name("relay-full-disk.txt")
        with subprocess.Popen(
            [sys.executable, Path(__file__).with_name("practice_loopback_host.py"), seed,
             "--lab", binary, "--input-log", relay_log],
            stdout=subprocess.PIPE, stderr=subprocess.PIPE, preexec_fn=restrict_file_size,
        ) as relay:
            try:
                announcement = relay.stdout.readline().decode("ascii").strip()
                port = int(announcement.rsplit(":", 1)[1])
                with socket.create_connection(("127.0.0.1", port), timeout=5) as home, \
                     socket.create_connection(("127.0.0.1", port), timeout=5) as away:
                    assert exchange(home, f"join home {configuration}").startswith("ok 0 ")
                    assert exchange(away, f"join away {configuration}").startswith("ok 0 ")
                    assert exchange(home, "input 1 128 128") == "waiting 1"
                    assert exchange(away, "input 1 0 0").startswith("ok 1 ")
                    assert exchange(home, "input 2 0 0") == "waiting 2"
                    away.sendall(b"input 2 0 0\n")
                    try:
                        outcome = receive_line(away)
                    except ConnectionResetError:
                        outcome = b""
                    assert outcome in (b"", b"error recording\n")
                assert relay.wait(timeout=3) == 1
                assert relay_log.read_bytes() == expected
            finally:
                if relay.poll() is None:
                    relay.terminate()


def check_explicit_host_address(binary, seed):
    host = Path(__file__).with_name("practice_loopback_host.py")
    base = [sys.executable, host, seed, "--lab", binary]
    for address in ("invalid", "192.168.001.1", "0.0.0.0", "203.0.113.1"):
        result = subprocess.run([*base, "--bind-address", address], capture_output=True, timeout=5)
        assert result.returncode != 0 and b"private IPv4 address" in result.stderr, result.stderr
    destination = seed.with_name("explicit-host-recording.txt")
    with socket.socket() as occupied:
        occupied.bind(("127.0.0.2", 0))
        occupied.listen()
        address, port = occupied.getsockname()
        command = [*base, "--bind-address", address, "--port", str(port), "--input-log", destination]
        result = subprocess.run(command, capture_output=True, timeout=5)
        assert result.returncode != 0
        assert not destination.exists(), "The failed host launch consumed the new recording path"
        assert f"Cannot listen on {address}:{port}".encode() in result.stderr, result.stderr
    with subprocess.Popen(command,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE) as relay:
        try:
            announcement = relay.stdout.readline().decode("ascii").strip()
            assert "127.0.0.2:" in announcement, announcement
            assert destination.exists(), "The retried host did not open its recording"
            port = int(announcement.rsplit(":", 1)[1])
            with connect(binary, seed) as engine:
                configuration = exchange(engine, "configuration").split()[1]
            with socket.create_connection(("127.0.0.2", port), timeout=5) as player:
                assert exchange(player, f"join home {configuration}").startswith("ok 0 ")
        finally:
            if relay.poll() is None:
                relay.terminate()


def check_host_startup_errors(binary, seed):
    host = Path(__file__).with_name("practice_loopback_host.py")
    recording = seed.with_name("existing-host-recording.txt")
    original = seed.read_bytes()
    recording.write_bytes(original)
    for lab, message in (
        (binary, b"Use a new file path"),
        (seed.with_name("missing match lab"), b"Cannot launch the match lab"),
    ):
        result = subprocess.run(
            [sys.executable, host, seed, "--lab", lab, "--buffered", "--input-log", recording],
            capture_output=True, timeout=5,
        )
        assert result.returncode == 1 and not result.stdout, (result.returncode, result.stdout, result.stderr)
        assert message in result.stderr and b"Traceback" not in result.stderr, result.stderr
        assert recording.read_bytes() == original, "The failed launch changed an existing recording"


def check_match(binary, directory):
    fixture = Path(__file__).resolve().parents[1] / "examples/practice-fixtures/lumen-shore.txt"
    header = b"CMJPRACTICE12 5 0 0 0 7 0 1\n" + fixture.read_bytes().replace(b"\r\n", b"\n")
    seed = directory / "kickoff.txt"
    seed.write_bytes(header)
    recording = directory / "recording.txt"
    ticks = []
    truncated = subprocess.run(
        [binary, "--practice-replica", seed], input=b"state\ninput 1 home 128 128\ninput 1 away 0 0",
        capture_output=True, check=True, timeout=8,
    ).stdout.splitlines()
    assert truncated[0].startswith(b"ok 0 0 ") and truncated[1:] == [b"waiting 1", b"error malformed"]
    control_byte = subprocess.run(
        [binary, "--practice-replica", seed],
        input=b"state\r\ninput 1 home 128 128\ninput 1 away 0 0\x1a\ninput 1 away 0 0\nstate\n",
        capture_output=True, check=True, timeout=8,
    ).stdout.splitlines()
    assert control_byte[:3] == [truncated[0], b"waiting 1", b"error malformed"]
    assert len(control_byte) == 5 and control_byte[3].startswith(b"ok 1 1 ") and control_byte[3] == control_byte[4]

    def store_step(response, number, home, away):
        keys = " ".join(map(str, (*home, *away)))
        kind, current, checkpoint = response.split(" ", 2)
        assert kind == "ok" and int(current) == number
        ticks.append(f"{keys} {checkpoint}\n".encode("ascii"))
        return list(map(int, checkpoint.split()))

    def advance(first, second, home=(0, 0), away=(0, 0)):
        number = len(ticks) + 1
        keys = " ".join(map(str, (*home, *away)))
        return store_step(agree(first, second, f"step {number} {keys}"), number, home, away)

    def advance_staggered(first, second, home, away):
        number = len(ticks) + 1
        before = agree(first, second, "state")
        home_input = f"input {number} home {home[0]} {home[1]}"
        away_input = f"input {number} away {away[0]} {away[1]}"
        assert exchange(first, home_input) == f"waiting {number}"
        assert exchange(second, away_input) == f"waiting {number}"
        assert agree(first, second, "state") == before
        assert exchange(first, home_input) == f"waiting {number}"
        assert exchange(first, f"input {number} home 16 0") == "error malformed"
        assert exchange(first, f"input {number} home 1 0") == "error duplicate"
        assert agree(first, second, f"step {number} 0 0 0 0") == f"error waiting {number}"
        assert agree(first, second, f"input {number + 1} home 0 0") == f"error sequence {number}"
        assert agree(first, second, "state") == before
        first_reply = exchange(first, away_input)
        assert exchange(second, home_input) == first_reply
        return store_step(first_reply, number, home, away)

    def play_to(first, second, phase):
        for _ in range(130):
            state = advance(first, second)
            if state[0] == phase:
                return state
        raise AssertionError(f"Match did not reach phase {phase}")

    confirm, action = (128, 128), (64, 64)
    with connect(binary, seed) as first:
        with connect(binary, seed, delay=0.001) as second:
            configuration = agree(first, second, "configuration")
            kind, fingerprint = configuration.split()
            assert kind == "configuration" and int(fingerprint) > 0
            renamed = directory / "renamed.txt"
            renamed.write_bytes(header.replace(b"Lumen\nShore", b"Juniper\nRobin"))
            with connect(binary, renamed) as translated:
                assert exchange(translated, "configuration") == configuration
            different = directory / "different.txt"
            different.write_bytes(header.replace(b"110 68", b"111 68"))
            with connect(binary, different) as changed:
                assert exchange(changed, "configuration") != configuration
            old_controls = directory / "old-controls.txt"
            old_controls.write_bytes(header.replace(b"CMJPRACTICE12 5 0 0 0 7 0 1\n", b"CMJPRACTICE11 5 0 0 0 7 0\n"))
            with connect(binary, old_controls) as changed:
                assert exchange(changed, "configuration") != configuration
            start = agree(first, second, "state")
            assert start.startswith("ok 0 0 ")
            assert agree(first, second, "step 2 0 0 0 0") == "error sequence 1"
            for malformed in ("step 1 0 0 0 128", "step 1 0 0 256 0", "step 1 0 0 0 0 extra", "step 1\0 0 0 0 0"):
                assert agree(first, second, malformed) == "error malformed"
            assert agree(first, second, "state") == start
            assert agree(first, second, " " * 129) == "error malformed"
            assert agree(first, second, "state") == start
            assert advance(first, second, home=confirm)[0] == 1
            before = agree(first, second, "state")
            assert agree(first, second, "step 1 128 128 0 0") == "error sequence 2"
            assert agree(first, second, "state") == before
            moved = advance_staggered(first, second, home=(8, 0), away=(2, 0))
            assert moved[13] == 46
            assert advance(first, second, home=action)[0] == 2
            assert advance(first, second, home=confirm)[0] == 3
            assert advance(first, second, home=confirm)[0] == 4
            assert play_to(first, second, 1)[6] == 1
            assert play_to(first, second, 5)[4:6] == [0, 0]
            pending_tick = len(ticks) + 1
            assert agree(first, second, f"input {pending_tick} home 0 0") == f"waiting {pending_tick}"
            assert agree(first, second, " " * 129) == "error malformed"
            assert agree(first, second, "state").startswith(f"ok {len(ticks)} 5 ")
        halftime = len(ticks)
        recording.write_bytes(header + b"".join(ticks))
        with connect(binary, recording, delay=0.001, tick=halftime) as second:
            assert agree(first, second, "configuration") == configuration
            assert agree(first, second, "state").startswith(f"ok {halftime} 5 ")
            assert advance_staggered(first, second, home=(0, 0), away=confirm)[0] == 0
            assert advance(first, second, home=confirm)[0] == 0
            assert advance(first, second, away=confirm)[0] == 1
            assert advance(first, second, away=action)[0] == 2
            assert advance(first, second, away=confirm)[0] == 3
            assert advance(first, second, away=confirm)[0] == 4
            assert play_to(first, second, 1)[6] == 4
            assert play_to(first, second, 6)[4:6] == [0, 0]
    recording.write_bytes(header + b"".join(ticks))
    replay = subprocess.run([binary, "--practice-replay", recording], check=True, capture_output=True, timeout=8)
    assert f"Replayed {len(ticks)} ticks.".encode("ascii") in replay.stdout and b"Draw" in replay.stdout
    check_player_connections(binary, seed, configuration, ticks, halftime)
    check_combined_confirmation(binary, seed)
    check_stream_confirmation(binary, seed)
    check_history_window(binary, seed)
    check_recorded_restart(binary, seed, ticks, halftime)
    check_recent_inputs(binary, seed)
    check_host_port_restart()
    check_host_active_client_teardown(binary, seed)
    check_host_blocked_upstream_teardown()
    check_explicit_host_address(binary, seed)
    check_host_startup_errors(binary, seed)
    print(f"Two replicas and two player connections agreed through {len(ticks)} ticks, a halftime reconnect and a host restart")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--binary", type=Path, default=Path("build/captain-match-lab"))
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="captain-replica-") as directory:
        check_match(options.binary.resolve(), Path(directory))
