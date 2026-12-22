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
    std::size_t pending = 0;
    std::vector<std::size_t> children;
    bool dependencies_passed = true;
};

JsonValue decision(const char* status, JsonArray selected = {}) {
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

}  // namespace

JsonValue plan_work(const JsonValue& board) {
    const auto revision = board.get_string("revision");
    auto budget = board.get_int("budget", -1);
    const auto workers = board.get_int("workers");
    const auto* field = board.get("jobs");
    const auto* rows = field ? field->as_array() : nullptr;
    if (board.get_string("goal").empty() || revision.empty() ||
        budget < 0 || budget > 1'000'000 || workers < 1 || workers > 64 ||
        !rows || rows->empty() || rows->size() > 256) {
        return decision("invalid");
    }

    std::map<std::string, std::size_t> ids;
    std::vector<Job> jobs(rows->size());
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        const auto& row = (*rows)[i];
        const auto id = row.get_string("id");
        if (id.empty() || !ids.emplace(id, i).second) return decision("invalid");
        auto& job = jobs[i];
        job.cost = row.get_int("cost");
        if (job.cost < 1 || job.cost > 1'000'000) return decision("invalid");
        if (const auto* field_score = row.get("score")) {
            const auto score = field_score->as_double();
            if (!score || !std::isfinite(*score) || *score < 0 || *score > 1) {
                return decision("invalid");
            }
            job.score = *score;
        }
        if (const auto* receipt = row.get("receipt")) {
            if (!read_receipt(*receipt, revision, job)) return decision("invalid");
        }
    }

    std::vector<std::size_t> queue;
    for (std::size_t i = 0; i < jobs.size(); ++i) {
        const auto* needs = (*rows)[i].get("needs");
        const auto* deps = needs ? needs->as_array() : nullptr;
        if (!deps || deps->size() >= jobs.size()) return decision("invalid");
        std::set<std::size_t> seen;
        for (const auto& dep : *deps) {
            if (!dep.is_string()) return decision("invalid");
            const auto parent = ids.find(*dep.as_string());
            if (parent == ids.end() || parent->second == i || !seen.insert(parent->second).second) {
                return decision("invalid");
            }
            jobs[parent->second].children.push_back(i);
        }
        jobs[i].pending = deps->size();
        if (deps->empty()) queue.push_back(i);
    }

    // Resolve receipts in topological order. A cycle invalidates even a board
    // with an independently observed failure.
    bool conflict = false;
    std::size_t passed = 0;
    std::vector<bool> ready(jobs.size());
    for (std::size_t head = 0; head < queue.size(); ++head) {
        const auto i = queue[head];
        const auto& job = jobs[i];
        const auto receipt = job.dependencies_passed ? job.receipt : Receipt::none;
        if (receipt == Receipt::fail) conflict = true;
        if (receipt == Receipt::pass) ++passed;
        ready[i] = job.dependencies_passed && receipt == Receipt::none;
        for (const auto child : job.children) {
            if (receipt != Receipt::pass) jobs[child].dependencies_passed = false;
            if (--jobs[child].pending == 0) queue.push_back(child);
        }
    }
    if (queue.size() != jobs.size()) return decision("invalid");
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

}  // namespace adi
