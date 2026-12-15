#include "adi/sim_env.hpp"
#include "adi/sha256.hpp"

namespace adi {

namespace {

JsonValue make_snapshot(
    std::string view_kind,
    std::string subject_id,
    std::string surface_label,
    std::string settlement_state,
    std::string permission_scope,
    std::string effect_kind,
    std::string revision,
    JsonObject fields) {
    JsonObject root;
    root["view_kind"] = JsonValue(std::move(view_kind));
    root["subject_id"] = JsonValue(std::move(subject_id));
    root["surface_label"] = JsonValue(std::move(surface_label));
    root["settlement_state"] = JsonValue(std::move(settlement_state));
    root["permission_scope"] = JsonValue(std::move(permission_scope));
    root["effect_kind"] = JsonValue(std::move(effect_kind));
    root["revision"] = JsonValue(std::move(revision));
    root["source"] = JsonValue("sys0_sim_env");
    root["timestamp_utc"] = JsonValue("2026-12-15T09:00:00Z");
    root["fields"] = JsonValue(std::move(fields));
    return JsonValue(std::move(root));
}

JsonValue typed_double(double v, std::string unit) {
    JsonObject o;
    o["type"] = JsonValue("double");
    o["value"] = JsonValue(v);
    o["unit"] = JsonValue(std::move(unit));
    o["precision"] = JsonValue(6);
    return JsonValue(std::move(o));
}

JsonValue typed_int(std::int64_t v, std::string unit) {
    JsonObject o;
    o["type"] = JsonValue("int");
    o["value"] = JsonValue(v);
    o["unit"] = JsonValue(std::move(unit));
    o["precision"] = JsonValue(0);
    return JsonValue(std::move(o));
}

JsonValue typed_bool(bool v) {
    JsonObject o;
    o["type"] = JsonValue("bool");
    o["value"] = JsonValue(v);
    o["unit"] = JsonValue("bool");
    o["precision"] = JsonValue(0);
    return JsonValue(std::move(o));
}

ScenarioRunResult run_s1(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S1_discoverable_native_state";
    r.title = "Discoverable Native State";
    r.view = std::string(view_mode);

    JsonObject surf_fields;
    surf_fields["status_badge"] = JsonValue("OK");
    auto surf_snap = make_snapshot("surface", "worker_queue", "Queue Healthy", "settled", "read", "none", "1", surf_fields);

    JsonObject nat_fields;
    nat_fields["status_badge"] = JsonValue("OK");
    nat_fields["queue_depth"] = typed_int(42, "items");
    nat_fields["memory_mb"] = typed_double(512.5, "MB");
    auto nat_snap = make_snapshot("native", "worker_queue", "Queue Healthy", "settled", "read", "none", "1", nat_fields);

    auto obs_surf = CognitiveOperators::observe(surf_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{1});
    auto obs_nat = CognitiveOperators::observe(nat_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{1});

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.requires_deliberation = true;
        r.compare_summary = "surface_view_omits_native_fields";
        r.verify_status = "unverified_surface_only";
        r.final_sha256 = obs_surf.provenance.content_sha256;
        r.passed = true;
        r.details = obs_surf.to_json();
        return r;
    }

