#!/usr/bin/env python3
"""Passive BlueZ TPMS capture tool (T8).

Records Tesla-protocol TPMS BLE advertisements without connecting to anything
and without transmitting scan requests, and exports captures with identifiers
replaced by sequential pseudonyms. Only labelled synthetic fixtures are ever
committed; real captures stay local.

Two modes:

  capture   run a passive scan on a local BlueZ adapter and record frames
  parse     convert an existing btmon text dump into the capture format
  export    pseudonymise a capture for fixtures

Passive guarantee: the live path shells out to ``hcitool lescan --passive``
(the controller listens but sends no SCAN_REQ) while ``btmon`` observes the
resulting advertising reports. No GATT, no connection, no writes, ever.

Record format (one JSON object per line):

  {"ts_ms": 1234, "source": "advertisement", "rssi": -62,
   "unit": "unit-0001", "adv_hex": "02010606ff2b0201fe03"}

``unit`` is a sequential pseudonym assigned by first-seen order. The raw
address is never written to the capture file; with ``--keep-addresses`` it is
written to a sidecar next to the capture so the owner can map units back.
"""
from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

PASSIVE_SCAN_FLAGS = ("--passive",)
FORBIDDEN_SUBSTRINGS = ("connect", "gatt", "pair", "bond", "enrol")


def build_scan_command(interface: str) -> list[str]:
    """The controller-enabling command. Passive mode is mandatory."""
    return ["hcitool", "-i", interface, "lescan", *PASSIVE_SCAN_FLAGS]


def build_monitor_command(interface: str) -> list[str]:
    """The HCI traffic observer. Observing sends nothing to the sensor."""
    return ["btmon", "-i", interface]


_ADDR_RE = re.compile(r"Address:\s*([0-9A-Fa-f:]{17})")
_DATA_LEN_RE = re.compile(r"Data length:\s*(\d+)")
_HEXBYTE_RE = re.compile(r"^[0-9a-fA-F]{2}(\s[0-9a-fA-F]{2})*\s*$")
_RSSI_RE = re.compile(r"RSSI:\s*(-?\d+)\s*dBm")


def parse_btmon_text(text: str, start_ms: int = 0) -> list[dict]:
    """Parse advertising reports out of btmon output.

    Tolerant by design: btmon's exact layout varies between BlueZ versions, so
    we look for the stable anchors (Address:, Data length:, hex bytes, RSSI:)
    and skip anything we do not fully understand rather than guessing.
    """
    records: list[dict] = []
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        if "LE Advertising Report" not in lines[i]:
            i += 1
            continue
        block: list[str] = []
        j = i + 1
        while j < len(lines) and lines[j].startswith((" ", "\t")):
            block.append(lines[j].strip())
            j += 1
        addr = data_len = rssi = None
        data_bytes: list[str] = []
        in_data = False
        for line in block:
            m = _ADDR_RE.search(line)
            if m:
                addr = m.group(1)
                continue
            m = _DATA_LEN_RE.search(line)
            if m:
                data_len = int(m.group(1))
                in_data = True
                continue
            m = _RSSI_RE.search(line)
            if m:
                rssi = int(m.group(1))
                in_data = False
                continue
            if in_data and _HEXBYTE_RE.match(line):
                data_bytes.extend(line.split())
            elif line and not line[0].isdigit() and ":" in line:
                in_data = False
        if addr and data_bytes and (data_len is None or len(data_bytes) >= data_len):
            hexstr = "".join(data_bytes)
            records.append(
                {
                    "ts_ms": start_ms + len(records),
                    "source": "advertisement",
                    "rssi": rssi if rssi is not None else 0,
                    "address": addr,
                    "adv_hex": hexstr,
                }
            )
        i = j
    return records


def pseudonymise(records: list[dict]) -> tuple[list[dict], dict[str, str]]:
    """Replace addresses with sequential pseudonyms, in place."""
    mapping: dict[str, str] = {}
    out = []
    for rec in records:
        addr = rec.pop("address", None)
        if addr is not None:
            unit = mapping.setdefault(addr, f"unit-{len(mapping) + 1:04d}")
            rec["unit"] = unit
        out.append(rec)
    return out, mapping


