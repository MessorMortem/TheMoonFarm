# /// script
# dependencies = ["websockets"]
# ///
"""Capture real Network API traffic from a live device as fixtures for frontend development.

Connects, authenticates, records the immediate `state` snapshot and a `ping`/`pong` round trip,
then keeps listening for the periodic `state` broadcasts for a while so the fixtures show
realistic sensor drift/actuator changes over time instead of one frozen instant.

Usage:
    uv run tools/capture_mock_state.py --host MoonController-XXXXXX.local
    uv run tools/capture_mock_state.py --host 192.168.5.8 --duration 120

Writes into --out-dir (default docs/mock-data/):
    state-sample.json   - one raw `state` message, exactly as received (drop-in fixture)
    state-stream.jsonl   - one JSON object per line: {"captured_at": <unix ts>, "message": <state>},
                            one per broadcast received during --duration
    pong-sample.json    - the `pong` reply to a `ping`

This is read-only - it never sends `write_setting`/`clear_errors`, so it's safe to run unattended
against a live device.
"""
import argparse
import asyncio
import json
import ssl
import sys
import time
from pathlib import Path

import websockets


def build_ssl_context(cert_file: str) -> ssl.SSLContext:
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    ctx.load_verify_locations(cafile=cert_file)
    ctx.check_hostname = False
    return ctx


async def run(args: argparse.Namespace) -> None:
    token = Path(args.token_file).read_text().strip()
    ctx = build_ssl_context(args.cert_file)
    uri = f"wss://{args.host}:{args.port}/ws"

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)

    print(f"connecting to {uri} ...")
    async with websockets.connect(uri, ssl=ctx) as ws:
        await ws.send(json.dumps({"type": "auth", "token": token}))

        initial_state = json.loads(await asyncio.wait_for(ws.recv(), timeout=10))
        if initial_state.get("type") != "state":
            print(f"expected initial state, got: {initial_state}", file=sys.stderr)
            sys.exit(1)

        (out_dir / "state-sample.json").write_text(json.dumps(initial_state, indent=2) + "\n")
        print("saved state-sample.json (initial snapshot)")

        # A periodic `state` broadcast can land in between our `ping` and its `pong` reply (the server's
        # broadcast timer runs independently of request handling) - skip anything that isn't the pong.
        await ws.send(json.dumps({"type": "ping"}))
        while True:
            msg = json.loads(await asyncio.wait_for(ws.recv(), timeout=10))
            if msg.get("type") == "pong":
                (out_dir / "pong-sample.json").write_text(json.dumps(msg, indent=2) + "\n")
                print("saved pong-sample.json")
                break

        stream_path = out_dir / "state-stream.jsonl"
        deadline = time.monotonic() + args.duration
        count = 0
        with stream_path.open("w") as stream_file:
            stream_file.write(json.dumps({"captured_at": time.time(), "message": initial_state}) + "\n")
            count += 1
            while time.monotonic() < deadline:
                remaining = deadline - time.monotonic()
                try:
                    raw = await asyncio.wait_for(ws.recv(), timeout=max(remaining, 0.1))
                except asyncio.TimeoutError:
                    break
                msg = json.loads(raw)
                if msg.get("type") != "state":
                    continue
                stream_file.write(json.dumps({"captured_at": time.time(), "message": msg}) + "\n")
                count += 1
                print(f"  captured broadcast {count}", end="\r")

        print(f"\nsaved state-stream.jsonl ({count} broadcasts over {args.duration}s)")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--host", required=True, help="device hostname/IP, e.g. MoonController-XXXXXX.local")
    parser.add_argument("--port", type=int, default=443)
    parser.add_argument("--token-file", default="secrets_token.hex")
    parser.add_argument("--cert-file", default="secrets_cert.pem")
    parser.add_argument("--duration", type=float, default=60, help="seconds to keep collecting state broadcasts")
    parser.add_argument("--out-dir", default="docs/mock-data")
    args = parser.parse_args()

    for path in (args.token_file, args.cert_file):
        if not Path(path).exists():
            print(f"error: {path} not found", file=sys.stderr)
            sys.exit(1)

    try:
        asyncio.run(run(args))
    except (ConnectionRefusedError, TimeoutError, OSError) as exc:
        print(f"connection failed: {exc}", file=sys.stderr)
        sys.exit(1)


if __name__ == "__main__":
    main()
