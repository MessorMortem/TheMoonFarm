#!/usr/bin/env python3
# /// script
# requires-python = ">=3.9"
# dependencies = ["esp-idf-nvs-partition-gen"]
# ///
"""Generates the Network API's secrets and the NVS partition image that carries them.

Two secrets, neither of which lives in the compiled firmware (see src/net/NetworkApiServer.* /
src/app/RuntimeSecrets.* / AGENTS.md "Secure Channel"):
  - a TLS server certificate + private key (self-signed, EC/prime256v1 - small and fast on ESP32),
    used by esp_https_server for real wss:// - not ESPAsyncWebServer, which has no mature TLS-server
    story on this platform;
  - an auth token, sent once by the client right after connecting (over the now-TLS-encrypted
    channel) to prove it's trusted. Comparison is constant-time on the device side, but the token
    itself still needs to stay secret - it's the only thing standing between "on the LAN" and "can
    control the farm".

Both are read at boot from their own small NVS partition ("secrets" in partitions.csv), flashed
independently of the application binary. Rotating either is then just re-running this script and
reflashing that one small partition, not rebuilding/reflashing the whole firmware.

Requires: openssl on PATH (for the self-signed cert/key)

Usage:
    uv run tools/generate_secrets_partition.py
    (or: pip install esp-idf-nvs-partition-gen, then python3 tools/generate_secrets_partition.py)

Writes (all gitignored):
    secrets_partition.bin - flash this to the "secrets" partition's offset (see partitions.csv)
    secrets_token.hex     - the raw auth token, for distributing to trusted clients out of band
    secrets_cert.pem      - the server certificate, for pinning in trusted clients (it's self-signed,
                             so clients must trust this exact cert, not a public CA)
"""
import csv
import secrets
import subprocess
import sys
from pathlib import Path

PARTITION_OFFSET = "0x290000"
PARTITION_SIZE = "0x3000"
NVS_NAMESPACE = "secrets"
TOKEN_KEY = "token"
CERT_KEY = "cert"
PRIVATE_KEY_KEY = "privkey"


def main() -> None:
    root = Path(__file__).resolve().parent.parent
    csv_path = root / "secrets_partition_input.csv"
    bin_path = root / "secrets_partition.bin"
    token_path = root / "secrets_token.hex"
    cert_path = root / "secrets_cert.pem"
    key_path = root / "secrets_key.pem"

    token_hex = secrets.token_bytes(32).hex()

    subprocess.run(
        ["openssl", "ecparam", "-genkey", "-name", "prime256v1", "-noout", "-out", str(key_path)],
        check=True,
    )
    subprocess.run(
        [
            "openssl", "req", "-new", "-x509", "-key", str(key_path), "-out", str(cert_path),
            "-days", "3650", "-subj", "/CN=themoonfarm",
        ],
        check=True,
    )

    with csv_path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["key", "type", "encoding", "value"])
        writer.writerow([NVS_NAMESPACE, "namespace", "", ""])
        writer.writerow([TOKEN_KEY, "data", "hex2bin", token_hex])
        writer.writerow([CERT_KEY, "file", "binary", str(cert_path)])
        writer.writerow([PRIVATE_KEY_KEY, "file", "binary", str(key_path)])

    try:
        subprocess.run(
            [
                sys.executable, "-m", "esp_idf_nvs_partition_gen.nvs_partition_gen",
                "generate", str(csv_path), str(bin_path), PARTITION_SIZE,
            ],
            check=True,
        )
    finally:
        csv_path.unlink(missing_ok=True)

    token_path.write_text(token_hex + "\n")

    print(f"\nWrote {bin_path.name} (flash this), {token_path.name} and {cert_path.name} (both for")
    print("trusted clients), and the private key stays only in secrets_key.pem/the partition image.")
    print(f"\nGive every trusted client the token from {token_path.name} (sent as the `auth` message's")
    print(f"`token` field, hex-encoded) and pin the cert in {cert_path.name} (self-signed - it won't")
    print("validate against a public CA, clients must trust this exact certificate).")
    print("\nFlash the partition (device must NOT be in use / disconnect any open client first):")
    print(f"  esptool.py --port <PORT> write_flash {PARTITION_OFFSET} {bin_path.name}")
    print("\n(If esptool.py isn't on your PATH, PlatformIO's bundled copy works too:")
    print("  ~/.platformio/penv/bin/python3 ~/.platformio/packages/tool-esptoolpy/esptool.py "
          f"--port <PORT> write_flash {PARTITION_OFFSET} {bin_path.name})")


if __name__ == "__main__":
    main()
