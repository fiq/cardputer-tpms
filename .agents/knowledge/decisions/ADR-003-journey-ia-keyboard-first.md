---
id: ADR-003
type: decision
title: Journey IA with explicit wheel identity and keyboard-first controls
status: proposed
summary: Five-screen journey IA (discover, assign, wheel, compare, diag) closes the false wheel-identity association, makes signal a hint only, drives keyboard and console through one host-tested controller, and uses the official M5Cardputer SDK keyboard (compile-verified, physically unverified).
owners: [tech-lead, architect]
tags: [adr, ux, identity, keyboard, honesty]
relates_to:
  - ADR-002
  - CON-001
  - DOM-001
decisions:
  - journey_ia_explicit_wheel_identity
  - signal_is_hint_never_identity
  - keyboard_first_official_sdk_unverified
  - voltage_primary_word_plus_colour
risks:
  - the Cardputer keyboard is compile-verified only; board detection on the generic devkitc-1 target is an open unknown, so no readiness claim is made
  - undo is one level; a deeper history is unjustified without evidence
evidence:
  - docs/decisions/0003-journey-ia-keyboard-first.md
  - specs/changes/TPMS-003-ux/design.md
  - tests/host/test_ui_controller.cpp
  - tests/host/test_display.cpp
---

# ADR-003 — Journey IA, explicit wheel identity, keyboard-first

See [docs/decisions/0003-journey-ia-keyboard-first.md](../../../docs/decisions/0003-journey-ia-keyboard-first.md)
for the full context, decision and consequences. Key points:

1. Five screens: DISCOVER (candidates, no wheel words), ASSIGN (car glyph,
   two-enter staging), WHEEL (voltage primary), COMPARE (unassigned wheels
   are empty outlines, never candidate sensors), DIAG (honest status).
2. One host-tested controller (`UiController` + `KeyEdges`) behind both the
   keyboard and the serial console.
3. Signal strength is a bar + dBm + the word hint, never identity; no code
   path sorts or assigns by RSSI.
4. The keyboard uses the official M5Cardputer SDK (TCA8418 on Adv, GPIO
   matrix on the original) and is compile-verified only.
