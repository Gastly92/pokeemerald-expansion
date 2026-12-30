# Syncing from upstream

Reference for merging `rh-hideout/pokeemerald-expansion` into the fork. The short rules are in
[AGENTS.md](../../AGENTS.md#fork--upstream-sync).

**The step-by-step procedure lives in the `sync-upstream` skill**
(`.claude/skills/sync-upstream/SKILL.md`) — invoke it with `/sync-upstream` when
starting a sync. It carries the ordered run (unshallow → fetch → merge → resolve →
build → chase every red test → land), the fork-delta recipe for a file upstream has
split or moved, and the "build clean upstream and run the same test there" check. The
sections below stay the reference for *why* each rule exists; the skill does not
repeat them.

The web container is ephemeral, so the `upstream` remote must be re-added each session. The
session-start hook does it; the fetch and merge commands are in the skill. The rules behind
them:

- **Unshallow before merging.** Web containers clone the fork shallowly, and a shallow clone
  has no common ancestor with upstream, so the merge refuses or conflicts on everything (and
  GitHub's "N commits behind" reads in the thousands). If `git merge-base HEAD
  upstream/master` prints nothing, you're still shallow. This is the single most common
  reason an upstream sync "looks impossible."
- Use **merge**, never rebase: rebasing rewrites history and force-pushes over a
  branch that other sessions/clones may share.
- **Never rewrite the upstream commits** the merge brings in (no `rebase --exec`,
  no amending their author/email even if a hook flags them "Unverified"). Rewriting them
  severs the shared-history link and makes the *next* sync conflict on everything. Only
  your own merge commit is yours to amend.
- On conflicts, favor our intentional feature divergences; keep upstream's
  changes everywhere else.
- After every sync, re-verify the build and tests (see "Building & testing" in
  [AGENTS.md](../../AGENTS.md)) before merging to `master`.

## Fetching upstream from a web session

**Try `git fetch upstream` first; it normally just works** (check with
`git ls-remote upstream HEAD`). The scoped GitHub proxy serves the public
`rh-hideout/pokeemerald-expansion` alongside our fork.

Everything below is the **fallback** for if that regresses to a `403`. Note that
`add_repo` for `rh-hideout/...` does *not* work: it refuses cross-owner adds.

- **A `403` is a repo-scope denial, not a network outage.** All git remotes are rewritten
  (an `insteadOf` rule in `/root/.gitconfig`) to a GitHub proxy that allows only the repos in
  the session's scope, independent of the network-access level. Test with
  `git ls-remote upstream HEAD`, not a `curl`.
- **`origin/upstream-mirror/master` is unreliable.** The fork's `upstream-mirror/*` branches
  can be far out of date, so merging them may be a no-op. Check
  `git rev-list --count HEAD..origin/upstream-mirror/master` before trusting it.
- **The working recipe: set Full network access, then fetch the public upstream
  directly over egress.**
  1. In the **website UI** (cloud/environment → edit → **Network access → Full**), not the iOS
     app, which cannot change it. It takes effect in the **same session**. Verify with
     `curl -o /dev/null -w '%{http_code}' https://github.com/rh-hideout/pokeemerald-expansion`
     → `200`.
  2. Temporarily drop the `insteadOf` rewrite, fetch upstream directly, then **restore** the
     config:
     ```bash
     cp /root/.gitconfig /root/.gitconfig.bak
     git config --global --unset-all "url.http://local_proxy@127.0.0.1:<port>/git/.insteadof"  # exact key: git config --global --get-regexp insteadof
     git remote add upstream-direct https://github.com/rh-hideout/pokeemerald-expansion.git
     git fetch --filter=blob:none upstream-direct master
     mv /root/.gitconfig.bak /root/.gitconfig   # restore the rewrite (origin must keep using the scoped proxy)
     git merge --no-edit upstream-direct/master   # MERGE, not rebase
     ```
- Alternative with no in-session egress change: GitHub's **"Sync fork"** button lands upstream
  commits on our fork server-side, then `git fetch origin && git merge origin/master` here. A
  heavily diverged branch often makes it refuse with conflicts.

## Our own README (`merge=ours`)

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
`fork-docs/FORK.md`, `AGENTS.md`, `CLAUDE.md`, `REVIEWING.md`, `WORKFLOW.md`, `PREFERENCES.md`, `CONTINUITY.md`) never conflict and don't need it.

## After the merge: what a git conflict does *not* tell you

Resolving every `<<<<<<<` marker is the start of a sync, not the end: a clean merge proves
nothing about behaviour. Budget for a full `make check` plus a
`UNUSED_ERROR=1 DEPRECATED_ERROR=1` build on every sync, and read the upstream commit behind
any test that changed state. Every trap below was hit in a real sync, and nearly all of them
merged without a marker. Add new ones here, under the class they belong to.

### Compile-time breaks

- **A signature change under our call site.** Upstream changed
  `TryDeactivateSleepClause`'s first parameter from `enum BattleSide` to `enum BattlerId`; our
  innate Natural Cure call merged cleanly and only the compiler rejected it. Grep the other
  call sites and copy how upstream now calls it.
- **A clean merge can un-register every fork config flag.** Upstream added a second instance
  of its config-group pattern (the generated getters in `include/config_changes.h`), listing
  only its own groups. **When the fork hooks into an upstream macro pattern, it has to hook
  into every *instance* of it.** Grep `BATTLE_CONFIG_DEFINITIONS(`: the fork's four groups must
  sit beside it at every hit.
- **A new upstream symbol can take the name of a fork one** (`TryTriggerAdditionalEffect`;
  ours became `RollAdditionalEffectChance`). The compiler catches it only once the two meet in
  one translation unit. Rename ours.
- **Fork code copied from an upstream function goes stale when upstream changes it.**
  `src/fork/damage_preview.c` mirrors `RecalcBattlerStats`, and broke when upstream removed the
  Speed Swap volatile. The compiler catches this only when symbols vanish.

### IDs, bitfields and enums

- **ID collisions, which the fork's own conflict-avoidance hides.** Upstream took AI-flag bits
  34/35 that the fork was using. Our flags live in `include/fork/*.h`, so there was **no
  conflict at all**, and `AI_FLAG_SMART_SPECIES_LOGIC` would silently have granted ability
  omniscience. See "ID spaces the fork claims" in [FORK_CODE.md](FORK_CODE.md) for the
  allocation rule and the build-time guards.
- **Bitfield padding that agrees by coincidence.** Upstream shrank `struct SpecialStatus`'s
  padding to the same number our line already had, so git merged it and the word overflowed.
  Never take either side's padding number: recompute it as *upstream's value minus the fork
  bits in that word*.
- **A bitfield word can fill up, not just shift.** When that sum goes negative (`BattlerState`),
  give the fork's bits a word of their own so upstream's word stays identical.
- **A sub-state enum value without its `case` hangs every damaging move**, and the whole suite
  goes to `TIMEOUT`. These state machines `switch` on a `u32`, so `-Wswitch` says nothing. If a
  test run is a wall of `TIMEOUT`s, look for a sub-state that never advances.

### Misplaced or duplicated lines

- **Git's 3-way alignment can be wrong, and `patch` can be wrong in a different way.** Git
  spliced one function's header onto another's body inside "clean" context. The skill's
  fork-delta recipe fixes that, but `patch --fuzz=0` applies a hunk whose context occurs twice
  at an *offset*, into the wrong function. After any fork-delta apply, list each `FORK:` line
  with its enclosing function in ours and in the result (the skill has a script); every
  difference must be one you made on purpose.
- **A fork line can sit dead in the wrong `case`.** The Sand Spit `animArg1` pin was found in
  `ABILITY_CUD_CHEW`, dropped there by an earlier sync, while the tests still passed because
  upstream had since covered it. When a conflict hunk holds a `FORK:` comment about a different
  feature from the code around it, find the feature's real hook and check whether upstream
  already covers it before keeping the line.
- **An `UPSTREAM:` fix that upstream made too, on a different line.** Git keeps both copies when
  the hunks don't touch (the Mimicry no-terrain guard; the `ShouldDoTrainerSlide` moved line).
  After a sync, diff every `UPSTREAM:`-tagged file against `upstream/master`. If upstream now
  has the fix, take its version, drop ours and its tag, and keep the fork test as the guard.
- **An untagged line the fork depends on gets deleted cleanly.** Upstream removed the per-set
  `.iv` write from `CreateFacilityMon`, which the roster's Trick Room sets need. When the fork
  *depends* on an upstream line it didn't write, tag it anyway.
- **A fork script that ends by falling into upstream's `return` loses it** when upstream inserts
  a script in between. End every fork script with its own `return`.

### Upstream fixes that overlap ours

- **Check theirs is complete before dropping ours.** Upstream's `ctx->baseMove` looked like it
  superseded the fork's `zmove.baseMoves` recovery, but it got signature Z-Moves' own power and
  the called-move path wrong. Before deleting a fork divergence because upstream "fixed it
  too", diff the two over the *edge cases ours was written for*. The fork test for the original
  bug is the fastest way, and the `FORK:` comment should name those edge cases.

### When upstream moves the hook out from under a fork feature

The most expensive class: upstream relocates or deletes the exact line a fork feature hooked
into, the merge takes upstream's version cleanly, and the feature quietly stops running. Fork
*tests* find these, not the compiler, so a red fork test after a sync is a lead: it usually
points at a hook that needs re-attaching. When a sync deletes an upstream symbol the fork
referenced, don't just delete the fork's usage; find where upstream moved the behaviour and
re-hook there. **A `FORK:` comment at a hook point should name the upstream mechanism it
depends on**, so the grep that finds the feature also explains what it needs.

- **Logic moves between files and layers**: a `? :` branch into a new helper that handles fewer
  cases (Z-Move category), a move effect into an additional-effect handler (`EFFECT_ABSORB` and
  Liquid Ooze), a battle-script `jumpifability` into C (Pickpocket and Sticky Hold), a deleted
  `Cmd_*` into `battle_move_resolution.c` cancelers.
- **A result flag can narrow.** `MOVE_RESULT_SUPER_EFFECTIVE` came to mean *exactly* 2x, so a
  fork gate for "super effective or better" stopped firing on 4x hits.
  `MOVE_RESULT_HIGH_EFFECTIVENESS` is the union.
- **An ability check that moves needs its innate clause again.** Cud Chew's arming moved from
  the end-turn switch (which the fork runs for innates) into `Cmd_removeitem`. Grep the new site
  for `GetBattlerAbility(...) == ABILITY_X` and add the innate clause.
- **When upstream removes a *call* to a function the fork edited, the edit goes with it.** The AI
  stopped calling `IsAbilityPreventingEscape` and so stopped respecting innate trappers. Grep the
  diff's `-` lines for functions with `FORK:` lines. Test: `test/fork/ai_switch_trapping.c`.
- **A new upstream builder can bypass the fork's chokepoint.** `CreateRentalMon` rebuilt Factory
  parties without `CreateFacilityMon`, skipping every fork edit there (now re-hooked through
  `ApplyRentalMonForkExtras`). Grep for new upstream functions that do the same job as one the
  fork hooks.
- **A new upstream *caller* is as dangerous as a changed callee.** `GetZMoveBasePower` returns 0
  for the one status signature Z-Move, which never mattered until the AI's damage simulation
  started calling it, read 0 damage as failure, and dropped the move. When a fork helper narrows
  an upstream number, its `FORK:` comment should say which callers it was written for.
- **A new upstream state reset can hit innates.** `RemoveAbilityFlags` on form change cleared an
  innate Unburden's boost on Mega Evolving; `TryBattleFormChange` puts it back. Test:
  `test/fork/innate_unburden_mega.c`.
- **An upstream "don't use" marker can contradict a fork flag.** Facility mons without `.teraType`
  get `TYPE_MYSTERY` and `BLOCK_AI_DYNAMAX`, and under `FEATURE_FREE_GIMMICKS` the marker became
  the real Tera Type. `ApplyDraftGimmickReadiness` clears both.

### Rules for code ported onto upstream's newer structures

- **Status moves are set-effect handlers** (`HandleSetEffect*`, `src/battle_set_effect.c`). Each
  runs twice: once with `cv->onlyChecking` before the animation, once for real. A fork edit there
  must (a) do nothing but report failure when `onlyChecking`, and (b) push a returning script with
  `BattleScriptPushAndSet(se->script, ...)` instead of jumping, so its scripts end in `return` and
  have no `attackanimation`.
- **A handler inherits battler globals that a jumped-to script set itself.** `SetMoveEffect` sets
  `gBattleScripting.battler` to the attacker and `gEffectBattler` to the effect battler, so a
  message reading `B_SCR` / `B_EFF` can name the wrong mon until the handler sets both. Only
  `MESSAGE` assertions catch it.
- **Move-end damage effects are per-target blocks** (`MoveEndDamagedEffectsBlock`). The on-hit
  innate step is a sub-state of it, and the `ABILITYEFFECT_MOVE_END` cases take the target as
  `battler`. A fork line there that reads `gBattlerTarget` is wrong, even if git merged it.
- **Facility mons come from a generator** (`GetFacilityMonGenerator` + `PickRandomFacilityMons` +
  `CreateFacilityMon`); the fork's draft hangs off it in `src/fork/frontier_facility_draft.c`. Keep
  the Tower roster switch local to the Tower draft, because `battle_partner.c` stores multi-battle
  partners as indices into upstream's list. The generator's `partySize:3` can't hold the 6v6
  sandbox's 12 rentals.

### Reading red tests

- **Compare against clean upstream before blaming either side.** Run the failing upstream test in
  a clean upstream worktree at the merged commit (recipe in the skill). Passing there and failing
  here means it is ours.
- **An upstream fix can invalidate a fork test's control case.** Upstream stopped Palafin-Hero
  switching out, so the "without the flag it pivots" control failed while the feature still
  worked. Read the upstream commit, then either repoint the control at a case that still diverges
  or flip it into a guard on the new behaviour, saying which in a comment.
- **Upstream `KNOWN_FAILING` tests can pass on the fork and fail the run** (`KNOWN_FAILING_PASS`
  exits non-zero). Confirm a fork fix is the reason, then remove the marker and add a `FORK:` note
  naming the fix. `ASSUMPTIONS_FAILED` alone does not fail the run; upstream freeze tests skip that
  way because `B_USE_FROSTBITE` is on.
- **A fork test can encode a parity claim that was never true.** Five "Mold Breaker pierces an
  innate X" tests asserted no cure follows, "like the real ability", which upstream has always
  cured. Before rewriting a test after a sync, run the same scenario with the real ability and
  match that.

### Post-sync checklist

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
