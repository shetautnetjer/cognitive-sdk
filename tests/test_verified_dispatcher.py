"""Optional real Z3 tests; explicit paths, no network. Not a default CTest."""
from contextlib import closing
import argparse, pathlib, sqlite3, tempfile, sys, unittest
from unittest.mock import patch
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/"tools"))
from verified_dispatcher import VerifiedDispatcher, filehash, jd, sha
def request(n,p,m):
    return {"equation_id":"M002","version":1,"inputs":{k:{"value":v,"unit":"tokens"} for k,v in zip(("spent","proposed","limit"),(n,p,m))}}
def ctx(n=1):return {"source_epoch":n,"source_sha":"a"*64,"scope_sha":"b"*64}
def atom(a,o,b):return {"lhs":a,"op":o,"rhs":b}
def imply(p,c):return {"equation_id":"M030","version":1,"inputs":{"vars":{"x":[0,3]},"premises":p,"claim":c}}
def fence(e=1,k=False):return {"equation_id":"M031","version":1,"inputs":{"token_owner":"a","current_owner":"a","token_epoch":e,"current_epoch":1,"cancelled":k,"snapshot_ref":"fixture"}}
def fixture(path,collation=None):
    with closing(sqlite3.connect(path)) as conn, conn as c:
        assert collation in (None,"NOCASE","RTRIM")
        collate="" if collation is None else " collate "+collation
        c.execute("create table equations(equation_id text"+collate+",version integer,formula text,source_id text)")
        c.executemany("insert into equations values(?,1,?,?)",[
            ("M002","spent + proposed <= limit","synthetic"),
            ("M030","SAT(A) AND UNSAT(A AND NOT C)","synthetic"),
            ("M031","commit permitted iff token.owner=current_owner AND token.epoch=current_epoch AND not cancelled","synthetic")
        ])
        c.execute("create view current_equations as select * from equations")
