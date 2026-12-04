"""Run the synthetic platform suite in its isolated temporary-directory contract."""

import argparse
import hashlib
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def contained(path, parent):
    try:
        path.relative_to(parent)
        return True
    except ValueError:
        return False


def positive_seconds(value):
    seconds = float(value)
    if not math.isfinite(seconds) or seconds <= 0 or seconds > 3600:
        raise argparse.ArgumentTypeError("timeout must be finite, greater than zero and at most 3600 seconds")
    return seconds


def digest(path):
    result = hashlib.sha256()
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            result.update(block)
    return result.hexdigest()


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", required=True, type=Path)
    parser.add_argument("--scratch-base", required=True, type=Path)
    timeout = parser.add_mutually_exclusive_group()
    timeout.add_argument("--timeout", type=positive_seconds, default=90.0,
                         help="child timeout in seconds (default: 90)")
    timeout.add_argument("--timeout90", dest="timeout", action="store_const",
                         const=90.0, default=argparse.SUPPRESS,
                         help="use the default 90-second child timeout")
    args = parser.parse_args(argv)

    try:
        executable = args.exe.expanduser().resolve(strict=True)
        base = args.scratch_base.expanduser().resolve(strict=True)
        if not executable.is_file():
            raise ValueError("--exe must identify an existing executable file")
        if not base.is_dir() or base == Path(base.anchor):
            raise ValueError("--scratch-base must be an existing non-root directory")
        checkout = Path(__file__).resolve().parents[2]
        if contained(base, checkout) and not contained(base, checkout / "build"):
            raise ValueError("scratch inside the checkout must remain under build/")
        executable_hash = digest(executable)
    except (OSError, ValueError) as error:
        parser.error(str(error))

    # Only these newly created descendants are owned by this invocation.
    # Retain them on every outcome; do not remove user files or prior receipts.
    try:
        root = Path(tempfile.mkdtemp(prefix="classic-platform-", dir=str(base))).resolve(strict=True)
        if root.parent != base:
            raise ValueError("temporary run directory escaped its scratch base")
        working = root / "codex-scratch-platform-integration"
        working.mkdir()
        if working.resolve(strict=True).parent != root:
            raise ValueError("platform working directory escaped its owned run directory")
    except (OSError, ValueError) as error:
        print("platform wrapper: cannot create owned scratch: " + str(error), file=sys.stderr)
        return 2

    child_env = os.environ.copy()
    for name in ("TEMP", "TMP", "TMPDIR"):
        child_env[name] = str(root)
    metadata = {
        "executable": str(executable),
        "executable_sha256": executable_hash,
        "scratch_base": str(base),
        "owned_run_directory": str(root),
        "working_directory": str(working),
        "timeout_seconds": args.timeout,
    }
    print("platform wrapper: retained run directory " + str(root), file=sys.stderr, flush=True)
    try:
        # Inherit stdout/stderr directly, without decoding or buffering test output.
        child = subprocess.run([str(executable)], cwd=str(working), env=child_env,
                               timeout=args.timeout, check=False)
        code = child.returncode
        metadata.update(status="exited", child_exit_code=code)
    except subprocess.TimeoutExpired:
        code = 124
        metadata.update(status="timeout", wrapper_exit_code=code)
        print("platform wrapper: child timed out after " + str(args.timeout)
              + " seconds; artifacts retained at " + str(root), file=sys.stderr)
    except OSError as error:
        code = 126
        metadata.update(status="launch_failed", wrapper_exit_code=code)
        print("platform wrapper: child launch failed: " + str(error), file=sys.stderr)

    try:
        with (root / "wrapper-result.json").open("x", encoding="utf-8") as output:
            json.dump(metadata, output, indent=2)
            output.write("\n")
    except OSError as error:
        # Receipt failure must not replace the actual test exit status.
        print("platform wrapper: could not write metadata: " + str(error), file=sys.stderr)
    return code


if __name__ == "__main__":
    sys.exit(main())
