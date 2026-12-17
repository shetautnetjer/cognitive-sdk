#include "adi/json.hpp"
#include "adi/math_faculties.hpp"
#include "adi/operators.hpp"
#include "adi/sha256.hpp"
#include "adi/sim_env.hpp"

#include <iostream>
#include <iterator>
#include <string>
#include <string_view>

namespace {

std::string read_stdin_all() {
    return std::string(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
}

int emit_envelope(
    std::string_view command,
    bool ok,
    const adi::JsonValue& result,
    std::uint64_t run_gen = 1,
    std::uint64_t epoch = 1) {
    adi::JsonObject env;
    env["format_version"] = adi::JsonValue("1.0");
    env["engine"] = adi::JsonValue("adi-cog-cpp20");
    env["command"] = adi::JsonValue(std::string(command));
    env["ok"] = adi::JsonValue(ok);
    env["run_generation"] = adi::JsonValue(run_gen);
    env["epoch"] = adi::JsonValue(epoch);
    env["content_sha256"] = adi::JsonValue(adi::Sha256::hash_hex(result.dump()));
    env["result"] = result;
    std::cout << adi::JsonValue(std::move(env)).dump(false) << '\n';
    return ok ? 0 : 1;
}

int emit_error(std::string_view command, std::string_view message) {
    adi::JsonObject err;
    err["error"] = adi::JsonValue(std::string(message));
    return emit_envelope(command, false, adi::JsonValue(std::move(err)));
}

std::optional<adi::JsonValue> parse_input_json(int argc, char** argv, std::string* err) {
    for (int i = 2; i < argc; ++i) {
        if (std::string_view(argv[i]) == "--input" && i + 1 < argc) {
            return adi::JsonValue::parse(argv[i + 1], err);
        }
    }
    const std::string body = read_stdin_all();
    if (body.empty()) {
        if (err) *err = "empty JSON input";
        return std::nullopt;
    }
    return adi::JsonValue::parse(body, err);
}

int handle_self_test() {
    const auto all_native = adi::System0SimEnv::run_all("native");
    const auto all_surface = adi::System0SimEnv::run_all("surface");

    bool all_passed = (all_native.size() == 8 && all_surface.size() == 8);
    for (const auto& r : all_native) {
        if (!r.passed || !r.ground_truth_resolved) all_passed = false;
    }

    // Fail-closed authority checks
    adi::AuthorityRequest pred_req{"act", adi::BudgetOutcome::ALLOW, adi::EvidenceKind::PREDICTION};
    const auto pred_dec = adi::CognitiveOperators::authorize(pred_req);
    if (pred_dec.allowed || pred_dec.reason_code != "prediction_cannot_grant_authority") {
        all_passed = false;
    }

    adi::AuthorityRequest unk_req{"act", adi::BudgetOutcome::UNKNOWN, adi::EvidenceKind::DIRECT_OBSERVATION};
    const auto unk_dec = adi::CognitiveOperators::authorize(unk_req);
    if (unk_dec.allowed || unk_dec.reason_code != "budget_unknown_fail_closed") {
        all_passed = false;
    }

    // Unit mismatch check
    adi::ComputeRequest unit_req;
    unit_req.op = adi::ComputeOp::ADD;
    unit_req.operands = {
        adi::TypedValue{10.0, "ms", 2},
        adi::TypedValue{5.0, "MB", 2},
    };
    const auto unit_res = adi::CognitiveOperators::compute(unit_req);
    if (unit_res.ok || unit_res.error_code != "unit_mismatch") {
        all_passed = false;
    }

    adi::JsonObject res;
    res["scenarios_native"] = adi::JsonValue(static_cast<std::int64_t>(all_native.size()));
    res["scenarios_surface"] = adi::JsonValue(static_cast<std::int64_t>(all_surface.size()));
    res["prediction_refused"] = adi::JsonValue(!pred_dec.allowed);
    res["unknown_budget_refused"] = adi::JsonValue(!unk_dec.allowed);
    res["unit_mismatch_rejected"] = adi::JsonValue(!unit_res.ok);
    return emit_envelope("self-test", all_passed, adi::JsonValue(std::move(res)));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        return emit_error("cli", "usage: adi-cog <version|self-test|observe|compare|authorize|compute|verify|sim-run|bellman-reach|iterative-correct>");
    }

    const std::string_view cmd(argv[1]);

    if (cmd == "version") {
        adi::JsonObject res;
        res["version"] = adi::JsonValue("1.0.0");
        res["cpp_standard"] = adi::JsonValue("C++20");
        res["zero_3p_deps"] = adi::JsonValue(true);
        return emit_envelope("version", true, adi::JsonValue(std::move(res)));
    }

    if (cmd == "self-test") {
        return handle_self_test();
    }

    if (cmd == "sim-run") {
        std::string scenario = "all";
        std::string view = "native";
        for (int i = 2; i < argc; ++i) {
            const std::string_view arg(argv[i]);
            if (arg == "--scenario" && i + 1 < argc) {
                scenario = argv[++i];
            } else if (arg == "--view" && i + 1 < argc) {
                view = argv[++i];
            }
        }
        if (view != "native" && view != "surface") {
            return emit_error("sim-run", "invalid --view (expected native|surface)");
        }
        if (scenario == "all") {
            const auto results = adi::System0SimEnv::run_all(view);
            adi::JsonArray arr;
            bool all_ok = true;
            for (const auto& r : results) {
                if (!r.passed) all_ok = false;
                arr.push_back(r.to_json());
            }
            adi::JsonObject res;
            res["view"] = adi::JsonValue(view);
            res["count"] = adi::JsonValue(static_cast<std::int64_t>(results.size()));
            res["scenarios"] = adi::JsonValue(std::move(arr));
            return emit_envelope("sim-run", all_ok, adi::JsonValue(std::move(res)));
        }
        auto single = adi::System0SimEnv::run_scenario(scenario, view);
        if (!single) {
            return emit_error("sim-run", "unknown scenario id: " + scenario);
        }
        return emit_envelope("sim-run", single->passed, single->to_json());
    }

    std::string parse_err;
    auto input = parse_input_json(argc, argv, &parse_err);
    if (!input) {
        return emit_error(cmd, parse_err);
    }

    if (cmd == "observe") {
        const auto run_gen = static_cast<std::uint64_t>(input->get_int("run_generation", 1));
        const auto attempt_gen = static_cast<std::uint64_t>(input->get_int("attempt_generation", 1));
        const auto epoch = static_cast<std::uint64_t>(input->get_int("epoch", 1));
        const auto obs = adi::CognitiveOperators::observe(
            *input,
            adi::RunGeneration{run_gen},
            adi::AttemptGeneration{attempt_gen},
            adi::Epoch{epoch});
        return emit_envelope("observe", true, obs.to_json(), run_gen, epoch);
    }

    if (cmd == "compare") {
        const auto* a = input->get("a");
        const auto* b = input->get("b");
        if (!a || !b) {
            return emit_error("compare", "compare requires JSON object with 'a' and 'b'");
        }
        auto obs_a = adi::Observation::from_json(*a);
        auto obs_b = adi::Observation::from_json(*b);
        if (!obs_a) obs_a = adi::CognitiveOperators::observe(*a);
        if (!obs_b) obs_b = adi::CognitiveOperators::observe(*b);
        const auto cmp = adi::CognitiveOperators::compare(*obs_a, *obs_b);
        return emit_envelope("compare", true, cmp.to_json());
    }

    if (cmd == "authorize") {
        std::string err;
        auto req = adi::AuthorityRequest::from_json(*input, &err);
        if (!req) return emit_error("authorize", err);
        const auto dec = adi::CognitiveOperators::authorize(*req);
        return emit_envelope("authorize", true, dec.to_json(), req->run_generation.value, req->epoch.value);
    }

    if (cmd == "compute") {
        std::string err;
        auto req = adi::ComputeRequest::from_json(*input, &err);
        if (!req) return emit_error("compute", err);
        const auto res = adi::CognitiveOperators::compute(*req);
        return emit_envelope("compute", res.ok, res.to_json());
    }

    if (cmd == "verify") {
        std::string err;
        auto req = adi::VerifyRequest::from_json(*input, &err);
        if (!req) return emit_error("verify", err);
        const auto res = adi::CognitiveOperators::verify(*req);
        return emit_envelope("verify", res.verified, res.to_json());
    }

    if (cmd == "bellman-reach") {
        std::string err;
        auto req = adi::BellmanRequest::from_json(*input, &err);
        if (!req) return emit_error("bellman-reach", err);
        const auto res = adi::BellmanReachabilitySolver::solve(*req);
        return emit_envelope("bellman-reach", res.ok, res.to_json());
    }

    if (cmd == "iterative-correct") {
        std::string err;
        auto req = adi::IterativeCorrectorRequest::from_json(*input, &err);
        if (!req) return emit_error("iterative-correct", err);
        for (int i = 2; i + 1 < argc; ++i) {
            if (std::string_view(argv[i]) == "--method") {
                req->method = argv[++i];
            }
        }
        const auto res = adi::IterativeCorrector::solve(*req);
        return emit_envelope("iterative-correct", res.ok, res.to_json());
    }

    return emit_error(cmd, "unknown subcommand");
}
