#!/usr/bin/env python3
"""Automated mutation tester for the TPMS-004 core (no dependencies).

Each mutant is a small, line-anchored source edit (comparison flip, constant
change, dropped guard). The working tree is NEVER modified: the repository is
copied to a temp dir, the edit applied there, the host suite built and run,
and the mutant is expected to turn at least one NAMED test RED. A surviving
mutant is reported as a gap.

    tools/mutate.py            # run every mutant
    tools/mutate.py --list     # show mutants, run nothing
    tools/mutate.py M3 M5      # run selected mutants
"""
import argparse
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# (id, file, find, replace, test that must fail)
MUTANTS = [
    ("M11", "core/src/registry.cpp",
     "if (is_protected(i)) {",
     "if (false) {",
     "host_registry_bound_quiet_is_protected"),
    ("M12", "core/src/registry.cpp",
     "if (victim == kNoRegistryIndex ||\n          static_cast<int32_t>(last - victim_last) <= 0) {",
     "if (victim == kNoRegistryIndex ||\n          static_cast<int32_t>(last - victim_last) < 0) {",
     "host_registry_eviction_tiebreak_deterministic"),
    ("M13", "core/src/registry.cpp",
     "if (!identity_is_set(identity)) {\n    return kNoRegistryIndex;",
     "if (false) {\n    return kNoRegistryIndex;",
     "host_registry_unset_identity_refused"),
    ("M14", "core/src/registry.cpp",
     "return a.type == b.type && std::memcmp(a.addr, b.addr, 6) == 0;",
     "return std::memcmp(a.addr, b.addr, 6) == 0;",
     "host_registry_address_type_distinguishes"),
    ("M15", "core/src/assignment_store.cpp",
     "if (assignment_crc32(data + 4, crc_offset - 4) != stored) {",
     "if (false) {",
     "host_store_corruption_is_defaults"),
    ("M16", "core/src/assignment_store.cpp",
     "if (data[4] != kAssignmentRecordVersion) {",
     "if (false) {",
     "host_store_unknown_version_rejected"),
    ("M17", "core/src/assignment_store.cpp",
     "if (wheel_raw < 1 || wheel_raw > kWheelCount) {\n      continue;",
     "if (false) {\n      continue;",
     "host_store_invalid_entries_dropped"),
    ("M18", "core/src/sightings.cpp",
     "event.source = reading.frame.source;",
     "event.source = Source::advertisement;",
     "host_sightings_event_source_retained"),
    ("M19", "core/src/sightings.cpp",
     "if (device.summary.event_count >= cap_for(device)) {",
     "if (device.summary.event_count >= kSightingsPinnedEvents) {",
     "host_sightings_ring_keeps_first_drops_interior"),
    ("M20", "core/src/sightings.cpp",
     "if (magnitude >= kSightingsRssiDelta) {",
     "if (magnitude > kSightingsRssiDelta + 100) {",
     "host_sightings_rssi_delta_stores_event"),
    ("M21", "core/src/sightings.cpp",
     "if (devices_[i].summary.pinned) {\n      continue;\n    }",
     "if (false) {\n      continue;\n    }",
     "host_sightings_pinned_never_evicted"),
    ("M22", "core/src/sightings.cpp",
     "if (s.pinned && pinned_left > 0) {\n      --pinned_left;",
     "if (false) {\n      --pinned_left;",
     "host_sightings_persisted_payload_excludes_unpinned_raw"),
    ("M23", "core/src/diag_session.cpp",
     "return request == DiagRequest::pressure_temperature;",
     "return request != DiagRequest::none;",
     "host/diag_forbidden_values_refused"),
    ("M24", "core/src/ui_controller.cpp",
     "if (row_is_bound(selected_)) {",
     "if (false) {",
     "host/ui_enter_bound_opens_big"),
    ("M25", "core/src/ui_controller.cpp",
     "pending_release_index_ = index;  // resolved NOW: shifts cannot retarget",
     "pending_release_index_ = position;  // mutation: position, not index",
     "host/ui_release_stays_on_its_registry_row"),
    ("M26", "core/src/display.cpp",
     "if (list_pos == strongest) {",
     "if (list_pos == strongest + 1) {",
     "host/display_discover_strongest_marker"),
]


def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("ids", nargs="*")
    ap.add_argument("--list", action="store_true")
    args = ap.parse_args(argv)
    selected = [m for m in MUTANTS if not args.ids or m[0] in args.ids]
    if args.list:
        for mid, path, find, replace, test in selected:
            print(f"{mid}: {path} :: {find[:50]!r} -> {test}")
        return 0
    survived = []
    for mid, path, find, replace, test in selected:
        with tempfile.TemporaryDirectory() as tmp:
            work = Path(tmp) / "repo"
            shutil.copytree(ROOT, work, ignore=shutil.ignore_patterns(
                ".git", ".pio", "build-host", ".worktrees", "__pycache__"))
            target = work / path
            text = target.read_text()
            if find not in text:
                print(f"{mid}: SITE-NOT-FOUND in {path}")
                survived.append(mid)
                continue
            target.write_text(text.replace(find, replace, 1))
            build = work / "build-mut"
            r = run(["cmake", "-S", ".", "-B", str(build),
                     "-DCMAKE_BUILD_TYPE=Release"], cwd=work)
            if r.returncode != 0:
                print(f"{mid}: BUILD-FAILED (mutant rejected by compiler)")
                survived.append(mid)
                continue
            r = run(["cmake", "--build", str(build), "-j", "8"], cwd=work)
            if r.returncode != 0:
                print(f"{mid}: BUILD-FAILED")
                survived.append(mid)
                continue
            tests = build / "tests" / "host" / "tpms_host_tests"
            r = run([str(tests)], cwd=work)
            failed_ids = {line.split()[1] for line in r.stdout.splitlines()
                          if line.startswith("FAIL ")}
            killed = test in failed_ids
            print(f"{mid}: {'KILLED by ' + test if killed else 'SURVIVED'}")
            if not killed:
                survived.append(mid)
    if survived:
        print("SURVIVORS:", ", ".join(survived))
        return 1
    print("ALL MUTANTS KILLED")
    return 0


if __name__ == "__main__":
    sys.exit(main())