def write_capture(records: list[dict], path: Path) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("w", encoding="utf-8") as fh:
        for rec in records:
            fh.write(json.dumps(rec, sort_keys=True) + "\n")


def cmd_capture(args: argparse.Namespace) -> int:
    for tool in ("hcitool", "btmon"):
        if shutil.which(tool) is None:
            print(f"ERROR: {tool} not found on PATH", file=sys.stderr)
            return 2
    scan = build_scan_command(args.interface)
    monitor = build_monitor_command(args.interface)
    print("# passive scan (no scan requests):", " ".join(scan), file=sys.stderr)
    print("# observing with:", " ".join(monitor), file=sys.stderr)
    procs = {}
    try:
        procs["monitor"] = subprocess.Popen(
            monitor, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True
        )
        procs["scan"] = subprocess.Popen(
            scan, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
        )
        deadline = time.monotonic() + args.duration
        while time.monotonic() < deadline and procs["monitor"].poll() is None:
            time.sleep(0.2)
    finally:
        for proc in procs.values():
            proc.terminate()
        for proc in procs.values():
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
    text = procs["monitor"].stdout.read() if procs["monitor"].stdout else ""
    return finish_records(text, args)


def cmd_parse(args: argparse.Namespace) -> int:
    text = Path(args.infile).read_text(encoding="utf-8", errors="replace")
    return finish_records(text, args)


def finish_records(text: str, args: argparse.Namespace) -> int:
    records = parse_btmon_text(text)
    if not records:
        print("# no advertising reports understood; nothing written", file=sys.stderr)
        return 1
    records, mapping = pseudonymise(records)
    out = Path(args.out)
    write_capture(records, out)
    if args.keep_addresses and mapping:
        sidecar = out.with_suffix(out.suffix + ".addrmap")
        sidecar.write_text(
            "\n".join(f"{unit} {addr}" for addr, unit in mapping.items()) + "\n",
            encoding="utf-8",
        )
    print(f"# wrote {len(records)} records to {out}", file=sys.stderr)
    return 0


def cmd_export(args: argparse.Namespace) -> int:
    src = Path(args.infile)
    records = [json.loads(line) for line in src.read_text().splitlines() if line.strip()]
    seq = 0
    for rec in records:
        rec.pop("address", None)
        rec.pop("name", None)
        rec.pop("addr", None)
        rec.pop("local_name", None)
        if "unit" not in rec:
            seq += 1
            rec["unit"] = f"unit-{seq:04d}"
        rec["label"] = args.label
    mac_like = re.compile(r"\b(?:[0-9A-Fa-f]{2}:){5}[0-9A-Fa-f]{2}\b")
    blob = "\n".join(json.dumps(r, sort_keys=True) for r in records)
    if mac_like.search(blob):
        print("ERROR: export still contains a device address", file=sys.stderr)
        return 2
    write_capture(records, Path(args.out))
    print(f"# exported {len(records)} pseudonymised records to {args.out}", file=sys.stderr)
    return 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_cap = sub.add_parser("capture", help="run a passive scan and record")
    p_cap.add_argument("--interface", default="hci0")
    p_cap.add_argument("--duration", type=int, default=60)
    p_cap.add_argument("--out", default="captures/session.jsonl")
    p_cap.add_argument("--keep-addresses", action="store_true",
                       help="write the pseudonym->address map to a local sidecar")
    p_cap.set_defaults(func=cmd_capture)

    p_par = sub.add_parser("parse", help="convert a btmon text dump")
    p_par.add_argument("infile")
    p_par.add_argument("--out", default="captures/session.jsonl")
    p_par.add_argument("--keep-addresses", action="store_true")
    p_par.set_defaults(func=cmd_parse)

    p_exp = sub.add_parser("export", help="pseudonymise a capture for fixtures")
    p_exp.add_argument("infile")
    p_exp.add_argument("--out", required=True)
    p_exp.add_argument("--label", default="synthetic")
    p_exp.set_defaults(func=cmd_export)

    args = parser.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
