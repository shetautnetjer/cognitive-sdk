#include <array>
#include <charconv>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <vector>
using I = std::int64_t;
using S = std::string_view;
static I number(S s) {
    I v{}; auto [p,err]=std::from_chars(s.data(), s.data()+s.size(),v);
    if (err!=std::errc{} || p!=s.data()+s.size()) throw std::runtime_error("number");
    return v;
}
static bool relation(I lhs,S op,I rhs) {
    if(op=="eq") return lhs==rhs;
    if(op=="ne") return lhs!=rhs;
    if(op=="lt") return lhs<rhs;
    if(op=="le") return lhs<=rhs;
    if(op=="gt") return lhs>rhs;
    if(op=="ge") return lhs>=rhs;
    throw std::runtime_error("operator");
}
struct Term { bool var; I value; I eval(const std::vector<I>& a) const {return var?a.at(static_cast<std::size_t>(value)):value;} };
struct Atom { Term a; S op; Term b; bool eval(const std::vector<I>& x) const {return relation(a.eval(x),op,b.eval(x));} };
int main(int argc,char** argv) {
    try {
        int p=1;
        auto get=[&]()->S { if(p>=argc) throw std::runtime_error("missing"); return argv[p++];};
        auto finish=[&](){if(p!=argc)throw std::runtime_error("trailing");};
        auto mode=get();
        if (mode=="M002") {
            auto spent=number(get()), proposed=number(get()), limit=number(get()); finish();
            if(spent<0||proposed<0||limit<0||proposed>std::numeric_limits<I>::max()-spent) {std::cout<<"INVALID\n";return 0;}
            std::cout << (spent+proposed<=limit?"TRUE":"FALSE") << '\n'; return 0;
        }
        if (mode=="M031") {
            auto owner=get(), current=get(); auto epoch=number(get()), now=number(get()); auto cancelled=get(); finish();
            if(owner.empty()||current.empty()||epoch<0||now<0||(cancelled!="0"&&cancelled!="1"))throw std::runtime_error("fence");
            std::cout<<(owner==current&&epoch==now&&cancelled=="0"?"TRUE":"FALSE")<<'\n'; return 0;
        }
        if (mode!="M030") throw std::runtime_error("operation");
        auto n=number(get());if(n<1||n>4)throw std::runtime_error("variable count");
        std::vector<I> lo,hi,cur;
        std::uint64_t total=1;
        for(I i=0;i<n;i++){
            I a=number(get()),b=number(get());if(a< -32||b>32||a>b)throw std::runtime_error("range");
            total*=static_cast<std::uint64_t>(b-a+1);if(total>4096)throw std::runtime_error("domain cap");
            lo.push_back(a);hi.push_back(b);cur.push_back(a);
        }
        auto term=[&](){
            auto s=get();if(s.size()<2)throw std::runtime_error("term");
            auto v=number(s.substr(1));
            if(s[0]=='v'&&v>=0&&v<n)return Term{true,v};
            if(s[0]=='i'&&v>=-64&&v<=64)return Term{false,v};
            throw std::runtime_error("term type");
        };
        auto atom=[&](){auto a=term();auto op=get();auto b=term(); (void)relation(0,op,0);return Atom{a,op,b};};
        auto count=number(get());if(count<0||count>12)throw std::runtime_error("premise count");
        std::vector<Atom> premises;for(I i=0;i<count;i++)premises.push_back(atom());
        auto claim=atom();finish();bool any=false, counter=false;
        for(std::uint64_t k=0;k<total;k++){
            bool holds=true;for(auto& a:premises)if(!a.eval(cur)){holds=false;break;}
            if(holds){any=true;if(!claim.eval(cur)){counter=true;break;}}
            for(std::size_t i=cur.size();i>0;--i){auto j=i-1;if(cur[j]<hi[j]){++cur[j];break;}cur[j]=lo[j];}
        }
        std::cout<<(counter?"FALSE":any?"TRUE":"INCONSISTENT")<<'\n';
    } catch(...) {std::cout<<"INVALID\n";}
}
