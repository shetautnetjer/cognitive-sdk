#include "adi/math_faculties.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <map>
#include <utility>

namespace adi {

namespace {

bool parse_double_vector(const JsonValue* arr_val, std::vector<double>& out) {
    if (!arr_val || !arr_val->as_array()) return false;
    out.clear();
    out.reserve(arr_val->as_array()->size());
    for (const auto& el : *arr_val->as_array()) {
        const auto d = el.as_double();
        if (!d || !std::isfinite(*d)) return false;
        out.push_back(*d);
    }
    return true;
}

bool parse_double_matrix(const JsonValue* mat_val, std::vector<std::vector<double>>& out) {
    if (!mat_val || !mat_val->as_array()) return false;
    out.clear();
    out.reserve(mat_val->as_array()->size());
    std::size_t cols = 0;
    for (const auto& row_val : *mat_val->as_array()) {
        std::vector<double> row;
        if (!parse_double_vector(&row_val, row)) return false;
        if (out.empty()) cols = row.size();
        else if (row.size() != cols) return false;
        out.push_back(std::move(row));
    }
    return !out.empty() && cols > 0;
}

double vec_norm2(const std::vector<double>& v) {
    double s = 0.0;
    for (double x : v) s += x * x;
    return std::sqrt(s);
}

double vec_dot(const std::vector<double>& a, const std::vector<double>& b) {
    double s = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) s += a[i] * b[i];
    return s;
}

bool all_finite(const std::vector<double>& v) {
    for (double x : v) {
        if (!std::isfinite(x)) return false;
    }
    return true;
}

std::vector<double> mat_vec(const std::vector<std::vector<double>>& M, const std::vector<double>& x) {
    std::vector<double> y(M.size(), 0.0);
    for (std::size_t i = 0; i < M.size(); ++i) {
        double s = 0.0;
        const auto& row = M[i];
        for (std::size_t j = 0; j < row.size(); ++j) s += row[j] * x[j];
        y[i] = s;
    }
    return y;
}

std::vector<double> mat_t_vec(const std::vector<std::vector<double>>& A, const std::vector<double>& r) {
    if (A.empty()) return {};
    const std::size_t cols = A[0].size();
    std::vector<double> g(cols, 0.0);
    for (std::size_t i = 0; i < A.size(); ++i) {
        const double ri = r[i];
        const auto& row = A[i];
        for (std::size_t j = 0; j < cols; ++j) g[j] += row[j] * ri;
    }
    return g;
}

std::vector<double> compute_residual(
    const std::vector<std::vector<double>>& A,
    const std::vector<double>& b,
    const std::vector<double>& x) {
    std::vector<double> r = mat_vec(A, x);
    for (std::size_t i = 0; i < b.size(); ++i) r[i] = b[i] - r[i];
    return r;
}

bool is_square_symmetric(const std::vector<std::vector<double>>& A) {
    const std::size_t n = A.size();
    if (n == 0 || A[0].size() != n) return false;
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t j = i + 1; j < n; ++j) {
            if (std::abs(A[i][j] - A[j][i]) > 1e-10) return false;
        }
    }
    return true;
}

}  // namespace