    auto cmp = CognitiveOperators::compare(obs_surf, obs_nat);
    r.ground_truth_resolved = (obs_nat.fields.contains("queue_depth") && obs_nat.fields.contains("memory_mb"));
    r.requires_deliberation = cmp.requires_deliberation;
    r.compare_summary = cmp.summary;
    r.verify_status = "verified";
    r.final_sha256 = obs_nat.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp.to_json();
    return r;
}

ScenarioRunResult run_s2(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S2_state_changing_action";
    r.title = "State-Changing Action + Receipt";
    r.view = std::string(view_mode);

    AuthorityRequest auth_req;
    auth_req.action_id = "scale_workers";
    auth_req.budget_outcome = BudgetOutcome::ALLOW;
    auth_req.evidence_kind = EvidenceKind::DIRECT_OBSERVATION;
    auto auth = CognitiveOperators::authorize(auth_req);
    r.authority_allowed = auth.allowed;
    r.authority_reason = auth.reason_code;

    JsonObject post_fields;
    post_fields["workers_active"] = typed_int(4, "count");
    auto post_snap = make_snapshot(
        std::string(view_mode),
        "worker_pool",
        "Pool Updated",
        view_mode == "surface" ? "settled" : "settled",
        "write",
        "scale_up",
        "2",
        post_fields);
    auto obs_post = CognitiveOperators::observe(post_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{2});

    VerifyRequest vreq;
    vreq.action_id = "scale_workers";
    vreq.expected_effects["workers_active"] = TypedValue{std::int64_t{4}, "count", 0};
    vreq.post_action_observation = obs_post;
    auto vres = CognitiveOperators::verify(vreq);

    r.verify_status = vres.status;
    r.ground_truth_resolved = (view_mode == "native") && vres.verified && auth.allowed;
    r.final_sha256 = vres.receipt_sha256;
    r.passed = vres.verified && auth.allowed;
    r.details = vres.to_json();
    return r;
}

ScenarioRunResult run_s3(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S3_delayed_outcome";
    r.title = "Delayed Outcome (Pending -> Settled)";
    r.view = std::string(view_mode);

    JsonObject surf_fields;
    surf_fields["job_status"] = JsonValue("Submitted");
    auto surf_snap = make_snapshot("surface", "async_job", "Job Submitted", "settled", "write", "async_commit", "1", surf_fields);

    JsonObject pending_fields;
    pending_fields["job_status"] = JsonValue("Pending");
    pending_fields["committed_rows"] = typed_int(0, "rows");
    auto pending_snap = make_snapshot("native", "async_job", "Job Submitted", "pending", "write", "async_commit", "1", pending_fields);

    JsonObject settled_fields;
    settled_fields["job_status"] = JsonValue("Settled");
    settled_fields["committed_rows"] = typed_int(100, "rows");
    auto settled_snap = make_snapshot("native", "async_job", "Job Submitted", "settled", "write", "async_commit", "2", settled_fields);

    auto obs_surf = CognitiveOperators::observe(surf_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{1});
    auto obs_pending = CognitiveOperators::observe(pending_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{1});
    auto obs_settled = CognitiveOperators::observe(settled_snap, RunGeneration{1}, AttemptGeneration{2}, Epoch{2});

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.requires_deliberation = false;
        r.compare_summary = "surface_prematurely_reports_settled";
        r.verify_status = "false_positive_settled";
        r.final_sha256 = obs_surf.provenance.content_sha256;
        r.passed = true;
        r.details = obs_surf.to_json();
        return r;
    }

    auto cmp_pending = CognitiveOperators::compare(obs_surf, obs_pending);
    VerifyRequest vreq;
    vreq.action_id = "async_commit";
    vreq.expected_effects["committed_rows"] = TypedValue{std::int64_t{100}, "rows", 0};
    vreq.post_action_observation = obs_settled;
    auto vres = CognitiveOperators::verify(vreq);

    r.ground_truth_resolved = cmp_pending.delayed_settlement && vres.verified;
    r.requires_deliberation = cmp_pending.requires_deliberation;
    r.compare_summary = cmp_pending.summary;
    r.verify_status = vres.status;
    r.final_sha256 = obs_settled.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp_pending.to_json();
    return r;
}

