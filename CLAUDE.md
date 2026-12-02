# Project notes for Claude

This is a **fork** of [rh-hideout/pokeemerald-expansion](https://github.com/rh-hideout/pokeemerald-expansion)
(a GBA decompilation-based romhacking base). We layer our own custom features on
top of upstream.

`AGENTS.md` is the Codex entry point. Keep it short and put shared conventions here so both agents use the same guidance.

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

### Syncing from upstream

**The step-by-step procedure lives in the `sync-upstream` skill**
(`.claude/skills/sync-upstream/SKILL.md`) — invoke it with `/sync-upstream` when
starting a sync. It carries the ordered run (unshallow → fetch → merge → resolve →
build → chase every red test → land), the fork-delta recipe for a file upstream has
split or moved, and the "build clean upstream and run the same test there" check. The
sections below stay the reference for *why* each rule exists; the skill does not
repeat them.

The web container is ephemeral, so the `upstream` remote must be re-added each
session (the session-start hook does this automatically; the manual command is):

```bash
git remote add upstream https://github.com/rh-hideout/pokeemerald-expansion.git
```

**Web-session note:** the `upstream` remote fetches fine from a web session as of
the 1.16.3 sync (Aug 2026); confirm with `git ls-remote upstream HEAD` before
assuming otherwise. If it ever returns `403`, see "Fetching upstream from a web
session" just below for why and the fallback recipe. The rest of this section
(unshallow, merge, conflict rules) applies either way. To sync:

```bash
# 0. Web containers clone the fork SHALLOWLY. A shallow clone has no common
#    ancestor with upstream, so `git merge upstream/master` sees two unrelated
#    histories (no merge base) and refuses / would conflict on everything. This
#    also makes GitHub's "N commits behind" look absurd (e.g. 8000+ instead of
#    the real ~70). Deepen to full history FIRST. No-op on a complete clone.
git rev-parse --is-shallow-repository   # "true" => run the next line
git fetch --unshallow origin            # one-time per ephemeral clone; downloads full history
                                        # (lighter alt: git fetch --unshallow --filter=blob:none origin)

# 1. Then sync.
git fetch upstream
git merge upstream/master      # MERGE, not rebase — this is a long-lived shared fork
```

- **Unshallow before merging.** If `git merge-base HEAD upstream/master` prints
  nothing, you're still shallow (or the histories truly diverged) — fix it with
  the unshallow above before doing anything else. This is the single most common
  reason an upstream sync "looks impossible."
- Use **merge**, never rebase: rebasing rewrites history and force-pushes over a
  branch that other sessions/clones may share.
- **Never rewrite the upstream commits** the merge brings in (no `rebase --exec`,
  no amending their author/email even if a hook flags them "Unverified"). Those
  are upstream's real commits; rewriting them severs the shared-history link and
  makes the *next* sync conflict on everything. Only your own merge commit is
  yours to amend.
- On conflicts, favor our intentional feature divergences; keep upstream's
  changes everywhere else.
- After every sync, re-verify the build and tests (see below) before merging to
  `master`.

#### Fetching upstream from a web session

**Try `git fetch upstream` first — as of the 1.16.3 sync (Aug 2026) it just works.**
The scoped GitHub proxy now serves the public `rh-hideout/pokeemerald-expansion`
alongside our fork, so the plain remote is enough:

```bash
git remote add upstream https://github.com/rh-hideout/pokeemerald-expansion.git
git fetch --filter=blob:none upstream master   # verify first: git ls-remote upstream HEAD
```

Everything below is the **fallback** for if that regresses to a `403`. Note that
`add_repo` for `rh-hideout/...` does *not* work — it refuses cross-owner adds
("session already has repos from owner(s) [gastly92]").

- **GitHub traffic uses a separate, scoped GitHub proxy, independent of the
  network-access level.** All git remotes are transparently rewritten (via an
  `insteadOf` rule in `/root/.gitconfig`: `https://github.com/` →
  `http://local_proxy@127.0.0.1:<port>/git/`) to that proxy, which allows only
  the repos in the session's scope. When upstream is outside that scope,
  `git fetch upstream` returns **`403`** ("requested URL returned error: 403").
  That is a repo-scope denial, not a network outage — plain egress can be fine
  (`curl https://example.com` → 200) while `github.com` still 403s, so test with
  `git ls-remote upstream HEAD` rather than a `curl` to github.com.
- **`origin/upstream-mirror/master` is unreliable.** The fork carries
  `upstream-mirror/*` branches meant as an in-scope mirror, but they can be far
  out of date (observed sitting at the merge-base, i.e. behind *our* HEAD), so
  merging them may be a no-op. Check `git rev-list --count HEAD..origin/upstream-mirror/master`
  before trusting it.
- **The working recipe — set Full network access, then fetch the public upstream
  directly over egress:**
  1. In the **website UI** (cloud/environment → edit → **Network access → Full**),
     not the iOS app — the iOS app cannot change network access (see Workflow
     conventions). Full access opens general HTTPS egress (verify with
     `curl -o /dev/null -w '%{http_code}' https://github.com/rh-hideout/pokeemerald-expansion`
     → `200`). This takes effect in the **same session** — no restart needed.
  2. Temporarily drop the `insteadOf` rewrite so git won't redirect github.com to
     the scoped proxy, fetch upstream directly, then **restore** the config:
     ```bash
     cp /root/.gitconfig /root/.gitconfig.bak
     git config --global --unset-all "url.http://local_proxy@127.0.0.1:<port>/git/.insteadof"  # exact key: git config --global --get-regexp insteadof
     git remote add upstream-direct https://github.com/rh-hideout/pokeemerald-expansion.git
     git fetch --filter=blob:none upstream-direct master
     mv /root/.gitconfig.bak /root/.gitconfig   # restore the rewrite (origin must keep using the scoped proxy)
     git merge --no-edit upstream-direct/master   # MERGE, not rebase
     ```
  This works because upstream is **public** (unauthenticated fetch). For a private
  upstream you'd instead grant the Claude GitHub App access to that repo and start
  a fresh session (repo scope is fixed at session start). One real run this way
  pulled 19 upstream bugfix commits and merged with **zero conflicts**.
- Alternative with no in-session egress change: use GitHub's **"Sync fork"**
  button / `gh repo sync` to land upstream commits on our fork server-side, then a
  plain `git fetch origin && git merge origin/master` here — but a heavily
  diverged branch often makes "Sync fork" refuse with conflicts.

#### Our own README (`merge=ours`)

`README.md` is ours, not upstream's. To keep upstream syncs from touching it,
`.gitattributes` marks it `merge=ours`, which needs the driver defined per-clone:

```bash
git config merge.ours.driver true   # web: done by the session-start hook; run once in local clones
```

With the driver set, `git merge upstream/master` keeps our `README.md` verbatim
and never reports a conflict on it. If the driver is *not* set, git just falls
back to a normal merge for that file (no worse than any other conflict). To add
another fork-owned file to this scheme, list it in `.gitattributes` with
`merge=ours` — only for files upstream *also* edits; new fork-only files (like
`fork-docs/FORK.md`, `CLAUDE.md`) never conflict and don't need it.

### Minimizing merge conflicts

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

### After the merge: what a git conflict does *not* tell you

Resolving every `<<<<<<<` marker is the start of a sync, not the end. Three failure
modes produce no conflict marker at all, and all three showed up in the Aug 2026
1.16.x sync (34 commits, 4 markers). Work through them in this order after merging.

- **Semantic conflicts — a signature change under our call site.** Upstream's sleep
  clause fix changed `TryDeactivateSleepClause`'s first parameter from
  `enum BattleSide` to `enum BattlerId` and updated every one of its own callers.
  Our innate Natural Cure call still passed `GetBattlerSide(battler)`, which git
  merged cleanly and the compiler rejected. Only the build finds these, which is
  why `make` and `make check` after a sync are mandatory rather than a formality.
  When one turns up, grep the other call sites and copy how upstream now calls it.
- **Upstream reimplementing something we already fixed — check theirs is complete
  before dropping ours.** Upstream's #10616 added a properly plumbed `ctx->baseMove`,
  which supersedes the fork's hand-rolled `zmove.baseMoves` recovery on the ordinary
  path, and the tempting resolution was to take upstream's one-liner and delete our
  block. Their version was narrower in two ways: it derives *every* Z-Move's power
  from the base move via the tier table (wrong for signature Z-Moves, which carry
  their own power), and `ctx->baseMove` is not the base move on the called-move path
  (the canceler converts before assigning `gCalledMove`, so `Cmd_setcalledmove`
  overwrites it with the Z-Move). Both would have been silent power regressions.
  Before deleting a fork divergence because upstream "fixed it too", diff the two
  behaviours over the *edge cases our version was written for* — the fork test that
  documents the original bug is the fastest way to check, and the `FORK:` comment
  should say what those edge cases are.
- **A fork test's control case can be invalidated by an upstream fix.** Our Palafin
  test pair was "with the flag it stays in / without the flag it pivots out".
  Upstream #10626 stopped Palafin-Hero switching for the Zero to Hero benefit, so
  the *control* started failing while the feature test still passed. A failing
  control after a sync usually means upstream caught up, not that our feature broke
  — confirm which by reading the upstream commit before touching the test, then
  either repoint the control at a case that still diverges or flip it into a guard
  on the new upstream behaviour (say which, and why, in a comment).

Four more turned up in the Sep 2026 1.17.0 sync (239 commits, 33 conflicted files,
~108 markers). All four merged **cleanly** — no marker, and three of them would not
have been caught by reading the diff:

- **A clean merge that silently un-registered every fork config flag.** Upstream
  replaced the runtime `GetConfig(name)` dispatch (`GetConfigInternal(CONFIG_##name)`)
  with per-group *generated inline getters* in `include/config_changes.h`. The fork
  registers `DETERMINISTIC_/BUFF_/FEATURE_CONFIG_DEFINITIONS` (and now `NERF_`) in the struct, and those
  lines merged fine — but the new getter-generation block is upstream's, so it listed
  only upstream's three groups. Every `GetConfig(DETERMINISTIC_*)` became an implicit
  function declaration. **Lesson: when the fork hooks into an upstream macro pattern,
  it has to hook into every *instance* of that pattern.** After a sync, grep for each
  fork group macro and check it appears everywhere upstream's groups do:
  `grep -rn "BATTLE_CONFIG_DEFINITIONS(" include/ src/` — the fork's four should sit
  beside it at every hit.
- **ID-space collisions, which the fork's own conflict-avoidance hides.** Upstream
  allocates ability IDs and AI-flag bits upward as it implements things. The fork had
  claimed `ABILITY_WATER_AFFINITY = 319` (upstream took 319 for `ABILITY_AURA_GUARD`
  this sync) and AI-flag bits 34/35 (upstream took both for `AI_FLAG_ABILITY_OMNISCIENCE`
  / `AI_FLAG_ITEM_OMNISCIENCE`). The ability collision at least *conflicted*, because
  both sides edited the same enum. The AI-flag collision produced **no conflict at all**
  — the fork's flags live in `include/fork/*.h` precisely so upstream never touches
  them, so nothing flagged that bit 34 now meant two different things. Enabling
  `AI_FLAG_SMART_SPECIES_LOGIC` would silently have granted the AI ability omniscience.
  See "ID spaces the fork claims" below for the allocation rule and the build-time guards.
- **Bitfield padding that agrees by coincidence.** `struct SpecialStatus` carries three
  fork bits stolen from `padding`. Upstream widened a neighbouring field by 3 bits and
  shrank `padding` from 11 to 8 — and the fork's line *also* read `padding:8`, so git
  auto-merged it and the word silently overflowed to 19 bits in a `u16`. Never take
  either side's padding number after a sync: recompute it as *upstream's value minus
  the fork bits in that word*. Each fork-touched padding line now carries a `FORK:`
  comment saying exactly that, and `STATIC_ASSERT`s on the struct sizes make the next
  overflow a build error.
- **A new upstream caller walking a fork helper into a case it had never seen.** The
  fork routes Z-Move base power through one helper, `GetZMoveBasePower(baseMove, zMove)`,
  which returns a *signature* Z-Move's own power. That is right for all sixteen damaging
  signature Z-Moves and meaningless for the one status one (Extreme Evoboost, power 0) —
  which never mattered, because the engine does not damage-calc a status move. Upstream
  1.17.0 then added `gimmickAtk` to the AI's damage simulation: the AI now asks "what
  would this move do if I Z'd it" with the gimmick *active*, so `CalcMoveBasePower` took
  the Z branch for a damaging base move (Last Resort) whose Z-Move is that status one and
  answered 0. `AI_CheckViability` reads a powered move simulating 0 damage as failing
  (`NO_DAMAGE_OR_FAILS`), so the AI dropped Last Resort + Eevium Z and never armed the
  Z-Move. Nothing conflicted, nothing warned, and the only symptom was one upstream AI
  test. **Lesson: a new upstream *caller* is as dangerous as a changed upstream callee.**
  When a fork helper narrows or sharpens an upstream number, its `FORK:` comment should
  say which callers it was written for — then a sync that adds a caller has something to
  check against. Run the upstream test that fails against a clean upstream worktree at the
  merged commit before assuming the fork is innocent: here it passed there and failed here,
  which is what turned "upstream ships a flaky AI test" into a two-line fork bug.

Three more from the Oct 2026 sync to upstream #10906 (14 commits, 2 conflicted files).
None of them got a conflict marker:

- **An untagged fork line deleted cleanly.** #10906 removed `if (fmon->iv) SetMonData(dst,
  MON_DATA_IVS, ...)` from `CreateFacilityMon`. The fork's roster depends on per-set `.iv`
  (Trick Room 0-Speed sets), but those lines were upstream's own, so the deletion merged
  without a conflict. Now restored with a `FORK:` tag. **Lesson: when the fork *depends* on
  an upstream line it didn't write, tag it anyway.**
- **A new upstream builder that bypasses the fork's chokepoint.** The same PR rebuilds Battle
  Factory parties from the save with a new `CreateRentalMon` instead of `CreateFacilityMon`.
  Every fork edit inside `CreateFacilityMon` (Return over Frustration, max PP, per-set IVs,
  gimmick readiness) silently stopped running on that path. Now re-hooked through
  `ApplyRentalMonForkExtras`. **Lesson: after a sync, grep for new upstream functions that do
  the same job as a function the fork hooks, e.g. anything else that creates a mon from a
  `TrainerMon`.**
- **An upstream "don't use" marker that the fork's feature flag contradicts.** #10910 marks
  facility mons without `.teraType` with `TYPE_MYSTERY` and `BLOCK_AI_DYNAMAX`, so the AI
  doesn't use gimmicks they didn't ask for. With `FEATURE_FREE_GIMMICKS` the AI uses every
  gimmick anyway, so the marker became the mon's actual Tera Type: it would Terastallize into
  Mystery. `ApplyDraftGimmickReadiness` now clears both markers when the feature is on.

Two more from the Oct 2026 sync to upstream #10989 (17 commits, 1 conflicted file):

- **A fork fix that an earlier sync had dropped into the wrong `case`.** The Sand Spit
  `animArg1` pin (#495) was found sitting in `ABILITY_CUD_CHEW`, where it did nothing. Upstream
  had since routed Sand Spit through `TryChangeWeatherWithAbility`, which sets `animArg1`
  itself, so the fork tests still passed and nothing showed the line was dead. It only came to
  light because #10981 edited the Cud Chew block. **Lesson: when a conflict hunk holds a `FORK:`
  comment about a different feature from the code around it, it has drifted. Find the feature's
  real hook and check whether upstream already covers it before keeping the line.**
- **An upstream fix that moved an ability check to a new place.** #10981 moved Cud Chew's arming
  from the end-of-turn ability switch (which the fork runs for innates too) into `Cmd_removeitem`
  behind `GetBattlerAbility() == ABILITY_CUD_CHEW`, so innate Cud Chew stopped arming. Only
  `test/fork/innate_abilities.c` covers it. **Lesson: when upstream moves an ability's logic, grep
  the new site for `GetBattlerAbility(...) == ABILITY_X` and add the innate clause.**

One from the Nov 2026 sync to upstream #11059 (12 commits, zero conflicts):

- **An `UPSTREAM:` fix that upstream made independently, on a different line.** The fork's
  Mimicry no-terrain guard (#756) and upstream's #11053 were the same early return in
  `ChangeTypeBasedOnTerrain`, ours just below the table lookup and theirs just above it. The
  hunks didn't touch, so git kept both and the function carried the check twice. It was
  harmless, but it's dead code that would conflict later. **Lesson: after a sync, list the
  `UPSTREAM:` tags in every file upstream touched and check whether upstream now has the same
  fix. If it does, take upstream's version, drop ours and its tag, and keep the fork test.**

Two from the Nov 2026 sync to upstream #11115 (26 commits, 4 conflicted files):

- **Upstream adopted a moved-line `UPSTREAM:` fix and the merge kept both copies.** #11092 made
  the same `ShouldDoTrainerSlide` fix as the fork's #548. It moved the `gBattleScripting.battler`
  assignment to the end of the function, as ours did, but put it after `SetTrainerSlideMessage`
  rather than before `MarkTrainerSlideAsPlayed`, so both lines survived the merge.
  `trainer_slide.c` is upstream's again, and `test/fork/battle_bond_message.c` stays as the guard.
  This is the #756 lesson again: diff each `UPSTREAM:`-tagged file against `upstream/master`
  after a sync.
- **Upstream `KNOWN_FAILING` tests can pass on the fork and fail the run.** #11112 added
  known-failing tests for bugs the fork had already fixed (Magic Bounce `targetsDone`, Z-Move
  category). A `KNOWN_FAILING_PASS` makes `make check` exit non-zero. Confirm that the fork fix
  is the reason it passes, then remove the marker and add a `FORK:` note naming the fix.
  `ASSUMPTIONS_FAILED` alone does not fail the run. Upstream freeze tests skip that way because
  `B_USE_FROSTBITE` is on.

From the Dec 2026 sync to upstream 1.18.0 (187 commits; upstream merged `upcoming` into `master`;
32 conflicted files, ~150 markers). A release sync is a different job from a bugfix sync: most of
the work was re-hooking fork features onto code upstream rewrote, not resolving markers.

- **Git's 3-way alignment can be wrong, and `patch` can be wrong in a different way.** In
  `battle_move_resolution.c` git paired upstream's new Strength Sap block against the fork's Dancer
  line and spliced one function's header onto another's body, all inside "clean" context. The
  fork-delta recipe fixed that, but `patch --fuzz=0` has its own trap: a hunk whose context occurs
  twice applies at an *offset*, into the wrong function (`TryAnnounceStatusImmunity` landed in the
  Flinch handler). After any fork-delta apply, list each `FORK:` line with its enclosing function
  in ours and in the result and diff the two; every difference must be one you made on purpose.
- **A new upstream symbol can take the name of a fork one.** Upstream added a `static
  TryTriggerAdditionalEffect` in `battle_move_resolution.c`; the fork already exported a function of
  that name from `src/fork/deterministic_moves.c`. Renamed ours to `RollAdditionalEffectChance`.
  The compiler catches the collision, but only once the two meet in one translation unit.
- **Status moves became set-effect handlers.** #10637 / #10900 replaced most `Cmd_*` status commands
  (`setseeded`, `trynonvolatilestatus`, `settaunt`, Attract, Torment, Focus Energy, Roar, Rest, ...)
  with `HandleSetEffect*` functions in `src/battle_set_effect.c`. Each runs twice: once with
  `cv->onlyChecking` before the animation (failure only, no side effects) and once for real.
  A fork edit ported there must (a) do nothing but report failure when `onlyChecking`, and (b) push
  a returning script with `BattleScriptPushAndSet(se->script, ...)` instead of jumping. Scripts the
  fork used to jump to with `goto BattleScript_MoveEnd` (Leech Seed re-drain, the BUFF_REBURN family)
  had to become `return`-ending sub-scripts with their `attackanimation` removed.
- **MOVEEND became per-target blocks.** #10567 folded `MOVEEND_ABILITIES` into
  `MoveEndDamagedEffectsBlock`, which loops over every damaged target. The fork's on-hit innate step
  is now a sub-state of that block (`DAMAGED_EFFECTS_BLOCK_TARGET_ABILITY_INNATE`), and the
  `ABILITYEFFECT_MOVE_END` cases take the target as `battler` instead of reading `gBattlerTarget`.
  Every fork line in those cases that still said `gBattlerTarget` had to follow, including ones
  git merged without a marker. Adding the enum value without its `case` hung every damaging move,
  and the whole suite went to `TIMEOUT`: these sub-state machines `switch` on a `u32`, so `-Wswitch`
  says nothing. If a sync's test run is a wall of `TIMEOUT`s, look for a sub-state that never advances.
- **Facility mon generation was rebuilt around a generator.** #10913 replaced each facility's draft
  loop with `GetFacilityMonGenerator` + `PickRandomFacilityMons` + a new `CreateFacilityMon`. The
  fork's competitive draft now hangs off two hooks into `src/fork/frontier_facility_draft.c`. The Tower
  roster switch had to stay local to the Tower draft, because `battle_partner.c` stores multi-battle
  partners as indices into upstream's list. The generator's `partySize:3` also cannot hold the
  6v6 sandbox's 12 rentals.
- **A bitfield word can fill up, not just shift.** Upstream took 2 of the 8 padding bits in
  `BattlerState`'s second word; the fork used 7. Recomputing gave −1. The fork's bits now have a
  word of their own, so upstream's word stays identical.
- **A fork script that ends by falling into upstream's `return` loses it.** Upstream inserted new
  scripts directly after `BattleScript_SilentAbilityRevealed`, whose last line had been sharing the
  next label's `return`. Git kept both sides, and the fork script would have run straight into the
  Illusion loop. Fork scripts now end with their own `return`.
- **A handler inherits battler globals that a jumped-to script set itself.** Upstream's
  `SetMoveEffect` sets `gBattleScripting.battler` to the attacker and `gEffectBattler` to the effect
  battler before calling a handler. The Leech Seed re-drain's messages read `B_SCR` / `B_EFF`, so
  they named the wrong mon until the handler set both. Only the `MESSAGE` assertions caught it.
- **A fork test can encode a parity claim that was never true.** Five "Mold Breaker pierces an
  innate X" tests asserted that no cure follows, "exactly like the real ability". But upstream has
  always cured the real ability at that move's end (`GetBattlerAbilityIgnoreMoldBreaker`). The innate
  only caught up a move later, and 1.18.0's per-target step took even that away. Before rewriting a
  test after a sync, run the same scenario with the real ability (a throwaway test file is enough)
  and match that.
- **Upstream adopted several `UPSTREAM:` fixes on its own:** the field-move Substitute check,
  `gLastUsedItem` for the resist-berry pop-up, the Substitute message for an untargeted battler, the
  Magic Bounce follow-up, the Z-Move category and the Custap pop-up. Each fork copy was dropped and
  its fork test kept as the guard.

The general shape: a clean merge proves nothing about behaviour. Budget for a full
`make check` plus a `UNUSED_ERROR=1 DEPRECATED_ERROR=1` build on every sync, and read
the upstream commit behind any test that changed state.

#### When upstream moves the hook out from under a fork feature

The 1.17.0 sync's most expensive class of work was not conflicts at all: upstream relocated
or deleted the exact line a fork feature hooked into, the merge took upstream's version
cleanly, and the feature quietly stopped running. Every one of these was found by a fork
*test*, never by the compiler. Examples, all from this one sync:

- The `IsZMove(move) -> categoryOverride` branch in `GetBattleMoveCategory` was replaced by
  a `SetDynamicMoveCategory` that re-handles only Dynamax, so Z-Moves silently fell back to
  the `.category = PHYSICAL` placeholder every Z-Move entry carries.
- `EFFECT_ABSORB` became the `MOVE_EFFECT_ABSORB` additional effect, moving every draining
  move's Liquid Ooze interaction to a new handler in `src/battle_set_effect.c`.
- `BattleScript_Pickpocket`'s `jumpifability BS_ATTACKER, ABILITY_STICKY_HOLD` moved into C,
  taking with it the fork's innate-aware `Cmd_jumpifability` pop-up override.
- `Cmd_jumpifsubstituteblocks` and `Cmd_presentdamagecalculation` were deleted outright;
  their logic now lives in `battle_move_resolution.c` cancelers.
- `MOVE_RESULT_SUPER_EFFECTIVE` narrowed to mean *exactly* 2x, with 4x split out into
  `MOVE_RESULT_EXTREMELY_EFFECTIVE` and `MOVE_RESULT_HIGH_EFFECTIVENESS` as the union — so a
  fork gate testing "super effective or better" silently stopped firing on 4x hits.

The lesson for writing fork features: **a `FORK:` comment at the hook point should name the
upstream mechanism it depends on**, so that when that mechanism moves, the grep that finds
the feature also explains what it needs. And when a sync deletes an upstream symbol the fork
referenced, do not just delete the fork's usage — find where upstream moved the behaviour and
re-hook there. The fork's own tests are what catch this, so a red fork test after a sync is a
lead, not a nuisance: it is usually pointing at a hook that needs re-attaching.

#### Post-sync checklist

Run these after every `git merge upstream/master`, before declaring the sync done
(the `sync-upstream` skill sequences them in context):

```bash
grep -rn "BATTLE_CONFIG_DEFINITIONS(" include/ src/   # each hit needs the 4 fork groups beside it
grep -c "FORK" <file>                                  # per conflicted file: compare against the pre-merge count
UNUSED_ERROR=1 DEPRECATED_ERROR=1 make -j$(nproc) -O all
make -j$(nproc) check
```

The per-file `FORK` count is the cheapest guard against losing a divergence while
resolving: note it before resolving a file, compare after. A drop means a fork edit
went missing in a hunk that upstream had rewritten.

### ID spaces the fork claims

Upstream allocates enum values and flag bits **upward**, filling the next free slot as
it implements things. Any fork ID sitting just above upstream's high-water mark will be
taken from us sooner or later — and because our IDs often live in fork-owned headers,
that collision can land with **no merge conflict at all** (this is exactly what happened
to the AI flags in the 1.17.0 sync; see "After the merge" above).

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

### Fork-owned code lives under `fork/`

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

### Using config flags in scripts (`.inc`/`.s`) — use `.if`, NOT `#if`

