// Deliberately linked only to CognitiveSDK::core. The host pins both binaries.
#include "adi/ptah.hpp"
#include "adi/watch.hpp"
#include <charconv>
#include <iostream>
#include <regex>
#include <sstream>
#include <stdexcept>

namespace {
using namespace adi;
using namespace adi::ptah;
uint64_t epoch(const std::string& s) {
    uint64_t value{};
    auto [p,err]=std::from_chars(s.data(),s.data()+s.size(),value);
    if(err!=std::errc{} || p!=s.data()+s.size() || !value || std::to_string(value)!=s)
        throw std::invalid_argument("bad epoch");
    return value;
}

int export_records(const std::string& current,const std::string& registry, bool watch) {
    const auto revision=epoch(current);
    if(!std::regex_match(registry,std::regex("[0-9a-f]{64}")))
        throw std::invalid_argument("bad registry");
    const std::regex symbol("[A-Za-z_][A-Za-z0-9_.-]{0,127}");
    const std::regex text("[A-Za-z0-9_./:-]{1,254}");
    std::vector<Claim> claims;
    std::vector<Observation> observations;
    Heads heads;
    std::ostringstream output;
    output<<"checkpoint 1 "<<current<<" "<<registry<<"\n";
    std::string line;
    size_t total=0;
    char ch;
    auto append=[&]{
        std::istringstream row(line);
        std::string id,seen,expected,actual,junk;
        if(claims.size()>=8192 || !(row>>id>>seen>>expected>>actual) || row>>junk ||
           id.starts_with("__") || !std::regex_match(id,symbol) ||
           !std::regex_match(expected,text) || !std::regex_match(actual,text))
            throw std::invalid_argument("bad checkpoint record");
        if(watch && (!valid_watch_state(expected) || !valid_watch_state(actual)))
            throw std::invalid_argument("invalid dependency state");
        (void)epoch(seen);
        Key k{id,"read","host"};
        if(!heads.emplace(k,Head{revision}).second)
            throw std::invalid_argument("duplicate checkpoint record");
        claims.push_back({id,k,"value",TypedValue{expected},{}});
        Observation o;
        o.subject_id=id;
        o.permission_scope=k.scope;
        o.provenance.source=k.source;
        o.provenance.revision=seen;
        o.uncertainty.abstained=false;
        o.evidence_kind=EvidenceKind::DIRECT_OBSERVATION;
        o.settlement_state="settled";
        o.fields["value"]=TypedValue{actual};
        observations.push_back(std::move(o));
        output<<"record "<<id<<" text s:"<<actual<<"\n";
        line.clear();
    };
    while(std::cin.get(ch)){
        if(++total>8*1024*1024 || line.size()>768) throw std::invalid_argument("input too large");
        if(ch=='\n') append();
        else line+=ch;
    }
    if(!line.empty()) append();
    if(!std::cin.eof() || claims.empty()) throw std::invalid_argument("incomplete input");
    auto report=verify(claims,heads,observations);
    for(const auto& c:claims){
        const auto& f=report.at(c.id);
        if(f.verdict!=Verdict::verified || f.receipt.empty()){
            std::cerr<<"checkpoint withheld: "<<f.reason<<"\n";
            return 2;
        }
    }
    std::cout<<output.str();
    return std::cout.flush()?0:1;
}
}
int main(int argc,char** argv) {
    try {
        const bool watch = argc==4 && std::string_view(argv[3])=="--watch";
        if(argc!=3 && !watch) throw std::invalid_argument("usage: adi-cog-checkpoint CURRENT REGISTRY [--watch] < evidence");
        return export_records(argv[1],argv[2],watch);
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<"\n";
        return 1;
    }
}
