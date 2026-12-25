# Cognitive SDK (`v0.1.0` Experimental)

[Research proposal: Agent-designed harnesses and runtimes](docs/agent-designed-runtimes.md)

[PTAH-01 typed evidence and LANG replay](docs/ptah.md)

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

## License

The original work in this repository is available under the [MIT + NO CLAUDE License (MITNC-1.0)](LICENSE). Section 2 excludes Anthropic and the other parties defined there. Copies and derivatives must preserve the applicable notices and restrictions. See the license for the independent-user provision and full terms.

Third-party materials retain their original terms. This license does not cover external works linked from this repository.

[Standalone Ptah checkpoint bridge](docs/checkpoint-bridge.md) exports
verified text observations through a separately installed executable.

### PTAH-25 candidate

Use `adi-cog-checkpoint CURRENT REGISTRY --watch` with the usual ID, epoch, expected and observed columns. Both values must be file:absent, env:absent or a file: or env: prefix followed by v and a lowercase 64-digit hex digest. Use `adi/watch.hpp` to validate payload syntax. Unknown states withhold the entire export. Pin the host capture plan, supply independent evidence and avoid sensitive values. Verify through the separate Ptah watch guard.

[PTAH-33 receipt mirror](docs/receipt-delta.md) stages ordered receipt
changes against independently supplied scope, epoch and full-state pins.

### Component receipts

Use `adi::replay::ComponentMirror` from `adi/receipt_delta.hpp` only for
an explicitly chosen PTAH-36 stream. The existing `ReceiptMirror` still
requires PTAH-33. Start a fresh mirror and independently verify full state
and coverage at a format change. Supply trusted scope, epoch and root on
each call. A rejected delta leaves historical state only.