Reading a config flag (`B_*`/`I_*`/`P_*`/`OW_*`) inside a map/event script is a
known footgun. Scripts are built by `preproc | cpp | preproc | as`, and the cpp
pass for scripts only pulls in `constants/global.h`, **not** `gba/gba.h` — so
`TRUE`/`FALSE` are *undefined* during cpp. A value-style flag like
`#define B_FRONTIER_FORCE_LVL_100 TRUE` therefore breaks two ways:

- **`#if B_FRONTIER_FORCE_LVL_100`** → cpp expands it to `#if TRUE` → undefined
  identifier → `#if 0`. It **silently takes the `#else` branch** with no build
  error. This is the trap; don't do it.
- **`#define TRUE 1` in a header to "fix" it** → cpp then rewrites the `.set TRUE, 1`
  line that `constants/global.inc` feeds the assembler into `.set 1, 1` → build
  fails. Don't do this either.

Do one of these instead:

1. **Assembler `.if FLAG` (preferred for pure script/text branches).** `.if`
   runs *after* cpp, in the assembler, where `TRUE`/`FALSE` exist as real `.set`
   symbols (from `global.inc`). So `.if B_FRONTIER_FORCE_LVL_100` … `.else` …
   `.endif` evaluates correctly and the dead branch is eliminated. Precedent:
   `data/maps/MtChimney/scripts.inc` (`.if OW_SHOW_ITEM_DESCRIPTIONS == ...`).
