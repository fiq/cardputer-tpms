# Intake — M5Stack Cardputer board revision (2026-11-27)

**Question.** Which board is the target: Cardputer ADV or Stamp-S3A? Does the
official documentation confirm the exact internal board revision?

**Source.** <https://docs.m5stack.com/en/core/Cardputer_Mesh_Kit>
**Fetched.** 2026-11-27 (UTC), by the W2 firmware worker over the network.

## What the page actually says

Direct statements, quoted from the fetched page:

- "The kit centers around the **Cardputer-Adv** core controller …"
- "**Cardputer-Adv** is a card-sized portable programmable controller built on
  the **Stamp-S3A** module (based on ESP32-S3FN8)."
- "It features a 1.14" LCD screen and a 56-key compact keyboard …"
- Features list: "Stamp-S3A core module (ESP32-S3FN8)", "56-key keyboard with
  160gf comfortable key actuation", "1.14" LCD screen (240 x 135px)".
- Specifications table: SoC "ESP32-S3FN8 @ Xtensa 32-bit LX7 dual-core
  processor, clock frequency 240MHz"; Flash "8MB"; Display "ST7789V2 @ 1.14",
  240 x 135px"; Keyboard "56 keys (4 x 14)".
- The page's own PlatformIO example for this kit is:

  ```ini
  [env:m5stack-cardputer-mesh-kit]
  platform = espressif32@6.12.0
  board = esp32-s3-devkitc-1
  framework = arduino
  ```

- Version Change table (only row): "2026.7.13 — Battery capacity changed from
  1750mAh to 1500mAh."

## Finding

**ADV and Stamp-S3A are not competing revisions.** They name different things:

| Term | What the page says it is |
|---|---|
| Cardputer-Adv | the product / core controller (whole device) |
| Stamp-S3A | the ESP32-S3FN8 module inside the Cardputer-Adv |

So the target family is confirmed: Cardputer-Adv built on a Stamp-S3A module,
ESP32-S3FN8, 8 MB flash, 1.14" 240x135 display, 56-key keyboard.

**The page does not confirm the exact revision of the owner's physical unit.**
It gives no serial/lot lookup, no board revision field, and no per-unit
identification. It does show that at least one revision point exists (the
2026-07-13 battery change), and the schematics link is labelled
`Sch_M5CardputerAdv_v1.0_2025_06_20`, which is a schematic revision, not proof
of the unit in hand. Therefore:

- board family and architecture: **confirmed**;
- exact internal board revision of the owner's device: **NOT confirmed**;
- flashability of this build against that unit: **unverified**, and flashing
  remains gated on explicit owner approval.

## Consequence for the firmware build

The vendor's own PlatformIO snippet targets `board = esp32-s3-devkitc-1` on the
official `espressif32` platform — the same fallback this project uses, because
the official platform (6.13.0 here) has no `m5stack-cardputer` board id. This is
supporting evidence for the fallback, not proof of pin-level compatibility; no
flash claim is made.

## Uncertainties kept open

- Exact unit revision (schematic/PCB revision, battery variant) — unverified.
- Whether the owner's unit matches the 8 MB / no-PSRAM target — assumed from the
  page, not measured on the device.
- The M5Stack page is a product page for the Cardputer *Mesh Kit* (SKU K152);
  the plain Cardputer-Adv product page was not separately fetched in this
  timebox.
