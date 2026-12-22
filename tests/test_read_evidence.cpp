#include "adi/read_evidence.hpp"
#include <stdexcept>

using namespace adi;
int main() {
    const JsonObject now{{"x",1},{"y",2}};
    JsonObject receipt{{"basis","v1"},{"complete",true},{"reads",JsonObject{{"x",1}}}};
    auto require=[](bool test){ if (!test) throw std::runtime_error("unexpected read audit"); };
    require(!audit_reads(receipt,now,"v1").reopen());
    require(audit_reads(receipt,now,"v2").reopen());
    require(!audit_reads(receipt,{},"v1").comparable);
    receipt["reads"]=JsonObject{{"x",true},{"y",9}};
    require(audit_reads(receipt,now,"v1").different==std::vector<std::string>({"x","y"}));
    receipt["complete"]=false;
    require(!audit_reads(receipt,now,"v1").comparable);
    receipt["complete"]=1;
    require(!audit_reads(receipt,now,"v1").comparable);
    receipt["complete"]=true;
    receipt["reads"]=JsonObject{};
    require(!audit_reads(receipt,now,"v1").reopen());
    receipt.erase("reads");
    require(audit_reads(receipt,now,"v1").reopen());
}
