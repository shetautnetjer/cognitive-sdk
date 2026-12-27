"""Independent synthetic git fixtures for the read-only Foundation gate."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

GATE = Path(__file__).with_name("foundation_freshness.py").resolve()
RECORDS = ("AGENTS.md", "PROJECT.md", "STATUS.md", "DECISIONS.md", "PROVENANCE.md", "README.md", "LICENSE")
STATUS_ENTRY = "## Foundation status: source update\n\n- Purpose: Add bounded behavior to native computation\n- Evidence: Local synthetic fixture and current CI pending\n- Next action: Inspect exact hosted candidate before acceptance\n"
RATIONALE = "Foundation-Status: unchanged\nFoundation-Reason: only restores existing externally verified behavior\nFoundation-Evidence: reviewed comparison and current regression suite\n"

class Fixture(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.repo = self.root / "repo"
        self.repo.mkdir()
        self.run_git("init", "-b", "main", "-q")
        self.run_git("config", "user.name", "Fixture")
        self.run_git("config", "user.email", "fixture@example.invalid")
        for record in RECORDS:
            self.write(record, "Original project record\n")
        self.write("src/base.cpp", "original\n")
        self.pin_data("1")
        self.base = self.commit("baseline")
        self.run_git("checkout", "-qb", "review")

    def run_git(self,*args, check=True):
        res=subprocess.run(["git",*args],cwd=self.repo,stdout=subprocess.PIPE,stderr=subprocess.PIPE,check=check)
        return res.stdout.decode("utf-8").strip() if check else res
    def write(self,name,body):
        p=self.repo/name; p.parent.mkdir(parents=True,exist_ok=True);p.write_text(body,encoding="utf-8")
    def commit(self,msg):
        self.run_git("add","-A");self.run_git("commit","--allow-empty","-qm",msg)
        return self.run_git("rev-parse","HEAD")
    def pin_data(self,digit, *, worker_suffix="\nfunction run(){return 1;}\n", mismatch=False):
        data={"repositories":[{"name":"ptah","sha":digit*40}],"reports":{"sha":"a"*40,"paths":["findings/x.md"]},"updated":"2026-12-27"}
        self.write("site/public-source.json",json.dumps(data,indent=2)+"\n")
        if mismatch: data["updated"]="2026-12-26"
        self.write("site/worker.mjs","const publicSource = "+json.dumps(data,separators=(",",":"))+";"+worker_suffix)
    def make_merge(self):
        self.proposed=self.commit("candidate")
        self.run_git("checkout","-q","main")
        self.run_git("merge","--no-ff","-qm","synthetic merge","review")
        return self.run_git("rev-parse","HEAD")
    def invoke(self, name, event, profile="sdk", expected=None):
        head=self.run_git("rev-parse","HEAD")
        event_path=self.root/"event.json";event_path.write_text(json.dumps(event))
        before=self.run_git("status","--porcelain=v1")
        env={**os.environ,"GITHUB_EVENT_NAME":name,"GITHUB_EVENT_PATH":str(event_path),"GITHUB_SHA":expected or head}
        result=subprocess.run(["python3","-I",str(GATE),"--profile",profile],cwd=self.repo,env=env,capture_output=True,text=True)
        self.assertEqual(self.run_git("rev-parse","HEAD"),head)
        self.assertEqual(self.run_git("status","--porcelain=v1"),before)
        return result
    def pr(self,*, body="",profile="sdk",make_merge=True,base=None,head=None,expected=None):
        if make_merge:self.make_merge()
        return self.invoke("pull_request",{"pull_request":{"base":{"sha":base or self.base},"head":{"sha":head or self.proposed},"body":body}},profile,expected)
    def passed(self,r):self.assertEqual(r.returncode,0,r.stderr+r.stdout)
    def rejected(self,r,contains=""):
        self.assertNotEqual(r.returncode,0,r.stdout)
        self.assertIn(contains,r.stderr)
    def test_no_op(self):self.passed(self.pr())
    def test_root_docs_only(self):self.write("README.md","better description");self.passed(self.pr())
    def test_docs_release_instruction_meaningful(self):self.write("docs/release.md","new package instructions");self.rejected(self.pr(),"Substantive changes")
    def test_docs_with_status(self):self.write("docs/guide.md","new implementation instructions");self.write("STATUS.md",STATUS_ENTRY);self.passed(self.pr())
    def test_status_only(self):self.write("STATUS.md","Changed record\n");self.passed(self.pr())
    def test_code_without_status(self):self.write("src/base.cpp","new");self.rejected(self.pr(),"Substantive changes")
    def test_code_with_status(self):self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY);self.passed(self.pr())
    def test_research_markdown_meaningful(self):self.write("findings/new.md","results");self.rejected(self.pr(profile="research"),"Substantive changes")
    def test_workflow_meaningful(self):self.write(".github/workflows/foundation.yml","workflow");self.rejected(self.pr(),"Substantive changes")
    def test_tests_meaningful(self):self.write("tests/example.py","test");self.rejected(self.pr(),"Substantive changes")
    def test_decision_record_meaningful(self):self.write("DECISIONS.md","new decision");self.rejected(self.pr(),"Substantive changes")
    def test_pr_rationale_never_bypasses(self):self.write("src/base.cpp","new");self.rejected(self.pr(body=RATIONALE),"Substantive changes")
    def test_duplicate_rationale_rejected(self):self.write("src/base.cpp","new");self.rejected(self.pr(body=RATIONALE+"Foundation-Status: unchanged\n"),"Substantive changes")
    def test_incomplete_rationale_rejected(self):self.write("src/base.cpp","new");self.rejected(self.pr(body="Foundation-Status: unchanged\nFoundation-Reason: verified behavior remains exactly unchanged\n"),"Substantive changes")
    def test_invalid_record_delete(self):(self.repo/"STATUS.md").unlink();self.rejected(self.pr(),"Missing or non-regular")
    def test_invalid_record_empty(self):self.write("PROJECT.md","");self.rejected(self.pr(),"Empty project record")
    def test_invalid_record_whitespace(self):self.write("STATUS.md"," \n\t");self.rejected(self.pr(),"Empty project record")
    def test_invalid_record_symlink(self):(self.repo/"STATUS.md").unlink();(self.repo/"STATUS.md").symlink_to("README.md");self.rejected(self.pr(),"Missing or non-regular")
    def test_ptah_extra_record_symlink(self):(self.repo/"PROVENANCE.md").unlink();(self.repo/"PROVENANCE.md").symlink_to("README.md");self.rejected(self.pr(profile="ptah"),"Missing or non-regular")
    def test_invalid_record_utf8(self):(self.repo/"STATUS.md").write_bytes(b"\xff");self.rejected(self.pr(),"Invalid UTF-8")
    def test_chmod_not_status_update(self):self.write("src/base.cpp","new");(self.repo/"STATUS.md").chmod(0o755);self.rejected(self.pr(),"Substantive changes")
    def test_rename_from_code_to_docs_requires_status(self):
        (self.repo/"docs").mkdir();(self.repo/"src/base.cpp").rename(self.repo/"docs/a\nwith space.md")
        r=self.pr();self.rejected(r,"Substantive changes");self.assertIn('a\\nwith space.md',r.stdout);self.assertIn('src/base.cpp',r.stdout)
    def test_pin_only_pair(self):self.pin_data("2");self.passed(self.pr(profile="research"))
    def test_pin_pair_and_status_only(self):self.pin_data("2");self.write("STATUS.md","source record refreshed");self.passed(self.pr(profile="research"))
    def test_pin_pair_and_other_work(self):self.pin_data("2");self.write("findings/new.md","new result");self.rejected(self.pr(profile="research"),"Substantive changes")
    def test_pin_pair_and_worker_logic(self):self.pin_data("2",worker_suffix="\nfunction run(){return 2;}\n");self.rejected(self.pr(profile="research"),"Substantive changes")
    def test_pin_pair_mismatch(self):self.pin_data("2",mismatch=True);self.rejected(self.pr(profile="research"),"Substantive changes")
    def test_pin_only_snapshot(self):self.pin_data("2");self.run_git("checkout","--","site/worker.mjs");self.rejected(self.pr(profile="research"),"Substantive changes")
    def test_pin_pair_in_other_repo_meaningful(self):self.pin_data("2");self.rejected(self.pr(profile="sdk"),"Substantive changes")
    def test_stale_base(self):self.write("STATUS.md","new");self.rejected(self.pr(base="1"*40),"exact base/head")
    def test_stale_head(self):self.write("STATUS.md","new");self.rejected(self.pr(head="1"*40),"exact base/head")
    def test_checkout_sha_mismatch(self):self.rejected(self.pr(expected="1"*40),"HEAD differs")
    def test_conflicting_pr_no_synthetic_merge(self):
        self.write("src/base.cpp","review differing content");self.proposed=self.commit("review changes")
        self.run_git("checkout","-q","main");self.write("src/base.cpp","main differing content");self.base=self.commit("main changes")
        conflict=self.run_git("merge","--no-ff","--no-commit","review",check=False);self.assertNotEqual(conflict.returncode,0)
        self.rejected(self.pr(make_merge=False),"exact base/head")
    def test_push_observational(self):
        self.write("src/base.cpp","new");self.commit("push");r=self.invoke("push",{"before":self.base});self.passed(r);self.assertIn("observation only",r.stdout)
    def test_push_without_before(self):r=self.invoke("push",{"before":"0"*40});self.passed(r);self.assertIn("record validation only",r.stdout)
    def test_push_missing_record(self):(self.repo/"STATUS.md").unlink();self.commit("push");self.rejected(self.invoke("push",{"before":self.base}),"Missing or non-regular")
    def test_status_whitespace_only(self):self.write("src/base.cpp","new");self.write("STATUS.md","  Original project record  \n");self.rejected(self.pr(),"Substantive changes")
    def test_status_unstructured(self):self.write("src/base.cpp","new");self.write("STATUS.md","different but no evidence");self.rejected(self.pr(),"Substantive changes")
    def test_status_incomplete(self):self.write("src/base.cpp","new");self.write("STATUS.md","## Foundation status: changed\nPurpose: credible changed behavior\nEvidence: regression passed\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_template_placeholder(self):self.write("src/base.cpp","new");self.write("STATUS.md","## Foundation status: changed\nPurpose: placeholder\nEvidence: not available\nNext action: todo later\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_duplicate_old_section(self):
        self.run_git("checkout","-q","main");self.write("STATUS.md",STATUS_ENTRY);self.base=self.commit("structured baseline")
        self.run_git("branch","-f","review",self.base);self.run_git("checkout","-q","review")
        self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY+"\n"+STATUS_ENTRY.replace("source update","new heading"))
        self.rejected(self.pr(),"Substantive changes")
    def test_status_reverted_changes(self):
        self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY);self.commit("temporary record")
        self.run_git("checkout",self.base,"--","STATUS.md");self.rejected(self.pr(),"Substantive changes")
    def test_status_revised_existing_entry(self):
        self.run_git("checkout","-q","main");self.write("STATUS.md",STATUS_ENTRY);self.base=self.commit("structured baseline")
        self.run_git("branch","-f","review",self.base);self.run_git("checkout","-q","review")
        self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY.replace("Local synthetic fixture and current CI pending","New reproducible fixture with observed checks"))
        self.passed(self.pr())
    def test_explicit_unchanged_explanation_in_status(self):
        self.write("src/base.cpp","new");self.write("STATUS.md", "## Foundation status: refactor\nPurpose: refactor only; existing reported behavior is unchanged\nEvidence: exact reviewed source comparison and native regressions\nNext action: verify hosted tests on this merge candidate\n")
        self.passed(self.pr())
    def test_status_fenced_example(self):self.write("src/base.cpp","new");self.write("STATUS.md","```markdown\n"+STATUS_ENTRY+"```\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_tilde_fenced_example(self):self.write("src/base.cpp","new");self.write("STATUS.md","~~~~markdown\n"+STATUS_ENTRY+"~~~~\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_long_fence_requires_matching_close(self):self.write("src/base.cpp","new");self.write("STATUS.md","````markdown\n```\n"+STATUS_ENTRY+"````\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_fields_inside_fence(self):self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY.replace("\n\n- Purpose", "\n```md\n- Purpose")+"```\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_html_comment_example(self):self.write("src/base.cpp","new");self.write("STATUS.md","<!-- template\n"+STATUS_ENTRY+"-->\n");self.rejected(self.pr(),"Substantive changes")
    def test_status_nested_heading_fields(self):self.write("src/base.cpp","new");self.write("STATUS.md",STATUS_ENTRY.replace("\n\n- Purpose","\n### Not direct fields\n- Purpose"));self.rejected(self.pr(),"Substantive changes")
    def test_status_real_entry_after_closed_fence(self):self.write("src/base.cpp","new");self.write("STATUS.md","```md\nexample\n```\n"+STATUS_ENTRY);self.passed(self.pr())
    def test_status_fence_with_comment_in_info_string(self):self.write("src/base.cpp","new");self.write("STATUS.md","```md <!-- test\n"+STATUS_ENTRY+"```\n");self.rejected(self.pr(),"Substantive changes")
    def test_dispatch(self):self.passed(self.invoke("workflow_dispatch",{}))

if __name__=="__main__":unittest.main(verbosity=2)
