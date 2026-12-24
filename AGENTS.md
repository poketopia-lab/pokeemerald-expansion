# Repository Operating Rules

This repository is a personal downstream fork of `rh-hideout/pokeemerald-expansion` built for the Emerald target.

## Hard Safety Boundaries

- **Never interact with upstream or third-party repositories.** Opening PRs, creating issues, posting comments, or pushing to `rh-hideout/pokeemerald-expansion` (or any repository outside this org) is strictly forbidden.
- Keep `upstream` push disabled (`git remote set-url --push upstream DISABLED`).
- When using `gh`, always pass `--repo poketopia-lab/pokeemerald-expansion` explicitly.
- Do not run destructive/irreversible remote operations (force push, deleting the repository or releases) without explicit approval.
- Keep project code, assets, tests, and repo docs inside this WSL checkout only; do not duplicate them to Windows drives.

## Branch and Tag Policy

- `master`: Unmodified mirror of `upstream/master` (do not edit or commit here; reserve for GitHub Sync fork).
- `main`: Playable base started from a stable `expansion/*` tag (`expansion/1.18.0`). No direct commits; merge via a Pull Request against `poketopia-lab/pokeemerald-expansion` (`--base main`) from short-lived branches.
- `feat/<name>`: One feature per branch. Commit, push to `origin`, open a PR targeting `poketopia-lab/pokeemerald-expansion` (`main`), merge it (`--merge`), then delete the branch and tag a `savepoint/`.
- `upgrade/<tag>`: One branch for merging a new stable `upstream` tag. Open a PR targeting `poketopia-lab/pokeemerald-expansion` (`main`), merge it, then delete the branch.
- Do **not** create `shelf/*`, `integration/*`, `snapshot/*`, `docs/*`, or date-suffixed (`-YYYYMMDD`) branches.
- Keep total local branches small (target: 3 or fewer). Use annotated tags for checkpoints and archives:
  - `savepoint/<nn>-<name>` (verified `main` milestone)
  - `archive/<name>` (rejected/paused work before deleting its branch)
  - `pre-upgrade/<old>-to-<new>` / `legacy/<old>-main` (before major upgrades or resets)

## Docs Policy

- Keep custom repository documentation minimal: only `AGENTS.md` and `docs/custom/README.md` (one row per merged feature).
- Do not add handoff notes, audit logs, branch ledgers, or date-stamped plans under `docs/`. Record detailed design notes, measurements, and session logs in the external knowledge base instead.
- Check touched upstream files with `git diff --stat <current-tag>..main`.

## Code Isolation and Upgrade Rules

- Put custom logic in new files (`src/custom_*.c`, `include/custom/*.h`, `data/scripts/custom_*.inc`).
- Keep edits to existing upstream files to thin `#if CUSTOM_<NAME>` hooks (use `TRUE`/`FALSE` with `#if`, not `#ifdef`).
- Put config/flag overrides in `include/custom/*_overrides.h`, included via a single line before `#endif` in the target header. Guard every `#undef` with `#ifndef <MACRO>` -> `#error` to detect upstream renames/removals.
- Group custom save fields into a single `struct CustomSaveData` (with a leading `version` field), preferring `SaveBlock3` and official `FREE_*` flags in `include/config/save.h`.
- On upstream breaking refactors (e.g., `enum` conversions or `migration_scripts/`), follow upstream conventions and adapt custom files rather than reverting upstream code.
- Gate optional emulator-only extensions behind `#if CUSTOM_MGBA_EXT` so vanilla mGBA separation stays clean.

## Build, Hooks, and UI Notes

- Setup commit guard after cloning: `git config core.hooksPath scripts/hooks`.
- Verify changes with `make -j$(nproc)` and `make -j$(nproc) check` (plus mGBA runtime checks for gameplay/UI changes).
- PR merge automation (own repo only): `gh pr create --repo poketopia-lab/pokeemerald-expansion --base main --head <branch>` then `gh pr merge --repo poketopia-lab/pokeemerald-expansion --merge --delete-branch`.
- HD UI design target: fixed `3:2` aspect ratio at `720x480` (3x GBA integer scale), nearest-neighbor sprites, horizontal player-vs-opponent preview layout, and per-species/rule type-disclosure policy.

## Multi-Session Parallel Work

Treat this repository as multi-session by default. Multiple agent or terminal sessions may work on it concurrently.

- Before editing or building, run `git worktree list` and `git status --short --branch`.
- Isolate concurrent work to one `feat/<name>` branch and one sibling `git worktree` inside WSL (for example, `../emerald-poketopia-wt-<name>`). Do not create Windows-side copies, do not place unignored worktrees inside the repo, and do not create `shelf/*`, `integration/*`, `snapshot/*`, `docs/*`, or date-suffixed branches.
- Never run `reset`, `checkout`, or `stash` against another session's dirty worktree. If the existing checkout has uncommitted changes, create the next worktree from a committed base.
- Assign shared files (common headers, `include/custom/*_overrides.h`, `SaveBlock` layout, `Makefile`) to a single session and follow `Code Isolation and Upgrade Rules`.
- Parallel `make` is allowed across separate worktrees; divide `-j` by the number of concurrent sessions (for example, `-j8` each for 2 sessions).
- Separate emulator/runtime roots per session when possible; otherwise serialize runtime checks with `flock -w 300`.
- Before opening or merging PRs, pre-check with `git merge-tree --write-tree <branch-a> <branch-b>`. Merge one PR at a time via `poketopia-lab/pokeemerald-expansion` (`--base main`) per `Branch and Tag Policy`; rebase the next `feat/<name>` branch onto updated `main`, re-run `make` and `make check`, then open/merge its PR.
- Remove finished worktrees promptly (`git worktree remove`) to stay within the 3-branch target.
- Fallback: if disk pressure, CPU contention, corrupted build artifacts, or runtime interference occurs, serialize builds and runtime checks with `flock -w 300`.
