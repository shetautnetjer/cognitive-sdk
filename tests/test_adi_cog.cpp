#include "adi/json.hpp"
#include "adi/math_faculties.hpp"
#include "adi/operators.hpp"
#include "adi/sha256.hpp"
#include "adi/sim_env.hpp"
#include "adi/types.hpp"

#include <algorithm>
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

void test_bellman_reachability_solver() {
    adi::BellmanRequest req;
    req.num_states = 4;
    req.goal_states = {3};
    req.horizon = 4;
    req.allow_predicted_edges = false;
    req.transitions = {
        {0, 0, 1, 1.0, "observed", true},
        {1, 0, 2, 1.0, "observed", true},
        {2, 0, 3, 1.0, "observed", true},
        {0, 1, 3, 1.0, "predicted", true},   // filtered when allow_predicted_edges == false
        {1, 1, 3, 1.0, "observed", false},   // filtered when precondition_ok == false
    };

    const auto r_obs = adi::BellmanReachabilitySolver::solve(req);
    check(r_obs.ok, "BellmanReachabilitySolver observed solve must succeed");
    check(std::fabs(r_obs.values[3] - 1.0) < 1e-9, "absorbing goal value must be 1");
    check(std::fabs(r_obs.values[0] - 1.0) < 1e-9, "state 0 reaches goal in 3 steps");
    check(r_obs.best_actions[0] == 0, "state 0 must pick observed action 0");
    check(r_obs.observed_edges_used == 3, "3 observed edges used");
    check(r_obs.predicted_edges_used == 0, "0 predicted edges used");
    check(r_obs.filtered_invalid_edges == 2, "2 invalid/disallowed edges filtered");

    // Allow predicted edges -> shortcut action 1 becomes available
    req.allow_predicted_edges = true;
    const auto r_pred = adi::BellmanReachabilitySolver::solve(req);
    check(r_pred.ok && r_pred.predicted_edges_used == 1, "predicted edge used when allowed");

    // Invalid probability sum > 1 must fail
    adi::BellmanRequest bad_p = req;
    bad_p.transitions = {{0, 0, 1, 0.7, "observed", true}, {0, 0, 2, 0.5, "observed", true}};
    const auto r_bad = adi::BellmanReachabilitySolver::solve(bad_p);
    check(!r_bad.ok && r_bad.error == "transition_probability_sum_exceeds_one", "prob sum > 1 must fail");
}

void test_iterative_corrector() {
    // 1. SPD 2x2 CG vs GD vs learned_verified vs learned_unverified blowup
    adi::IterativeCorrectorRequest req;
    req.A = {{4.0, 1.0}, {1.0, 3.0}};
    req.b = {1.0, 2.0};
    req.max_iters = 25;
    req.tol = 1e-8;
    req.method = "cg";
    const auto r_cg = adi::IterativeCorrector::solve(req);
    check(r_cg.ok && r_cg.status == "converged", "CG must converge on 2x2 SPD");
    check(r_cg.final_residual_norm <= 1e-7, "CG final residual <= 1e-7");

    // Adversarial bad precond_M -> learned_unverified diverges, learned_verified rolls back and converges
    req.precond_M = {{50.0, 0.0}, {0.0, 50.0}};
    req.method = "learned_unverified";
    const auto r_unv = adi::IterativeCorrector::solve(req);
    check(!r_unv.ok && r_unv.status == "diverged", "learned_unverified with unstable M must diverge");

    req.method = "learned_verified";
    const auto r_ver = adi::IterativeCorrector::solve(req);
    check(r_ver.ok && r_ver.status == "converged", "learned_verified must roll back and converge");
    check(r_ver.rollbacks >= 1, "learned_verified must record rollbacks");

    // 2. Overdetermined infeasible system: x = 1, x = -1 -> irreducible residual
    adi::IterativeCorrectorRequest inf_req;
    inf_req.A = {{1.0}, {1.0}};
    inf_req.b = {1.0, -1.0};
    inf_req.method = "cg";
    inf_req.max_iters = 25;
    inf_req.tol = 1e-6;
    const auto r_inf = adi::IterativeCorrector::solve(inf_req);
    check(r_inf.ok && r_inf.status == "infeasible_irreducible_residual",
          "contradictory overdetermined system must report infeasible_irreducible_residual");
}


