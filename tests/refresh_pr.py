"""Model GitHub requests locally. These tests never use the network or a real token."""
from contextlib import redirect_stdout
from copy import deepcopy
import io
import json
import os
from pathlib import Path
import runpy
import subprocess
import sys
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "refresh_pr.py"
PUBLISH = runpy.run_path(str(SCRIPT))
REPO = PUBLISH["REPO"]
RID, BOT, CID = PUBLISH["REPO_ID"], PUBLISH["BOT_ID"], PUBLISH["CI_ID"]
BASE, HEAD, TREE, RELEASE = (char * 40 for char in "1234")
BRANCH = "ci/refresh-carplay-" + RELEASE[:12]
PINS = json.loads((ROOT / "vendor/origins.json").read_text())
ENV = {"GITHUB_REPOSITORY": REPO, "GITHUB_REF": "refs/heads/main",
       "GITHUB_ACTIONS": "true", "GH_TOKEN": "fixture-only"}


class FakeGitHub:
    def __init__(self, case):
        self.case = case
        self.events = []
        self.pr = {
            "user": {"login": "github-actions[bot]", "id": BOT, "type": "Bot"},
            "state": "open", "draft": False, "number": 7, "labels": [],
            "base": {"ref": "main", "sha": BASE, "repo": {"id": RID}}, "html_url": "local-pr",
            "head": {"repo": {"full_name": REPO, "id": RID}, "ref": BRANCH, "sha": HEAD},
            "mergeable_state": "clean",
        }
        if case == "forged-label":
            self.pr["user"]["id"] = 99
            self.pr["labels"] = [{"name": "automerge"}, {"name": "refresh"}]
        if case == "lookalike":
            self.pr["head"]["repo"]["id"] = 4242
        if case == "draft":
            self.pr["draft"] = True
        self.delta = {}
        self.dispatch = False
        self.verified = False

    def request(self, cmd, input=None, **kwargs):
        if cmd[0] == "git":
            assert cmd == ["git", "rev-parse", "HEAD"]
            return BASE + "\n"
        assert cmd[:3] == ["gh", "api", "--method"]
        assert cmd[4:6] == ["-H", "X-GitHub-Api-Version: 2026-03-10"]
        prefix = "repos/" + REPO + "/"
        assert cmd[6].startswith(prefix)
        route = cmd[6][len(prefix):]
        payload = json.loads(input) if input else {}
        self.events.append((cmd[3], route))
        return json.dumps(self.handle(cmd[3], route, payload)).encode()

    def handle(self, method, route, payload):
        case = self.case
        if route == "git/ref/heads/main":
            return {"object": {"sha": "stale" if case == "behind" else BASE}}
        if route == "rules/branches/main":
            check_id = 1 if case == "wrong-app" or (case == "unprotected" and self.verified) else 15368
            return [{"type": "another-rule"}, {"type": "required_status_checks", "parameters": {
                "strict_required_status_checks_policy": True, "required_status_checks": [
                    {"context": "different", "integration_id": 1},
                    {"context": "F15 change scan", "integration_id": 15368},
                    {"context": "F15 coverage gate", "integration_id": check_id}]}}]
        if route.startswith("pulls?"):
            assert route.endswith("Flippylolz:" + BRANCH)
            if case == "closed":
                return [{"state": "closed", "number": 7}]
            if case in ("resume", "unexpected-author", "branch-moved"):
                if case == "unexpected-author":
                    self.pr["user"]["login"] = "stranger"
                return [self.pr]
            return []
        if route == "git/commits/" + BASE:
            return {"tree": {"sha": "base-tree"}}
        if route.startswith("git/trees/"):
            entries = [{"mode": "100644", "type": "blob", "path": "README.md", "sha": "readme"}]
            on_head = route == "git/trees/" + HEAD + "?recursive=1"
            for path, data in self.delta.items():
                entries.append({"mode": "100644", "type": "blob", "path": path,
                                "sha": PUBLISH["UPSTREAM"]["AUDIT"]["blob"](data) if on_head else "old"})
            if on_head and case == "tree-extra":
                entries.append(dict(entries[0], path=".github/workflows/extra.yml"))
            if on_head and case == "tree-edited":
                entries[-1]["sha"] = "unreviewed"
            if on_head and case == "tree-mode":
                entries[0]["mode"] = "120000"
            return {"tree": entries, "truncated": case == "incomplete"}
        if route == "git/trees":
            assert method == "POST" and payload["base_tree"] == "base-tree"
            assert {row["path"] for row in payload["tree"]} == {
                "vendor/carplay/src/h264sw.h", "SOURCES.md", "vendor/origins.json"}
            assert all(row["mode"] == "100644" and row["type"] == "blob" for row in payload["tree"])
            return {"sha": TREE}
        if route == "git/matching-refs/heads/" + BRANCH:
            if case in ("resume", "unexpected-author", "branch-moved"):
                return [{"ref": "refs/heads/" + BRANCH, "object": {"sha": HEAD}}]
            return []
        if route == "git/commits/" + HEAD:
            return {"tree": {"sha": "other" if case == "branch-moved" else TREE},
                    "parents": [{"sha": BASE}] * (2 if case == "extra-parent" else 1)}
        if route == "git/commits":
            assert method == "POST" and payload["parents"] == [BASE] and payload["tree"] == TREE
            return {"sha": HEAD}
        if route == "git/refs":
            assert method == "POST" and payload == {"ref": "refs/heads/" + BRANCH, "sha": HEAD}
            return {}
        if route == "pulls":
            assert method == "POST" and payload["base"] == "main" and payload["head"] == BRANCH
            return self.pr
        if route == "actions/workflows/ci.yml/dispatches":
            assert method == "POST" and payload == {"ref": BRANCH, "inputs": {"refresh_pr": "7"}}
            self.dispatch = True
            return {"workflow_run_id": 88, "html_url": "local-run"}
        if route == "actions/runs/88":
            assert self.verified
            return {"head_sha": "other" if case == "wrong-sha" else HEAD, "head_branch": BRANCH,
                    "repository": {"id": RID}, "workflow_id": 9 if case == "lookalike-workflow" else CID,
                    "event": "workflow_dispatch", "run_attempt": 2 if case == "rerun" else 1,
                    "actor": {"id": BOT},
                    "conclusion": "cancelled" if case == "cancelled" else "success"}
        if route == "actions/runs/88/jobs":
            jobs = [{"name": key, "conclusion": "success", "head_sha": HEAD}
                    for key in sorted(PUBLISH["CHECKS"] | PUBLISH["SCANS"] | {"F15 offline preview", "F15 Arm cold boots"})]
            if case == "skipped":
                jobs[0]["conclusion"] = "skipped"
            if case == "missing-scan":
                jobs = [j for j in jobs if j["name"] != "F15 change scan"]
            if case == "missing-preview":
                jobs = [j for j in jobs if j["name"] != "F15 offline preview"]
            if case == "missing-guest":
                jobs = [j for j in jobs if j["name"] != "F15 Arm cold boots"]
            if case == "different-head":
                jobs[1]["head_sha"] = "other"
            return {"jobs": jobs}
        if route == "pulls/7":
            if case == "changed":
                self.pr["head"]["sha"] = "new"
            if case == "blocked":
                self.pr["mergeable_state"] = "blocked"
            return self.pr
        if route == "pulls/7/merge":
            assert method == "PUT" and self.verified
            assert payload["sha"] == HEAD and payload["merge_method"] == "squash"
            return {"merged": case != "refused", "sha": "merge"}
        raise AssertionError(route)

    def watch(self, args, **kwargs):
        assert self.dispatch and args[:4] == ["gh", "run", "watch", "88"]
        assert "--exit-status" in args and kwargs["check"]
        if self.case == "failed":
            raise subprocess.CalledProcessError(1, args)
        self.verified = True


