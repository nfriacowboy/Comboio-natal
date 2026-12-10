# Contributing

## Branches (gitflow)
| branch | from | merges into | for |
|---|---|---|---|
| `main` | - | - | released code only; every merge is tagged `vX.Y.Z` |
| `develop` | `main` | - | integration of finished work; the default branch |
| `feature/<issue>-<slug>` | `develop` | `develop` | one issue each |
| `bugfix/<issue>-<slug>` | `develop` | `develop` | non-urgent fixes |
| `release/X.Y.Z` | `develop` | `main` and `develop` | stabilisation, version bump, changelog |
| `hotfix/X.Y.Z` | `main` | `main` and `develop` | urgent production fixes |

`main` and `develop` are never committed to or pushed directly: every change is a pull request (merge commit,
no squash, no rebase) with green CI. The git hooks enforce this locally.

## Commits
[Conventional Commits](https://www.conventionalcommits.org/): `type(scope): summary (#issue)`, types `feat fix docs
style refactor perf test build ci chore revert security`. The `commit-msg` hook enforces it.

## Development process (DevSecOps)
1. **Ready**: the issue has acceptance criteria, an owner and, for risky changes, a threat-model note.
2. **Branch** from `develop`: `git switch -c feature/12-password-reset develop`.
3. **Tests first**: write the failing tests for the acceptance criteria.
4. **Implement** until they pass. Hooks run on every commit: secret scan, lint, fast tests.
5. **Verify** before the PR: `devsecops check . ci`, `devsecops scan .`, cppcheck (via `devsecops check . ci`
   must pass, no new security hotspots left unreviewed).
6. **Pull request** to `develop` using the template; CI (`tests`, `secrets`, `sast`, `dependencies`, `process`) must pass;
   security-relevant changes get the `security:review-required` label and a security review.
7. **Release**: `release/X.Y.Z` from `develop`, update `CHANGELOG.md` and version, full scan, PR to `main`, tag
   `vX.Y.Z` after the merge, then merge `main` back into `develop`.

Never bypass the hooks (`--no-verify`), never force-push shared branches, never commit secrets.

## Setup after cloning
The security tooling is shared, not part of this repo: it lives in
[dev_env](https://github.com/nfriacowboy/dev_env) (SonarQube, scanners, the `devsecops` CLI and the git hook logic).
`.githooks/` only holds small shims that call it.
```bash
ln -s <dev_env>/bin/devsecops ~/.local/bin/devsecops   # once per machine
git config core.hooksPath .githooks                     # once per clone (or: devsecops hooks .)
```
