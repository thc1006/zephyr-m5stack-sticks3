#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Exercise publication gates without contacting GitHub or a container runtime."""

import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


SCRIPTS = Path(os.environ.get("GATE_TEST_SCRIPTS", Path(__file__).resolve().parent))
REAL_GIT = shutil.which("git")
HEAD = "a" * 40

DISPATCH = r'''#!/usr/bin/env python3
import json
import os
from pathlib import Path
import subprocess
import sys

args = sys.argv[1:]
tool = Path(sys.argv[0]).name
root = Path(os.environ["GATE_FIXTURE"])
case = json.loads((root / "case.json").read_text())
with (root / "calls.jsonl").open("a") as log:
    log.write(json.dumps([tool, *args]) + "\n")

if tool == "git":
    if case.get("move_base_on_log") and "log" in args and not (root / "base-moved").exists():
        subprocess.check_call([os.environ["GATE_REAL_GIT"], "-C", case["move_base_on_log"],
                               "update-ref", "refs/heads/gate-base", case["new_base"]])
        (root / "base-moved").touch()
    if case.get("remote_list_error") and args[-1:] == ["remote"]:
        sys.exit(128)
    if case.get("remote_url_error") and "get-url" in args:
        sys.exit(128)
    if case.get("reflog_error") and "reflog" in args:
        sys.exit(128)
    if case.get("diff_error_sha") and "diff" in args and args[-1] == case["diff_error_sha"]:
        sys.exit(128)
    if "ls-remote" in args:
        if case.get("remote_error"):
            print("fixture: fork ref lookup failed", file=sys.stderr)
            sys.exit(128)
        print(case.get("fork_refs", ""))
        sys.exit(0)
    sys.exit(subprocess.call([os.environ["GATE_REAL_GIT"], *args]))
if tool == "gate-runtime":
    if args[:1] == ["run"]:
        if "runtime_expect_patches" in case:
            stage = next(a.rsplit(":", 1)[0] for a in args if a.endswith(":/host"))
            if len(list((Path(stage) / "patches").glob("*.patch"))) != case["runtime_expect_patches"]:
                sys.exit(42)
        if case.get("runtime_change_head"):
            subprocess.check_call([os.environ["GATE_REAL_GIT"], "-C", case["runtime_change_head"],
                                   "commit", "--allow-empty", "-m", "x" * 106],
                                  stdout=subprocess.DEVNULL)
        if case.get("runtime_change_branch"):
            subprocess.check_call([os.environ["GATE_REAL_GIT"], "-C", case["runtime_change_branch"],
                                   "switch", "-c", "changed-during-gate"],
                                  stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        sys.exit(case.get("runtime_exit", 0))
    sys.exit(0)
if tool == "rg":
    print("fixture: ripgrep is unavailable", file=sys.stderr)
    sys.exit(127)
if args[:2] == ["pr", "list"]:
    if case.get("list_error"):
        sys.exit(1)
    branch = args[args.index("--head") + 1]
    print("\n".join(str(n) for n in case.get("prs", {}).get(branch, [])))
elif args[:2] == ["pr", "view"]:
    print(case.get("decision", "REVIEW_REQUIRED"))
elif args[:2] == ["api", "graphql"]:
    if case.get("comments_error"):
        sys.exit(1)
    if case.get("comments_raw") is not None:
        print(case["comments_raw"])
    else:
        pages = case["comment_pages"]
        for page in pages if "--paginate" in args else pages[:1]:
            print(json.dumps(page))
elif args[:1] == ["api"]:
    endpoint = next((a for a in args if a.startswith("repos/")), "")
    if endpoint.endswith("/reviews"):
        if case.get("reviews_error"):
            sys.exit(1)
        pages = case.get("review_pages", [[]])
        if "--slurp" in args:
            print(json.dumps(pages))
        else:
            for page in pages:
                print(json.dumps(page))
    elif "/pulls/" in endpoint:
        counter = root / "head-reads.txt"
        count = int(counter.read_text()) if counter.exists() else 0
        counter.write_text(str(count + 1))
        heads = case.get("heads", ["a" * 40])
        print(heads[min(count, len(heads) - 1)])
    else:
        sys.exit(2)
else:
    print("unexpected fixture command: " + repr(args), file=sys.stderr)
    sys.exit(2)
'''


def comment(login="reviewer", **changes):
    row = {"isMinimized": False, "author": {"login": login, "__typename": "User"},
           "bodyText": "fixture comment"}
    row.update(changes)
    return row


def page(nodes, more=False, cursor=None):
    return {"data": {"repository": {"pullRequest": {"comments": {
        "nodes": nodes, "pageInfo": {"hasNextPage": more, "endCursor": cursor}}}}}}


