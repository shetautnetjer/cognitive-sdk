#include "adi/work_plan.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace adi {
namespace {

enum class Receipt { none, pass, fail };

struct Job {
    std::int64_t cost = 0;
    double score = 0;
    Receipt receipt = Receipt::none;
    std::string stamp;
    std::set<std::string> needs;
    std::size_t pending = 0;
    std::vector<std::size_t> children;
    bool dependencies_passed = true;
};

struct Board {
    std::int64_t budget = 0;
    std::int64_t workers = 0;
    std::map<std::string, std::size_t> ids;
    std::vector<Job> jobs;
    std::vector<std::size_t> order;
};

JsonObject decision(const char* status, JsonArray selected = {}) {
    return JsonObject{{"status", status}, {"selected", std::move(selected)}};
}

bool read_receipt(const JsonValue& value, const std::string& revision, Job& job) {
    const auto generation = value.get_string("revision");
    const auto kind = value.get_string("kind");
    const auto verdict = value.get_string("verdict");
    if (generation.empty() || value.get_string("evidence").empty() ||
        (kind != "observed" && kind != "predicted") ||
        (verdict != "pass" && verdict != "fail")) {
        return false;
    }
    if (generation == revision && kind == "observed") {
        job.receipt = verdict == "pass" ? Receipt::pass : Receipt::fail;
    }
    return true;
}

bool read_board(const JsonValue& board, bool require_stamps, Board& parsed) {
    const auto revision = board.get_string("revision");
    parsed.budget = board.get_int("budget", -1);
    parsed.workers = board.get_int("workers");
    const auto* field = board.get("jobs");
    const auto* rows = field ? field->as_array() : nullptr;
    if (board.get_string("goal").empty() || revision.empty() ||
        parsed.budget < 0 || parsed.budget > 1'000'000 || parsed.workers < 1 || parsed.workers > 64 ||
        !rows || rows->empty() || rows->size() > 256) {
        return false;
    }

    auto& ids = parsed.ids;
    auto& jobs = parsed.jobs;
    jobs.resize(rows->size());
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        const auto& row = (*rows)[i];
        const auto id = row.get_string("id");
        if (id.empty() || !ids.emplace(id, i).second) return false;
        auto& job = jobs[i];
        if (require_stamps) {
            job.stamp = row.get_string("stamp");
            if (job.stamp.empty()) return false;
        }
        job.cost = row.get_int("cost");
        if (job.cost < 1 || job.cost > 1'000'000) return false;
        if (const auto* field_score = row.get("score")) {
            const auto score = field_score->as_double();
            if (!score || !std::isfinite(*score) || *score < 0 || *score > 1) {
                return false;
            }
            job.score = *score;
        }
        if (const auto* receipt = row.get("receipt")) {
            if (!read_receipt(*receipt, revision, job)) return false;
        }
    }

    auto& queue = parsed.order;
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        const auto* needs = (*rows)[i].get("needs");
        const auto* deps = needs ? needs->as_array() : nullptr;
        if (!deps || deps->size() >= jobs.size()) return false;
        auto& seen = jobs[i].needs;
        for (const auto& dep : *deps) {
            if (!dep.is_string()) return false;
            const auto parent = ids.find(*dep.as_string());
            if (parent == ids.end() || parent->second == i || !seen.insert(parent->first).second) {
                return false;
            }
            jobs[parent->second].children.push_back(i);
        }
        jobs[i].pending = deps->size();
        if (deps->empty()) queue.push_back(i);
    }

    // Validate the entire DAG before considering any receipt, including failures.
    for (std::size_t head = 0; head < queue.size(); ++head) {
        for (const auto child : jobs[queue[head]].children) {
            if (--jobs[child].pending == 0) queue.push_back(child);
        }
    }
    return queue.size() == jobs.size();
}

JsonArray carry_receipts(const Board& previous, Board& current) {
    // Match local definitions by ID, independent of row and dependency order.
    std::vector<Receipt> carried(current.jobs.size(), Receipt::none);
    for (const auto& [id, i] : current.ids) {
        const auto& job = current.jobs[i];
        const auto match = previous.ids.find(id);
        if (job.receipt != Receipt::none || match == previous.ids.end()) continue;
        const auto& old = previous.jobs[match->second];
        if (job.stamp == old.stamp && job.needs == old.needs) carried[i] = old.receipt;
    }

    // Only carried passes can support further carry. In particular, a fresh
    // pass may unlock current work but must invalidate old descendant receipts.
    for (const auto i : current.order) {
        if (carried[i] == Receipt::pass) continue;
        for (const auto child : current.jobs[i].children) carried[child] = Receipt::none;
    }

    JsonArray retained;
    for (const auto& [id, i] : current.ids) {
        if (carried[i] == Receipt::none) continue;
        current.jobs[i].receipt = carried[i];
        retained.emplace_back(id);
    }
    return retained;
}

JsonObject plan_board(Board& board) {
    auto budget = board.budget;
    const auto workers = board.workers;
    const auto& ids = board.ids;
    auto& jobs = board.jobs;
    bool conflict = false;
    std::size_t passed = 0;
    std::vector<bool> ready(jobs.size());
    for (const auto i : board.order) {
        const auto& job = jobs[i];
        const auto receipt = job.dependencies_passed ? job.receipt : Receipt::none;
        if (receipt == Receipt::fail) conflict = true;
        if (receipt == Receipt::pass) ++passed;
        ready[i] = job.dependencies_passed && receipt == Receipt::none;
        for (const auto child : job.children) {
            if (receipt != Receipt::pass) jobs[child].dependencies_passed = false;
        }
    }
    if (conflict) return decision("conflict");
    if (passed == jobs.size()) return decision("complete");

    // Repeated bounded scans preserve ID order on equal cross products.
    // The ready set only shrinks, so a child can never join this wave.
    JsonArray selected;
    while (selected.size() < static_cast<std::size_t>(workers)) {
        auto best = ids.end();
        for (auto it = ids.begin(); it != ids.end(); ++it) {
            const auto& job = jobs[it->second];
            if (!ready[it->second] || job.cost > budget) continue;
            if (best == ids.end() ||
                job.score * jobs[best->second].cost > jobs[best->second].score * job.cost) {
                best = it;
            }
        }
        if (best == ids.end()) break;
        selected.emplace_back(best->first);
        budget -= jobs[best->second].cost;
        ready[best->second] = false;
    }
    if (selected.empty()) return decision("deferred");
    return decision("dispatch", std::move(selected));
}

}  // namespace

JsonValue plan_work(const JsonValue& board) {
    const auto* previous = board.get("previous");
    Board current;
    if (!read_board(board, previous != nullptr, current)) return decision("invalid");
    if (!previous) return plan_board(current);

    Board old;
    if (previous->get("previous") ||
        previous->get_string("goal") != board.get_string("goal") ||
        previous->get_string("revision") == board.get_string("revision") ||
        !read_board(*previous, true, old)) {
        return decision("invalid");
    }

    auto retained = carry_receipts(old, current);
    auto result = plan_board(current);
    result.emplace("retained", std::move(retained));
    return result;
}

}  // namespace adi