def test_publish():
    cases = {"new", "resume", "closed", "stale-ref", "behind", "wrong-app", "branch-moved",
             "unexpected-author", "extra-file", "unprotected", "failed", "cancelled", "wrong-sha",
             "skipped", "changed", "blocked", "refused", "forged-label", "lookalike", "draft",
             "tree-extra", "tree-edited", "tree-mode", "incomplete", "extra-parent", "lookalike-workflow",
             "rerun", "missing-scan", "missing-preview", "missing-guest", "different-head"}
    for case in sorted(cases):
        fake = FakeGitHub(case)
        pins = deepcopy(PINS)
        line, number = pins["carplay"]["ref"].rsplit(".", 1)
        pins["carplay"].update(ref=line + "." + str(int(number) + 1), commit=RELEASE)
        delta = {"vendor/origins.json": json.dumps(pins).encode(), "SOURCES.md": b"source",
                 "vendor/carplay/src/h264sw.h": b"header"}
        fake.delta = delta
        if case == "extra-file":
            delta[".github/workflows/ci.yml"] = b"unapproved"
        env = dict(ENV)
        if case == "stale-ref":
            env["GITHUB_REF"] = "refs/heads/pr"
        with patch.dict(os.environ, env), patch.dict(PUBLISH["UPSTREAM"], {"proposal": lambda _: delta}), \
                patch.object(subprocess, "check_output", side_effect=fake.request), \
                patch.object(subprocess, "run", side_effect=fake.watch), redirect_stdout(io.StringIO()):
            try:
                PUBLISH["publish"]("carplay")
            except (ValueError, subprocess.CalledProcessError):
                assert case not in ("new", "resume", "closed")
            else:
                assert case in ("new", "resume", "closed")
        assert (("PUT", "pulls/7/merge") in fake.events) == (case in ("new", "resume", "refused"))
        if case in ("closed", "extra-file", "wrong-app", "behind", "stale-ref"):
            assert all(method == "GET" for method, _ in fake.events)
        if case == "resume":
            assert ("POST", "pulls") not in fake.events and ("POST", "git/refs") not in fake.events

    # Execute the actual entry point against a pinned no-op. Leave the local
    # audit intact. The patch also prevents any accidental live API request.
    fake = FakeGitHub("up-to-date")
    def no_updates(cmd, *args, **kwargs):
        if cmd[:2] == ["gh", "api"] and cmd[2].startswith("repos/st1ng/"):
            if cmd[2] == "repos/" + PINS["carplay"]["repository"]:
                return json.dumps({"full_name": PINS["carplay"]["repository"],
                                   "id": PUBLISH["UPSTREAM"]["REPOSITORY_IDS"]["carplay"]}).encode()
            return b"[]" if "releases?" in cmd[2] else json.dumps({"sha": PINS["carplay"]["commit"]}).encode()
        return fake.request(cmd, *args, **kwargs)
    with patch.dict(os.environ, ENV), patch.object(subprocess, "check_output", side_effect=no_updates), \
            patch.object(sys, "argv", [str(SCRIPT), "--source", "carplay"]), redirect_stdout(io.StringIO()):
        runpy.run_path(str(SCRIPT), run_name="__main__")
    assert all(method == "GET" for method, _ in fake.events)
    # Independently reconstruct the release under the read-only scanner.
    verification = ("clean", "forged-label", "lookalike", "tree-extra", "tree-mode",
                    "tree-edited", "no-update", "wrong-release")
    for case in verification:
        fake = FakeGitHub(case)
        pin = deepcopy(PINS)
        pin["carplay"]["commit"] = "a" * 40 if case == "wrong-release" else RELEASE
        fake.delta = {} if case == "no-update" else {"vendor/origins.json": json.dumps(pin).encode()}
        with patch.object(subprocess, "check_output", side_effect=fake.request), \
                patch.dict(PUBLISH["UPSTREAM"], {"proposal": lambda _: fake.delta}), redirect_stdout(io.StringIO()):
            try:
                PUBLISH["verify_pull"]("7", HEAD)
            except ValueError:
                assert case != "clean"
            else:
                assert case == "clean"
        assert all(method == "GET" for method, _ in fake.events)
    fake = FakeGitHub("lookalike")
    with patch.object(subprocess, "check_output", side_effect=fake.request), \
            patch.object(sys, "argv", [str(SCRIPT), "--verify", "7", HEAD]):
        try:
            runpy.run_path(str(SCRIPT), run_name="__main__")
        except ValueError as exc:
            assert "untrusted refresh PR" in str(exc)
        else:
            raise AssertionError("Lookalike PR passed CLI verification")
    print(f"Refresh PR tests passed for {len(cases) + 2 + len(verification)} local GitHub scenarios.")


if __name__ == "__main__":
    test_publish()
