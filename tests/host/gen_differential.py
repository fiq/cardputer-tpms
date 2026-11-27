#!/usr/bin/env python3
"""Generate tests/fixtures/differential_vectors.json (run once, documented).

Cross-check source: the pinned MIT reference decoder
anufryieu/tesla-tpms-ble @ dd5cd70
(custom_components/tesla_tpms_ble/decoder.py, dependency-free).

Every vector is SYNTHETIC: payloads are constructed to cover nominal, extreme,
implausible, sleep and truncated shapes. Expected values come from running the
reference decoder, so the C++ implementation is checked against an independent
reimplementation of the same documented layout, not against itself.

Usage:
  python3 tests/host/gen_differential.py /path/to/upstream/checkout out.json
"""
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(sys.argv[1]) / "custom_components" / "tesla_tpms_ble"))
import decoder  # noqa: E402  (pinned reference implementation)

# (hex manufacturer payload, note). All synthetic.
VECTORS = [
    ("01fe03", "real-shape sleep frame (upstream capture shape)"),
    ("01020a8601480e", "truncated awake"),
    ("01020a8601480e", "nominal awake"),
    ("01020a860148ea0b", "nominal awake battery 3050"),
    ("010205c830ea0b", "high pressure"),
    ("01020a0a009a0b", "room temp low battery"),
    ("01020affff3004d2", "max pressure implausible"),
    ("01020a86feea0b", "negative temp extreme"),
    ("01020a8619a00b", "high temp"),
    ("01020a861ff0a00b", "boundary battery low"),
    ("01020a861fc60b", "boundary battery high"),
    ("010203e8480bb8", "42 psi placard-ish"),
    ("01020fa030ea0b", "high kPa"),
    ("01020fa030ea2b", "battery 11000 implausible"),
    ("0102", "too short"),
    ("010203", "sleep status 3 with nothing after"),
    ("010203e8480ea0b"[:14], "sleep status with residual bytes"),
    ("010204e8480ea0b"[:14], "sleep status 4 residual"),
    ("010205", "awake status 5 truncated"),
    ("010205e848", "awake truncated mid"),
    ("ffff0a86148ea0b"[:14], "unknown byte0/1"),
    ("01020a8614be0b", "battery 3054"),
    ("01020a86140a0b", "battery 2570"),
    ("01020a8614c40b", "battery 3140"),
    ("01020c1e3c8c0b", "typical loaded"),
    ("01020c4864ba0b", "hot high pressure"),
    ("01020b545ce80b", "warm mid"),
]


def main() -> int:
    out = Path(sys.argv[2])
    records = []
    for hexstr, note in VECTORS:
        payload = bytes.fromhex(hexstr)
        reading = decoder.decode(payload)
        rec = {
            "label": "synthetic",
            "payload_hex": hexstr,
            "note": note,
        }
        if reading is None:
            rec["expected"] = None
        else:
            rec["expected"] = {
                "awake": reading.awake,
                "pressure_bar": reading.pressure_bar,
                "temperature_c": reading.temperature_c,
                "battery_volts": reading.battery_volts,
            }
        records.append(rec)
    import hashlib

    dec_path = (
        Path(sys.argv[1]) / "custom_components" / "tesla_tpms_ble" / "decoder.py"
    )
    provenance = (
        "# synthetic differential vectors - expected values produced by the\n"
        "# pinned MIT reference decoder anufryieu/tesla-tpms-ble @ dd5cd70\n"
        f"# decoder.py sha256 {hashlib.sha256(dec_path.read_bytes()).hexdigest()}\n"
        "# profile: default (kPa absolute / Celsius native)\n"
        "# columns: payload_hex note awake pressure_bar temperature_c battery_volts\n"
        "# '-' means the reference produced no value for that field\n"
    )
    lines = [provenance]
    for rec in records:
        exp = rec.get("expected")
        if exp is None:
            row = ["none", "-", "-", "-"]
        else:
            row = [
                "1" if exp["awake"] else "0",
                "-" if exp["pressure_bar"] is None else repr(exp["pressure_bar"]),
                "-" if exp["temperature_c"] is None else repr(exp["temperature_c"]),
                "-" if exp["battery_volts"] is None else repr(exp["battery_volts"]),
            ]
        lines.append(
            "\t".join([rec["payload_hex"], rec["note"].replace("\t", " ")] + row) + "\n"
        )
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text("".join(lines))
    print(f"wrote {len(records)} vectors to {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
