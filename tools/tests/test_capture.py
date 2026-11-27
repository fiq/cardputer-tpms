"""Unit tests for the passive capture tool (S13, S14).

Prints PASS/FAIL lines with the acceptance test ids from
specs/changes/TPMS-001-passive-telemetry/change.toon.
"""
import json
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from tpms_capture import (  # noqa: E402
    build_monitor_command,
    build_scan_command,
    cmd_export,
    parse_btmon_text,
    pseudonymise,
)

TOOL = Path(__file__).resolve().parents[1] / "tpms_capture.py"

# Synthetic btmon sample (labelled synthetic: no real device is involved; the
# addresses and bytes are invented for this test, modelled on the btmon text
# format documented in BlueZ).
SYNTH_BTMON = """
> HCI Event: LE Meta Event (0x3e) plen 32
      LE Advertising Report (0x02)
        Num reports: 1
        Event type: ADV_IND (0x00)
        Address type: Random (0x01)
        Address: BC:6A:29:11:22:33 (Texas Instruments)
        Data length: 8
        02 01 06 06 ff 2b 02 01 fe 03 00 00
        RSSI: -62 dBm (0xc2)
> HCI Event: LE Meta Event (0x3e) plen 32
      LE Advertising Report (0x02)
        Num reports: 1
        Event type: ADV_NONCONN_IND (0x03)
        Address type: Random (0x01)
        Address: BC:6A:29:44:55:66 (Texas Instruments)
        Data length: 12
        02 01 06 06 ff 2b 02 01 02 0a 86 01 48 ea 0b
        RSSI: -71 dBm (0xb9)
> HCI Event: LE Meta Event (0x3e) plen 20
      LE Advertising Report (0x02)
        Num reports: 1
        Address: AA:BB:CC:DD:EE:FF (Unknown)
        Data length: 4
        03 ff 00 01
        RSSI: -90 dBm (0xa6)
"""

FAILURES: list[str] = []


def check(test_id: str, condition: bool, detail: str = "") -> None:
    if condition:
        print(f"PASS {test_id}")
    else:
        FAILURES.append(test_id)
        print(f"FAIL {test_id} {detail}")


class CaptureTests(unittest.TestCase):
    def test_s13_records_without_connecting(self):
        scan = build_scan_command("hci0")
        monitor = build_monitor_command("hci0")
        check("tools/capture_records_without_connecting", "--passive" in scan,
              f"scan command is not passive: {scan}")
        joined = " ".join(scan + monitor).lower()
        for banned in ("connect", "gatt", "pair", "bond"):
            check(f"tools/capture_records_without_connecting[{banned}]",
                  banned not in joined, f"command mentions {banned}")
        records = parse_btmon_text(SYNTH_BTMON)
        check("tools/capture_records_without_connecting[count]",
              len(records) == 3, f"parsed {len(records)} reports, want 3")
        first = records[0]
        self.assertEqual(first["source"], "advertisement")
        self.assertIn("adv_hex", first)
        self.assertIn("rssi", first)
        self.assertIn("ts_ms", first)
        check("tools/capture_records_without_connecting[fields]",
              first["adv_hex"].startswith("020106") and first["rssi"] == -62)

    def test_s14_export_redacts_identifiers(self):
        records = parse_btmon_text(SYNTH_BTMON)
        pseudonymised, mapping = pseudonymise(records)
        check("tools/capture_export_redacts_identifiers[pseudonyms]",
              sorted(mapping.values()) == ["unit-0001", "unit-0002", "unit-0003"]
              and all("address" not in r for r in pseudonymised),
              f"mapping={mapping}")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "in.jsonl"
            out = Path(tmp) / "out.jsonl"
            src.write_text("\n".join(json.dumps(r, sort_keys=True) for r in pseudonymised))
            rc = cmd_export(
                type("A", (), {"infile": str(src), "out": str(out), "label": "synthetic"})()
            )
            blob = out.read_text()
            mac = re.compile(r"\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b")
            check("tools/capture_export_redacts_identifiers[export]",
                  rc == 0 and not mac.search(blob) and '"label": "synthetic"' in blob,
                  f"rc={rc}")
            lines = [json.loads(l) for l in blob.splitlines()]
            check("tools/capture_export_redacts_identifiers[no_address_field]",
                  all("address" not in l and "unit" in l for l in lines))


def main() -> int:
    unittest.main(exit=False, verbosity=0)
    if FAILURES:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
