"""Publish only the verified vendor delta from trusted main in GitHub Actions."""
import argparse
import json
import os
import re
from pathlib import Path
import runpy
import subprocess

ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = runpy.run_path(str(ROOT / "tools" / "refresh.py"))
REPO = "Flippylolz/bmw-f15-waze-hud"
BOT = "github-actions[bot]"
REPO_ID, BOT_ID, CI_ID = 1501041310, 41898282, 458339609
CHECKS = {"F15 coverage gate", "F15 change scan"}
SCANS = {"CodeQL (" + lang + ")" for lang in ("c-cpp", "actions", "python", "javascript-typescript")}
require = UPSTREAM["require"]


def api(path, method="GET", **body):
    """Use the job-scoped token from GH_TOKEN. Keep all content off the command line."""
    args = ["gh", "api", "--method", method, "-H", "X-GitHub-Api-Version: 2026-03-10",
            "repos/" + REPO + "/" + path]
    if body:
        args += ["--input", "-"]
    return json.loads(subprocess.check_output(args, input=json.dumps(body).encode() if body else None))


def protected():
    required = set()
    for rule in api("rules/branches/main"):
        if rule["type"] == "required_status_checks":
            params = rule["parameters"]
            for check in params["required_status_checks"]:
                if params["strict_required_status_checks_policy"] and check["integration_id"] == 15368:
                    required.add(check["context"])
    return CHECKS <= required


def branch_for(branch, base, title, tree):
    """Never force-push. Safely resume if a previous run stopped after creating the ref."""
    ref = "refs/heads/" + branch
    existing = [r for r in api("git/matching-refs/heads/" + branch) if r["ref"] == ref]
    if existing:
        sha = existing[0]["object"]["sha"]
        current = api("git/commits/" + sha)
        require(current["tree"]["sha"] == tree and [p["sha"] for p in current["parents"]] == [base],
                "refresh branch or base changed")
        return sha
    head = api("git/commits", "POST", message=title, tree=tree, parents=[base])["sha"]
    api("git/refs", "POST", ref=ref, sha=head)
    return head


def same_pull(pr, branch, base, head):
    # Labels, the PR title and the author's display name grant no trust.
    return (pr["user"]["id"] == BOT_ID and pr["user"]["type"] == "Bot" and pr["user"]["login"] == BOT
            and pr["state"] == "open" and not pr["draft"] and pr["base"]["ref"] == "main"
            and pr["base"]["repo"]["id"] == REPO_ID and pr["base"]["sha"] == base
            and pr["head"]["repo"]["id"] == REPO_ID and pr["head"]["repo"]["full_name"] == REPO
            and pr["head"]["ref"] == branch and pr["head"]["sha"] == head)


def snapshot(commit):
    tree = api("git/trees/" + commit + "?recursive=1")
    require(tree["tree"] and not tree["truncated"], "incomplete PR tree")
    return {entry["path"]: (entry["type"], entry["mode"], entry["sha"])
            for entry in tree["tree"] if entry["type"] != "tree"}


def exact_tree(base, head, changes):
    """Compare every blob, mode and submodule, including paths omitted by a paged diff."""
    require([p["sha"] for p in api("git/commits/" + head)["parents"]] == [base],
            "refresh must be one commit directly on current main")
    expected = snapshot(base)
    for path, data in changes.items():
        expected[path] = ("blob", "100644", UPSTREAM["AUDIT"]["blob"](data))
    require(snapshot(head) == expected, "refresh includes missing or unexpected content")


def branch_name(name, pin):
    return "ci/refresh-" + name + "-" + pin["commit"][:12]


def checkout_base():
    base = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    require(api("git/ref/heads/main")["object"]["sha"] == base and protected(), "main is stale or unprotected")
    return base


def verify_pull(number, head):
    """Run on a separate read-only runner with only main checked out."""
    base = checkout_base()
    pr = api("pulls/" + str(int(number)))
    branch = pr["head"]["ref"]
    match = re.fullmatch(r"ci/refresh-([a-z]+)-[a-f0-9]{12}", branch)
    require(match and match[1] in UPSTREAM["CHANNELS"] and same_pull(pr, branch, base, head),
            "untrusted refresh PR, head or base")
    changes = UPSTREAM["proposal"](match[1])
    require(changes, "no current upstream update")
    pin = json.loads(changes["vendor/origins.json"])[match[1]]
    require(branch == branch_name(match[1], pin), "branch differs from the current release")
    exact_tree(base, head, changes)
    print("PR identity and complete Git tree match the independently rebuilt release.")