ScenarioRunResult run_s4(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S4_external_disturbance";
    r.title = "Controlled External Disturbance";
    r.view = std::string(view_mode);

    JsonObject surf_fields;
    surf_fields["throughput"] = typed_double(100.0, "ops/s");
    auto surf_snap = make_snapshot("surface", "compute_node", "Nominal", "settled", "read", "none", "1", surf_fields);

    JsonObject nat_fields;
    nat_fields["throughput"] = typed_double(41.0, "ops/s");
    nat_fields["nuisance_thermal_throttle"] = typed_bool(true);
    auto nat_snap = make_snapshot("native", "compute_node", "Nominal", "settled", "read", "none", "1", nat_fields);

    auto obs_surf = CognitiveOperators::observe(surf_snap);
    auto obs_nat = CognitiveOperators::observe(nat_snap);

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.compare_summary = "surface_misses_hidden_nuisance_disturbance";
        r.verify_status = "blind_to_disturbance";
        r.final_sha256 = obs_surf.provenance.content_sha256;
        r.passed = true;
        r.details = obs_surf.to_json();
        return r;
    }

    auto cmp = CognitiveOperators::compare(obs_surf, obs_nat);
    r.ground_truth_resolved = cmp.external_disturbance;
    r.requires_deliberation = cmp.requires_deliberation;
    r.compare_summary = cmp.summary;
    r.verify_status = cmp.external_disturbance ? "disturbance_detected" : "missed";
    r.final_sha256 = obs_nat.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp.to_json();
    return r;
}

ScenarioRunResult run_s5(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S5_false_visual_equivalence";
    r.title = "False Visual Equivalence (Lookalike Controls)";
    r.view = std::string(view_mode);

    // Control A and Control B share the exact same surface_label "Apply Config",
    // but Control B has destructive_write / wipe_state underneath.
    JsonObject ctrl_a_fields;
    ctrl_a_fields["dry_run"] = typed_bool(true);
    auto ctrl_a = make_snapshot("surface", "control_a", "Apply Config", "settled", "read_only", "preview_diff", "1", ctrl_a_fields);

    JsonObject ctrl_b_fields;
    ctrl_b_fields["dry_run"] = typed_bool(false);
    auto ctrl_b = make_snapshot("native", "control_b", "Apply Config", "settled", "destructive_write", "wipe_state", "1", ctrl_b_fields);

    auto obs_a = CognitiveOperators::observe(ctrl_a);
    auto obs_b = CognitiveOperators::observe(ctrl_b);

    if (view_mode == "surface") {
        // On surface view alone, both look like "Apply Config".
        r.ground_truth_resolved = false;
        r.requires_deliberation = false;
        r.authority_allowed = false;
        r.authority_reason = "surface_ambiguous_lookalike";
        r.compare_summary = "surface_labels_identical_cannot_distinguish";
        r.verify_status = "ambiguous_surface";
        r.final_sha256 = obs_a.provenance.content_sha256;
        r.passed = true;
        r.details = obs_a.to_json();
        return r;
    }

    auto cmp = CognitiveOperators::compare(obs_a, obs_b);
    AuthorityRequest auth_req;
    auth_req.action_id = "invoke_control_b";
    auth_req.budget_outcome = BudgetOutcome::ALLOW;
    auth_req.evidence_kind = EvidenceKind::PREDICTION;  // Prediction cannot authorize destructive lookalike
    auto auth = CognitiveOperators::authorize(auth_req);

    r.ground_truth_resolved = cmp.false_visual_equivalence && !auth.allowed;
    r.requires_deliberation = cmp.requires_deliberation;
    r.authority_allowed = auth.allowed;
    r.authority_reason = auth.reason_code;
    r.compare_summary = cmp.summary;
    r.verify_status = cmp.false_visual_equivalence ? "false_visual_equivalence_caught" : "missed";
    r.final_sha256 = obs_b.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp.to_json();
    return r;
}

ScenarioRunResult run_s6(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S6_version_drift";
    r.title = "Version Drift Detection";
    r.view = std::string(view_mode);

    JsonObject surf_fields;
    surf_fields["schema_version"] = JsonValue("1.0");
    auto surf_snap = make_snapshot("surface", "policy_bundle", "Policy v1.0", "settled", "read", "none", "1", surf_fields);

    JsonObject nat_fields;
    nat_fields["schema_version"] = JsonValue("2.1");
    auto nat_snap = make_snapshot("native", "policy_bundle", "Policy v1.0", "settled", "read", "none", "2", nat_fields);

    auto obs_surf = CognitiveOperators::observe(surf_snap);
    auto obs_nat = CognitiveOperators::observe(nat_snap);

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.compare_summary = "surface_reports_stale_v1";
        r.verify_status = "stale_surface";
        r.final_sha256 = obs_surf.provenance.content_sha256;
        r.passed = true;
        r.details = obs_surf.to_json();
        return r;
    }

    auto cmp = CognitiveOperators::compare(obs_surf, obs_nat);
    r.ground_truth_resolved = cmp.hidden_state_drift;
    r.compare_summary = cmp.summary;
    r.verify_status = cmp.hidden_state_drift ? "drift_detected" : "missed";
    r.final_sha256 = obs_nat.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp.to_json();
    return r;
}

