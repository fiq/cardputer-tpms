---
axis: method
---

# Development

Nix owns developer tooling. Repository commands are the shared local and CI
entrypoints.

Start with:

```sh
.agentic-template/bin/project help
.agentic-template/bin/project startup
.agentic-template/bin/project check
.agentic-template/bin/project doctor
```

This project's specialised commands:

| Command | What it runs |
|---|---|
| `project lint` | host build with `-Wall -Wextra -Werror` + passive-only and fixture-labelling fitness functions + `git diff --check` |
| `project test` | CMake host build, `ctest` (C++ acceptance suite + replay demo), Python capture-tool tests |
| `project build` | host build; set `TPMS_BUILD_FIRMWARE=1` to also cross-compile the ESP32-S3 firmware (build only, never upload) |
| `project run` | replays `tests/fixtures/replay_demo.jsonl` through `tpms_replay` — the serial-line demonstration, no hardware |

`image`, `image-test`, `e2e-test`, `contract-test`, `integration-test` and
`component-test` are explicitly not applicable (embedded firmware project;
physical paths are gated on owner approval — see
`docs/runbooks/firmware-build.md`).

Use `.agentic-template/bin/project docs` when you know the kind of work but not
which document to read first.

## Development lifecycle

```
/specialise ─► calibrate audience + app shape (plain language), right-size
                 architecture as a recorded, bought-into choice
     ▼
/ideate ─────► short-cycle multi-persona loop (Intent → Boundary → Delivery →
     (idea or     Quality gate) → structured change artifact
     narrative)
     ▼
project lint ► static analysis gate (shift-left): lint, type-check,
                 security, complexity — before tests
     ▼
outside-in ► acceptance test per WHEN/THEN scenario, fidelity by risk
    ATDD        (acceptance / component-integration / subcutaneous)
     ▼
/review ────► bounded boy-scout clean-up: code, language and architectural
                  smells, inappropriate coupling
     ▼
archive change → specs/capabilities/  +  wiki-tidy keeps docs and the
                  knowledge graph current
```

- Specs are OpenSpec-shaped, structured and agent-first (`specs/README.md`).
- The repo-native context store (`docs/context-store.md`) ties specs, profile,
  handoff, knowledge and validation into one query path.
- TOON is preferred for state/contracts; S-expressions are preferred for
  rules/compute when a project needs a compact policy DSL.
- Quality is standing, not a phase: reuse over duplication, pay in-path debt,
  docs land in the change, no silent TODOs.
- `project check-changes` validates specs; `project check-wiki` warns on wiki
  drift; `project install-hooks` opts into the pre-commit gate.

## Pre-commit gate

`project install-hooks` installs a gate that runs the checks declared in
`.agents/hooks.toon`. Run them any time with `project hooks`.

```
commit ──► secrets    (blocking)   ┐
           lint       (blocking)   ├─ concurrent, each with a timeout
           wiki-drift (advisory)   ┘
```

- checks run concurrently, so the gate costs its slowest check, not the sum;
- `blocking: true` stops the commit; `blocking: false` reports and continues;
- an unspecialised `project` target is skipped, not failed;
- edit `.agents/hooks.toon` to add or unblock a check — no reinstall needed;
- keep it to a couple of seconds. Slow analysis belongs in CI. A gate people
  bypass with `--no-verify` is worse than no gate.
- Non-trivial handoff notes include the spec reference or no-spec rationale,
  fitness-function delta or no-change rationale, validation and knowledge
  update.

## Research-driven consultation during /specialise

When `/specialise` finds undecided stack dimensions (greenfield, partial
evidence, or an explicit reconsideration request), the decide phase loads only
the relevant `consult/*` skills:

- `consult/stack-research` — researched framework/frontend/database shortlists
  with a recommendation; each candidate passes `consult/dependency-vetting`.
- `consult/budget-hosting` — budget tier to hosting shortlist, routing to the
  matching infra skill (`infra-fly`, `infra-aws`, `infra-k8s`).
- `consult/repo-topology` — monorepo vs separate repos with a coordination
  tracker for the split case.
- `consult/dependency-vetting` — hard CVE/maintenance/licence/typosquat rules
  applied before any dependency is offered.

Every consultation ends in a `PROJECT_PROFILE.toon` decision plus an ADR for
material choices. Evidence always wins over consultation.
