#!/usr/bin/env bash
# Replay demo acceptance (T6): the host CLI turns a labelled synthetic
# capture into serial lines. Sleep frames must never imply a measurement;
# an awake frame after a long gap must report stale with an age.
set -euo pipefail

replay="$1"
fixture="$2"

out="$("$replay" "$fixture")"

echo "$out"

grep -q "state=fresh" <<<"$out" || { echo "replay demo: no fresh state"; exit 1; }
grep -q "state=stale" <<<"$out" || { echo "replay demo: no stale state"; exit 1; }
grep -q "state=missing" <<<"$out" || { echo "replay demo: no missing state"; exit 1; }
grep -q "pressure=290.0kPa" <<<"$out" || { echo "replay demo: no 290.0kPa"; exit 1; }
grep -q "battery=unavailable" <<<"$out" || { echo "replay demo: no unavailable battery"; exit 1; }
grep -q "battery=3.050V" <<<"$out" || { echo "replay demo: no 3.050V"; exit 1; }
grep -q "source=advertisement" <<<"$out" || { echo "replay demo: no source"; exit 1; }
grep -q "age=" <<<"$out" || { echo "replay demo: no age"; exit 1; }
grep -q "awake=2" <<<"$out" || { echo "replay demo: no awake count"; exit 1; }
grep -q "adverts=" <<<"$out" || { echo "replay demo: no advert count"; exit 1; }

echo "PASS host/replay_demo_synthetic_capture"
