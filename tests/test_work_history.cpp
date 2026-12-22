#include "adi/work_plan.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

using namespace adi;

namespace {
JsonValue receipt(const char* rev, const char* verdict) {
    return JsonObject{{"revision",rev},{"verdict",verdict},{"kind","observed"},{"evidence","test"}};
}

JsonObject job(const char* id, JsonArray needs, const char* stamp="s") {
    return JsonObject{{"id",id},{"stamp",stamp},{"needs",needs},{"cost",1}};
}

void expect(const JsonValue& board, const char* status, JsonArray selected, JsonArray retained) {
    const auto copy = board;
    const JsonValue expected = JsonObject{{"status",status},{"selected",selected},{"retained",retained}};
    const auto actual = plan_work(board);
    if (board != copy || actual != expected) throw std::runtime_error(actual.dump());
}
}

int main() {
    auto a = job("a",{}), b = job("b",{"a"}), c = job("c",{"b"}), d = job("d",{});
    JsonObject now{{"revision","r2"},{"goal","test"},{"workers",3},{"budget",4},
                   {"jobs",JsonArray{d,c,b,a}}};
    auto prior = now;
    prior["revision"] = "r1";
    auto old_a = a, old_b = b, old_c = c, old_d = d;
    for (auto* item : {&old_a,&old_b,&old_c,&old_d}) (*item)["receipt"] = receipt("r1","pass");
    prior["jobs"] = JsonArray{old_a,old_b,old_c,old_d};
    now["previous"] = prior;
    expect(now,"complete",{},{"a","b","c","d"});
    now["jobs"] = JsonArray{job("a",{},"s2"),b,c,d};
    expect(now,"dispatch",{"a"},{"d"});
    now["jobs"] = JsonArray{a,job("b",{"a","d"}),c,d};
    expect(now,"dispatch",{"b"},{"a","d"});
    old_a["receipt"] = receipt("r1","fail");
    prior["jobs"] = JsonArray{old_a,old_b,old_c,old_d};
    now["previous"] = prior;
    now["jobs"] = JsonArray{a,b,c,d};
    expect(now,"conflict",{},{"a","d"});
    a["receipt"] = receipt("r2","pass");
    now["jobs"] = JsonArray{a,b,c,d};
    expect(now,"dispatch",{"b"},{"d"});
    now["budget"] = 0;
    expect(now,"deferred",{},{"d"});
    prior["previous"] = nullptr;
    now["previous"] = prior;
    if (plan_work(now).get_string("status") != "invalid") return 1;
    std::cout << "7 work history cases passed\n";
}