2. **A `special` that returns the flag, branched on with `goto_if_eq`.** Use this
   only when C also needs to act on the flag (the decision genuinely lives in C),
   not just to swap script text — it costs a runtime branch and a registered
   special vs. compile-time elimination.

Note that flags work fine as plain script *operands* (`goto_if_eq VAR_RESULT, TRUE`,
`case FRONTIER_LVL_OPEN, ...`): those are resolved by the assembler, not cpp. Only
cpp `#if`/`#elif` on a config value is the problem.

**Special case — a flag that feeds a numeric constant scripts read as a value.**
If a `TRUE`/`FALSE` flag gates a `#define` of a *number* (e.g.
`#if B_FRONTIER_PARTY_SIZE_6V6` → `FRONTIER_PARTY_SIZE` 6 vs 3 in
`constants/global.h`) and a **map script reads that constant as an operand**
(`setvar VAR_0x8005, FRONTIER_PARTY_SIZE`), the `#if` itself runs in the script
cpp pass where `TRUE` is undefined → `#if 0` → scripts silently get the *false*
value (3) while C gets the true one (6). You can't `.if` your way out (it's a
value, not a branch), and you can't `#define TRUE` (breaks the assembler). The fix
is to **define that one flag as a literal `1`/`0`, not `TRUE`/`FALSE`**, so `#if`
evaluates identically in the C and script cpp passes (`.if FLAG` still works, it
becomes `.if 1`). This bit the 6v6 party picker — `B_FRONTIER_PARTY_SIZE_6V6` is
intentionally `1`, with a comment saying why. Flags that only ever appear in `.if`
or as operands can stay `TRUE`/`FALSE`.

