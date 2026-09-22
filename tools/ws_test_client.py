#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# dependencies = ["websockets"]
# ///
"""Interactive test client for TheMoonFarm's wss:// Network API.

Manual testing tool for use before the companion app exists - not part of the firmware build.

Usage (run from the project root, where secrets_token.hex / secrets_cert.pem live):
    uv run tools/ws_test_client.py --host MoonController-XXXXXX.local
    uv run tools/ws_test_client.py --host 192.168.1.42

(uv creates and caches an isolated env for this script's deps automatically - no manual
venv/pip install needed. Without uv: pip install websockets, then run with plain python3.)

State broadcasts print one summarized line each, plus a highlighted line whenever a relay/fan
value or an error's present/absent status actually changes - so a change is easy to spot even
while lines are scrolling by once a second. Commands:
    w <key> <value>      write_setting, e.g.: w manual_fan.intake_duty 45
    c all                clear_errors action=all
    c present             clear_errors action=present
    c code <n>            clear_errors action=code, code=<n>
    p                      ping
    v                      toggle verbose mode (dump the full raw JSON of every message)
    q                      quit
"""
import argparse
import asyncio
import json
import ssl
import sys
import time
from pathlib import Path

import websockets

_USE_COLOR = sys.stdout.isatty()
RESET = "\033[0m" if _USE_COLOR else ""
RED = "\033[31m" if _USE_COLOR else ""
YELLOW = "\033[33m" if _USE_COLOR else ""
GREEN = "\033[32m" if _USE_COLOR else ""
CYAN = "\033[36m" if _USE_COLOR else ""
BOLD = "\033[1m" if _USE_COLOR else ""

COMMAND_HELP = "commands: w <key> <value> | c all|present|code <n> | p | v | q"


def ts() -> str:
    return time.strftime("%H:%M:%S")


def build_ssl_context(cert_file: str) -> ssl.SSLContext:
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
    context.load_verify_locations(cafile=cert_file)
    context.check_hostname = False
    return context


def parse_value(raw_value: str):
    if raw_value.lower() == "true":
        return True
    if raw_value.lower() == "false":
        return False
    try:
        if "." in raw_value:
            return float(raw_value)
        return int(raw_value)
    except ValueError:
        return raw_value


class StatePrinter:
    """Prints each state broadcast, plus a highlighted line on any relay/fan/error transition."""

    def __init__(self):
        self.verbose = False
        self.prev_relay = None
        self.prev_fan = None
        self.prev_errors_present = {}

    def toggle_verbose(self):
        self.verbose = not self.verbose
        print(f"{ts()} verbose raw-json dump: {'ON' if self.verbose else 'OFF'}")

    def handle_state(self, msg: dict):
        sensors = msg.get("sensors", {})
        actuators = msg.get("actuators", {})
        errors = msg.get("errors", {})
        relay = actuators.get("relay", {}).get("active", {})
        fan = actuators.get("fan", {}).get("active", {})

        self._report_dict_transitions("relay", self.prev_relay, relay)
        self.prev_relay = dict(relay)
        self._report_dict_transitions("fan", self.prev_fan, fan)
        self.prev_fan = dict(fan)
        self._report_error_transitions(errors.get("entries", []))

        print(self._format_summary(sensors, relay, fan, errors))
        if self.verbose:
            print(json.dumps(msg, indent=2))

    @staticmethod
    def _report_dict_transitions(label: str, prev, current: dict):
        if prev is None:
            return
        for key, value in current.items():
            if prev.get(key) != value:
                print(f"{ts()} {YELLOW}*** {label}.{key}: {prev.get(key)} -> {value} ***{RESET}")

    def _report_error_transitions(self, entries: list):
        current_present = {e["code"]: e.get("present", False) for e in entries}
        for code, present in current_present.items():
            was_present = self.prev_errors_present.get(code, False)
            if present and not was_present:
                text = next((e.get("text", "") for e in entries if e["code"] == code), "")
                print(f"{ts()} {RED}{BOLD}!!! ERROR {code} RAISED: {text} !!!{RESET}")
            elif was_present and not present:
                print(f"{ts()} {GREEN}--- error {code} cleared ---{RESET}")
        self.prev_errors_present = current_present

    @staticmethod
    def _format_summary(sensors, relay, fan, errors) -> str:
        def fmt_dht(name):
            s = sensors.get(name, {})
            if not s.get("valid"):
                return f"{RED}{name}=INVALID{RESET}"
            return f"{name}={s.get('temp_c')}C/{s.get('humidity_pct')}%"

        soil = sensors.get("soil", {})
        soil_str = (
            f"soil={soil.get('raw')}({soil.get('moisture_pct')}%)"
            if soil.get("valid")
            else f"{RED}soil=INVALID{RESET}"
        )

        # errors.count from the device is the total LOG size (history), not how many are currently
        # active - color/alarm on active count only, a pile of cleared history entries isn't a problem.
        total_count = errors.get("count", 0)
        active_count = sum(1 for e in errors.get("entries", []) if e.get("present"))
        if active_count:
            errors_str = f"{RED}errors={active_count} active{RESET} ({total_count} logged)"
        elif total_count:
            errors_str = f"errors=0 active ({total_count} logged)"
        else:
            errors_str = "errors=0"

        return (
            f"{CYAN}{ts()}{RESET} {fmt_dht('intake')} {fmt_dht('plant')} {soil_str} "
            f"relay(pump={relay.get('pump')},hum={relay.get('humidifier')},lamp={relay.get('lamp')}) "
            f"fan(in={fan.get('intake_duty')},ex={fan.get('exhaust_duty')}) {errors_str}"
        )