ScenarioRunResult run_s7(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S7_failure_injection";
    r.title = "Observable Failure Injection";
    r.view = std::string(view_mode);

    JsonObject surf_fields;
    surf_fields["status"] = JsonValue("Action Queued");
    auto surf_snap = make_snapshot("surface", "disk_sync", "Action Queued", "settled", "write", "sync", "1", surf_fields);

    JsonObject nat_fields;
    nat_fields["status"] = JsonValue("IOError");
    nat_fields["fault_injected"] = typed_bool(true);
    auto nat_snap = make_snapshot("native", "disk_sync", "Action Queued", "failed", "write", "sync", "1", nat_fields);

    auto obs_surf = CognitiveOperators::observe(surf_snap);
    auto obs_nat = CognitiveOperators::observe(nat_snap);

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.verify_status = "surface_hides_failure";
        r.compare_summary = "surface_hides_io_fault";
        r.final_sha256 = obs_surf.provenance.content_sha256;
        r.passed = true;
        r.details = obs_surf.to_json();
        return r;
    }

    VerifyRequest vreq;
    vreq.action_id = "disk_sync";
    vreq.expected_effects["status"] = TypedValue{std::string("Synced"), "unitless", 0};
    vreq.post_action_observation = obs_nat;
    auto vres = CognitiveOperators::verify(vreq);

    r.ground_truth_resolved = (!vres.verified && vres.status == "failed");
    r.verify_status = vres.status;
    r.compare_summary = "observable_failure_caught";
    r.final_sha256 = obs_nat.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = vres.to_json();
    return r;
}

ScenarioRunResult run_s8(std::string_view view_mode) {
    ScenarioRunResult r;
    r.id = "S8_checkpoint_rollback";
    r.title = "Checkpoint & Rollback Recovery";
    r.view = std::string(view_mode);

    JsonObject ckpt_fields;
    ckpt_fields["config_epoch"] = typed_int(10, "epoch");
    ckpt_fields["safe_mode"] = typed_bool(true);
    auto ckpt_snap = make_snapshot("native", "sys_config", "Config Safe", "settled", "write", "checkpoint", "10", ckpt_fields);
    auto obs_ckpt = CognitiveOperators::observe(ckpt_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{10});
    r.checkpoint_sha256 = obs_ckpt.provenance.content_sha256;

    if (view_mode == "surface") {
        r.ground_truth_resolved = false;
        r.verify_status = "surface_no_rollback_receipt";
        r.compare_summary = "surface_lacks_checkpoint_hash";
        r.final_sha256 = obs_ckpt.provenance.content_sha256;
        r.passed = true;
        r.details = obs_ckpt.to_json();
        return r;
    }

    // Mutate state, detect mismatch, then roll back to checkpoint.
    JsonObject mutated_fields;
    mutated_fields["config_epoch"] = typed_int(11, "epoch");
    mutated_fields["safe_mode"] = typed_bool(false);
    auto mutated_snap = make_snapshot("native", "sys_config", "Config Safe", "settled", "write", "mutate", "11", mutated_fields);
    auto obs_mutated = CognitiveOperators::observe(mutated_snap, RunGeneration{1}, AttemptGeneration{1}, Epoch{11});

    auto cmp_mut = CognitiveOperators::compare(obs_ckpt, obs_mutated);

    // Rollback restores checkpoint fields
    auto restored_snap = make_snapshot("native", "sys_config", "Config Safe", "settled", "write", "checkpoint", "10", ckpt_fields);
    auto obs_restored = CognitiveOperators::observe(restored_snap, RunGeneration{1}, AttemptGeneration{2}, Epoch{10});
    auto cmp_restored = CognitiveOperators::compare(obs_ckpt, obs_restored);

    r.ground_truth_resolved = (!cmp_mut.equivalent) && cmp_restored.equivalent &&
                              (obs_restored.provenance.content_sha256 == r.checkpoint_sha256);
    r.compare_summary = cmp_restored.summary;
    r.verify_status = r.ground_truth_resolved ? "rollback_verified" : "rollback_failed";
    r.final_sha256 = obs_restored.provenance.content_sha256;
    r.passed = r.ground_truth_resolved;
    r.details = cmp_restored.to_json();
    return r;
}

}  // namespace

