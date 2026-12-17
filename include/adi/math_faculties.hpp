#pragma once

#include "adi/json.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace adi {

struct BellmanTransition {
    std::size_t from{0};
    int action{0};
    std::size_t to{0};
    double prob{1.0};
    std::string edge_kind{"observed"};  // "observed" | "predicted"
    bool precondition_ok{true};
};

struct BellmanRequest {
    std::size_t num_states{0};
    std::vector<std::size_t> goal_states{};
    std::size_t horizon{1};
    std::vector<BellmanTransition> transitions{};
    bool allow_predicted_edges{false};

    [[nodiscard]] static std::optional<BellmanRequest> from_json(const JsonValue& val, std::string* err = nullptr);
};

struct BellmanResult {
    bool ok{false};
    std::string error{};
    std::vector<double> values{};
    std::vector<int> best_actions{};
    std::size_t horizon{0};
    double max_bellman_residual{0.0};
    std::uint64_t observed_edges_used{0};
    std::uint64_t predicted_edges_used{0};
    std::uint64_t filtered_invalid_edges{0};
    double wall_us{0.0};

    [[nodiscard]] JsonValue to_json() const;
};

class BellmanReachabilitySolver {
public:
    [[nodiscard]] static BellmanResult solve(const BellmanRequest& req);
};

struct IterativeCorrectorRequest {
    std::vector<std::vector<double>> A{};
    std::vector<double> b{};
    std::vector<double> x0{};
    std::string method{"cg"};  // "cg" | "gd" | "learned_verified" | "learned_unverified"
    std::size_t max_iters{25};
    double tol{1e-6};
    double step_size{0.1};
    std::vector<std::vector<double>> precond_M{};

    [[nodiscard]] static std::optional<IterativeCorrectorRequest> from_json(
        const JsonValue& val,
        std::string* err = nullptr);
};

struct IterativeCorrectorResult {
    bool ok{true};
    std::string status{"max_iters"};  // "converged" | "max_iters" | "infeasible_irreducible_residual" | "diverged"
    std::string error{};
    std::vector<double> x{};
    double initial_residual_norm{0.0};
    double final_residual_norm{0.0};
    std::size_t iterations{0};
    std::size_t rollbacks{0};
    std::size_t verified_steps{0};
    double wall_us{0.0};

    [[nodiscard]] JsonValue to_json() const;
};

class IterativeCorrector {
public:
    [[nodiscard]] static IterativeCorrectorResult solve(const IterativeCorrectorRequest& req);
};

}  // namespace adi
