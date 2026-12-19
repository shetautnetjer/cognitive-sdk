# Let agents build their own harnesses and runtimes

**Design proposal · No new API or performance claim.** The current foundation is the portable C++20 operator library. The research goal is to measure how much more a fixed foundation model can accomplish when it can design, test and revise the way it works.

## What an agent should be able to do

Given an objective, evidence and a resource budget, Aya or another agent should be able to discover available computations, compose them into a task-specific harness, and build a runtime that executes that harness. A runtime may change scheduling, batching, caching or execution backends. A harness may change what to investigate, which skills to combine and when to stop. Record each version separately so experiments can isolate their effects.

LangChain and LangGraph are useful reference points for tools and stateful execution. The research question here is whether the agent can invent a better organization of work and demonstrate that improvement on unseen tasks. Parameter count alone cannot establish how much expertise is available.

## Proposed contracts

| Artifact | Minimum information |
| --- | --- |
| Capability | Version, typed inputs and outputs, preconditions, uncertainty semantics, estimated cost, side effects, backend and verification method |
| Skill | Objective, applicable conditions, graph fragment or procedure, dependencies, examples, failure cases and tests |
| Graph revision | Parent revision, stimulus, evidence for the change, operations, dependencies, join and stop rules, budget |
| Runtime recipe | Executor version, scheduling and cancellation policy, isolation requirements, resource ceilings, checkpoint format and replay inputs |
| Result | Value or explicit unknown, evidence references, provenance, measured resources, verifier outcome and failure details |

These are proposed data contracts. The harness owns its Graph IR, policy and execution decisions. The SDK should expose reusable operations for inspecting, composing, validating and comparing proposed work without embedding one preferred reasoning sequence. Keep the dependency direction from harness to SDK.

## Extending cognition

1. Inspect available capabilities. Prefer an existing skill or operator when it meets the need. A direct response is a valid plan.
2. When a gap recurs, describe a falsifiable improvement and the smallest new operator, skill or runtime that could deliver it.
3. Build a versioned candidate in isolation. Reject incompatible types, missing prerequisites, unbounded recurrence and requests beyond delegated authority. Runtime changes cannot grant permissions or rewrite the evaluator.
4. Compare the candidate with its parent on common fixtures and independent held-out cases. Record failures and regressions alongside gains. Retain the previous version for rollback.

Candidate extensions include JEPA-style state prediction, Gaussian uncertainty estimation, NeDO experiments, small decision models and formal checkers. Each must specify when its output is meaningful and when to abstain. Test behavioral changes before investing in specialized mathematics.

Preserve the dependency-free C++20 core. Keep Python bindings, model services and optional CUDA kernels behind adapters. Profile end-to-end latency including transfers and verify numerical agreement with a reference before selecting an accelerator.

## First acceptance test

Have two agents consume the same capability descriptions and produce different valid plans for one task. Replay each plan, substitute one runtime component, and check that evidence, budgets, authority decisions and outcomes remain attributable to the correct version. Include a malformed graph, a missing backend and an attempted privilege increase as negative cases.

See the [companion harness proposal](https://github.com/shetautnetjer/cognitive-harness/blob/docs/agent-designed-runtimes/docs/agent-designed-runtimes.md) for the experiment and evaluation design.