def print_message(msg: dict, printer: StatePrinter):
    msg_type = msg.get("type")
    if msg_type == "state":
        printer.handle_state(msg)
    elif msg_type == "error":
        print(f"{ts()} {RED}[error] {msg.get('message')}{RESET}")
    elif msg_type == "write_setting_result":
        if msg.get("ok"):
            print(f"{ts()} {GREEN}[write_setting_result] ok{RESET}")
        else:
            print(f"{ts()} {RED}[write_setting_result] FAILED: {msg.get('error')}{RESET}")
    elif msg_type == "clear_errors_result":
        if msg.get("ok"):
            print(f"{ts()} {GREEN}[clear_errors_result] ok{RESET}")
        else:
            print(f"{ts()} {RED}[clear_errors_result] FAILED: {msg.get('error')}{RESET}")
    elif msg_type == "pong":
        print(f"{ts()} [pong]")
    else:
        print(f"{ts()} [{msg_type}] {json.dumps(msg)}")
    if printer.verbose and msg_type != "state":
        print(json.dumps(msg, indent=2))


async def reader(ws, printer: StatePrinter):
    async for raw in ws:
        try:
            msg = json.loads(raw)
        except json.JSONDecodeError:
            print(f"{ts()} {RED}[raw, not JSON] {raw}{RESET}")
            continue
        print_message(msg, printer)


async def stdin_commands(ws, printer: StatePrinter):
    loop = asyncio.get_event_loop()
    print(COMMAND_HELP)
    while True:
        line = await loop.run_in_executor(None, sys.stdin.readline)
        if not line:
            break
        line = line.strip()
        if not line:
            continue
        parts = line.split(maxsplit=2)
        cmd = parts[0].lower()
        try:
            if cmd == "q":
                break
            elif cmd == "p":
                await ws.send(json.dumps({"type": "ping"}))
            elif cmd == "v":
                printer.toggle_verbose()
            elif cmd == "w" and len(parts) == 3:
                key, raw_value = parts[1], parts[2]
                await ws.send(json.dumps({
                    "type": "write_setting", "key": key, "value": parse_value(raw_value),
                }))
            elif cmd == "c" and len(parts) >= 2:
                action = parts[1]
                if action == "code" and len(parts) == 3:
                    await ws.send(json.dumps({
                        "type": "clear_errors", "action": "code", "code": int(parts[2]),
                    }))
                elif action in ("all", "present"):
                    await ws.send(json.dumps({"type": "clear_errors", "action": action}))
                else:
                    print("usage: c all | c present | c code <n>")
            else:
                print(COMMAND_HELP)
        except Exception as exc:
            print(f"{ts()} {RED}command error: {exc}{RESET}")


async def run(args) -> int:
    token_path = Path(args.token_file)
    cert_path = Path(args.cert_file)
    if not token_path.is_file():
        print(f"{RED}token file not found: {token_path}{RESET}")
        return 1
    if not cert_path.is_file():
        print(f"{RED}cert file not found: {cert_path}{RESET}")
        return 1

    token = token_path.read_text().strip()
    ssl_context = build_ssl_context(str(cert_path))
    uri = f"wss://{args.host}:{args.port}/ws"

    print(f"{ts()} connecting to {uri} ...")
    try:
        async with websockets.connect(uri, ssl=ssl_context) as ws:
            print(f"{ts()} TLS connected, sending auth ...")
            await ws.send(json.dumps({"type": "auth", "token": token}))

            printer = StatePrinter()
            reader_task = asyncio.create_task(reader(ws, printer))
            stdin_task = asyncio.create_task(stdin_commands(ws, printer))
            _done, pending = await asyncio.wait(
                {reader_task, stdin_task}, return_when=asyncio.FIRST_COMPLETED,
            )
            for task in pending:
                task.cancel()
    except ssl.SSLCertVerificationError as exc:
        print(f"{RED}TLS certificate verification failed: {exc}\n"
              f"  -> check --cert-file matches this device's secrets_cert.pem "
              f"(it must be an exact match, self-signed certs don't chain to anything).{RESET}")
        return 1
    except (ConnectionRefusedError, TimeoutError) as exc:
        print(f"{RED}could not reach {args.host}:{args.port}: {exc}\n"
              f"  -> check the device is powered on, on the same network, and the "
              f"host/IP is correct.{RESET}")
        return 1
    except OSError as exc:
        print(f"{RED}network/DNS error connecting to {args.host}:{args.port}: {exc}\n"
              f"  -> if using a .local hostname, mDNS resolution may have failed; "
              f"try the device's IP instead.{RESET}")
        return 1
    except websockets.exceptions.ConnectionClosed as exc:
        print(f"{YELLOW}connection closed: {exc}{RESET}")
        return 0
    except websockets.exceptions.WebSocketException as exc:
        print(f"{RED}WebSocket handshake failed: {exc}{RESET}")
        return 1
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    parser.add_argument("--host", required=True, help="Device hostname (...local) or IP")
    parser.add_argument("--port", type=int, default=443)
    parser.add_argument("--token-file", default="secrets_token.hex")
    parser.add_argument("--cert-file", default="secrets_cert.pem")
    args = parser.parse_args()
    try:
        return asyncio.run(run(args))
    except KeyboardInterrupt:
        return 0


if __name__ == "__main__":
    sys.exit(main())
