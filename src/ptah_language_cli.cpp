#include "adi/ptah.hpp"
#include "adi/sha256.hpp"
#include <algorithm>
#include <charconv>
#include <cctype>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
using namespace adi;using namespace adi::ptah;
enum class Type {I64,Bool,Text};
struct Value {Type type;std::optional<TypedValue> v;std::set<std::string> deps;};
struct Ins {std::vector<std::string> t;size_t line;};
using Rows=std::vector<Ins>;
void need(bool yes,const std::string&msg){if(!yes)throw std::runtime_error(msg);}
bool name(const std::string&s){if(s.empty()||s.size()>128||s.starts_with("__")||!(std::isalpha((unsigned char)s[0])||s[0]=='_'))return false;return std::all_of(s.begin(),s.end(),[](unsigned char c){return std::isalnum(c)||c=='_'||c=='.'||c=='-';});}
bool symbol(const std::string& s){
    static const std::set<std::string> reserved{"true","false","ptah","observe","let","verify","emit","yield","after","i64","bool","text","head","obs"};
    return name(s)&&!reserved.contains(s);
}
template<class T> std::optional<T> number(const std::string&s){T x{};auto [end,ec]=std::from_chars(s.data(),s.data()+s.size(),x);if(ec!=std::errc{}||end!=s.data()+s.size())return {};return x;}
Type type(const std::string&s){if(s=="i64")return Type::I64;if(s=="bool")return Type::Bool;if(s=="text")return Type::Text;throw std::runtime_error("unknown type "+s);}
TypedValue fallback(Type t){if(t==Type::I64)return TypedValue{int64_t{0}};if(t==Type::Bool)return TypedValue{false};return TypedValue{std::string{}};}
std::optional<Value> literal(const std::string&s){
 if(s=="true"||s=="false")return Value{Type::Bool,TypedValue{s=="true"},{}};
 if(s.starts_with("s:")){need(s.size()>2&&s.size()<=256,"invalid text");for(unsigned char c:s.substr(2))need(std::isalnum(c)||c=='_'||c=='-'||c=='.'||c==':'||c=='/',"invalid text character");return Value{Type::Text,TypedValue{s.substr(2)}, {}};}
 if(auto i=number<int64_t>(s))return Value{Type::I64,TypedValue{*i},{}};
 return {};
}
Type value_type(const TypedValue&v){if(std::holds_alternative<int64_t>(v.data))return Type::I64;if(std::holds_alternative<bool>(v.data))return Type::Bool;if(std::holds_alternative<std::string>(v.data))return Type::Text;throw std::runtime_error("unsupported native type");}
std::string read(const std::string&path){std::ifstream f(path,std::ios::binary);need(bool(f),"cannot open supplied input");std::string s;char b[4096];while(f){f.read(b,sizeof(b));s.append(b,(size_t)f.gcount());need(s.size()<=65536,"input too large");}need(f.eof(),"input read failed");return s;}
Rows lex(const std::string&source,size_t max){
 std::istringstream f(source);std::string line;Rows rows;size_t n=0;
 while(std::getline(f,line)){++n;for(unsigned char c:line)need(c=='\t'||c=='\r'||(c>=32&&c<127),"non-ASCII or control byte");auto p=line.find('#');if(p!=std::string::npos)line.resize(p);std::istringstream ss(line);std::string t;Ins ins{{},n};while(ss>>t){need(t.size()<=256,"token too large");ins.t.push_back(t);}if(!ins.t.empty())rows.push_back(std::move(ins));need(rows.size()<=max,"too many records");}
 return rows;
}
Type operand_type(const std::string&s,const std::map<std::string,Type>&env){if(auto l=literal(s))return l->type;auto it=env.find(s);need(it!=env.end(),"unknown value "+s);return it->second;}
Rows compile(const std::string&s){
 auto rows=lex(s,257);need(!rows.empty()&&rows[0].t==std::vector<std::string>{"ptah","1"},"expected ptah 1");rows.erase(rows.begin());
 std::map<std::string,Type> env;std::set<std::string> ids,claims,emits;std::set<Key> keys;
 for(const auto& in:rows){const auto&t=in.t;try{
  if(t[0]=="observe"){need(t.size()==7&&symbol(t[1]),"observe NAME TYPE SUBJECT SCOPE SOURCE FIELD");need(ids.insert(t[1]).second,"duplicate symbol");for(size_t i=3;i<7;i++)need(name(t[i]),"bad source identifier");need(keys.insert({t[3],t[4],t[5]}).second,"one observed field per key in v0");env[t[1]]=type(t[2]);}
  else if(t[0]=="let"){need(t.size()==6&&symbol(t[1])&&t[2]=="=","let NAME = VALUE OP VALUE");need(ids.insert(t[1]).second,"duplicate symbol");need(operand_type(t[3],env)==Type::I64&&operand_type(t[5],env)==Type::I64,"integer arithmetic only");need(t[4]=="+"||t[4]=="-"||t[4]=="*"||t[4]=="/","invalid arithmetic operator");env[t[1]]=Type::I64;}
  else if(t[0]=="verify"){need(t.size()>=6&&symbol(t[1])&&t[2]=="=","verify NAME = VALUE CMP VALUE [after CLAIM ...]");need(ids.insert(t[1]).second,"duplicate symbol");auto a=operand_type(t[3],env),b=operand_type(t[5],env);need(a==b,"comparison type mismatch");need(t[4]=="=="||t[4]=="!="||(a==Type::I64&&(t[4]=="<"||t[4]=="<="||t[4]==">"||t[4]==">=")),"invalid comparison");if(t.size()>6){need(t.size()>=8&&t[6]=="after","after requires prior claims");std::set<std::string> deps;for(size_t i=7;i<t.size();i++)need(claims.contains(t[i])&&deps.insert(t[i]).second,"unknown/forward/duplicate dependency");}claims.insert(t[1]);}
  else if(t[0]=="emit"){need(t.size()==2&&claims.contains(t[1])&&emits.insert(t[1]).second,"emit prior unique claim");}
  else if(t[0]=="yield"){need(t.size()>=4&&env.contains(t[1])&&t[2]=="after","yield VALUE after CLAIM ...");need(emits.insert("__yield."+t[1]).second,"duplicate yield");std::set<std::string> ds;for(size_t i=3;i<t.size();i++)need(claims.contains(t[i])&&ds.insert(t[i]).second,"unknown/forward/duplicate yield dependency");}
  else throw std::runtime_error("unknown instruction "+t[0]);
 }catch(const std::exception&e){throw std::runtime_error("line "+std::to_string(in.line)+": "+e.what());}}
 need(!emits.empty(),"no emit");return rows;
}
struct Snapshot {Heads heads;std::vector<Observation> obs;};
Snapshot parse_snapshot(const std::string&s){
 Snapshot z;auto rows=lex(s,1024);
 for(auto&in:rows){const auto&t=in.t;
 if(t[0]=="head"){need(t.size()==5,"head SUBJECT SCOPE SOURCE REV");for(size_t i=1;i<4;i++)need(name(t[i]),"bad head identifier");auto r=number<uint64_t>(t[4]);need(r.has_value()&&std::to_string(*r)==t[4],"invalid head revision");need(z.heads.emplace(Key{t[1],t[2],t[3]},Head{*r}).second,"duplicate head");}
 else if(t[0]=="obs"){need(t.size()==10,"obs SUBJECT SCOPE SOURCE FIELD REV KIND STATE TYPE VALUE");for(size_t i=1;i<5;i++)need(name(t[i]),"bad observation identifier");auto r=number<uint64_t>(t[5]);need(r&&*r>0&&std::to_string(*r)==t[5],"invalid observation revision");
  Observation o;o.subject_id=t[1];o.permission_scope=t[2];o.provenance.source=t[3];o.provenance.revision=t[5];o.uncertainty.abstained=false;
  if(t[6]=="direct")o.evidence_kind=EvidenceKind::DIRECT_OBSERVATION;else if(t[6]=="effect")o.evidence_kind=EvidenceKind::VERIFIED_EFFECT;else if(t[6]=="predicted")o.evidence_kind=EvidenceKind::PREDICTION;else if(t[6]=="remembered")o.evidence_kind=EvidenceKind::REMEMBERED;else throw std::runtime_error("invalid evidence kind");
  need(t[7]=="settled"||t[7]=="pending"||t[7]=="failed","invalid settlement");o.settlement_state=t[7];
  auto v=literal(t[9]);need(v&&v->type==type(t[8]),"invalid typed snapshot value");o.fields[t[4]]=*v->v;
  std::string canonical;for(auto&x:t)canonical+=std::to_string(x.size())+"#"+x;o.provenance.content_sha256=Sha256::hash_hex(canonical);z.obs.push_back(std::move(o));
 }else throw std::runtime_error("unknown snapshot record");
 }return z;
}
Value get(const std::string&s,const std::map<std::string,Value>&env){if(auto v=literal(s))return *v;return env.at(s);}
std::set<std::string> deps(const Value&a,const Value&b){auto d=a.deps;d.insert(b.deps.begin(),b.deps.end());return d;}
Value calc(const Value&a,const Value&b,const std::string&op){
 Value c{Type::I64,{},deps(a,b)};if(!a.v||!b.v)return c;
 auto x=std::get<int64_t>(a.v->data),y=std::get<int64_t>(b.v->data);int64_t r{};bool overflow=false;
 if(op=="+")overflow=__builtin_add_overflow(x,y,&r);else if(op=="-")overflow=__builtin_sub_overflow(x,y,&r);else if(op=="*")overflow=__builtin_mul_overflow(x,y,&r);else {if(y==0||(x==std::numeric_limits<int64_t>::min()&&y==-1))return c;r=x/y;}
 if(!overflow)c.v=TypedValue{r};
 return c;
}
std::optional<bool> cmp(const Value&a,const Value&b,const std::string&op){
 if(!a.v||!b.v)return {};
 if(op=="==")return *a.v==*b.v;
 if(op=="!=")return !(*a.v==*b.v);
 auto x=std::get<int64_t>(a.v->data),y=std::get<int64_t>(b.v->data);
 if(op=="<")return x<y;
 if(op=="<=")return x<=y;
 if(op==">")return x>y;
 return x>=y;
}
std::string label(Verdict v){if(v==Verdict::verified)return "verified";if(v==Verdict::refuted)return "refuted";return "deferred";}
int execute(const Rows&rows,const std::string&program,Snapshot z){
 std::map<std::string,Value> env;std::map<std::string,Value> yields;std::vector<Claim> claims;std::vector<std::string> emits;auto ph=Sha256::hash_hex(program);
 for(auto&in:rows){auto&t=in.t;
 if(t[0]=="observe"){
  Key k{t[3],t[4],t[5]};auto ty=type(t[2]);std::string id="__obs."+t[1];Value v{ty,{}, {id}};
  auto hi=z.heads.find(k);if(hi!=z.heads.end()&&hi->second.revision>0)
   for(const auto&o:z.obs)if(o.subject_id==k.subject&&o.permission_scope==k.scope&&o.provenance.source==k.source&&o.provenance.revision==std::to_string(hi->second.revision)&&(o.evidence_kind==EvidenceKind::DIRECT_OBSERVATION||o.evidence_kind==EvidenceKind::VERIFIED_EFFECT)&&o.settlement_state=="settled"){
    auto fi=o.fields.find(t[6]);if(fi!=o.fields.end()&&value_type(fi->second)==ty){v.v=fi->second;break;}}
  claims.push_back({id,k,t[6],v.v.value_or(fallback(ty)),{}});env.emplace(t[1],std::move(v));
 }else if(t[0]=="let"){env.emplace(t[1],calc(get(t[3],env),get(t[5],env),t[4]));}
 else if(t[0]=="verify"){
  auto a=get(t[3],env),b=get(t[5],env);auto ds=deps(a,b);for(size_t j=7;j<t.size();j++)ds.insert(t[j]);
  Key k{"__calc."+t[1],"compute","__ptah_eval"};z.heads.emplace(k,Head{1});
  claims.push_back({t[1],k,"value",TypedValue{true},std::vector<std::string>(ds.begin(),ds.end())});
  if(auto result=cmp(a,b,t[4])){Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=TypedValue{*result};o.provenance.content_sha256=Sha256::hash_hex(ph+"#"+t[1]+"#"+(*result?"1":"0"));z.obs.push_back(std::move(o));}
 }else if(t[0]=="yield"){
  auto v=env.at(t[1]);auto ds=v.deps;for(size_t j=3;j<t.size();j++)ds.insert(t[j]);
  auto id="__yield."+t[1];Key k{id,"compute","__ptah_eval"};z.heads.emplace(k,Head{1});
  claims.push_back({id,k,"value",v.v.value_or(fallback(v.type)),std::vector<std::string>(ds.begin(),ds.end())});
  if(v.v){Observation o;o.subject_id=k.subject;o.permission_scope=k.scope;o.provenance.source=k.source;o.provenance.revision="1";o.uncertainty.abstained=false;o.fields["value"]=*v.v;o.provenance.content_sha256=Sha256::hash_hex(ph+"#"+id);z.obs.push_back(std::move(o));}
  yields.emplace(id,v);emits.push_back(id);
 }else emits.push_back(t[1]);
 }
 auto r=verify(claims,z.heads,z.obs);bool ok=true;
 for(auto&id:emits){
  auto&f=r.at(id);ok=ok&&f.verdict==Verdict::verified;auto yi=yields.find(id);
  std::cout<<"{\"claim\":\""<<(yi==yields.end()?id:id.substr(8))<<"\",\"verdict\":\""<<label(f.verdict)<<"\",\"reason\":\""<<f.reason<<"\",\"receipt\":\""<<f.receipt<<"\",\"program_sha256\":\""<<ph<<"\"";
  if(yi!=yields.end()){
   auto&v=yi->second;std::cout<<",\"type\":\""<<(v.type==Type::I64?"i64":v.type==Type::Bool?"bool":"text")<<"\",\"value\":";
   if(f.verdict!=Verdict::verified||!v.v)std::cout<<"null";
   else if(v.type==Type::I64)std::cout<<std::get<int64_t>(v.v->data);
   else if(v.type==Type::Bool)std::cout<<(std::get<bool>(v.v->data)?"true":"false");
   else std::cout<<"\""<<std::get<std::string>(v.v->data)<<"\"";
  }
  std::cout<<"}\n";
 }
 return ok?0:2;
}
int main(int argc,char**argv){try{
 need(argc>=3,"usage: ptah --check FILE | --run FILE SNAPSHOT");std::string cmd=argv[1];auto source=read(argv[2]);auto rows=compile(source);
 if(cmd=="--check"&&argc==3){std::cout<<"compiled "<<rows.size()<<" instructions\n";return 0;}
 need(cmd=="--run"&&argc==4,"usage: ptah --check FILE | --run FILE SNAPSHOT");
 return execute(rows,source,parse_snapshot(read(argv[3])));
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}}