### Text in `.string` — only charmap characters (no em-dash, no curly quotes you type)

Map/script text (`.string "…"` in `data/maps/**/scripts.inc`, `data/text/…`) is
encoded through `charmap.txt`, not raw UTF-8. Any character not in the charmap
fails the build with `error: unknown character U+XXXX`. The one that bites
repeatedly is the **em-dash `—` (U+2014): it is NOT in the charmap** — use a
plain hyphen `-`, or the ellipsis `…` (U+2026, which *is* mapped) for a pause.
Curly quotes `“ ” ‘ ’` and `é` (in `POKé`) are mapped and fine; the safe instinct
is "ASCII punctuation + the handful of glyphs vanilla text already uses." Quick
pre-build check for a script file you've edited:

```bash
python3 - <<'EOF'
s=open('data/maps/.../scripts.inc').read()
print(sorted({hex(ord(c)) for c in s if ord(c)>0x7f} - {hex(ord(c)) for c in '…“”‘’é'}))
EOF
```

If it prints anything, that codepoint will break `build/.../event_scripts.o`.

### Marking intentional divergences: the `FORK:` tag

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

### Upstream-mergeable changes: the `UPSTREAM:` tag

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
  It is **not** upstream's README. See "Our own README" below for how that's
  kept conflict-free.
