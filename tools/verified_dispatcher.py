"""Optional CPU verifier host; no effect authority and no trusted registry bundled.

The caller owns the authenticated current snapshot, pins, policy, and atomic
commit boundary. Solver inputs come only from the bounded typed operation DSL.
"""
from __future__ import annotations
import hashlib, json, pathlib, re, sqlite3, subprocess, time, os, select
from collections import OrderedDict
from contextlib import closing
MAX_I64=2**63-1
# Exact catalog strings for the three version-1 algorithms below and the
# native worker. Formula text is data, never dynamically evaluated. Altering
# a formula or its version requires implementation and independent review.
SUPPORTED_FORMULAS={
    ("M002",1):"spent + proposed <= limit",
    ("M030",1):"SAT(A) AND UNSAT(A AND NOT C)",
    ("M031",1):"commit permitted iff token.owner=current_owner AND token.epoch=current_epoch AND not cancelled",
}
IDS={eq for eq,_ in SUPPORTED_FORMULAS}
UNITS={"tokens","cents","ms","bytes","steps"}
OWNER=re.compile(r"[A-Za-z0-9_.:-]{1,64}\Z")
VAR=re.compile(r"[a-z][a-z0-9_]{0,15}\Z")
OP={"eq":"=","ne":"distinct","lt":"<","le":"<=","gt":">","ge":">="}

class Problem(Exception): pass

def jd(x): return json.dumps(x,sort_keys=True,separators=(",",":"),ensure_ascii=True,allow_nan=False).encode()
def sha(x): return hashlib.sha256(x).hexdigest()
def filehash(path): return sha(path.read_bytes())
def keys(o,expected):
    if type(o) is not dict or set(o)!=set(expected): raise Problem("invalid_object_fields")
def integer(x,lo,hi):
    if type(x) is not int or not lo<=x<=hi: raise Problem("invalid_integer")
    return x
def ident(x,pattern):
    if type(x) is not str or not pattern.fullmatch(x): raise Problem("invalid_identifier")
    return x
def no_duplicates(pairs):
    result={}
    for k,v in pairs:
        if k in result: raise Problem("duplicate_json_key")
        result[k]=v
    return result
def parse_request(data):
    if len(data)>16384: raise Problem("request_size")
    try:
        return json.loads(data,object_pairs_hook=no_duplicates,parse_constant=lambda x: (_ for _ in ()).throw(Problem("nonfinite_json")))
    except (ValueError,UnicodeError,RecursionError): raise Problem("invalid_json") from None

def smt_int(n): return str(n) if n>=0 else f"(- {-n})"
def typed_expr(req):
    """Strict allowlisted translation: no eval, exec, arbitrary SQL or user-supplied SMT."""
    keys(req,("equation_id","version","inputs"))
    eq=req["equation_id"]; version=integer(req["version"],1,2**31-1)
    if type(eq) is not str or eq not in IDS: raise Problem("equation_not_implemented")
    i=req["inputs"]
    args=[eq]; st=[]
    def declare(name,sort): st.append(f"(declare-const {name} {sort})")
    def fact(s): st.append(f"(assert {s})")
    if eq=="M002":
        keys(i,("spent","proposed","limit"))
        vals=[];units=[]
        for key in ("spent","proposed","limit"):
            a=i[key]; keys(a,("value","unit"))
            vals.append(integer(a["value"],0,MAX_I64))
            if type(a["unit"]) is not str or a["unit"] not in UNITS: raise Problem("invalid_unit")
            units.append(a["unit"])
        if len(set(units))!=1: raise Problem("unit_mismatch")
        args += [str(v) for v in vals]
        for key,val in zip(("spent","proposed","lim"),vals):
            declare(key,"Int");fact(f"(= {key} {val})");fact(f"(and (<= 0 {key}) (<= {key} {MAX_I64}))")
        fact(f"(<= (+ spent proposed) {MAX_I64})")
        claim="(<= (+ spent proposed) lim)"
    elif eq=="M031":
        keys(i,("token_owner","current_owner","token_epoch","current_epoch","cancelled","snapshot_ref"))
        o=ident(i["token_owner"],OWNER); c=ident(i["current_owner"],OWNER)
        e=integer(i["token_epoch"],0,MAX_I64); n=integer(i["current_epoch"],0,MAX_I64)
        if type(i["cancelled"]) is not bool: raise Problem("invalid_cancelled")
        ident(i["snapshot_ref"],OWNER)
        args += [o,c,str(e),str(n),"1" if i["cancelled"] else "0"]
        # Whitelisted identifiers contain no SMT quoting/control characters.
        for name,value in (("tok_owner",o),("cur_owner",c)):
            declare(name,"String");fact(f'(= {name} "{value}")')
        for name,value in (("tok_epoch",e),("cur_epoch",n)):
            declare(name,"Int");fact(f"(= {name} {value})");fact(f"(<= 0 {name})")
        declare("cancelled","Bool");fact("(= cancelled "+str(i["cancelled"]).lower()+")")
        claim="(and (= tok_owner cur_owner) (= tok_epoch cur_epoch) (not cancelled))"
    else:
        keys(i,("vars","premises","claim"))
        if type(i["vars"]) is not dict or not 1<=len(i["vars"])<=4: raise Problem("variable_count")
        names=sorted(i["vars"]); ids={}; total=1
        args.append(str(len(names)))
        for idx,name in enumerate(names):
            ident(name,VAR); bounds=i["vars"][name]
            if type(bounds) is not list or len(bounds)!=2: raise Problem("invalid_bounds")
            lo=integer(bounds[0],-32,32); hi=integer(bounds[1],-32,32)
            if lo>hi: raise Problem("invalid_bounds")
            total*=hi-lo+1
            if total>4096: raise Problem("domain_cap")
            vn=f"v{idx}";ids[name]=vn;args += [str(lo),str(hi)]
            declare(vn,"Int");fact(f"(and (<= {smt_int(lo)} {vn}) (<= {vn} {smt_int(hi)}))")
        def term(t):
            if type(t) is int:
                x=integer(t,-64,64);return f"i{x}",smt_int(x)
            if type(t) is str and t in ids:return ids[t],ids[t]
            raise Problem("invalid_term")
        def atom(a):
            keys(a,("lhs","op","rhs"))
            op=a["op"]
            if type(op) is not str or op not in OP: raise Problem("invalid_operator")
            l,sl=term(a["lhs"]);r,sr=term(a["rhs"])
            args.extend((l,op,r))
            return f"({OP[op]} {sl} {sr})"
        if type(i["premises"]) is not list or len(i["premises"])>12:raise Problem("premise_cap")
        args.append(str(len(i["premises"])))
        for a in i["premises"]:fact(atom(a))
        claim=atom(i["claim"])
    smt="\n".join(["(set-option :timeout 1000)",*st,"(check-sat)","(push 1)",f"(assert (not {claim}))","(check-sat)","(pop 1)",""])
    return eq,version,args,smt