class Tests(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory();self.db=pathlib.Path(self.tmp.name)/"registry.sqlite";fixture(self.db)
        self.d=VerifiedDispatcher(catalog=self.db,registry_sha=filehash(self.db),native=NATIVE,native_sha=filehash(NATIVE),solver=Z3,solver_sha=filehash(Z3),cache_capacity=2)
    def tearDown(self):self.d.close();self.tmp.cleanup()
    def check(self,req,expected,**kwargs):
        r=self.d.dispatch(req,**ctx(**kwargs));self.assertEqual(r["status"],expected,r);self.assertFalse(r["action_authorized"]);h=r.pop("receipt_sha");self.assertEqual(h,sha(jd(r)));return r
    def test_live_reset_cache_and_revision(self):
        a=self.check(request(1,1,2),"VERIFIED_TRUE");self.assertFalse(a["cache_hit"])
        self.assertTrue(self.check(request(1,1,2),"VERIFIED_TRUE")["cache_hit"])
        self.assertFalse(self.check(request(1,1,2),"VERIFIED_TRUE",n=2)["cache_hit"])
        self.check(request(3,1,2),"VERIFIED_FALSE")
        self.check(imply([atom("x","gt",3)],atom("x","eq",1)),"DEFER")
        self.check(imply([],atom("x","ge",0)),"VERIFIED_TRUE")
        self.check(fence(k=True),"VERIFIED_FALSE");self.check(fence(e=0),"VERIFIED_FALSE")
    def test_fault_and_tamper(self):
        self.check(request(1,1,2),"VERIFIED_TRUE")
        with patch.object(self.d,"_native",return_value="FALSE"):
            r=self.check(request(1,1,2),"DEFER");self.assertEqual(r["reason"],"backend_disagreement")
        self.assertFalse(self.check(request(1,1,2),"VERIFIED_TRUE")["cache_hit"])
        with patch.object(self.d.worker,"query",return_value=("sat","unknown")):self.check(request(1,1,4),"DEFER")
        with patch.object(self.d.worker,"query",side_effect=TimeoutError):self.check(request(1,1,5),"DEFER")
        self.assertEqual(self.check(request((1<<63)-1,1,(1<<63)-1),"DEFER")["reason"],"native_invalid_or_overflow")
        with self.db.open("ab") as f:f.write(b"tamper")
        self.assertEqual(self.check(request(1,1,2),"DEFER")["reason"],"registry_digest_mismatch")
    def test_formula_binding_before_execution_or_cache(self):
        cases=(
            ("opposite", "update equations set formula='spent + proposed > limit' where equation_id='M002'",1,"registry_formula_mismatch"),
            ("future", "update equations set version=2 where equation_id='M002'",2,"equation_version_not_implemented"),
            ("stale_version", "update equations set version=2 where equation_id='M002'",1,"registry_version_not_current"),
            ("non_integer_version", "update equations set version='1x' where equation_id='M002'",1,"registry_version_not_current"),
            ("ambiguous", "insert into equations select * from equations where equation_id='M002'",1,"registry_ambiguous_equation"),
            ("two_versions", "insert into equations select equation_id,2,formula,source_id from equations where equation_id='M002'",1,"registry_ambiguous_equation"),
            ("placeholder", "update equations set formula='M002 bounded' where equation_id='M002'",1,"registry_formula_mismatch"),
        )
        for label,sql,version,reason in cases:
            with self.subTest(label=label):
                db=pathlib.Path(self.tmp.name)/label;fixture(db)
                with closing(sqlite3.connect(db)) as conn, conn as c:c.execute(sql)
                with VerifiedDispatcher(catalog=db,registry_sha=filehash(db),native=NATIVE,native_sha=filehash(NATIVE),solver=Z3,solver_sha=filehash(Z3),cache_capacity=4) as d:
                    good=imply([],atom("x","ge",0))
                    self.assertEqual(d.dispatch(good,**ctx())["status"],"VERIFIED_TRUE")
                    self.assertTrue(d.dispatch(good,**ctx())["cache_hit"])
                    req=request(1,1,2);req["version"]=version
                    for n in (1,1,2):
                        r=d.dispatch(req,**ctx(n))
                        self.assertEqual(r["status"],"DEFER",r)
                        self.assertEqual(r["reason"],reason,r)
                        self.assertIsNone(r["native"]);self.assertIsNone(r["solver"])
                        self.assertIsNone(r["cache_key"]);self.assertFalse(r["cache_hit"])
                        self.assertFalse(r["action_authorized"])
                        receipt=r.pop("receipt_sha");self.assertEqual(sha(jd(r)),receipt)
                    self.assertTrue(d.dispatch(good,**ctx())["cache_hit"])
    def test_equation_identifier_exact(self):
        for collation,alias in (("NOCASE","m002"),("RTRIM","M002 ")):
            with self.subTest(collation=collation):
                db=pathlib.Path(self.tmp.name)/collation;fixture(db,collation)
                with closing(sqlite3.connect(db)) as conn, conn as c:
                    c.execute("update equations set equation_id=? where equation_id='M002'",(alias,))
                with VerifiedDispatcher(catalog=db,registry_sha=filehash(db),native=NATIVE,native_sha=filehash(NATIVE),solver=Z3,solver_sha=filehash(Z3),cache_capacity=4) as d:
                    for n in (1,1,2):
                        r=d.dispatch(request(1,1,2),**ctx(n))
                        self.assertEqual(r["status"],"DEFER",r)
                        self.assertIsNone(r["native"]);self.assertIsNone(r["solver"])
                        self.assertIsNone(r["cache_key"]);self.assertFalse(r["cache_hit"])
                        self.assertFalse(r["action_authorized"])
                    good=imply([],atom("x","ge",0))
                    self.assertEqual(d.dispatch(good,**ctx())["status"],"VERIFIED_TRUE")
                    self.assertTrue(d.dispatch(good,**ctx())["cache_hit"])
    def test_implication_and_fence_formula_mismatch(self):
        for eq,req in (("M030",imply([],atom("x","ge",0))),("M031",fence())):
            with self.subTest(eq=eq):
                db=pathlib.Path(self.tmp.name)/eq;fixture(db)
                with closing(sqlite3.connect(db)) as conn, conn as c:
                    c.execute("update equations set formula='unsupported predicate' where equation_id=?",(eq,))
                with VerifiedDispatcher(catalog=db,registry_sha=filehash(db),native=NATIVE,native_sha=filehash(NATIVE),solver=Z3,solver_sha=filehash(Z3)) as d:
                    r=d.dispatch(req,**ctx())
                    self.assertEqual(r["status"],"DEFER",r)
                    self.assertEqual(r["reason"],"registry_formula_mismatch",r)
                    self.assertIsNone(r["native"]);self.assertIsNone(r["solver"]);self.assertIsNone(r["cache_key"])
                    self.assertFalse(r["action_authorized"])
    def test_source_scope_and_invalid_operation(self):
        self.check(request(0,0,0),"VERIFIED_TRUE")
        self.assertFalse(self.d.dispatch(request(0,0,0),source_epoch=1,source_sha="c"*64,scope_sha="b"*64)["cache_hit"])
        self.assertEqual(self.d.dispatch(request(0,0,0),source_epoch=0,source_sha="a"*64,scope_sha="b"*64)["status"],"DEFER")
        x=request(1,1,1);x["equation_id"]="M999";self.check(x,"DEFER")
if __name__=="__main__":
    p=argparse.ArgumentParser();p.add_argument("--native",type=pathlib.Path,required=True);p.add_argument("--z3",type=pathlib.Path,required=True)
    a,u=p.parse_known_args();NATIVE=a.native.resolve();Z3=a.z3.resolve();unittest.main(argv=[sys.argv[0],*u])