std::optional<BellmanRequest> BellmanRequest::from_json(const JsonValue& val, std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "BellmanRequest must be a JSON object";
        return std::nullopt;
    }
    BellmanRequest req;
    const auto ns = val.get_int("num_states", -1);
    if (ns <= 0) {
        if (err) *err = "BellmanRequest requires num_states > 0";
        return std::nullopt;
    }
    req.num_states = static_cast<std::size_t>(ns);
    req.horizon = static_cast<std::size_t>(std::max<std::int64_t>(1, val.get_int("horizon", 1)));
    req.allow_predicted_edges = val.get_bool("allow_predicted_edges", false);

    if (const auto* gs = val.get("goal_states"); gs && gs->as_array()) {
        for (const auto& g : *gs->as_array()) {
            const auto gi = g.as_int();
            if (!gi || *gi < 0) {
                if (err) *err = "invalid goal_states entry";
                return std::nullopt;
            }
            req.goal_states.push_back(static_cast<std::size_t>(*gi));
        }
    }

    if (const auto* ts = val.get("transitions"); ts && ts->as_array()) {
        for (const auto& t : *ts->as_array()) {
            if (!t.is_object()) {
                if (err) *err = "transition must be an object";
                return std::nullopt;
            }
            BellmanTransition bt;
            const auto from_i = t.get_int("from", -1);
            const auto to_i = t.get_int("to", -1);
            if (from_i < 0 || to_i < 0) {
                bt.from = req.num_states;  // mark out-of-bounds to be counted as filtered_invalid_edges
                bt.to = req.num_states;
            } else {
                bt.from = static_cast<std::size_t>(from_i);
                bt.to = static_cast<std::size_t>(to_i);
            }
            bt.action = static_cast<int>(t.get_int("action", 0));
            bt.prob = t.get_double("prob", 1.0);
            if (const auto* kind = t.get("edge_kind"); kind && !kind->is_string()) {
                if (err) *err = "edge_kind must be a string";
                return std::nullopt;
            }
            bt.edge_kind = t.get_string("edge_kind", "observed");
            bt.precondition_ok = t.get_bool("precondition_ok", true);
            req.transitions.push_back(std::move(bt));
        }
    }
    return req;
}

JsonValue BellmanResult::to_json() const {
    JsonObject obj;
    obj["ok"] = JsonValue(ok);
    obj["error"] = JsonValue(error);
    JsonArray vals;
    for (double v : values) vals.emplace_back(v);
    obj["values"] = JsonValue(std::move(vals));
    JsonArray acts;
    for (int a : best_actions) acts.emplace_back(a);
    obj["best_actions"] = JsonValue(std::move(acts));
    obj["horizon"] = JsonValue(static_cast<std::uint64_t>(horizon));
    obj["max_bellman_residual"] = JsonValue(max_bellman_residual);
    obj["observed_edges_used"] = JsonValue(observed_edges_used);
    obj["predicted_edges_used"] = JsonValue(predicted_edges_used);
    obj["filtered_invalid_edges"] = JsonValue(filtered_invalid_edges);
    obj["wall_us"] = JsonValue(wall_us);
    return JsonValue(std::move(obj));
}

