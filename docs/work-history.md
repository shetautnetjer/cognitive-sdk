# COG-02 acceptance contract

Extend the existing C++20 adi::plan_work(const JsonValue&) in src/work_plan.cpp. Keep the COG-01 contract for boards with no "previous" field, including the exact response shape. No new libraries, headers outside the SDK, actions or LLM calls. All invariants and limits in COG-01 still apply. The harness passes the board through unchanged on the deterministic path.

If "previous" is present it must be a complete, valid COG-01 board object with the same goal and a different revision, without a nested "previous". Both boards must be structurally valid including their receipts and DAGs. Complete here means all required structural fields. The old jobs may be pending or failed. All jobs in BOTH boards must also have a nonempty string "stamp" for local data, tools and check definition. Treat other extra fields per COG-01. On malformed inputs return status invalid and selected [], omit retained. Never fall back to a fresh run on malformed history.

For a structurally valid pair return the usual status and selected, plus "retained", a lexicographically sorted list of job IDs carried from the old board. A trusted caller supplies authenticated, deterministic receipts and complete manifests. Compare IDs, stamps and sets of direct dependency IDs exactly. A job may carry only if
- it exists in both boards with those three fields unchanged (row order, dependency order, cost, score and capacity may change),
- its old receipt is observed at the old revision, and
- every dependency is itself carried with a pass, transitively.

A current observed receipt at the current revision always supersedes the corresponding old receipt, preventing retention at that job AND its descendants. Old passes and old failures are both eligible to carry. A retained failure gives conflict. An observed receipt at another revision or a prediction on the current job has no effect on carry. Only a job without a superseding receipt can be retained. Include all retained IDs even on conflict, complete or deferred. Treat eligible carried receipts as observed at the current revision for the COG-01 decision. Other current observations are still gated by the normal COG-01 prerequisite validity rule. Do not edit input. Assume bytewise ASCII job IDs for ordering.

Never accept the output of a candidate as its own proof. No time or score threshold can compensate for an incorrect answer.