def approval(head=HEAD):
    return {"state": "APPROVED", "commit_id": head, "user": {"login": "reviewer"}}


class GateTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory(prefix="zephyr-gate-test-")
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        bin_dir = self.root / "bin"
        bin_dir.mkdir()
        # GitHub's repo-integrity runner does not provide ripgrep.
        for name in ("gh", "git", "gate-runtime", "rg"):
            path = bin_dir / name
            path.write_text(DISPATCH)
            path.chmod(0o755)
        self.env = os.environ.copy()
        self.env.update(PATH=str(bin_dir) + os.pathsep + self.env["PATH"],
                        GATE_FIXTURE=str(self.root), GATE_REAL_GIT=REAL_GIT,
                        ZEPHYR_LOGIN="thc1006", ZEPHYR_REPO="zephyrproject-rtos/zephyr",
                        ZEPHYR_CONTAINER_RUNTIME="gate-runtime")
        self.env.pop("ZEPHYR_GATE_ALLOW_DISMISS", None)

    def run_gate(self, script, case, *args, override=False):
        (self.root / "case.json").write_text(json.dumps(case))
        env = self.env.copy()
        if override:
            env["ZEPHYR_GATE_ALLOW_DISMISS"] = "1"
        return subprocess.run(["bash", str(SCRIPTS / script), *args], env=env,
                              text=True, capture_output=True, timeout=15)

    def assert_refused(self, result):
        self.assertNotEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertNotIn("ok   #77:", result.stdout)
        self.assertNotIn("gate passed", result.stdout)
        self.assertNotIn("gate checks passed", result.stdout)

    def make_repo(self):
        repo = self.root / "worktree"
        repo.mkdir()
        def git(*args):
            return subprocess.check_output([REAL_GIT, "-C", str(repo), *args], text=True,
                                           stderr=subprocess.DEVNULL).strip()
        git("init", "-b", "local-rewrite")
        git("config", "user.name", "Gate Test")
        git("config", "user.email", "gate@example.invalid")
        git("config", "commit.gpgsign", "false")
        git("config", "core.hooksPath", "/dev/null")
        source = repo / "fixture.txt"
        source.write_text("base\n")
        git("add", "fixture.txt")
        git("commit", "-m", "test: fixture base")
        base = git("rev-parse", "HEAD")
        source.write_text("changed\n")
        git("add", "fixture.txt")
        git("commit", "-s", "-m", "test: exercise gate", "-m", "Exercise the publication gate.")
        git("remote", "add", "origin", "https://github.com/zephyrproject-rtos/zephyr.git")
        git("remote", "add", "fork", "https://github.com/fixture/zephyr.git")
        return str(repo), base, git("rev-parse", "HEAD")

    def test_comment_empty(self):
        result = self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [page([])]}, "77")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comment_other_person(self):
        result = self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [page([comment()])]}, "77")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comment_ours(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {
            "comment_pages": [page([comment("thc1006")])]}, "77"))

    def test_comment_page_two_is_ours(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [
            page([comment()] * 100, True, "cursor1"), page([comment("thc1006")])]}, "77"))

    def test_comment_page_two_is_other_person(self):
        result = self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [
            page([comment("thc1006")] * 100, True, "cursor1"), page([comment()])]}, "77")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comment_deleted_author(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {
            "comment_pages": [page([comment(author=None)])]}, "77"))

    def test_comment_malformed(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {"comments_raw": "not json"}, "77"))

    def test_comment_graphql_errors(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [
            {"data": None, "errors": [{"message": "fixture failure"}]}]}, "77"))

    def test_comment_incomplete_pages(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [
            page([comment()], True, "cursor1")]}, "77"))

    def test_comment_minimized_and_bot(self):
        result = self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [page([
            comment(), comment("thc1006", isMinimized=True),
            comment("automation", author={"login": "automation", "__typename": "Bot"})])]}, "77")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_comment_automation_user_does_not_reset_human(self):
        self.assert_refused(self.run_gate("zephyr_comment_gate.sh", {"comment_pages": [page([
            comment("thc1006"), comment("zephyrbot")])]}, "77"))

    def test_votes_none(self):
        result = self.run_gate("zephyr_live_votes.sh", {}, "77")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_votes_one_approval(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"review_pages": [[approval()]]}, "77"))

    def test_votes_approval_on_page_two(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"review_pages": [
            [{"state": "COMMENTED", "commit_id": HEAD, "user": {"login": "person"}}] * 100,
            [approval()]]}, "77"))

    def test_votes_head_changed(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"heads": [HEAD, "b" * 40]}, "77"))

    def test_votes_bad_head(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"heads": ["null"]}, "77"))

    def test_votes_lookup_error(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"reviews_error": True}, "77"))

    def test_votes_malformed_pages(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {
            "review_pages": [{"message": "not a review page"}]}, "77"))

    def test_votes_deleted_author(self):
        vote = approval()
        vote["user"] = None
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"review_pages": [[vote]]}, "77"))

    def test_votes_invalid_commit(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {
            "review_pages": [[approval("")]]}, "77"))

    def test_votes_decision_disagrees(self):
        self.assert_refused(self.run_gate("zephyr_live_votes.sh", {"decision": "APPROVED"}, "77"))

    def test_votes_probe_error_takes_priority(self):
        result = self.run_gate("zephyr_live_votes.sh", {
            "review_pages": [[approval()]], "heads": [HEAD, HEAD, HEAD, "b" * 40]}, "77", "78")
        self.assertEqual(result.returncode, 2, result.stdout + result.stderr)

    def test_new_branch(self):
        repo, base, _ = self.make_repo()
        result = self.run_gate("zephyr_pr_gate.sh", {}, repo, base)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_no_ripgrep_dependency(self):
        repo, base, _ = self.make_repo()
        result = self.run_gate("zephyr_pr_gate.sh", {}, repo, base)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        calls = [json.loads(line) for line in (self.root / "calls.jsonl").read_text().splitlines()]
        self.assertFalse(any(call[0] == "rg" for call in calls))

    def test_missing_signoff(self):
        repo, base, _ = self.make_repo()
        subprocess.check_call([REAL_GIT, "-C", repo, "commit", "--amend", "-m", "test: no signoff",
                               "-m", "Exercise the message guard."], stdout=subprocess.DEVNULL)
        result = self.run_gate("zephyr_pr_gate.sh", {}, repo, base)
        self.assert_refused(result)
        self.assertIn("missing its Signed-off-by", result.stdout)

    def test_generated_footer(self):
        repo, base, _ = self.make_repo()
        subprocess.check_call([REAL_GIT, "-C", repo, "commit", "--amend", "-s", "-m", "test: footer",
                               "-m", "Exercise the message guard.\n\nGenerated with Example Tool"],
                              stdout=subprocess.DEVNULL)
        result = self.run_gate("zephyr_pr_gate.sh", {}, repo, base)
        self.assert_refused(result)
        self.assertIn("bot authorship or generated-with", result.stdout)

    def test_fork_lookup_failure(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"remote_error": True}, repo, base))

    def test_remote_enumeration_failure(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"remote_list_error": True}, repo, base))

    def test_remote_url_failure(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"remote_url_error": True}, repo, base))

    def test_reflog_failure(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"reflog_error": True}, repo, base))

    def test_fork_file_comparison_failure(self):
        repo, base, _ = self.make_repo()
        def git(*args):
            return subprocess.check_output([REAL_GIT, "-C", repo, *args], text=True,
                                           stderr=subprocess.DEVNULL).strip()
        git("switch", "-c", "other-series", base)
        (Path(repo) / "fixture.txt").write_text("different change\n")
        git("commit", "-am", "test: other series")
        foreign = git("rev-parse", "HEAD")
        git("switch", "local-rewrite")
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {
            "fork_refs": foreign + "\trefs/heads/remote-reviewed",
            "diff_error_sha": foreign}, repo, base))

    def test_remote_alias_approval(self):
        repo, base, head = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {
            "fork_refs": head + "\trefs/heads/remote-reviewed",
            "prs": {"remote-reviewed": [77]}, "review_pages": [[approval()]]}, repo, base))

    def test_unknown_fork_object(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {
            "fork_refs": "b" * 40 + "\trefs/heads/updated-elsewhere"}, repo, base))

    def test_override_allows_confirmed_approval(self):
        repo, base, _ = self.make_repo()
        result = self.run_gate("zephyr_pr_gate.sh", {"prs": {"local-rewrite": [77]},
            "review_pages": [[approval()]], "comment_pages": [page([])]}, repo, base, override=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)

    def test_override_refuses_probe_error(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {
            "prs": {"local-rewrite": [77]}, "reviews_error": True}, repo, base, override=True))

    def test_container_failure(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"runtime_exit": 7}, repo, base))

    def test_local_head_changes_during_checks(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"runtime_change_head": repo}, repo, base))

    def test_local_branch_changes_during_checks(self):
        repo, base, _ = self.make_repo()
        self.assert_refused(self.run_gate("zephyr_pr_gate.sh", {"runtime_change_branch": repo}, repo, base))

    def test_base_ref_changes_during_checks(self):
        repo, base, head = self.make_repo()
        subprocess.check_call([REAL_GIT, "-C", repo, "branch", "gate-base", base])
        result = self.run_gate("zephyr_pr_gate.sh", {
            "move_base_on_log": repo, "new_base": head, "runtime_expect_patches": 1}, repo, "gate-base")
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)


if __name__ == "__main__":
    unittest.main()