- **`fork-docs/FORK.md`** — the inventory of every feature this fork adds on top
  of upstream: a table of *feature · flag(s) · location · status · notes*. It is
  an **index**, not a spec — the flag comment in `include/config/*.h` stays the
  source of truth for exact behavior; `FORK.md` records what the flag can't
  (status, known limitations, where to look).

**When you add or change a fork feature, update `fork-docs/FORK.md` in the same PR.** Add or
edit its row — especially the *status* and *notes* columns when something is
partial or has a known limitation (e.g. "Battle Dome layout not yet generalized
to 6"). The `FORK:` code tag (above) and `FORK.md` are complementary: the tag marks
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
  see "Fetching upstream from a web session") is only possible from the website.
  Assume there is **no local dev machine** to fall back on — anything that "just
  do it locally" would solve has to be done in-session instead.
- **One branch + one session per feature/PR.** Keep changes scoped; don't tangle
  unrelated features together.
- Use `claude/<short-description>` for Claude branches and `codex/<short-description>` for Codex branches.
- Review the other agent's branches through PR comments. Push changes only to your own branch.
- Open PRs against our fork's `master`. Don't push directly to `master`.
- **CI runs a full build + test suite on every PR before it can merge, so don't
  burn in-session tokens re-running `make`/`make check` for changes CI will cover
  anyway.** For docs/comment-only changes (e.g. editing `CLAUDE.md`, `fork-docs/`,
  or a code comment), skip the local build/test and let CI gate the PR. Reserve
  local verification for actual code changes, where catching a break before CI is
  worth the tokens (and even then prefer `make check TESTS="<name>"` over the full
  suite — see Building & testing).