SHA=re.compile(r"[0-9a-f]{64}\Z")
def pin(s):return ident(s,SHA)
def read_row(path,expected,eq,version):
    raw=path.read_bytes()
    if sha(raw)!=expected:raise Problem("registry_digest_mismatch")
    with closing(sqlite3.connect(":memory:")) as db:
        db.deserialize(raw);db.execute("PRAGMA trusted_schema=OFF");db.execute("PRAGMA query_only=ON")
        rows=db.execute("SELECT equation_id,version,formula,source_id FROM current_equations WHERE equation_id COLLATE BINARY=? LIMIT 2",(eq,)).fetchall()
    if len(rows)>1:raise Problem("registry_ambiguous_equation")
    if not rows:raise Problem("registry_version_not_current")
    registered_id,registered,formula,source_id=rows[0]
    if type(registered_id) is not str or registered_id!=eq:raise Problem("registry_version_not_current")
    if type(registered) is not int or registered!=version or type(formula) is not str or type(source_id) is not str:
        raise Problem("registry_version_not_current")
    return formula,source_id

class _PersistentSolver:
    """Private worker: the only caller is the typed dispatcher below."""
    def __init__(self,exe):
        self.exe=exe;self.process=None
    def close(self):
        if self.process is not None:
            p=self.process;self.process=None
            if p.poll() is None:p.kill()
            p.wait(timeout=2)
            for f in (p.stdin,p.stdout):
                if f:f.close()
    def query(self,smt,timeout):
        try:
            if self.process is None:
                self.process=subprocess.Popen([str(self.exe),"-in","-smt2"],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,bufsize=0)
            p=self.process
            # Generated script is bounded (typed_expr), not user-supplied SMT text.
            p.stdin.write(("(reset)\n"+smt+'(echo "AYA_END")\n').encode());p.stdin.flush()
            buf=b"";end=time.monotonic()+timeout
            while b"AYA_END\n" not in buf:
                left=end-time.monotonic()
                if left<=0 or not select.select([p.stdout],[],[],left)[0]:raise TimeoutError()
                b=os.read(p.stdout.fileno(),4096)
                if not b or len(buf)+len(b)>8192:raise Problem("solver_protocol")
                buf+=b
            pre,post=buf.split(b"AYA_END\n",1)
            if post:raise Problem("solver_protocol")
            s=pre.decode("ascii").split()
            if len(s)!=2 or any(v not in ("sat","unsat","unknown") for v in s):raise Problem("solver_protocol")
            return s[0],s[1]
        except BaseException:
            self.close();raise

def file_identity(p):
    st=p.stat()
    return (st.st_dev,st.st_ino,st.st_size,st.st_mtime_ns,st.st_ctime_ns)

