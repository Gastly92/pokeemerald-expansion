# Project notes for agents

This is a **fork** of [rh-hideout/pokeemerald-expansion](https://github.com/rh-hideout/pokeemerald-expansion)
(a GBA decompilation-based romhacking base). We layer our own custom features on
top of upstream.

This file holds the shared instructions for every agent working in this repo; `CLAUDE.md`
imports it for Claude. Some notes name Claude Code's tools, slash commands and session hooks:
use the equivalents in your own session.

**For any pull request work, follow [REVIEWING.md](REVIEWING.md):** @REVIEWING.md
**When authoring a pull request, follow [WORKFLOW.md](WORKFLOW.md):** @WORKFLOW.md
**For local time and notifications, follow [PREFERENCES.md](PREFERENCES.md):** @PREFERENCES.md
**For decisions and session handoffs, follow [CONTINUITY.md](CONTINUITY.md):** @CONTINUITY.md
Detailed references live in `fork-docs/agents/`; see "Reference docs" below for which to read when.

## Design priorities: flavor and fun over balance

The romhack is **played against the computer, never against other people**: no link
battles, no online play. So competitive balance is a secondary concern. **Flavor and
fun come first** in every design call: buffs, new abilities, innates, frontier sets,
item reworks. When an idea is strong but flavorful and fun, lean toward doing it, and
raise the balance concern in a sentence rather than steering away from it. The balance
that *does* matter is the player's experience against the AI: a fight should be winnable
and interesting. So flag anything that would make a common AI opponent feel unbeatable
or tedious, and things the player can abuse are a much smaller worry.

## Navigating efficiently (token budget)

This is a huge tree (~30k files, ~1.5M lines) with large auto-generated data
files. Reading one whole costs 25–60k tokens — so don't, and scope searches so
they don't fan out across 11k sprites and palettes.

- **Never `Read` these whole** — `Grep` for the entry, then `Read` with
  `offset`/`limit` around the hit: `data/battle_anim_scripts.s`,
  `src/data/graphics/pokemon.h`, `src/data/moves_info.h`, `src/data/items.h`,
  `src/data/pokemon/level_up_learnsets/*.h`,
  `src/data/pokemon/species_info/*.h`.
- **Scope every search.** Pass `type`/`glob` + a `path`; start with
  `files_with_matches` or `count`, pull content only where it matches. Searches
  that don't need assets should skip `graphics/`, `sound/`, and `data/`.
- **Delegate broad sweeps to a subagent** (`Explore`/`general-purpose`) so the
  file-churn stays out of the main thread — you get the conclusion, not the dump.
- **Iterate with `make check TESTS="<name>"`**, not the full 951-file suite; run
  the full `make check` only before pushing. Keep build logs out of context —
  the actionable signal is the error lines, not the whole transcript.

## Fork & upstream sync

- **We pull in upstream updates, but we do NOT push our features back upstream.**
  Never open pull requests against `rh-hideout/pokeemerald-expansion`.
- Our custom features live on top of upstream. All our PRs target *our* fork's
  `master` (`Gastly92/pokeemerald-expansion`).
- Upstream has two relevant branches: `master` (stable releases) and `upcoming`
  (bleeding edge). We track **`master`** by default.

### Reference docs: read before that kind of work

Detail lives in linked docs under `fork-docs/agents/`. Read the matching one **before**
starting that kind of work; the bullets here are only the rules you must not miss.

- **Upstream sync** → [SYNCING.md](fork-docs/agents/SYNCING.md), with the ordered procedure in
  the `sync-upstream` skill. Unshallow before merging, **merge, never rebase**, never rewrite
  upstream's commits, favor our intentional divergences on conflict, and run the post-sync
  checklist (build with CI's flags, full `make check`). A clean merge proves nothing.
- **Editing any upstream-owned file** → [FORK_CODE.md](fork-docs/agents/FORK_CODE.md). New fork
  code goes in `src/fork/`, `include/fork/` (included as `"fork/..."`) and `test/fork/`; fork
  config flags go in fork-owned headers (`config/fork.h`, `config/buff.h`, ...), never in an
  upstream one. Keep edits to upstream files small and additive. Tag a deliberate divergence
  `FORK:` and an upstream-worthy fix `UPSTREAM:`. Never allocate a fork ID just above upstream's
  highest.
- **Map/event scripts and `.string` text** → [SCRIPTS.md](fork-docs/agents/SCRIPTS.md). Branch on a
  config flag with assembler `.if`, never cpp `#if` (it silently takes the wrong branch). Text may
  only use charmap characters: no em-dash.
- **A bug the maintainer saw in play** → [DEBUGGING.md](fork-docs/agents/DEBUGGING.md). Reproduce
  first, with `AI_SINGLE_BATTLE_TEST` for anything involving messages or turn order.

## Documenting fork features

We keep our human-facing docs in files we own (so they never conflict on sync).
`README.md` stays at the repo root (it's the front page); all other fork docs
live under **`fork-docs/`**. New files in a fork-owned directory never conflict on
sync. `FORK.md` carries the current doc index; as of now it is `DETERMINISM.md`,
`INNATE_ABILITIES.md`, `INNATE_LIST.md`, `NEW_ABILITIES.md`, `NEW_TYPES.md`, `FRONTIER_ENDLESS.md`,
`FRONTIER_ROSTER.md`, `HELD_ITEMS.md`, `FREE_GIMMICKS.md`, `BATTLE_INFO.md`, `DAMAGE_PREVIEW.md`, `HEALTHBOX_HP_PERCENT.md`, `MULTI_HIT_PP.md` and
`LINE_REVIEW.md`.
The two top-level docs:

- **`README.md`** (root) — the repo's front page, rewritten as our own (a short
  intro describing the standalone Battle Frontier romhack, linking to
  `fork-docs/FORK.md` and crediting upstream).
  It is **not** upstream's README. See "Our own README" in [SYNCING.md](fork-docs/agents/SYNCING.md) for how that's
  kept conflict-free.
- **`fork-docs/FORK.md`** — the inventory of every feature this fork adds on top
  of upstream: a table of *feature · flag(s) · location · status · notes*. It is
  an **index**, not a spec — the flag comment in `include/config/*.h` stays the
  source of truth for exact behavior; `FORK.md` records what the flag can't
  (status, known limitations, where to look).

**When you add or change a fork feature, update `fork-docs/FORK.md` in the same PR.** Add or
edit its row — especially the *status* and *notes* columns when something is
partial or has a known limitation (e.g. "Battle Dome layout not yet generalized
to 6"). The `FORK:` code tag ([FORK_CODE.md](fork-docs/agents/FORK_CODE.md)) and `FORK.md` are complementary: the tag marks
the divergence in-code, the table indexes the feature for a human.

**A row is one or two sentences. This is a hard rule, and it has been enforced
once already** — the table had grown to 82 KB with single cells over 8,000 chars,
which is unreadable on a phone, and it had silently duplicated (and drifted from)
`FRONTIER_ENDLESS.md`, `INNATE_ABILITIES.md` and `NEW_ABILITIES.md`. When a feature
needs more than two sentences:

- **Put the detail in the relevant `fork-docs/` doc** and have the row point at it
  with a link. The `DETERMINISTIC_*` rows are the model to copy: one sentence of
  what-it-does, a `[Mechanics](DOC.md#anchor)` link, and the test file.
- **Create a new doc** if no existing one fits, and add it to `FORK.md`'s doc-index
  table. `BATTLE_INFO.md`, `FREE_GIMMICKS.md` and `FRONTIER_ROSTER.md` were all
  created this way.
- **Never restate a detail doc, a flag comment, or another row.** Two copies drift;
  the row is the copy that gets stale.
- **Don't narrate development history in a row.** "It used to display Prankster
  because…" belongs in the commit message or the detail doc's rationale, not the
  index. Describe current behavior only.

## Workflow conventions

- **The maintainer develops exclusively from a phone** using the Claude Code iOS
  app, occasionally switching to the **website (Safari)** for things the iOS app
  can't do. Concretely: the iOS app **cannot change a session's network access
  level** — setting **Full** access (needed to fetch the public upstream directly,
  see "Fetching upstream from a web session" in [SYNCING.md](fork-docs/agents/SYNCING.md)) is only possible from the website.
  Assume there is **no local dev machine** to fall back on — anything that "just
  do it locally" would solve has to be done in-session instead.
- **Repeatable work has a written procedure** under `.claude/skills/` (`sync-upstream`,
  `line-review`, `innate-flavor`). Follow the matching `SKILL.md` directly if its slash
  command is unavailable.
- **One branch + one session per feature/PR.** Keep changes scoped; don't tangle
  unrelated features together.
- Each agent uses its own default branch prefix (Claude: `claude/`, Codex: `codex/`).
  The branch prefix helps reviewers identify the author agent.
- Review another agent's branches through PR comments. Push changes only to your own branch.
- Open PRs against our fork's `master`. Don't push directly to `master`.
- **CI runs a full build + test suite on every PR before it can merge, so don't
  burn in-session tokens re-running `make`/`make check` for changes CI will cover
  anyway.** For docs/comment-only changes (e.g. editing `AGENTS.md`, `fork-docs/`,
  or a code comment), skip the local build/test and let CI gate the PR. Reserve
  local verification for actual code changes, where catching a break before CI is
  worth the tokens (and even then prefer `make check TESTS="<name>"` over the full
  suite — see Building & testing).

### Reviewing and authoring pull requests

Follow [REVIEWING.md](REVIEWING.md) for all pull request work and [WORKFLOW.md](WORKFLOW.md)
when authoring one. Those two, [PREFERENCES.md](PREFERENCES.md) and
[CONTINUITY.md](CONTINUITY.md) are identical copies of the masters in `Gastly92/agent-city`.
Don't edit them here: change the master there first, then copy it into every repo that uses it.

### Merging

- **Feature PRs: squash merge.** One clean commit per feature on `master`; drops
  intermediate "fix review"/"trigger CI" noise.
- **Upstream sync PRs: merge commit, never squash.** Squashing a sync collapses
  upstream's commits into one and severs the shared-history link, which makes the
  *next* `git merge upstream/master` conflict heavily. Preserve the merge.
- Don't enable "Require linear history" on `master` — it would block the upstream
  merge commits above.

## Building & testing

Toolchain: the GBA cross-compiler (`arm-none-eabi-*`). In a fresh Debian/Ubuntu cloud
checkout, run `bash scripts/setup-dev.sh` from the repo root as the environment setup command;
Claude's `.claude/hooks/session-start.sh` hook runs it automatically. Locally, see `INSTALL.md`.

```bash
make -j$(nproc) -O all        # build the Emerald ROM -> pokeemerald.gba
make -j$(nproc) check         # build + run the full test suite (mGBA test runner)
make -j$(nproc) check TESTS="<name>"   # run a single/filtered test (much faster)
make -j$(nproc) release        # optimized build -> pokeemerald-release.gba
```

- A clean `make` doubles as the linter: CI sets `UNUSED_ERROR=1` and
  `DEPRECATED_ERROR=1`, so warnings fail the build.
- **Verify locally with CI's flags before pushing.** A plain `make` won't error
  on unused statics/vars, but CI does. Build with them set —
  `UNUSED_ERROR=1 DEPRECATED_ERROR=1 make -j$(nproc) -O all` — so e.g. a function
  referenced only inside a now-disabled `#if` is caught here, not in CI.
- **Build new config flags in both states.** Code under an inactive `#if FLAG`
  isn't compiled in the default build, so errors there stay hidden until the flag
  flips (or CI builds another config). Toggle each new/changed flag — and relevant
  combinations with related flags (e.g. `SKIP_TITLE_SEQUENCE` × `EXPANSION_INTRO`)
  — and rebuild before pushing.
- Baseline (unmodified upstream) test result: all tests pass, exit 0. Compare
  against this after changes to catch regressions.
- **Run one `make` target at a time — don't launch builds concurrently.** All
  targets (`-O all`, `check`, per-flag rebuilds) share the same `build/` tree, so
  running them in parallel makes them clobber each other's object files and
  produces bogus failures (e.g. a spurious non-zero `check` exit). Serialize them,
  or `rm -rf build` between configs. To wait on a background build, block on its
  completion (a single bounded wait) rather than firing off the next `make`.
- **A full `make check` takes more than 10 minutes in a web session**, and a
  foreground Bash call is capped at 10. Run it with `run_in_background` and a
  generous `timeout` (e.g. 5400000 ms). A background command's `timeout` is its
  kill deadline, so a 600000 ms one gets killed partway through and the run is
  wasted (this happened in the Oct 2026 sync).

## CI

- `.github/workflows/build.yml` builds Emerald/FireRed/LeafGreen, runs the test
  suite, and gates everything behind a single `build` status check.
- On pushes to `master`, the `release` job uploads `pokeemerald-release.gba` as a
  downloadable workflow artifact (Actions run -> Artifacts).
