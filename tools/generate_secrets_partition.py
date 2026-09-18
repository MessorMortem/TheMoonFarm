#!/usr/bin/env python3
"""Generates a fresh Network API pre-shared key and the NVS partition image that carries it.

The key never lives in the compiled firmware (see src/net/SecureChannel.* / AGENTS.md "Secure
Channel") - it's read at boot from its own small NVS partition ("secrets" in partitions.csv), flashed
independently of the application binary. Rotating the key is then just re-running this script and
reflashing that one small partition, not rebuilding/reflashing the whole firmware.

Requires: pip install esp-idf-nvs-partition-gen

Usage:
    python3 tools/generate_secrets_partition.py

Writes (both gitignored):
    secrets_partition.bin - flash this to the "secrets" partition's offset (see partitions.csv)
    secrets_key.hex       - the raw key, for distributing to trusted clients out of band. Keep it safe;
                             this file is the only record of the key once written.
"""
import csv
import secrets
import subprocess
import sys
from pathlib import Path

PARTITION_OFFSET = "0x290000"
PARTITION_SIZE = "0x3000"
NVS_NAMESPACE = "secrets"
NVS_KEY = "psk"


def main() -> None:
    root = Path(__file__).resolve().parent.parent
    csv_path = root / "secrets_partition_input.csv"
    bin_path = root / "secrets_partition.bin"
    key_path = root / "secrets_key.hex"

    key_hex = secrets.token_bytes(32).hex()

    with csv_path.open("w", newline="") as f:
        writer = csv.writer(f)
        writer.writerow(["key", "type", "encoding", "value"])
        writer.writerow([NVS_NAMESPACE, "namespace", "", ""])
        writer.writerow([NVS_KEY, "data", "hex2bin", key_hex])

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

    key_path.write_text(key_hex + "\n")

    print(f"\nWrote {bin_path.name} (flash this) and {key_path.name} (the raw key).")
    print(f"Give the key in {key_path.name} to every trusted client, out of band - it is never sent")
    print("over the network in any form.")
    print("\nFlash it (device must NOT be in use / disconnect any open Network API client first):")
    print(f"  esptool.py --port <PORT> write_flash {PARTITION_OFFSET} {bin_path.name}")
    print("\n(If esptool.py isn't on your PATH, PlatformIO's bundled copy works too:")
    print("  ~/.platformio/penv/bin/python3 ~/.platformio/packages/tool-esptoolpy/esptool.py "
          f"--port <PORT> write_flash {PARTITION_OFFSET} {bin_path.name})")


if __name__ == "__main__":
    main()