def pin_file(p,expected):
    before=file_identity(p)
    if filehash(p)!=expected or file_identity(p)!=before:
        raise Problem("backend_identity_changed")
    return before

def solver_verdict(s):
    if not s or s[0]!="sat" or s[1] not in ("sat","unsat"):return "DEFER"
    return "TRUE" if s[1]=="unsat" else "FALSE"

class VerifiedDispatcher:
    """Explicitly owned single-threaded session; default cache disabled.
    Do not share between threads. Missing/mismatched evidence always defers.
    A digest identifies bytes, not proof authenticity or permission to act.
    """
    def __init__(self,*,catalog,registry_sha,native,native_sha,solver,solver_sha,cache_capacity=0):
        self.catalog=pathlib.Path(catalog).resolve()
        self.native=pathlib.Path(native).resolve();self.solver=pathlib.Path(solver).resolve()
        self.registry_sha=pin(registry_sha);self.native_sha=pin(native_sha);self.solver_sha=pin(solver_sha)
        self.capacity=integer(cache_capacity,0,512);self.cache=OrderedDict()
        self.worker=_PersistentSolver(self.solver)
        self.dispatcher_sha=filehash(pathlib.Path(__file__))
        self.identities={p:pin_file(p,h) for p,h in ((self.native,self.native_sha),(self.solver,self.solver_sha),(pathlib.Path(__file__),self.dispatcher_sha))}
    def close(self):
        self.worker.close();self.cache.clear()
    def __enter__(self):return self
    def __exit__(self,*unused):self.close()
    def _native(self,args):
        p=subprocess.run([str(self.native),*args],capture_output=True,text=True,timeout=2,check=True)
        result=p.stdout.strip()
        if result not in ("TRUE","FALSE","INVALID","INCONSISTENT"):raise Problem("native_protocol")
        return result
    def dispatch(self,req,*,source_epoch,source_sha,scope_sha):
        """Host pins authenticated observations independently; no action is authorized."""
        start=time.perf_counter_ns()
        r={"schema":"aya-verified-dispatch/0.2","status":"DEFER","reason":"unclassified","action_authorized":False,
           "registry_sha":self.registry_sha,"dispatcher_sha":self.dispatcher_sha,"native_sha":self.native_sha,"solver_sha":self.solver_sha,
           "request_sha":None,"source_epoch":None,"source_sha":None,"scope_sha":None,"equation_id":None,"version":None,
           "formula_sha":None,"source_id":None,"cache_key":None,"cache_hit":False,"native":None,"solver":None}
        try:
            source_epoch=integer(source_epoch,1,MAX_I64);source_sha=pin(source_sha);scope_sha=pin(scope_sha)
            eq,ver,args,smt=typed_expr(req)
            r.update(request_sha=sha(jd(req)),source_epoch=source_epoch,source_sha=source_sha,scope_sha=scope_sha,equation_id=eq,version=ver)
            formula,source_id=read_row(self.catalog,self.registry_sha,eq,ver)
            r.update(formula_sha=sha(formula.encode()),source_id=source_id)
            expected=SUPPORTED_FORMULAS.get((eq,ver))
            if expected is None:raise Problem("equation_version_not_implemented")
            if formula!=expected:raise Problem("registry_formula_mismatch")
            if any(file_identity(p)!=identity for p,identity in self.identities.items()):
                self.close();raise Problem("backend_identity_changed")
            key=sha(jd({k:r[k] for k in ("registry_sha","dispatcher_sha","native_sha","solver_sha","request_sha","source_epoch","source_sha","scope_sha","equation_id","version","formula_sha","source_id")}))
            r["cache_key"]=key
            n=self._native(args);r["native"]=n
            if n=="INVALID":raise Problem("native_invalid_or_overflow")
            if key in self.cache:
                s=self.cache[key];self.cache.move_to_end(key);r["cache_hit"]=True
            else:s=self.worker.query(smt,3)
            r["solver"]=list(s);v=solver_verdict(s)
            if v=="DEFER":
                raise Problem("inconsistent_or_unknown")
            if n!=v:
                self.cache.pop(key,None);raise Problem("backend_disagreement")
            r["status"]="VERIFIED_"+v;r["reason"]="dual_agreement"
            if self.capacity:
                self.cache[key]=s
                if len(self.cache)>self.capacity:self.cache.popitem(last=False)
        except Problem as e:
            r["reason"]=str(e)
        except (subprocess.TimeoutExpired,TimeoutError):
            self.close();r["reason"]="backend_timeout"
        except (OSError,subprocess.SubprocessError,ValueError,TypeError,sqlite3.Error,RecursionError,OverflowError):
            self.close();r["reason"]="backend_or_input_error"
        if r["reason"]=="registry_digest_mismatch":self.close()
        r["elapsed_ns"]=time.perf_counter_ns()-start;r["receipt_sha"]=sha(jd(r))
        return r