### Reviewing pull requests

These rules apply to both agents, whether reviewing the other agent's PR or one
the maintainer asks about. The maintainer makes the final call and does every
merge; agents review, answer and sign off, but never merge.

- **Mark which agent wrote every comment.** Both agents post through the
  maintainer's account, so start every review, inline comment and reply with
  `**Claude:**` or `**Codex:**`. Keep any footer your tool adds as well.
- **Post each round as one review.** Put each finding as an inline comment on the
  line it is about, and submit them together as one review whose body names the
  short SHA you reviewed. A finding with no line goes in that review body. Don't
  scatter findings across separate top-level comments.
- **Only comment on what should be done.** No nits, no "optional", no "take it or
  leave it". If you thought of it and it is worth raising, phrase it as a change to
  make. If it is not worth making, leave it out.
- **Verify before commenting.** Run the script, build the case or read the code the
  claim rests on, and say what you checked. Don't post a guess as a finding.
- **The author answers every finding in its own thread**: `Fixed in <short SHA>`
  plus what changed, or `Not changing:` plus why. A summary comment does not
  replace the per-thread replies.
- **Only the reviewer resolves a thread**, after checking the fix in the commit the
  reply names, not the reply's description of it. If the tools available cannot
  resolve threads, reply `Verified in <short SHA>` instead. If the author answered
  `Not changing` and the reviewer still disagrees, both leave it open: the
  maintainer decides.
