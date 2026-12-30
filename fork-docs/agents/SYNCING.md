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
- After every sync, re-verify the build and tests (see "Building & testing" in
  [AGENTS.md](../../AGENTS.md)) before merging to
  `master`.

## Fetching upstream from a web session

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
     not the iOS app — the iOS app cannot change network access (see "Workflow
     conventions" in [AGENTS.md](../../AGENTS.md)). Full access opens general HTTPS egress (verify with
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
  See "ID spaces the fork claims" in [FORK_CODE.md](FORK_CODE.md) for the allocation rule and the build-time guards.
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

From the Dec 2026 sync to upstream #11313 (64 commits, 6 conflicted files, 10 markers):

- **Upstream swapped an innate-aware helper for its own inline checks.** #11217 replaced
  `IsAbilityPreventingEscape` in the AI's `CanBattlerConsiderSwitch` with direct Shadow Tag, Arena Trap
  and Magnet Pull reads. It merged without a conflict, and AI mons stopped respecting innate trappers.
  It also lost the Ghost-type exemption and
  inverted the Gen 3 Shadow Tag rule, both upstream bugs (tagged `UPSTREAM:`). **Lesson: when upstream
  removes a *call* to a function the fork edited, the edit goes with it. Grep the diff's `-` lines for
  functions with `FORK:` lines.** Tests: `test/fork/ai_switch_trapping.c`.
- **A new upstream state reset that also hits innates.** #11213 runs `RemoveAbilityFlags` on form
  change, which clears `unburdenActive` with the old chosen ability. An innate Unburden (Mega Sceptile,
  Mega Hawlucha) lost its boost on Mega Evolving. `TryBattleFormChange` now puts it back.
  Test: `test/fork/innate_unburden_mega.c`.
- **Fork code copied from an upstream function goes stale when upstream simplifies it.** #11175 removed
  the Speed Swap volatile and `B_MEGA_EVO_SPEED_SWAP`, which `src/fork/damage_preview.c` mirrored from
  `RecalcBattlerStats`. The compiler caught this one, because the symbols were gone.

The general shape: a clean merge proves nothing about behaviour. Budget for a full
`make check` plus a `UNUSED_ERROR=1 DEPRECATED_ERROR=1` build on every sync, and read
the upstream commit behind any test that changed state.

### When upstream moves the hook out from under a fork feature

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