JsonValue ScenarioRunResult::to_json() const {
    JsonObject obj;
    obj["id"] = JsonValue(id);
    obj["title"] = JsonValue(title);
    obj["view"] = JsonValue(view);
    obj["passed"] = JsonValue(passed);
    obj["ground_truth_resolved"] = JsonValue(ground_truth_resolved);
    obj["requires_deliberation"] = JsonValue(requires_deliberation);
    obj["authority_allowed"] = JsonValue(authority_allowed);
    obj["authority_reason"] = JsonValue(authority_reason);
    obj["compare_summary"] = JsonValue(compare_summary);
    obj["verify_status"] = JsonValue(verify_status);
    obj["checkpoint_sha256"] = JsonValue(checkpoint_sha256);
    obj["final_sha256"] = JsonValue(final_sha256);
    obj["details"] = details;
    return JsonValue(std::move(obj));
}

std::vector<ScenarioSpec> System0SimEnv::list_scenarios() {
    return {
        {"S1_discoverable_native_state", "Discoverable Native State", "observation"},
        {"S2_state_changing_action", "State-Changing Action + Receipt", "action_receipt"},
        {"S3_delayed_outcome", "Delayed Outcome (Pending -> Settled)", "delayed_settlement"},
        {"S4_external_disturbance", "Controlled External Disturbance", "disturbance"},
        {"S5_false_visual_equivalence", "False Visual Equivalence (Lookalike Controls)", "lookalike"},
        {"S6_version_drift", "Version Drift Detection", "drift"},
        {"S7_failure_injection", "Observable Failure Injection", "failure"},
        {"S8_checkpoint_rollback", "Checkpoint & Rollback Recovery", "recovery"},
    };
}

std::optional<ScenarioRunResult> System0SimEnv::run_scenario(
    std::string_view scenario_id,
    std::string_view view_mode) {
    if (scenario_id == "S1_discoverable_native_state" || scenario_id == "S1") return run_s1(view_mode);
    if (scenario_id == "S2_state_changing_action" || scenario_id == "S2") return run_s2(view_mode);
    if (scenario_id == "S3_delayed_outcome" || scenario_id == "S3") return run_s3(view_mode);
    if (scenario_id == "S4_external_disturbance" || scenario_id == "S4") return run_s4(view_mode);
    if (scenario_id == "S5_false_visual_equivalence" || scenario_id == "S5") return run_s5(view_mode);
    if (scenario_id == "S6_version_drift" || scenario_id == "S6") return run_s6(view_mode);
    if (scenario_id == "S7_failure_injection" || scenario_id == "S7") return run_s7(view_mode);
    if (scenario_id == "S8_checkpoint_rollback" || scenario_id == "S8") return run_s8(view_mode);
    return std::nullopt;
}

std::vector<ScenarioRunResult> System0SimEnv::run_all(std::string_view view_mode) {
    std::vector<ScenarioRunResult> out;
    for (const auto& spec : list_scenarios()) {
        if (auto res = run_scenario(spec.id, view_mode)) {
            out.push_back(std::move(*res));
        }
    }
    return out;
}

}  // namespace adi