BellmanResult BellmanReachabilitySolver::solve(const BellmanRequest& req) {
    const auto t0 = std::chrono::steady_clock::now();
    BellmanResult res;
    res.horizon = req.horizon;

    if (req.num_states == 0) {
        res.ok = false;
        res.error = "num_states_must_be_positive";
        return res;
    }

    std::vector<bool> is_goal(req.num_states, false);
    for (std::size_t g : req.goal_states) {
        if (g >= req.num_states) {
            res.ok = false;
            res.error = "goal_state_out_of_bounds";
            return res;
        }
        is_goal[g] = true;
    }

    // Group valid transitions by (from, action)
    std::map<std::pair<std::size_t, int>, std::vector<BellmanTransition>> grouped;
    for (const auto& t : req.transitions) {
        if (t.from >= req.num_states || t.to >= req.num_states ||
            !std::isfinite(t.prob) || t.prob < 0.0) {
            ++res.filtered_invalid_edges;
            continue;
        }
        if (!t.precondition_ok) {
            ++res.filtered_invalid_edges;
            continue;
        }
        if (t.edge_kind != "observed" && !(req.allow_predicted_edges && t.edge_kind == "predicted")) {
            ++res.filtered_invalid_edges;
            continue;
        }
        grouped[{t.from, t.action}].push_back(t);
    }

    std::vector<std::map<int, std::vector<std::pair<std::size_t, double>>>> adj(req.num_states);
    for (const auto& [key, list] : grouped) {
        double psum = 0.0;
        for (const auto& t : list) psum += t.prob;
        if (psum > 1.0 + 1e-9) {
            res.ok = false;
            res.error = "transition_probability_sum_exceeds_one";
            res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            return res;
        }
        auto& vec = adj[key.first][key.second];
        for (const auto& t : list) {
            vec.emplace_back(t.to, t.prob);
            if (t.edge_kind == "predicted") ++res.predicted_edges_used;
            else ++res.observed_edges_used;
        }
    }

    std::vector<double> v_prev(req.num_states, 0.0);
    for (std::size_t g : req.goal_states) v_prev[g] = 1.0;
    std::vector<int> best_acts(req.num_states, -1);

    double last_res = 0.0;
    for (std::size_t h = 0; h < req.horizon; ++h) {
        std::vector<double> v_cur(req.num_states, 0.0);
        last_res = 0.0;
        for (std::size_t s = 0; s < req.num_states; ++s) {
            if (is_goal[s]) {
                v_cur[s] = 1.0;
                best_acts[s] = -1;
                continue;
            }
            double best_q = 0.0;
            int best_a = -1;
            bool first_a = true;
            for (const auto& [act, edges] : adj[s]) {
                double q = 0.0;
                for (const auto& [to, p] : edges) q += p * v_prev[to];
                if (first_a || q > best_q) {
                    best_q = q;
                    best_a = act;
                    first_a = false;
                }
            }
            v_cur[s] = best_q;
            best_acts[s] = (best_q > 0.0) ? best_a : -1;
            last_res = std::max(last_res, std::abs(v_cur[s] - v_prev[s]));
        }
        v_prev = std::move(v_cur);
    }

    res.ok = true;
    res.values = std::move(v_prev);
    res.best_actions = std::move(best_acts);
    res.max_bellman_residual = last_res;
    res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

std::optional<IterativeCorrectorRequest> IterativeCorrectorRequest::from_json(
    const JsonValue& val,
    std::string* err) {
    if (!val.is_object()) {
        if (err) *err = "IterativeCorrectorRequest must be a JSON object";
        return std::nullopt;
    }
    IterativeCorrectorRequest req;
    if (!parse_double_matrix(val.get("A"), req.A)) {
        if (err) *err = "invalid or empty matrix A";
        return std::nullopt;
    }
    if (!parse_double_vector(val.get("b"), req.b) || req.b.size() != req.A.size()) {
        if (err) *err = "invalid vector b or dimension mismatch with A";
        return std::nullopt;
    }
    if (const auto* x0_val = val.get("x0")) {
        if (!parse_double_vector(x0_val, req.x0) || req.x0.size() != req.A[0].size()) {
            if (err) *err = "invalid vector x0 or dimension mismatch with A";
            return std::nullopt;
        }
    }
    req.method = val.get_string("method", "cg");
    req.max_iters = static_cast<std::size_t>(std::max<std::int64_t>(1, val.get_int("max_iters", 25)));
    req.tol = std::max(1e-15, val.get_double("tol", 1e-6));
    req.step_size = val.get_double("step_size", 0.1);
    if (const auto* m_val = val.get("precond_M")) {
        if (!parse_double_matrix(m_val, req.precond_M)) {
            if (err) *err = "invalid precond_M";
            return std::nullopt;
        }
    }
    return req;
}

JsonValue IterativeCorrectorResult::to_json() const {
    JsonObject obj;
    obj["ok"] = JsonValue(ok);
    obj["status"] = JsonValue(status);
    obj["error"] = JsonValue(error);
    JsonArray xv;
    for (double v : x) xv.emplace_back(v);
    obj["x"] = JsonValue(std::move(xv));
    obj["initial_residual_norm"] = JsonValue(initial_residual_norm);
    obj["final_residual_norm"] = JsonValue(final_residual_norm);
    obj["iterations"] = JsonValue(static_cast<std::uint64_t>(iterations));
    obj["rollbacks"] = JsonValue(static_cast<std::uint64_t>(rollbacks));
    obj["verified_steps"] = JsonValue(static_cast<std::uint64_t>(verified_steps));
    obj["wall_us"] = JsonValue(wall_us);
    return JsonValue(std::move(obj));
}

IterativeCorrectorResult IterativeCorrector::solve(const IterativeCorrectorRequest& req) {
    const auto t0 = std::chrono::steady_clock::now();
    IterativeCorrectorResult res;

    if (req.A.empty() || req.A[0].empty() || req.b.size() != req.A.size()) {
        res.ok = false;
        res.status = "diverged";
        res.error = "invalid_dimensions";
        return res;
    }

    const std::size_t m = req.A.size();
    const std::size_t n = req.A[0].size();
    std::vector<double> x = req.x0.empty() ? std::vector<double>(n, 0.0) : req.x0;
    if (x.size() != n) {
        res.ok = false;
        res.status = "diverged";
        res.error = "x0_dimension_mismatch";
        return res;
    }

    const double b_norm = vec_norm2(req.b);
    const double atb_norm = vec_norm2(mat_t_vec(req.A, req.b));

    std::vector<double> r = compute_residual(req.A, req.b, x);
    double r_norm = vec_norm2(r);
    res.initial_residual_norm = r_norm;

    auto check_terminal = [&](const std::vector<double>& r_vec, double rn) -> bool {
        if (rn <= req.tol * (1.0 + b_norm)) {
            res.status = "converged";
            return true;
        }
        const double atr_norm = vec_norm2(mat_t_vec(req.A, r_vec));
        if (atr_norm <= req.tol * (1.0 + atb_norm) && rn > 10.0 * req.tol * (1.0 + b_norm)) {
            res.status = "infeasible_irreducible_residual";
            return true;
        }
        return false;
    };

    if (check_terminal(r, r_norm)) {
        res.ok = true;
        res.x = std::move(x);
        res.final_residual_norm = r_norm;
        res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
        return res;
    }

    const bool has_valid_M = (!req.precond_M.empty() && req.precond_M.size() == n && req.precond_M[0].size() == m);

    if (req.method == "cg") {
        // Use direct CG on square symmetric A; fall back to CGLS if non-symmetric, rectangular, or non-PD step
        bool use_direct_cg = is_square_symmetric(req.A);
        std::vector<double> p = r;
        std::vector<double> s_ls;
        std::vector<double> p_ls;
        double gamma_ls = 0.0;
        if (!use_direct_cg) {
            s_ls = mat_t_vec(req.A, r);
            p_ls = s_ls;
            gamma_ls = vec_dot(s_ls, s_ls);
        }

        for (std::size_t it = 0; it < req.max_iters; ++it) {
            ++res.iterations;
            if (use_direct_cg) {
                const std::vector<double> q = mat_vec(req.A, p);
                const double pq = vec_dot(p, q);
                const double rr = vec_dot(r, r);
                if (pq <= 1e-18 || !std::isfinite(pq)) {
                    // Switch to CGLS on normal equations
                    use_direct_cg = false;
                    s_ls = mat_t_vec(req.A, r);
                    p_ls = s_ls;
                    gamma_ls = vec_dot(s_ls, s_ls);
                } else {
                    const double alpha = rr / pq;
                    for (std::size_t j = 0; j < n; ++j) x[j] += alpha * p[j];
                    for (std::size_t i = 0; i < m; ++i) r[i] -= alpha * q[i];
                    ++res.verified_steps;
                    r_norm = vec_norm2(r);
                    if (check_terminal(r, r_norm)) break;
                    const double rr_new = vec_dot(r, r);
                    const double beta = rr_new / std::max(1e-30, rr);
                    for (std::size_t j = 0; j < n; ++j) p[j] = r[j] + beta * p[j];
                    continue;
                }
            }

            // CGLS step
            const std::vector<double> q_ls = mat_vec(req.A, p_ls);
            const double qq = vec_dot(q_ls, q_ls);
            if (qq <= 1e-30) {
                (void)check_terminal(r, r_norm);
                break;
            }
            const double alpha = gamma_ls / qq;
            for (std::size_t j = 0; j < n; ++j) x[j] += alpha * p_ls[j];
            for (std::size_t i = 0; i < m; ++i) r[i] -= alpha * q_ls[i];
            ++res.verified_steps;
            r_norm = vec_norm2(r);
            if (check_terminal(r, r_norm)) break;
            s_ls = mat_t_vec(req.A, r);
            const double gamma_new = vec_dot(s_ls, s_ls);
            const double beta = gamma_new / std::max(1e-30, gamma_ls);
            for (std::size_t j = 0; j < n; ++j) p_ls[j] = s_ls[j] + beta * p_ls[j];
            gamma_ls = gamma_new;
        }
    } else if (req.method == "gd") {
        for (std::size_t it = 0; it < req.max_iters; ++it) {
            ++res.iterations;
            const std::vector<double> g = mat_t_vec(req.A, r);
            const std::vector<double> Ag = mat_vec(req.A, g);
            const double gg = vec_dot(g, g);
            const double AgAg = vec_dot(Ag, Ag);
            if (AgAg <= 1e-30) {
                (void)check_terminal(r, r_norm);
                break;
            }
            const double exact_alpha = gg / AgAg;
            const double alpha = (req.step_size > 0.0) ? std::min(req.step_size, exact_alpha) : exact_alpha;
            for (std::size_t j = 0; j < n; ++j) x[j] += alpha * g[j];
            r = compute_residual(req.A, req.b, x);
            r_norm = vec_norm2(r);
            ++res.verified_steps;
            if (check_terminal(r, r_norm)) break;
        }
    } else if (req.method == "learned_unverified") {
        if (!has_valid_M) {
            res.ok = false;
            res.status = "diverged";
            res.error = "missing_or_invalid_precond_M";
            res.x = std::move(x);
            res.final_residual_norm = r_norm;
            res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
            return res;
        }
        for (std::size_t it = 0; it < req.max_iters; ++it) {
            ++res.iterations;
            const std::vector<double> delta = mat_vec(req.precond_M, r);
            for (std::size_t j = 0; j < n; ++j) x[j] += delta[j];
            if (!all_finite(x)) {
                res.ok = false;
                res.status = "diverged";
                res.error = "non_finite_iterate";
                res.final_residual_norm = r_norm;
                res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                return res;
            }
            r = compute_residual(req.A, req.b, x);
            r_norm = vec_norm2(r);
            if (!std::isfinite(r_norm) || r_norm > 1e6 * (1.0 + res.initial_residual_norm)) {
                res.ok = false;
                res.status = "diverged";
                res.error = "residual_blowup";
                res.x = std::move(x);
                res.final_residual_norm = r_norm;
                res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
                return res;
            }
            if (check_terminal(r, r_norm)) break;
        }
    } else {
        // "learned_verified"
        for (std::size_t it = 0; it < req.max_iters; ++it) {
            ++res.iterations;
            bool accepted_learned = false;
            if (has_valid_M) {
                const std::vector<double> delta = mat_vec(req.precond_M, r);
                std::vector<double> x_cand = x;
                for (std::size_t j = 0; j < n; ++j) x_cand[j] += delta[j];
                if (all_finite(x_cand)) {
                    std::vector<double> r_cand = compute_residual(req.A, req.b, x_cand);
                    const double rc_norm = vec_norm2(r_cand);
                    if (std::isfinite(rc_norm) && rc_norm < r_norm) {
                        x = std::move(x_cand);
                        r = std::move(r_cand);
                        r_norm = rc_norm;
                        ++res.verified_steps;
                        accepted_learned = true;
                    }
                }
            }
            if (!accepted_learned) {
                ++res.rollbacks;
                const std::vector<double> g = mat_t_vec(req.A, r);
                const std::vector<double> Ag = mat_vec(req.A, g);
                const double gg = vec_dot(g, g);
                const double AgAg = vec_dot(Ag, Ag);
                if (AgAg <= 1e-30) {
                    (void)check_terminal(r, r_norm);
                    break;
                }
                const double alpha = gg / AgAg;
                std::vector<double> x_fb = x;
                for (std::size_t j = 0; j < n; ++j) x_fb[j] += alpha * g[j];
                std::vector<double> r_fb = compute_residual(req.A, req.b, x_fb);
                const double rfb_norm = vec_norm2(r_fb);
                if (std::isfinite(rfb_norm) && rfb_norm < r_norm) {
                    x = std::move(x_fb);
                    r = std::move(r_fb);
                    r_norm = rfb_norm;
                    ++res.verified_steps;
                }
            }
            if (check_terminal(r, r_norm)) break;
        }
    }

    res.ok = true;
    res.x = std::move(x);
    res.final_residual_norm = r_norm;
    res.wall_us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
    return res;
}

}  // namespace adi
