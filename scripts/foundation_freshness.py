"""Read-only Foundation record/freshness gate. Runs on exact checked-out trees.

The PR's synthetic merge delta determines changed paths; push/dispatch only
observe. A changed structured record is evidence for review, not proof of
correctness, approval, or authorization. No network or repository writes.
"""
import argparse
import json
import os
import re
import subprocess
import sys
from pathlib import Path

RECORDS = ("AGENTS.md", "PROJECT.md", "STATUS.md", "DECISIONS.md")
PTAH_RECORDS = RECORDS + ("PROVENANCE.md", "README.md", "LICENSE")
ROOT_DOCS = frozenset(("STATUS.md", "PROVENANCE.md", "README.md", "CHANGELOG.md", "CONTRIBUTING.md"))
SITE_SNAPSHOT, SITE_WORKER = "site/public-source.json", "site/worker.mjs"
MARKER = re.compile(rb"(?m)^const publicSource = (.+);[ \t]*\r?$")
SHA = re.compile(r"(?:[0-9a-f]{40}|[0-9a-f]{64})\Z")

class GateFailure(Exception):
    pass

def git(*args):
    result = subprocess.run(["git", *args], stdout=subprocess.PIPE, stderr=subprocess.PIPE, check=False)
    if result.returncode:
        raise GateFailure(f"git {args[0]} failed (exit {result.returncode}); inspect checkout and event refs")
    return result.stdout

def object_sha(value):
    if not isinstance(value, str) or not SHA.fullmatch(value):
        raise GateFailure("Missing or invalid immutable commit SHA")
    return value

def head_sha():
    return object_sha(git("rev-parse", "HEAD").decode("ascii").strip())

def tree_blob(revision, path):
    # Read committed bytes rather than following workspace links, and require an
    # ordinary regular blob in the checked tree. Callers use fixed paths only.
    entry = git("ls-tree", "-z", revision, "--", path)
    match = re.fullmatch(rb"(100644|100755) blob ([0-9a-f]{40}|[0-9a-f]{64})\t" + re.escape(path.encode()) + rb"\x00", entry)
    if match is None:
        raise GateFailure(f"Missing or non-regular project file: {path}")
    return git("cat-file", "blob", match[2].decode("ascii"))

def check_records(head, profile):
    for name in PTAH_RECORDS if profile == "ptah" else RECORDS:
        try:
            content = tree_blob(head, name).decode("utf-8", errors="strict")
        except UnicodeDecodeError as exc:
            raise GateFailure(f"Invalid UTF-8 project record: {name}") from exc
        if not content.strip():
            raise GateFailure(f"Empty project record: {name}")

def changed_paths(base, head):
    # No rename heuristic: every renamed/copied source/destination appears as
    # deletion/addition as appropriate. -z preserves spaces, tabs and newlines.
    raw = git("diff", "--name-only", "--no-renames", "-z", base, head, "--")
    if not raw:
        return set()
    if not raw.endswith(b"\0") or b"\0\0" in raw:
        raise GateFailure("Invalid changed-path stream")
    return {os.fsdecode(path) for path in raw[:-1].split(b"\0")}

def marker_snapshot(worker, snapshot):
    matches = list(MARKER.finditer(worker))
    if len(matches) != 1:
        raise ValueError("expected exactly one publicSource declaration")
    data = json.loads(snapshot)
    if not isinstance(data, dict) or set(data) != {"repositories", "reports", "updated"}:
        raise ValueError("unexpected public source inventory")
    if json.loads(matches[0][1]) != data:
        raise ValueError("worker marker and snapshot disagree")
    # The marker's ONLY excluded portion is its JSON payload. Preserve the
    # declaration, trailing whitespace, newline and every other worker byte.
    match = matches[0]
    return worker[:match.start(1)] + b"<publicSource payload>" + worker[match.end(1):]

def pin_only(base, head, paths):
    if not {SITE_SNAPSHOT, SITE_WORKER}.issubset(paths):
        return False
    try:
        old = marker_snapshot(tree_blob(base, SITE_WORKER), tree_blob(base, SITE_SNAPSHOT))
        new = marker_snapshot(tree_blob(head, SITE_WORKER), tree_blob(head, SITE_SNAPSHOT))
        return old == new
    except (GateFailure, ValueError, UnicodeDecodeError):
        # Malformed or missing old/new pair is NOT an exemption. The ordinary
        # gate and existing site checks decide whether to merge the change.
        return False

def classify(paths, *, allow_pins):
    exempt = set(ROOT_DOCS)
    if allow_pins:
        exempt.update((SITE_SNAPSHOT, SITE_WORKER))
    # Only explicitly named root document records are exempt. docs/ may
    # contain release/build/API instructions, so classify those, research
    # reports, code, tests, workflows and unknown paths as substantive.
    return paths - exempt

def visible_markdown_lines(text):
    """Conservative top-level Markdown view; ignore fenced code and comments."""
    fence = None
    comment = False
    for line in text.splitlines():
        if fence:
            end = re.fullmatch(r" {0,3}(" + re.escape(fence[0]) + r"{"
                               + str(len(fence)) + r",})[ \t]*", line)
            if end:
                fence = None
            continue
        if comment:
            if "-->" in line:
                comment = False
            continue
        opening = re.match(r"^ {0,3}(`{3,}|~{3,})(.*)$", line)
        if opening and not (opening[1][0] == "`" and "`" in opening[2]):
            fence = opening[1]
            continue
        if "<!--" in line:
            if "-->" not in line.split("<!--",1)[1]:
                comment = True
            continue
        yield line