// Verification v1.1. Test oracle only. Integer scores use the indicated
// common denominator per fixture. No conversion through binary64 for ties.
void test_v11_decision_reference() {
    using I = std::int64_t;
    enum Action { commit = 1, abstain = 2, read = 4 };
    auto opt = [](I keep, I lookup) {
        const I best = std::max<I>({keep, 0, lookup});
        return (best == keep ? commit : 0) | (best == 0 ? abstain : 0)
             | (best == lookup ? read : 0);
    };
    // 0A: preserve both actions at each boundary. Units of 1e-18.
    constexpr I unit = 1000000000000000000LL;
    auto conflict = [&](I q, I cost) {
        return opt(unit - 2*q, (unit - q) - cost);
    };
    const I c = 15*(unit/100), q = unit-c;
    check(conflict(2*c,c) == read && conflict(c/3,c) == commit, "0A interior");
    check(conflict(c,c) == (commit|read), "0A low tie");
    check(conflict(q,c) == (abstain|read), "0A high tie");
    check(conflict(q,c-1) == read && conflict(q,c+1) == abstain, "0A adjacent rational costs");

    // 0B/C: utility in twentieths, p is P(target=true) in twentieths.
    auto approve = [](int p) { return 4*p-60; };
    check(opt(approve(20),17) == commit, "0B owner decision");
    check(approve(14)==-4 && approve(6)==-36 && opt(approve(14),17)==read, "0C AND");
    check(opt(approve(20),17)==commit, "0C OR");

    // 0D: enumerate all fair worlds, grouping by visible bits.
    auto score = [](unsigned mask) {
        int counts[4][2]{};
        for (unsigned w=0; w<4; ++w) ++counts[w&mask][(w&1) != (w>>1)];
        int hits=0;
        for (const auto& row : counts) hits += std::max(row[0],row[1]);
        return 5*hits - 2*int((mask&1)+(mask>>1));
    };
    check(score(0)==10 && score(1)==8 && score(2)==8 && score(3)==16, "0D XOR");
    // 0E: q and cost in twentieths, sum both equally likely contexts.
    auto value = [](int prob,int cost) { return std::max(20-2*prob,20-prob-cost); };
    for (int cost : {2,3,5}) {
        int pooled=2*value(5,cost), selective=value(4,cost)+value(6,cost);
        check(pooled==(cost==2?26:cost==3?24:20) && selective-pooled==(cost==5?1:0),
              "0E cost transfer");
    }
    check(opt(10,10)==(commit|read), "0E pooled tie");

    // Bernoulli forecast variance in units of 1/800.
    auto variance = [](int p) { return p*(20-p); };
    check(2*variance(5)==150 && variance(4)+variance(6)==148, "0E Brier");
    check(opt(8,12)==read && opt(12,14)==read && opt(12,13)==read, "0E read interior");
    check(opt(8,9)==read && opt(12,11)==commit, "0E high cost switch");

    // 0K: flip prior in fiftieths. 4*p_change = 3*pi/2.
    struct Row { int prior, stop, cheap, expensive; };
    for (Row row : {Row{0,100,commit,commit}, Row{50,0,read,read},
                    Row{25,25,read,read}, Row{9,73,read,commit},
                    Row{5,85,commit|read,commit}, Row{10,70,read,commit|read}}) {
        int keep=100-3*row.prior;
        check(std::max(keep,0)==row.stop && opt(keep,85)==row.cheap &&
              opt(keep,70)==row.expensive, "0K parity and ties");
    }
    check((5000-9*30)-73*50==1080, "0K perfect cue gain 27/125");
    check((100-3*9)-70==3 && 100-4*9<70, "0K naive read regret");
    // Separate 1D_2t diagnostic. 128ths, no read.
    int mixture=32*(16-1)/16, homogeneous=64-25;
    check(mixture==30 && homogeneous==39 && 128-4*mixture==8 &&
          128-4*homogeneous==-28, "1D_2t divergent retain values");

    // Real SDK integration: reachability deliberately ignores utility.
    auto reach = [](double p, double alternative) {
        adi::BellmanRequest r;
        r.num_states=3;
        r.goal_states={1};
        r.transitions={{0,1,1,p},{0,1,2,1-p},{0,2,1,alternative},{0,2,2,1-alternative}};
        auto result=adi::BellmanReachabilitySolver::solve(r);
        check(result.ok && result.best_actions.size()==3, "reachability result");
        return result.best_actions.at(0);
    };
    check(reach(.70,0)==1 && approve(14)<0, "risk vs abstain");
    check(reach(.95,1)==2 && approve(19)>20-6, "costly certainty");
}

}  // namespace

int main() {
    test_v11_decision_reference();
    test_monotonic_generations_and_fail_closed_budget();
    test_sha256_known_vectors();
    test_authorize_adversarial_refusals();
    test_compute_unit_validation_and_math();
    test_false_visual_equivalence_and_disturbance();
    test_delayed_outcome_and_verify();
    test_all_8_sim_scenarios_and_json_roundtrip();
    test_json_utf16_surrogates();
    test_bellman_reachability_solver();
    test_iterative_corrector();

    std::cout << "ALL " << g_tests_run << " CHECKS PASSED\n";
    return 0;
}
