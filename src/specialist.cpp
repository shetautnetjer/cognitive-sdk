#include "adi/specialist.hpp"
#include <algorithm>
#include <cmath>
#include <set>

namespace adi {
namespace {
constexpr double margin=0.005;
struct Score {
    double square=0, delay=0;
    int failing=0, hits=0;
    double loss=0;
    bool add(const JsonValue& row, const std::string& key, const JsonArray& labels) {
        const auto* field=row.get(key);
        const auto* values=field ? field->as_array() : nullptr;
        if (!values || values->size()!=labels.size()) return false;
        std::vector<std::size_t> rank;
        for (std::size_t i=0;i<labels.size();++i) {
            auto v=(*values)[i].as_double();
            auto y=labels[i].as_int();
            if (!v || !std::isfinite(*v) || *v<0 || *v>1 || !y || (*y!=0 && *y!=1)) return false;
            const double diff=*v-*y;
            square+=diff*diff/labels.size();
            rank.push_back(i);
        }
        std::stable_sort(rank.begin(),rank.end(),[&](auto i,auto j){
            return *(*values)[i].as_double()>*(*values)[j].as_double();
        });
        for (std::size_t r=0;r<rank.size();++r) {
            if (*labels[rank[r]].as_int()==1) {
                ++failing;
                if (r==0) ++hits;
                delay+=double(r)/(rank.size()-1);
                break;
            }
        }
        return true;
    }
    JsonObject finish(std::size_t n,bool tests) {
        const double mse=square/n;
        loss=mse+(tests && failing ? 0.25*delay/failing : 0.0);
        JsonObject result{{"brier",mse},{"loss",loss},{"positive_builds",failing}};
        if (tests && failing) {
            result["first_hits"]=hits;
            result["mean_fraction_before_failure"]=delay/failing;
        }
        return result;
    }
};
JsonValue invalid() {
    return JsonObject{{"status","invalid"},{"route","baseline"}};
}
}

JsonValue assess_specialist(const JsonValue& w) {
    const auto stage=w.get_string("stage"), task=w.get_string("task");
    if (task!="link" && task!="test") return invalid();
    const bool selecting=stage=="select" || stage=="audit";
    if (!selecting && stage!="screen" && stage!="monitor") return invalid();
    const auto* field=w.get("rows");
    const auto* rows=field ? field->as_array() : nullptr;
    if (!rows || rows->empty() || rows->size()>1024) return invalid();
    std::set<std::string> seen;
    Score base, first, second;
    for (const auto& row:*rows) {
        const auto id=row.get_string("build");
        const auto* label=row.get("observed");
        const auto* y=label ? label->as_array() : nullptr;
        if (id.empty() || !seen.insert(id).second || !y || y->size()!=(task=="test"?15u:4u) ||
            !base.add(row,"baseline",*y) || !first.add(row,"v1",*y) ||
            (selecting && !second.add(row,"v2",*y))) return invalid();
    }
    JsonObject metrics{{"baseline",base.finish(rows->size(),task=="test")},
                       {"v1",first.finish(rows->size(),task=="test")}};
    if (selecting) metrics["v2"]=second.finish(rows->size(),task=="test");
    const bool known=rows->size()>=6 && (task!="test" || base.failing>0);
    const bool trusted1=known && first.loss+margin<=base.loss;
    const bool trusted2=known && selecting && second.loss+margin<=base.loss;
    std::string status="trust", route="v1";
    if (stage=="audit") {
        route=w.get_string("frozen");
        if (route!="baseline" && route!="v1" && route!="v2") return invalid();
        if (route=="baseline") status="retired";
        else if (!(route=="v1" ? trusted1 : trusted2)) {
            route="baseline";
            status="suspend";
        }
    } else if (trusted2 && (!trusted1 || second.loss+margin<=first.loss)) {
        status="promote";
        route="v2";
    } else if (!trusted1) {
        route="baseline";
        status=selecting ? "retire" : "retrain";
    }
    return JsonObject{{"status",status},{"route",route},{"metrics",metrics},
                      {"sufficient",known},{"margin",margin},{"may_skip_tests",false}};
}
} // namespace adi