def status_entries(raw):
    # A concise, machine-findable current section, not a duplicate journal.
    # Compare normalized content with the base so a reintroduced same section,
    # mode-only change, empty field or whitespace edit cannot satisfy the gate.
    text = "\n".join(visible_markdown_lines(raw.decode("utf-8", errors="strict")))
    sections = re.split(r"(?m)(?=^#{1,6}[ \t])", text)
    entries = set()
    for section in sections:
        lines = section.splitlines()
        if not lines or not re.fullmatch(r"## Foundation status: .+", lines[0]):
            continue
        fields = {}
        invalid = False
        for line in lines[1:]:
            m = re.fullmatch(r"(?:- )?(Purpose|Evidence|Next action):[ \t]*(.*)", line)
            if m:
                if m[1] in fields:
                    invalid = True
                fields[m[1]] = " ".join(m[2].split())
        if invalid or set(fields) != {"Purpose", "Evidence", "Next action"}:
            continue
        if any(len(value) < 8 or value.casefold() in {"not available", "not applicable", "todo later", "placeholder", "none provided"} for value in fields.values()):
            continue
        # Compare values, not formatting or heading alone; a copied entry
        # with a new date/title or different Markdown bullets is not new evidence.
        entries.add(tuple(re.sub(r"\s+", "", fields[key]) for key in ("Purpose", "Evidence", "Next action")))
    return entries

def require_status_delta(base, head):
    current = tree_blob(head, "STATUS.md")
    try:
        previous = tree_blob(base, "STATUS.md")
    except GateFailure:
        previous = b""  # legitimate first regular STATUS introduction
    if not status_entries(current) - status_entries(previous):
        raise GateFailure("Substantive changes require a new or revised '## Foundation status: ...' entry in STATUS.md with Purpose, Evidence, and Next action. Explain an unchanged result there; PR text never bypasses this gate.")

def check_pr(head, profile, event):
    try:
        base = object_sha(event["pull_request"]["base"]["sha"])
        proposed = object_sha(event["pull_request"]["head"]["sha"])
    except (KeyError, TypeError) as exc:
        raise GateFailure("Missing pull request parent metadata") from exc
    # Checkout must be the exact two-parent synthetic merge. Do not diff the
    # PR head against a stale merge-base or assume HEAD^1 without validation.
    # cat-file exposes actual parent headers even at a shallow boundary.
    commit = git("cat-file", "commit", head).split(b"\n\n", 1)[0]
    parents = [line.removeprefix(b"parent ").decode("ascii") for line in commit.splitlines() if line.startswith(b"parent ")]
    if parents != [base, proposed]:
        raise GateFailure("Checked-out tree is not the event's exact base/head synthetic merge; rerun against current PR")
    paths = changed_paths(base, head)
    meaningful = classify(paths, allow_pins=profile == "research" and pin_only(base, head, paths))
    log = dict(event="pull_request", base=base, head=proposed, tested_merge=head, changed_paths=sorted(paths), substantive_paths=sorted(meaningful))
    print(json.dumps(log, ensure_ascii=True))
    if meaningful:
        require_status_delta(base, head)
        if any(path.startswith(("include/", "cmake/", "schema/", "src/", "rust/")) or path in {"CMakeLists.txt", "LICENSE"} for path in meaningful) and "DECISIONS.md" not in paths:
            print("::warning::Check compatibility and explain why DECISIONS.md is unchanged.")
    print("Foundation freshness evidence present; semantic accuracy and acceptance still require review.")

def check_observation(head, name, event):
    log = dict(event=name, tested_revision=head, comparison="not a pull request; record validation only")
    if name == "push":
        before = event.get("before")
        if isinstance(before, str) and SHA.fullmatch(before) and any(ch != '0' for ch in before):
            try:
                paths = changed_paths(before, head)
                log.update(before=before, changed_paths=sorted(paths), comparison="event before to checked-out head; observation only")
            except GateFailure:
                log.update(before=before, comparison="event-before object unavailable (possibly shallow checkout); no delta claim")
    print(json.dumps(log, ensure_ascii=True))
    print("Foundation records valid; push/dispatch/tag never auto-edits records or asserts acceptance.")

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--profile", choices=("sdk", "harness", "research", "ptah", "lang"), required=True)
    args = ap.parse_args()
    try:
        head = head_sha()
        expected = os.environ.get("GITHUB_SHA")
        if expected is not None and object_sha(expected) != head:
            raise GateFailure("HEAD differs from GITHUB_SHA")
        name = os.environ.get("GITHUB_EVENT_NAME", "manual")
        event_path = os.environ.get("GITHUB_EVENT_PATH")
        event = json.loads(Path(event_path).read_text(encoding="utf-8")) if event_path else {}
        if not isinstance(event, dict):
            raise GateFailure("Invalid event object")
        check_records(head, args.profile)
        if name == "pull_request":
            check_pr(head, args.profile, event)
        else:
            check_observation(head, name, event)
        return 0
    except (GateFailure, OSError, ValueError) as exc:
        # JSON escaping avoids treating uncontrolled path/message characters as
        # GitHub workflow command lines. Error code, not annotation, gates.
        print("Foundation gate failed: " + json.dumps(str(exc), ensure_ascii=True), file=sys.stderr)
        return 1

if __name__ == "__main__":
    sys.exit(main())
