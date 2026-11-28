"""Host tests for `project deploy` (.agentic-template/bin/tpms-deploy).

Covers the owner-approval gate and the PlatformIO command construction using
a FAKE pio executor on PATH — no real subprocess flashing, no serial port, no
hardware, and TPMS_ALLOW_FLASH is never set for a real deploy path (the fake
executor only logs its argv and exits with a scripted code).

Prints PASS/FAIL lines with the deploy gate test ids from
specs/changes/TPMS-004-registry-persistence/change.toon (DT- family).
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEPLOY = REPO / ".agentic-template" / "bin" / "tpms-deploy"

# Fake PlatformIO executor: appends each invocation to $FAKE_PIO_LOG, then
# exits 1 when FAKE_BUILD_FAIL / FAKE_UPLOAD_FAIL select that phase.
# Deliberately refuses to touch any device or port.
FAKE_PIO = """\
#!/bin/sh
printf '%s\\n' "$*" >> "$FAKE_PIO_LOG"
case "$*" in
  *"-t upload"*)
    [ -n "$FAKE_UPLOAD_FAIL" ] && exit 1
    exit 0
    ;;
  *)
    [ -n "$FAKE_BUILD_FAIL" ] && exit 1
    exit 0
    ;;
esac
"""


def check(test_id: str, condition: bool, detail: str = "") -> None:
    if condition:
        print(f"PASS {test_id}")
    else:
        FAILURES.append(test_id)
        print(f"FAIL {test_id} {detail}")


FAILURES: list[str] = []


class DeployGateTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="tpms-deploy-test-")
        self.addCleanup(self.tmp.cleanup)
        self.log = Path(self.tmp.name) / "fake-pio.log"
        bin_dir = Path(self.tmp.name) / "bin"
        bin_dir.mkdir()
        self.pio = bin_dir / "pio"
        self.pio.write_text(FAKE_PIO)
        self.pio.chmod(0o755)
        self.base_env = {
            "PATH": str(bin_dir),  # ONLY the fake executor: no real toolchain
            "FAKE_PIO_LOG": str(self.log),
            "PLATFORMIO_CORE_DIR": str(Path(self.tmp.name) / "pio-core"),
        }

    def run_deploy(self, args, *, allow_flash, extra_env=None):
        env = dict(self.base_env)
        env.pop("TPMS_ALLOW_FLASH", None)
        if allow_flash:
            env["TPMS_ALLOW_FLASH"] = "1"
        env.update(extra_env or {})
        return subprocess.run(
            [sys.executable, str(DEPLOY), *args],
            cwd=str(REPO),
            env=env,
            stdout=subprocess.PIPE,
            stderr=subprocess.STDOUT,
            text=True,
            timeout=60,
        )

    # ---- DT-1: approval gate refuses BEFORE anything else -------------
    def test_dt1_refuses_without_owner_variable(self):
        result = self.run_deploy(["cardputer"], allow_flash=False)
        check("deploy/refuses_without_owner_variable", result.returncode == 2,
              f"exit {result.returncode}")
        check("deploy/refusal_names_variable", "TPMS_ALLOW_FLASH" in result.stdout)
        check("deploy/refusal_says_how_to_rerun", "nix run .#deploy" in result.stdout)
        check("deploy/refusal_names_stationary_rule", "STATIONARY" in result.stdout)

    def test_dt1_gate_fires_without_toolchain_installed(self):
        # The gate must not depend on pio: PATH has no pio at all here and the
        # fake executor is outside the PATH given to the script.
        env = dict(self.base_env)
        env["PATH"] = str(Path(self.tmp.name) / "bin-empty")
        (Path(self.tmp.name) / "bin-empty").mkdir(exist_ok=True)
        merged = {
            "PATH": env["PATH"],
            "FAKE_PIO_LOG": str(self.log),
            "PLATFORMIO_CORE_DIR": env["PLATFORMIO_CORE_DIR"],
        }
        result = subprocess.run(
            [sys.executable, str(DEPLOY), "cardputer"],
            cwd=str(REPO), env=merged,
            stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=60,
        )
        check("deploy/gate_fires_without_toolchain",
              result.returncode == 2 and "TPMS_ALLOW_FLASH" in result.stdout,
              f"exit {result.returncode}: {result.stdout}")
        check("deploy/no_toolchain_error_before_gate",
              "pio not found" not in result.stdout)

    def test_dt1_gate_precedes_any_execution(self):
        result = self.run_deploy(["cardputer", "--monitor"], allow_flash=False)
        check("deploy/gate_precedes_any_execution",
              not self.log.exists() or self.log.read_text() == "",
              f"fake executor ran: {self.log.read_text() if self.log.exists() else ''}")

    # ---- DT-2: command construction through the fake executor ---------
    def invocations(self):
        return [line for line in self.log.read_text().splitlines() if line]

    def test_dt2_build_then_upload_commands(self):
        result = self.run_deploy(["cardputer"], allow_flash=True)
        check("deploy/build_upload_exit_zero", result.returncode == 0,
              f"exit {result.returncode}: {result.stdout}")
        inv = self.invocations()
        check("deploy/build_command_construction",
              inv[:1] == ["run -e cardputer"], f"got {inv}")
        check("deploy/upload_command_construction",
              len(inv) >= 2 and inv[1] == "run -e cardputer -t upload", f"got {inv}")
        check("deploy/no_upload_port_by_default",
              all("--upload-port" not in line for line in inv), f"got {inv}")
        check("deploy/no_monitor_by_default",
              not any("device monitor" in line for line in inv), f"got {inv}")

    def test_dt2_port_passthrough(self):
        self.run_deploy(["cardputer-ui", "--port", "/dev/ttyACM0"], allow_flash=True)
        inv = self.invocations()
        check("deploy/upload_port_passthrough",
              len(inv) >= 2 and "--upload-port /dev/ttyACM0" in inv[1], f"got {inv}")

    def test_dt2_monitor_optional_and_construction(self):
        self.run_deploy(["cardputer-diag", "--monitor", "--port", "/dev/ttyACM0"],
                        allow_flash=True)
        inv = self.invocations()
        check("deploy/monitor_command_construction",
              len(inv) >= 3 and inv[2] == "device monitor -b 115200 --port /dev/ttyACM0",
              f"got {inv}")
        check("deploy/monitor_runs_after_upload",
              len(inv) >= 3 and "-t upload" in inv[1], f"got {inv}")

    def test_dt2_unknown_environment_refused(self):
        result = self.run_deploy(["cardputer-nope"], allow_flash=False)
        # argparse rejection (invalid choice), distinct from the approval
        # gate's exit 2, and nothing executed either way.
        check("deploy/unknown_environment_refused",
              result.returncode == 2 and "invalid choice" in result.stdout
              and not self.log.exists(),
              f"exit {result.returncode}: {result.stdout}")

    # ---- DT-3: failure propagation -------------------------------------
    def test_dt3_build_failure_stops_before_upload(self):
        result = self.run_deploy(["cardputer"], allow_flash=True,
                                 extra_env={"FAKE_BUILD_FAIL": "1"})
        check("deploy/build_failure_reports",
              "DEPLOY FAILED (build)" in result.stdout, result.stdout)
        check("deploy/build_failure_propagates", result.returncode != 0,
              f"exit {result.returncode}")
        check("deploy/build_failure_skips_upload",
              len(self.invocations()) == 1, f"got {self.invocations()}")

    def test_dt3_upload_failure_reported(self):
        result = self.run_deploy(["cardputer"], allow_flash=True,
                                 extra_env={"FAKE_UPLOAD_FAIL": "1"})
        check("deploy/upload_failure_reported",
              "DEPLOY FAILED (upload" in result.stdout, result.stdout)
        check("deploy/upload_failure_propagates", result.returncode != 0,
              f"exit {result.returncode}")
        check("deploy/upload_failure_skips_monitor",
              len(self.invocations()) == 2, f"got {self.invocations()}")


if __name__ == "__main__":
    outcome = unittest.main(exit=False, verbosity=0).result
    errored = [t for t, _ in outcome.errors]
    if FAILURES or errored or outcome.failures:
        print(f"DEPLOY TOOL TESTS FAILED ({len(FAILURES)} checks, "
              f"{len(errored)} errors, {len(outcome.failures)} unittest failures)")
        sys.exit(1)
    print("DEPLOY TOOL TESTS OK")
    sys.exit(0)
