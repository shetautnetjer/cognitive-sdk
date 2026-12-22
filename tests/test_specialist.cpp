#include "adi/specialist.hpp"
#include <stdexcept>
using namespace adi;
namespace {
JsonObject window(std::string stage, double initial, double replacement) {
    JsonArray rows;
    for(int i=0;i<8;++i) rows.emplace_back(JsonObject{{"build",std::to_string(i)},
        {"observed",JsonArray{0,0,0,0}},{"baseline",JsonArray(4,0.5)},
        {"v1",JsonArray(4,initial)},{"v2",JsonArray(4,replacement)}});
    return {{"stage",stage},{"task","link"},{"rows",rows},{"frozen","v2"}};
}
void check(const JsonValue& w,const std::string& expected) {
    auto result=assess_specialist(w);
    if(result.get_string("status")!=expected || result.get_bool("may_skip_tests",false))
        throw std::runtime_error("unexpected specialist status");
}
}
int main(){
    check(window("screen",.2,.1),"trust");
    check(window("monitor",.6,.1),"retrain");
    check(window("select",.1,.1),"trust");
    check(window("select",.6,.1),"promote");
    check(window("select",.6,.6),"retire");
    check(window("audit",.1,.6),"suspend");
    check(window("audit",.6,.1),"trust");
    check(window("select",2,.6),"invalid");
    auto w=window("audit",.3,.4);
    w["frozen"]="baseline";
    check(w,"retired");
    w["task"]="test";
    check(w,"invalid");
    w["task"]="link";
    const auto row=w.at("rows").as_array()->front();
    w["rows"]=JsonArray{row,row};
    check(w,"invalid");
    w["rows"]=JsonArray{row};
    w["stage"]="screen";
    check(w,"retrain");
}
