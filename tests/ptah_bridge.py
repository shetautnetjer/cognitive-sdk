"""Run with explicit installed SDK exporter and standalone Ptah binary paths."""
from pathlib import Path
import json
import subprocess
import sys
import tempfile

sdk, ptah = map(lambda name: Path(name).resolve(strict=True), sys.argv[1:])
if sdk.parent == ptah.parent:
    raise ValueError("use separate package prefixes")


def call(args, code=0, stdin=""):
    result = subprocess.run(args,input=stdin,text=True,capture_output=True,timeout=15)
    if result.returncode != code or (code and args[0] == sdk and result.stdout):
        raise RuntimeError(result)
    return result.stdout


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    a, b = "a"*64, "b"*64
    def export(name, epoch, registry, rows):
        path = root/name
        path.write_text(call([sdk,str(epoch),registry],stdin=rows))
        return path
    def check(op, observed, current, pin, status):
        program = root/"p"
        program.write_text(f"ptah 1\n{op} ok\nemit ok\n")
        row = json.loads(call([ptah,"--run",program,root/"empty","--"+op,base,observed,
                               str(current),pin],status))
        if (row["verdict"]=="verified") != (status==0) or bool(row["receipt"]) != (status==0):
            raise RuntimeError(row)
    (root/"empty").write_text("")
    base = export("base",1,a,"hold 1 yes yes\noutput 1 blue blue\n")
    trial = export("trial",2,b,"output 2 blue blue\nhold 2 yes yes\nnew 2 X X\n")
    back = export("back",3,a,"output 3 blue blue\nhold 3 yes yes\n")
    swap = export("swap",3,a,"output 3 yes yes\nhold 3 blue blue\n")
    check("retain",trial,2,b,0)
    check("retain",trial,2,"same",2)
    check("rollback",back,3,"2",0)
    check("rollback",swap,3,"2",2)
    check("retain",swap,3,"same",2)
    call([sdk,"3",a],2,"hold 3 yes yes\noutput 3 blue red\n")
    print("Installed SDK and Ptah bridge controls passed")
    def watched(name, epoch, state):
        out = root/name
        rows = f"cfg {epoch} {state} {state}\nflag {epoch} env:v{b} env:v{b}\n"
        out.write_text(call([sdk,str(epoch),a,"--watch"],stdin=rows))
        return out
    base = watched("absent",1,"file:absent")
    check("watch",watched("same",2,"file:absent"),2,"same",0)
    check("watch",watched("created",2,"file:v"+a),2,"same",2)
    check("watch",watched("stale",2,"file:absent"),3,"same",2)
    check("rollback",watched("restored",3,"file:absent"),3,"2",0)
    print("Installed watch and restore controls passed")