def check_and_merge(number, branch, base, head, title, changes):
    # Bot pushes can suppress automatic Actions runs. Dispatch the real, read-only
    # workflow against this branch. Never manufacture a passing commit status.
    run = api("actions/workflows/ci.yml/dispatches", "POST", ref=branch, inputs={"refresh_pr": str(number)})
    run_id = str(int(run["workflow_run_id"]))
    print("Checking", run["html_url"], flush=True)
    subprocess.run(["gh", "run", "watch", run_id, "--repo", REPO, "--exit-status",
                    "--compact", "--interval", "10"], check=True)
    details = api("actions/runs/" + run_id)
    require(details["head_sha"] == head and details["head_branch"] == branch and
            details["repository"]["id"] == REPO_ID and details["workflow_id"] == CI_ID and
            details["event"] == "workflow_dispatch" and details["run_attempt"] == 1 and
            details["actor"]["id"] == BOT_ID and details["conclusion"] == "success",
            "CI source or tested revision differs")
    jobs = api("actions/runs/" + run_id + "/jobs")["jobs"]
    names = {j["name"] for j in jobs if j["conclusion"] == "success" and j["head_sha"] == head}
    require(CHECKS | SCANS | {"F15 offline preview", "F15 Arm cold boots"} <= names, "required job missing, failed, or skipped")
    exact_tree(base, head, changes)
    route = "pulls/" + str(number)
    current = api(route)
    require(same_pull(current, branch, base, head) and current["mergeable_state"] == "clean",
            "PR has changed or other checks are pending")
    require(protected(), "main lost its required check")
    result = api(route + "/merge", "PUT", sha=head, merge_method="squash", commit_title=title)
    require(result["merged"], "GitHub refused the merge")
    print("Merged verified refresh", result["sha"])


def publish(name):
    require(os.environ.get("GITHUB_REPOSITORY") == REPO and os.environ.get("GITHUB_REF") == "refs/heads/main"
            and os.environ.get("GITHUB_ACTIONS") == "true" and os.environ.get("GH_TOKEN"),
            "only the trusted main workflow can publish")
    base = checkout_base()
    changes = UPSTREAM["proposal"](name)
    if not changes:
        return
    pin = json.loads(changes["vendor/origins.json"])[name]
    branch = branch_name(name, pin)
    title = f"Refresh {pin['repository']} to {pin['ref']}"
    pulls = api("pulls?state=all&base=main&head=Flippylolz:" + branch)
    if pulls and pulls[0]["state"] == "closed":
        print("Respecting previously closed PR", pulls[0]["number"])
        return

    # Only existing allowlisted files can ever enter the Git tree. Workflows,
    # scripts, licensing terms, the F15 patch and our wrapper code stay fixed.
    local = json.loads((ROOT / "vendor/origins.json").read_text())[name]
    allowed = {"vendor/origins.json", "SOURCES.md"} | {
        f"vendor/{name}/{file}" for file in local["blobs"] if file.startswith(("src/", "tests/", "include/"))}
    require(changes.keys() <= allowed, "unexpected file in refresh")
    original_tree = api("git/commits/" + base)["tree"]["sha"]
    entries = [{"path": path, "mode": "100644", "type": "blob", "content": data.decode("utf-8")}
               for path, data in changes.items()]
    tree = api("git/trees", "POST", base_tree=original_tree, tree=entries)["sha"]
    head = branch_for(branch, base, title, tree)
    body = (f"Update the selected files from {pin['repository']} at {pin['commit']}. "
            "The original patch, wrappers and license notices were checked before opening this PR. "
            "Automatic merging requires a clean PR, independent reconstruction, CodeQL, an offline browser test, Arm cold boots and full coverage on this exact commit.")
    pr = pulls[0] if pulls else api("pulls", "POST", title=title, head=branch, base="main", body=body)
    require(same_pull(pr, branch, base, head), "unexpected PR author, branch or revision")
    print("Refresh PR", pr["html_url"], flush=True)
    check_and_merge(pr["number"], branch, base, head, title, changes)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_mutually_exclusive_group(required=True)
    commands.add_argument("--source", choices=sorted(UPSTREAM["CHANNELS"]))
    commands.add_argument("--verify", nargs=2, metavar=("PR", "SHA"))
    args = parser.parse_args()
    if args.verify:
        verify_pull(*args.verify)
    else:
        publish(args.source)
