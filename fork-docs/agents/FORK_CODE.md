# Writing fork code in upstream-owned files

How fork changes are placed and tagged so upstream syncs stay cheap. The short rules are in
[AGENTS.md](../../AGENTS.md#fork--upstream-sync).

## Minimizing merge conflicts

Conflicts happen line-by-line in files upstream *also* edits. The goal isn't
"separate files" for its own sake — it's keeping our edits to upstream-owned
files small and additive. New files never conflict; small additive edits resolve
easily; rewrites of existing logic conflict the most.

- **Prefer the config system over patching core logic.** Behaviors gated by
  `include/config/*.h` flags (`B_*`/`I_*`/`P_*`/`OW_*`) should be changed via the
  flag, not by editing the function — the change then lands in a file we own.
- **Define our *own* config flags in fork-owned headers, never inline in an
  upstream config header.** Upstream actively edits `config/general.h`,
  `config/battle.h`, etc., so a fork flag wedged into one of those blocks
  conflicts whenever upstream touches a nearby line (this is exactly what bit the
  new-game flags). The fork keeps its flags in headers we own:
  `config/deterministic.h`, `config/buff.h`, `config/nerf.h` and `config/feature.h` (runtime-registered via
  `*_CONFIG_DEFINITIONS` for per-test `WITH_CONFIG` toggling) and `config/fork.h`
  (plain compile-time `#if` flags), each pulled in with a one-line additive
  `#include` (`config/fork.h` from `global.h`, right after `general.h`). The
  *usages* still hook into upstream files where the behavior lives, but the
  *definitions* never conflict. To add a flag, drop a `#define` in the right fork
  header — don't add it to an upstream one.
- **Put feature code in new files under the fork code dirs** —
  `src/fork/my_feature.c` + `include/fork/my_feature.h` (+ `test/fork/my_feature.c`)
  — and register it at the smallest possible hook point in an upstream file,
  instead of inlining a whole feature into an existing function. See "Fork-owned
  code lives under `fork/`" below for the directory convention and the one
  exception (config headers).
- **When you must touch a shared file, keep edits additive and localized** (append
  a switch case / table entry / new function) rather than restructuring.
- **Add a line; don't rewrite upstream's line — this buys cheap *resolution*, not
  avoidance.** It bites most often when making a condition innate-aware. Prefer
  ```c
  if (... || aiData->abilities[battler] == ABILITY_GOOD_AS_GOLD  // upstream's line, untouched
         || IsInnateActive(battler, ABILITY_GOOD_AS_GOLD))       // FORK: innate-aware
  ```
  over folding upstream's test into `BattlerHasAbility(battler, ABILITY_GOOD_AS_GOLD)`.
  The two are equivalent (`BattlerHasAbility` *is* `GetBattlerAbility(b) == a ||
  IsInnateActive(b, a)`), but only the first leaves upstream's own test recognizable in
  the conflict. Same for a negated test: `X != ABILITY_FOO && !IsInnateActive(b, ABILITY_FOO)`
  rather than `!BattlerHasAbility(b, ABILITY_FOO)`.

  **Be honest about what this rule does.** The 1.17.0 sync measured it: of 40 hunks that
  added innate-awareness, **29 were already in the additive form and every one of them
  still conflicted** — because upstream edited the same statement for its own reasons
  (`IsMoldBreakerTypeAbility` gained a `move` parameter, `confusionTurns` became
  `confusionTimer`, `gFieldStatuses` became `gFieldTimers.terrain`). Our added clause sits
  inside the same `if`, so any upstream edit to that statement overlaps it. What the
  additive form actually buys is a *mechanical* resolution — take upstream's new line,
  re-append our `||` clause — instead of having to reconstruct what upstream's test used
  to be. That is worth having, but it is triage, not prevention: do not expect this rule
  to shrink the conflict count.
- **Where upstream already has a predicate, make *it* innate-aware instead of each call
  site.** Five of those 40 hunks were literally `IsAbilityOnSide(x, A) || IsInnateOnSide(x, A)`
  at five different call sites. Teaching upstream's `IsAbilityOnSide` about innates inside
  its own body would have made that one conflict instead of five. This only works when the
  call sites go through a shared helper; the other 25 compare a raw field
  (`aiData->abilities[b] == ABILITY_X`), where the innate clause has to be at the call site
  and the additive form above is the best available.
  Where a rewrite is genuinely unavoidable — a `? :` we must extend, a hoisted local a
  hot loop needs, a restructured `if/else if` chain — leave a `FORK:` hint saying how to
  resolve it, and accept the recurring conflict.
- **Tag every changed-value line in an upstream config header with its upstream
  default.** Upstream rewords the comments in `include/config/*.h` wholesale on a
  release (1.17.0 reworded nearly every line of `config/battle.h`), so every flag whose
  *value* we changed conflicts — and the conflict is 95% comment churn with one real
  decision buried in it. Writing the divergence into the line itself makes the next
  resolution mechanical ("take upstream's comment, keep our value"):
  ```c
  #define B_USE_FROSTBITE TRUE // FORK: upstream default is FALSE. In PLA, Frostbite replaces Freeze...
  ```
  That tag is only for flags **upstream owns** and we merely re-value. A fork-*only*
  flag has no business in an upstream config header at all — `B_CLEAN_HEALTHBOX` used to
  sit in `config/battle.h` and now lives in `config/fork.h`, where upstream never edits.
  There are currently **no** fork-only defines left in upstream config headers; keep it
  that way. To check after a sync:
  ```bash
  # any define we have that upstream does not = a fork-only flag in the wrong file
  diff <(git show upstream/master:include/config/battle.h | grep -oE "^#define [A-Z_0-9]+" | sort) \
       <(grep -oE "^#define [A-Z_0-9]+" include/config/battle.h | sort) | grep "^>"
  ```
- Caveats: this is not a silver bullet — adding enum values, species, moves, etc.
  still touches shared tables. And new files don't prevent *semantic* conflicts
  (upstream renaming a symbol we call breaks the build without a git conflict),
  which is why re-running `make`/`make check` after every sync is mandatory. Don't
  over-split files just to dodge conflicts; keep it idiomatic.

## ID spaces the fork claims

Upstream allocates enum values and flag bits **upward**, filling the next free slot as
it implements things. Any fork ID sitting just above upstream's high-water mark will be
taken from us sooner or later — and because our IDs often live in fork-owned headers,
that collision can land with **no merge conflict at all** (this is exactly what happened
to the AI flags in the 1.17.0 sync; see "After the merge" in [SYNCING.md](SYNCING.md)).

**The rule: never allocate a fork ID immediately above upstream's highest.** Leave a gap
upstream will not cross in years, or allocate downward from the top of the space.

| Space | Upstream grows | Fork uses | Rule |
| --- | --- | --- | --- |
| AI flags (`AI_FLAG(x)`, 64 bits) | up from bit 36 | 59, 58 (`include/fork/battle_ai_*.h`) | allocate **downward from 59** — bits 60-63 are upstream's "other" block |
| Ability IDs (`enum Ability`) | up from 320 | a block at `FORK_ABILITY_BASE` = 400 (`include/constants/abilities.h`) | append to the fork block; raise the base if the guard ever fires |
| `STRINGID_*` | appended | appended in a marked fork block at the very end | keep the fork block last |
| `MOVEEND_*` | inserted anywhere | `MOVEEND_ABILITIES_INNATE` after `MOVEEND_ABILITIES` | order is semantic; re-check placement each sync |

**Ability IDs were the outstanding hazard, and are now fixed.** The fork used to sit at
314/317/320 — two of those squatting on upstream's reserved `ABILITY_314` / `ABILITY_317`
placeholders, the third on the next free slot — which guaranteed a conflict every sync and
lost 319 to `ABILITY_AURA_GUARD` in 1.17.0. They now live in their own block based at
`FORK_ABILITY_BASE` (400), and the 313-319 region is byte-identical to upstream again.
Measured cost: 2,212 bytes of zeroed ROM for the 79-slot gap (28 bytes per
`gAbilitiesInfo[]` entry), and no RAM. The trade the old scheme was making — a smaller
`ABILITIES_COUNT` in exchange for a guaranteed annual conflict — was simply a bad one.

The gap makes `gAbilitiesInfo[]` **sparse**: entries below the fork block are zeroed, so
`.description` is `NULL` there. Anything that *iterates* the ability space rather than
indexing a known ability must skip empty entries (`test/text.c` is the only such place).

Where a collision would otherwise be silent, add a `STATIC_ASSERT` so the next one is a
build error instead — `src/fork/fork_id_guards.c` holds these.

## Fork-owned code lives under `fork/`

Just like our docs live under `fork-docs/`, our **net-new code files** live under a
`fork/` subdirectory of each tree, so the fork's own code is listable and
greppable at a glance and never tangles with upstream's files:

- **`src/fork/`** — fork-owned C sources (e.g. `src/fork/innate_abilities.c`).
- **`include/fork/`** — fork-owned headers. Because the compiler's `-iquote` points
  at `include/` (not `include/fork/`), these are included with the **`fork/`
  prefix everywhere**: `#include "fork/innate_abilities.h"` — from upstream hook
  points, from other fork sources, *and* from one fork header including another.
- **`test/fork/`** — fork-owned tests (e.g. `test/fork/deterministic_*.c`). Battle
  tests work the same from here; the runner discovers them by content, not path.

This needs **no build-system change**: the Makefile globs sources recursively
(`src/*/*.c`, `test/*/*.c`) and the linker script matches objects with broad
`*.o(...)` wildcards (and `src/*.o` spans nested paths), so a `fork/` subdir is
picked up automatically. New directories never conflict on sync; the only edits
that land in upstream-owned files are the hook-point `#include "fork/…"` lines,
which are conflict-neutral.

**Exceptions (deliberately *not* moved):**
- **Config flag headers stay in `include/config/`** (`config/fork.h`,
  `config/deterministic.h`, `config/buff.h`, `config/nerf.h`, `config/feature.h`,
  `config/frontier.h`, `config/accessibility.h`). They're fork-owned *files* but
  belong with upstream's config headers conceptually, and are wired in through
  upstream-owned files (`global.h`, `include/constants/global.h`,
  `include/constants/config_changes.h`). Moving them would mean rewriting those
  upstream `#include "config/…"` lines for zero conflict-reduction — the
  separation that matters (own file, never edited by upstream) is already there.
- **Assets stay where upstream references them by path** (e.g. the fork's
  `graphics/battle_interface/healthbox_*_notail.png`), since relocating an asset
  means chasing its `INCBIN`/graphics-table path through upstream code.

When you add a fork feature, create its files under these `fork/` dirs from the
start. Don't relocate an upstream file into `fork/` (that maximizes conflicts) —
`fork/` is for files that are *ours*.

**This applies to a single fork-authored function just as much as to a feature.** A
fork function parked in an upstream file is fine until upstream edits *its neighbours* —
then git drags the whole block into a conflict with nothing on upstream's side. The
1.17.0 sync produced four of these, the cleanest being
`ApplyHealthbarColorBlindPalette`, which sat directly after upstream's unused
`BattleLoadAllHealthBoxesGfxAtOnce`: upstream deleted that function and our 43 lines
came along as a conflict. In `src/fork/` with a one-line call at the hook point, the
same deletion auto-merges. `asm/macros/` counts too — fork battle-script macros live in
`asm/macros/fork/battle_script.inc`, pulled in by an additive `.include` line in
`data/battle_scripts_[12].s`.

**Prioritise by upstream's churn, not by count.** The fork's code in upstream files is
spread very unevenly against how hard upstream rewrites each file. Measured over the
1.17.0 sync (`git diff --numstat <merge-base> upstream/master -- <file>`):

| File | upstream churn in one sync | fork code there |
| --- | --- | --- |
| `src/battle_script_commands.c` | 3337 lines / 50 commits | 2 callnatives (must stay — see below) |
| `src/battle_util.c` | 1797 lines / 70 commits | was 20 functions, now 9 |
| `src/battle_move_resolution.c` | 1651 lines / 54 commits | was 6, now 1 |
| `src/battle_ai_util.c` | 802 lines / 32 commits | was 6, now 1 |
| `src/pokemon_summary_screen.c` | 54 lines / 8 commits | 8 (deliberately left) |
| `src/battle_gimmick.c` | 45 lines / 4 commits | 8 (deliberately left) |

Moving fork code out of the top four is worth real effort; moving it out of the bottom two
buys almost nothing and costs a lot, because those functions are `static` helpers wired into
file-local state (the innate browser's `sInnateCursorPos`/`sInnateScroll`, the party-menu
callbacks). **Leave those, and say so, rather than churning them for symmetry.**

Two lessons from doing this once:

- **A `static` helper that moves has to become external**, which costs inlining. Where both
  the moved code and the code left behind need it, put it in the fork *header* as
  `static inline` instead (`InnateUnawareBoonStage` is the worked example — the damage calc
  and the deterministic PP maths both inline it).
- **Some fork code genuinely belongs in the upstream file.** The `BS_*` callnatives expand
  `battle_script_commands.c`'s file-local `NATIVE_ARGS` macro; copying that macro into a fork
  file would create exactly the silent-drift hazard this whole document is about. They stay,
  with a comment saying why.

To list what is left:

```bash
# a definition in an upstream src/*.c that exists at neither the merge base nor upstream's tip is ours
git grep -n '^[a-z].*(' -- 'src/*.c'   # then check each name against $(git merge-base HEAD upstream/master) and upstream/master
```

## Marking intentional divergences: the `FORK:` tag

When we deliberately diverge from upstream inside a file upstream also owns —
especially a **deletion**, or a moved/replaced block git can't auto-merge — leave
a `FORK:` comment at the divergence point so a future sync resolves it correctly
instead of silently re-inlining or dropping our change.

- **Tag:** `FORK:` — greppable, so `grep -rn "FORK:" src include` lists every
  intentional divergence at a glance.
- **Make it a durable resolution hint, not a description of upstream's internals**
  (the latter goes stale). Say what we did, where the logic went, and how to
  resolve a conflict here — e.g. "extracted to `LoadGameSaveAfterBootup()`; on
  conflict, port upstream's change there rather than re-inlining."
- Keep it at the exact spot that would conflict (it shows up on *our* side of the
  conflict markers, where the person resolving will see it).
- **Only in upstream-owned files.** Everything under `fork/` (and the fork-owned
  config headers) is ours and never conflicts, so a `FORK:` there carries no
  information — write a plain comment instead. The tag's value is that
  `grep -rn "FORK:" src include` lists exactly the divergences a sync has to respect.

## Upstream-mergeable changes: the `UPSTREAM:` tag

Sometimes we touch upstream-owned code in a way that is not a divergence we want
to *keep* — either a pure readability improvement (replacing a magic `3` with the
named `FRONTIER_PARTY_SIZE`, naming an unexplained constant) or a fix to a genuine
bug in upstream's own code. Both should go back upstream, unlike `FORK:`
divergences, which are intentionally ours and must never go upstream.

- **Tag:** `UPSTREAM:` — the counterpart to `FORK:` (FORK: stays ours; UPSTREAM:
  is meant to be sent back). Greppable (`grep -rn "UPSTREAM:" src include`), so
  the set of upstream-mergeable changes can be collected into a PR later.
- **What qualifies:** behavior-preserving cleanups at the vanilla config (a `3 →
  FRONTIER_PARTY_SIZE` swap is behavior-preserving when the flag is off / the
  constant is 3), **and upstream bug fixes** — a change that alters behavior is
  still an `UPSTREAM:` when the old behavior was upstream's bug rather than our
  preference. `ShouldDoTrainerSlide()` in `src/trainer_slide.c` is the worked
  example (PR #548). The test is ownership, not behavior: would upstream take this
  patch? If the change encodes a *choice of ours* they would not take, it's a `FORK:`.
- **A moved line needs a marker at BOTH ends — and a test.** The rule from the
  `FORK:` section applies here too, and deletions are the dangerous case: if the fix
  removes or relocates an upstream statement, leave a note at the spot it used to
  occupy saying where it went and that re-inlining it reintroduces the bug. Tag the
  destination too, so the pair is greppable, and **put the destination note directly
  above the line it describes** — a comment parked a few statements away rides along
  with whatever upstream code it happens to sit on, and lands in unrelated conflicts
  while the line it documents drifts elsewhere.
- **Markers are a signpost, not a guard.** They only help when the conflict lands
  where the note is. If upstream restructures the function, moves the statement
  itself, or fixes the bug differently, git can auto-merge their version cleanly and
  leave our note pointing at nothing — silently reintroducing what we fixed. The only
  thing that actually catches that is a **regression test that fails when the bug
  comes back**; name it in the comment so whoever resolves the conflict knows what to
  run. `ShouldDoTrainerSlide()` + `test/fork/battle_bond_message.c` is the worked pair.
  A moved-line `UPSTREAM:` fix without such a test is one quiet sync from being undone.
- **Audit what your edit DELETES, not just what it adds.** Inserting a comment above
  an upstream statement by replacing the block it sits in quietly eats upstream's own
  comment — a pure loss that also shows up as a spurious deletion in any patch sent
  back, and as a conflict on the next sync. Before pushing a change to an
  upstream-owned file, print the removal set and check every line is one you meant to
  remove:
  ```bash
  git diff origin/master -- <file> | grep '^-' | grep -v '^---'
  ```
  For an `UPSTREAM:` fix that set should be tiny and deliberate — ideally the single
  statement you moved.
- Keep the note short; say what was clarified or fixed and why it's upstream-safe.
