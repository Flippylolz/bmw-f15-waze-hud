# Refreshing upstream sources

This repository combines selected files from three projects. The [refresh workflow](../.github/workflows/refresh.yml) checks published releases every day at **04:17 UTC**. The jobs run one at a time against the latest `main`. A conflict in one project leaves the other two eligible for checking.

| Source | Release selection | What is preserved |
| --- | --- | --- |
| [clusterhud-service](https://github.com/st1ng/clusterhud-service/releases) | Highest numeric `vX.Y.Z` release, including numerically tagged prereleases | The F15 host patch, profile, encoder, line positions used for coverage and the original family separation |
| [HUD Plus](https://github.com/LeongKY/HUD-Plus/releases) | Highest numeric `vX.Y.Z` release marked stable | The reference encoder excerpt and its local wrapper |
| [CarPlay Advanced](https://github.com/st1ng/nbtevo-carplay-advanced/releases) | Highest `v2.0.0-beta.N` on the current beta channel | Crop, conversion, Waze mask and callback excerpts in their local wrappers |

See [current revisions](../SOURCES.md) and [the machine-readable inventory](../vendor/origins.json). The checker compares numeric versions among the latest 100 releases. It ignores drafts and downgrades. The CarPlay channel stays on the 2.0.0 beta line until a maintainer deliberately changes it. GitHub may delay scheduled jobs. No release means no branch or PR.

## What qualifies for an automatic merge

1. [The release checker](../tools/refresh.py) validates the current files and the existing tag against its pinned commit. The candidate must be a descendant. The updater reads the Git tree and selected blobs through GitHub’s API. It never runs a downloaded installer or a program from the candidate in the publishing job.
2. The checker works in a disposable copy. It refuses changed license files, notices and detected attribution lines in imported files, non-regular files, altered or ambiguous wrapped blocks, corrupt blobs and shifted patch hunks. An unchanged excerpt can move to another line. The checker records its new position. A changed excerpt requires human review.
3. [The publisher](../tools/refresh_pr.py) checks that the current default branch still requires **F15 coverage gate** from GitHub Actions. It builds a Git tree containing only changes to selected existing upstream files, `vendor/origins.json` and the revision table in `SOURCES.md`. Each source and upstream commit gets a dedicated branch and PR. A closed PR stays closed. An existing branch can be reused only with its original expected tree and parent.
4. The publisher explicitly [dispatches](https://docs.github.com/en/actions/how-tos/write-workflows/choose-when-workflows-run/trigger-a-workflow) [the read-only CI workflow](../.github/workflows/ci.yml) on that branch. GitHub can suppress bot-triggered push runs or hold a PR run for approval. The publisher waits for the real coverage job to pass on exactly the proposed commit. It never approves its own PR or writes a synthetic check result.
5. The bot rereads the PR and the branch rule. The PR must be open, clean, owned by GitHub Actions, in this repository, and still on the same base and head. A successful check alone is insufficient if another required review or check blocks the merge. The [squash merge request](https://docs.github.com/en/rest/pulls/pulls#merge-a-pull-request) includes the tested head SHA. GitHub rejects a changed head. No administrator override, force push or permanent personal token is used.

A failure before publication leaves the current pins in place. Failures after PR creation leave the PR available for investigation. Review the [Actions logs](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/refresh.yml), inspect upstream changes and resolve the conflict explicitly. Changes to release channels, wrappers, license terms or the F15 patch require a separate reviewed change. Neither a refresh nor a merge changes a car.

## Running a check

Open [Refresh pinned sources](https://github.com/Flippylolz/bmw-f15-waze-hud/actions/workflows/refresh.yml) and select **Run workflow** on `main`. Leave **Check releases without creating branches or pull requests** selected for a read-only comparison. Uncheck it to use the normal scheduled publication path. The public workflow runs only in the original repository. The publishing job needs the repository’s [permission to create pull requests](https://docs.github.com/en/repositories/managing-your-repositorys-settings-and-features/enabling-features-for-your-repository/managing-github-actions-settings-for-a-repository), plus the permissions scoped to that workflow.

For a local comparison, use Python 3 and an authenticated GitHub CLI. These commands leave tracked files unchanged.

```sh
python3 -I -B tools/refresh.py clusterhud
python3 -I -B tools/refresh.py hudplus
python3 -I -B tools/refresh.py carplay
```

For manual review in a clean development checkout, append `--write` to one of the local commands. Review the diff and run [`make ci`](VERIFICATION.md#coverage-gate). The local command cannot publish a PR.

## Offline tests

[Release tests](../tests/upstream.py) use invented releases and the checked-in source files to check version selection, dry runs, all three clean updates and rejection paths. [PR tests](../tests/refresh_pr.py) use local API responses to exercise publication, a retry, an intentional closure, a changed head, blocked checks and failed merges. The coverage gate runs both suites without reaching GitHub.
