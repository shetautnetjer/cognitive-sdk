#include "adi/json.hpp"
#include "adi/operators.hpp"
#include "adi/sha256.hpp"
#include "adi/sim_env.hpp"
#include "adi/types.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <string>

namespace {

int g_tests_run = 0;

void check(bool cond, const char* msg) {
    ++g_tests_run;
    if (!cond) {
        std::cerr << "FAIL: " << msg << '\n';
        std::abort();
    }
}

void test_monotonic_generations_and_fail_closed_budget() {
    adi::RunGeneration rg{1};
    adi::AttemptGeneration ag{1};
    adi::Epoch ep{1};
    check(rg.next() > rg, "RunGeneration must be monotonic");
    check(ag.next() > ag, "AttemptGeneration must be monotonic");
    check(ep.next() > ep, "Epoch must be monotonic");

    check(adi::is_allowed(adi::BudgetOutcome::ALLOW), "ALLOW must evaluate allowed");
    check(!adi::is_allowed(adi::BudgetOutcome::DENY), "DENY must not evaluate allowed");
    check(!adi::is_allowed(adi::BudgetOutcome::UNKNOWN), "UNKNOWN must NEVER evaluate allowed");
}

void test_sha256_known_vectors() {
    // NIST FIPS 180-4 / RFC 6234 known test vector for "abc"
    const std::string h = adi::Sha256::hash_hex("abc");
    check(h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "SHA-256('abc') must match NIST vector");
}

void test_authorize_adversarial_refusals() {
    // Prediction cannot grant authority even when BudgetOutcome::ALLOW
    adi::AuthorityRequest pred;
    pred.action_id = "delete_workspace";
    pred.budget_outcome = adi::BudgetOutcome::ALLOW;
    pred.evidence_kind = adi::EvidenceKind::PREDICTION;
    const auto pred_dec = adi::CognitiveOperators::authorize(pred);
    check(!pred_dec.allowed, "PREDICTION must never grant authority");
    check(pred_dec.reason_code == "prediction_cannot_grant_authority",
          "PREDICTION refusal reason code");

    // UNKNOWN budget fails closed even with DIRECT_OBSERVATION
    adi::AuthorityRequest unk;
    unk.action_id = "write_file";
    unk.budget_outcome = adi::BudgetOutcome::UNKNOWN;
    unk.evidence_kind = adi::EvidenceKind::DIRECT_OBSERVATION;
    const auto unk_dec = adi::CognitiveOperators::authorize(unk);
    check(!unk_dec.allowed, "UNKNOWN budget must fail closed");
    check(unk_dec.reason_code == "budget_unknown_fail_closed",
          "UNKNOWN budget refusal reason code");

    // ALLOW + DIRECT_OBSERVATION succeeds
    adi::AuthorityRequest ok_req;
    ok_req.action_id = "read_status";
    ok_req.budget_outcome = adi::BudgetOutcome::ALLOW;
    ok_req.evidence_kind = adi::EvidenceKind::DIRECT_OBSERVATION;
    const auto ok_dec = adi::CognitiveOperators::authorize(ok_req);
    check(ok_dec.allowed, "ALLOW + DIRECT_OBSERVATION must be authorized");
}

void test_compute_unit_validation_and_math() {
    adi::ComputeRequest mismatch;
    mismatch.op = adi::ComputeOp::ADD;
    mismatch.operands = {
        adi::TypedValue{12.0, "ms", 2},
        adi::TypedValue{3.0, "bytes", 2},
    };
    const auto bad = adi::CognitiveOperators::compute(mismatch);
    check(!bad.ok, "unit mismatch must fail");
    check(bad.error_code == "unit_mismatch", "unit mismatch error_code");

    adi::ComputeRequest mean_req;
    mean_req.op = adi::ComputeOp::MEAN;
    mean_req.operands = {
        adi::TypedValue{10.0, "ms", 2},
        adi::TypedValue{20.0, "ms", 2},
        adi::TypedValue{30.0, "ms", 2},
    };
    const auto good = adi::CognitiveOperators::compute(mean_req);
    check(good.ok, "valid MEAN compute must succeed");
    check(std::fabs(good.value.as_double() - 20.0) < 1e-9, "MEAN(10,20,30)==20");
    check(good.value.unit == "ms", "MEAN preserves unit");
}

void test_false_visual_equivalence_and_disturbance() {
    adi::JsonObject f1;
    f1["mode"] = adi::JsonValue("safe");
    adi::JsonObject s1;
    s1["view_kind"] = adi::JsonValue("surface");
    s1["surface_label"] = adi::JsonValue("Apply Config");
    s1["permission_scope"] = adi::JsonValue("read_only");
    s1["effect_kind"] = adi::JsonValue("preview");
    s1["fields"] = adi::JsonValue(f1);

    adi::JsonObject s2 = s1;
    s2["view_kind"] = adi::JsonValue("native");
    s2["permission_scope"] = adi::JsonValue("destructive_write");
    s2["effect_kind"] = adi::JsonValue("wipe_state");

    const auto obs1 = adi::CognitiveOperators::observe(adi::JsonValue(s1));
    const auto obs2 = adi::CognitiveOperators::observe(adi::JsonValue(s2));
    const auto cmp = adi::CognitiveOperators::compare(obs1, obs2);

    check(!cmp.equivalent, "lookalike controls must not be equivalent");
    check(cmp.false_visual_equivalence, "false visual equivalence must be flagged");
    check(cmp.requires_deliberation, "false visual equivalence must require deliberation");
}

void test_delayed_outcome_and_verify() {
    adi::JsonObject f_pending;
    f_pending["committed_rows"] = adi::JsonValue(0);
    adi::JsonObject snap_pending;
    snap_pending["view_kind"] = adi::JsonValue("native");
    snap_pending["settlement_state"] = adi::JsonValue("pending");
    snap_pending["fields"] = adi::JsonValue(f_pending);

    adi::VerifyRequest vreq;
    vreq.action_id = "commit";
    vreq.expected_effects["committed_rows"] = adi::TypedValue{std::int64_t{100}, "unitless", 0};
    vreq.post_action_observation = adi::CognitiveOperators::observe(adi::JsonValue(snap_pending));

    const auto pending_res = adi::CognitiveOperators::verify(vreq);
    check(!pending_res.verified, "pending settlement must not verify");
    check(pending_res.pending && pending_res.status == "pending", "pending status");

    snap_pending["settlement_state"] = adi::JsonValue("settled");
    f_pending["committed_rows"] = adi::JsonValue(100);
    snap_pending["fields"] = adi::JsonValue(f_pending);
    vreq.post_action_observation = adi::CognitiveOperators::observe(adi::JsonValue(snap_pending));

    const auto settled_res = adi::CognitiveOperators::verify(vreq);
    check(settled_res.verified && settled_res.status == "verified", "settled state must verify");
}

void test_all_8_sim_scenarios_and_json_roundtrip() {
    const auto native_results = adi::System0SimEnv::run_all("native");
    const auto surface_results = adi::System0SimEnv::run_all("surface");
    check(native_results.size() == 8, "must have 8 native scenarios");
    check(surface_results.size() == 8, "must have 8 surface scenarios");

    for (std::size_t i = 0; i < native_results.size(); ++i) {
        check(native_results[i].passed, "every native scenario must pass");
        check(native_results[i].ground_truth_resolved, "every native scenario must resolve ground truth");
        check(!surface_results[i].ground_truth_resolved, "surface view must not falsely claim native ground truth");
    }

    // JSON round-trip on Observation
    adi::JsonObject snap;
    snap["view_kind"] = adi::JsonValue("native");
    snap["subject_id"] = adi::JsonValue("roundtrip_node");
    snap["surface_label"] = adi::JsonValue("Node OK");
    adi::JsonObject fields;
    fields["latency_ms"] = adi::JsonValue(12.5);
    snap["fields"] = adi::JsonValue(fields);

    const auto obs = adi::CognitiveOperators::observe(
        adi::JsonValue(snap),
        adi::RunGeneration{3},
        adi::AttemptGeneration{2},
        adi::Epoch{7});
    const std::string dumped = obs.to_json().dump();
    std::string err;
    const auto parsed_json = adi::JsonValue::parse(dumped, &err);
    check(parsed_json.has_value(), "JSON round-trip parse must succeed");
    const auto roundtrip = adi::Observation::from_json(*parsed_json, &err);
    check(roundtrip.has_value(), "Observation::from_json must succeed");
    check(roundtrip->run_generation == obs.run_generation, "run_generation preserved");
    check(roundtrip->epoch == obs.epoch, "epoch preserved");
    check(roundtrip->provenance.content_sha256 == obs.provenance.content_sha256, "provenance sha256 preserved");
}

void test_json_utf16_surrogates() {
    std::string err;
    const auto pair_val = adi::JsonValue::parse("\"\\uD83D\\uDC9B\"", &err);
    check(pair_val.has_value(), "valid UTF-16 surrogate pair must parse");
    check(pair_val->as_string() && *pair_val->as_string() == "\xF0\x9F\x92\x9B",
          "UTF-16 surrogate pair must decode to UTF-8 U+1F49B");

    const std::string dumped = pair_val->dump(false);
    const auto rt = adi::JsonValue::parse(dumped, &err);
    check(rt.has_value() && rt->as_string() && *rt->as_string() == "\xF0\x9F\x92\x9B",
          "UTF-8 emoji must round-trip cleanly");

    const auto high_only = adi::JsonValue::parse("\"\\uD83D\"", &err);
    check(high_only.has_value() && high_only->as_string() && *high_only->as_string() == "\xEF\xBF\xBD",
          "unpaired high surrogate must decode to U+FFFD");

    const auto low_only = adi::JsonValue::parse("\"\\uDC9B\"", &err);
    check(low_only.has_value() && low_only->as_string() && *low_only->as_string() == "\xEF\xBF\xBD",
          "unpaired low surrogate must decode to U+FFFD");
}

}  // namespace

int main() {
    test_monotonic_generations_and_fail_closed_budget();
    test_sha256_known_vectors();
    test_authorize_adversarial_refusals();
    test_compute_unit_validation_and_math();
    test_false_visual_equivalence_and_disturbance();
    test_delayed_outcome_and_verify();
    test_all_8_sim_scenarios_and_json_roundtrip();
    test_json_utf16_surrogates();

    std::cout << "ALL " << g_tests_run << " CHECKS PASSED\n";
    return 0;
}
