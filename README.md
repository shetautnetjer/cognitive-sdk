# Cognitive SDK (`v0.1.0` Experimental)

[Research proposal: Agent-designed harnesses and runtimes](docs/agent-designed-runtimes.md)

Portable C++20 native computational operators, mathematical System 0 faculties, typed observation/verification primitives, and optional CUDA acceleration hooks.

- **Zero third-party dependencies** in core (`-std=c++20 -Wall -Wextra -Werror -Wpedantic`).
- **Targets exported:** `CognitiveSDK::core` (backward-compatible `adi_cog_core` alias) and `adi-cog` CLI (`self-test`, `sim-run`, `compute`, `bellman-reach`, `iterative-correct`).
- **Namespaces preserved:** `adi::` (`v0.1.0` experimental compatibility contract).

## Build & Install

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
ctest --test-dir build --output-on-failure
cmake --install build --prefix /tmp/cognitive-sdk-prefix
```

## CMake Options
- `COGNITIVE_SDK_ENABLE_CUDA` (`OFF`): Reserved for profiled CUDA C++ kernels.
- `COGNITIVE_SDK_BUILD_SIM_FIXTURES` (`ON`): Synthetic simulation fixtures for `adi-cog sim-run`.
- `COGNITIVE_SDK_BUILD_TESTS` (`ON`): Unit & adversarial test suite (`test_adi_cog`).

## COG-01 CPU planner (experimental)

Include adi/work_plan.hpp and call adi::plan_work(board). See [the work-board contract](docs/work-plan.md). This is a pure decision over a coordinator-validated snapshot. Callers must validate receipt provenance, bind the generation to the whole manifest and inputs, charge cost and invalidate stale downstream work. No job bodies execute. A decision confers no permission. The companion COG-01 harness exposes this operator via attachments.work_board. The SDK also includes the earlier SDK-EVIDENCE-01 fix for unrecognized Bellman edge kinds.

## COG-02 · Carrying evidence across revisions

Use the optional previous board described in [the history contract](docs/work-history.md). A receipt can carry forward only when the check, its direct dependencies and its whole prerequisite chain still match. A newly observed result replaces the old result at that job and reopens its descendants. Unchanged failures still block completion. The retained list can include failed jobs. Never infer a pass from membership alone.

Supply a stamp for every job in both snapshots. Bind the stamp to all local inputs, code, settings and tools that affect the outcome. A missing dependency or a stale stamp can make reuse unsound. Validate the evidence, scope and complete manifest outside this pure planner. Keep original receipts immutable. Use a distinct revision for the next board. To force a fresh run omit previous and start without current receipts.

## COG-03 · Reads behind a stored claim

Include adi/read_evidence.hpp. Call adi::audit_reads(crystal,current,basis) with the original trace, fresh source values (a JsonObject), and a fingerprint binding the program, configuration and environment. The trace object contains a matching string basis, boolean complete and a reads object holding the original values under their input keys. A changed value marks the claim for rechecking. Missing values, unknown coverage, malformed trace fields or a different basis require checking too. Only an authenticated complete trace for a deterministic operation can justify reuse.

Call reopen() on the returned ReadAudit before using any item in different. An empty difference list can also mean insufficient evidence. After rechecking replace the trace even if the answer stayed equal. Seal observations outside the model. An omitted read incorrectly labeled complete can leave a stale claim undetected.

## COG-04 · Specialist decisions

Include `adi/specialist.hpp` and call `adi::assess_specialist(window)` on a closed evaluation window. Rows contain unique nonempty build IDs, binary observations and matching score arrays in [0,1]. The four link targets measure executable byte changes. The fifteen test targets measure nonzero exits. The caller owns target ordering, chronology, provenance and separation of training from evaluation.

The function compares mean squared prediction error against a baseline. For tests it adds one quarter of the mean fraction of earlier passing checks on failing builds. Stable ties follow input order. Trust requires at least six builds, a failure for the test task and a loss advantage of at least 0.005. The limit is 1024 builds. Insufficient evidence sends a candidate back for training or removes its advisory role. Invalid evidence routes to baseline with status invalid. Treat that as an error.

The selection step can retain v1, promote v2 or retire both. An audit judges the already chosen route and can suspend it. No route may waive a check. See [the experiment and evidence](https://github.com/shetautnetjer/LANG-01/tree/cog-04/cog04) for the exact data split, model receipts and outcome.