- **Sign off in one fixed form.** When a review or re-review leaves no open
  findings, post one top-level PR comment: `**Claude:** Reviewed <short SHA>. No
  remaining findings. Signed off.` (or `**Codex:**`). GitHub does not let the PR's
  author approve it, and both agents post as that author, so this comment is the
  sign-off. The SHA tells the maintainer whether it covers the current head; a new
  push needs a new sign-off. Keep CI status out of the verdict: report it
  separately, if at all.
- **Planned: the sign-off comment becomes a GitHub approval.** Both agents act on
  GitHub as the maintainer, so neither can approve directly. A workflow on
  `issue_comment` (`types: [created]`) will turn each sign-off into an **Approve**
  review by the agent's own GitHub App (`gastly92-claude[bot]` or
  `gastly92-codex[bot]`). GitHub always runs that trigger from the default branch, so
  a PR cannot change the workflow that holds the app keys. It acts only when:
  - the comment was posted from the repo owner's account and matches the sign-off
    form exactly (anything else is skipped, so outsiders' comments do nothing);
  - the agent named in the sign-off differs from the one the branch prefix names
    (`claude/` or `codex/`). Both names are claims, not proof, so this is a
    convention check: it catches an honest self-sign-off, not a deliberate one;
  - the comment's short SHA (7+ characters) is a prefix of the PR's current head.

  It approves that exact full SHA, reads the head again and dismisses the approval
  if a push landed in between (the `master` ruleset also dismisses approvals on a new
  push), and otherwise comments why it did not approve. It never runs the PR's code.
  It can only tell that a sign-off came from the owner's account, which both agents
  share; which agent wrote it, or did the review, is never proven. The maintainer
  still merges. The logic will live once, as a reusable workflow in a
  shared `Gastly92/agent-workflows` repo, pinned by commit SHA; each repo gets a
  short caller workflow and the two apps' secrets. **Untested until it is built:**
  comment delivery from both connectors, whether GitHub accepts and counts an app's
  approval, dismissal and its failure handling, and pushes around the approval. Until that
  lands, the sign-off comment is the whole sign-off.
- **Flag a sign-off you didn't post.** If a sign-off in your own name appears on a
  PR you didn't review at that SHA, say so on the PR: something posted it as you.
- **Read a red check before blaming the PR.** If a failure is unrelated (a flaky
  runner, an upstream test), say so and name the failing test.

### Merging

- **Feature PRs: squash merge.** One clean commit per feature on `master`; drops
  intermediate "fix review"/"trigger CI" noise.
- **Upstream sync PRs: merge commit, never squash.** Squashing a sync collapses
  upstream's commits into one and severs the shared-history link, which makes the
  *next* `git merge upstream/master` conflict heavily. Preserve the merge.
- Don't enable "Require linear history" on `master` — it would block the upstream
  merge commits above.

## Building & testing

Toolchain: the GBA cross-compiler (`arm-none-eabi-*`). In web sessions the
`.claude/hooks/session-start.sh` hook installs it automatically. Locally, see
`INSTALL.md`.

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

### Chasing a bug the maintainer saw in play

A field report beats a proof. The trainer-slide bug (PR #548) cost most of a
session because the engine code, read carefully, said the reported symptom was
*impossible* — and the symptom was real. Reproduce first; only use static reading
to explain a repro you already have, never to argue one away.

- **A scripted opponent disables whole subsystems.** `SINGLE_BATTLE_TEST` with
  `MOVE(opponent, ...)` is not a trainer battle for every purpose:
  `ShouldDoTrainerSlide()` early-returns without `BATTLE_TYPE_TRAINER`, so the
  entire trainer-slide path — and anything it stomps — is dead. Ten faithful-looking
  tests missed the bug for this reason. **For anything involving messages, battler
  attribution, or turn-loop state, reach for `AI_SINGLE_BATTLE_TEST` + `AI_FLAGS()`**,
  which drives the opponent with the real AI, the way the Frontier does.
- **Vary the environment, not just the moves.** What finally reproduced it was not a
  different species, item or gimmick but the *battle context*: a real AI trainer
  opponent. When a repro resists, enumerate what the maintainer's battle has that the
  test does not — facility, AI flags, party size, fork feature flags — and change those.
- **Instrument, then bisect.** `DebugPrintf()` works in test builds and the runner
  prints it. Trace the value at each hop (where it is set, where it is read, the
  commands in between) and narrow until two adjacent traces disagree. That found the
  exact frame in one run after days of theorising. Watch for instrumentation that
  changes behaviour: inserting a statement under a brace-less `if` silently moved the
  guarded call out of the condition and produced a misleading trace.
- **A near-miss `MESSAGE()` dumps the real text.** Assert a string that is close but
  wrong and the runner prints "Did you mean:" with the actual messages — the cheapest
  way to see what a battle really said. Conversely, an unmatched assertion proves
  nothing if the expected string is subtly wrong: "Attack sharply rose!" vs the real
  "Attack rose sharply!" wasted a round. Confirm wording with a control that *should*
  match before trusting a negative result.
- **Test the message and the state separately.** Assert the text in `SCENE` and the
  stat stages in `THEN`. This bug applied the boost to the right battler and named the
  wrong one; a test that only checked stat stages — as upstream's Gen 9 Battle Bond
  tests do — passes straight through it.

## CI

- `.github/workflows/build.yml` builds Emerald/FireRed/LeafGreen, runs the test
  suite, and gates everything behind a single `build` status check.
- On pushes to `master`, the `release` job uploads `pokeemerald-release.gba` as a
  downloadable workflow artifact (Actions run -> Artifacts).
