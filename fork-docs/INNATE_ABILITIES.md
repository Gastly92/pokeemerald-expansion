# Innate abilities — how to add one

Fork feature, gated by `FEATURE_INNATE_ABILITIES` (`include/config/feature.h`).
A species' *innate* abilities are always active **in addition to** its single
chosen ability. This doc is the extension playbook plus the record of exact
per-ability semantics (the [wiring reference](#per-ability-wiring-reference) at the
end). For a one-line-per-ability lookup table, see [`INNATE_LIST.md`](INNATE_LIST.md).

It's an **allowlist, grown one ability at a time**. Routing every "does this battler
have ability X?" check through `BattlerHasAbility()` would mean a conflict-prone sweep
of hundreds of upstream sites, so instead one ability's behavior is wired at a time and
species may only declare innates from that set. The allowlist is `sImplementedInnates[]`
in `test/fork/innate_abilities.c`, enforced by CI.

A request like *"add ability X as an innate for species A/B/C"* is therefore **data**
(always generic) plus **effect wiring** (depends on the kind of ability).

## The design principle: an innate is a *pure boon*

An innate should **only ever help its holder, never carry the real ability's
downside.** When the real ability is a clean upside (Regenerator, Sturdy), the innate
copies it 1:1. When it has a cost, the innate keeps the upside and drops the cost.
Suppression is unaffected: `IsInnateActive()` still suppresses the innate exactly like
the real ability, only the *effect* diverges. Worked examples:

- **Levitate**: a real Levitate forgoes field terrain and can't clear Toxic Spikes. The
  innate keeps the Ground/hazard immunity but stays grounded for those benefits
  (`IsBattlerGroundedForBenefit()`).
- **Unaware**: a real Unaware also ignores a foe's stat *drops*. The innate ignores only
  the foe's *boosts* (`InnateUnawareBoonStage()`).
- **Prankster**: a real Prankster's boosted status moves fail against Dark-types. The
  innate keeps the +1 priority but never sets `pranksterElevated`, the flag that block
  keys off.

**When you wire a new ability, ask "does the real ability ever hurt its user?"** If yes,
skip that branch and note the divergence in the ability's block below.

## Why some abilities are never wired (the `:x:` set)

> **An ability is `:x:` (never-an-innate) if and only if it is absent from
> `sImplementedInnates[]` in `test/fork/innate_abilities.c`.**

There is no third "pending" state. An ability is `:x:` when it isn't a pure boon, or
can't be identity-neutral, AI-tractable or determinism-safe. The buckets:

- **Identity / form / type-transform.** Innates are never copied, swapped or displayed as
  identity, and `-ate` abilities retype moves. Trace, Color Change, Forecast, Imposter,
  Illusion, Zen Mode, Stance Change, Schooling, Disguise, Power Construct, Multitype, RKS
  System, Protean, Libero, Mimicry, Battle Bond, Ice Face, Hunger Switch, Zero to Hero,
  Commander, As One (×2), Tera Shift/Shell/Teraform Zero, Embody Aspect (×4), Gulp
  Missile, Shields Down, Flower Gift, Refrigerate, Pixilate, Aerilate, Galvanize, Liquid
  Voice, Normalize, Dragonize, and the fork's Affinity family. Transformation abilities
  carry `cantBeCopied = TRUE` in `src/data/abilities.h` and no wired innate does, so check
  that flag before wiring anything.
  **Flower Gift** was briefly wired as a stat boost only and reverted: the bloom *is* the
  ability. Do not re-wire it. It is not a usable override pick either, since upstream gates
  it on `SPECIES_CHERRIM_SUNSHINE`.
- **Ability copy / swap / nullify.** Mummy, Wandering Spirit, Receiver, Power of Alchemy,
  Neutralizing Gas, Lingering Aroma, Synchronize.
- **Global-field / weather / terrain / auras.** They change the field for *everyone*.
  Drizzle, Sand Stream, Drought, Snow Warning, Electric/Psychic/Misty/Grassy Surge,
  Primordial Sea, Desolate Land, Delta Stream, Orichalcum Pulse, Hadron Engine, Cloud
  Nine, Air Lock, Dark Aura, Fairy Aura, Vessel/Sword/Tablets/Beads of Ruin, and the
  fork's Escalate and Halo. **Aura Break** too: it only reverses Dark and Fairy Aura,
  which are themselves `:x:`, so it would be dead code.
- **Pure drawback.** Truant, Slow Start, Defeatist, Stall, Klutz, Gorilla Tactics,
  Mycelium Might.
- **Double-edged (upside welded to downside).** Simple, Contrary, Moody, Fluffy, Anger
  Shell, Dry Skin, Rivalry, Hustle (Atk +50% against a **+1 PP tax on the user's physical
  moves**, which is what `DETERMINISTIC_ACCURACY_EVASION` turns its accuracy cut into),
  Weak Armor, Perish Body (without the self-faint it is a bespoke auto-KO).
  **No Guard** is here for a fork-specific reason: "the foe never misses either" costs
  nothing where nothing misses, and on the PP axis it is a pure boon. What stays welded on
  is that it also zeroes the holder's *own* evasion taxes and lets foes hit through its
  Fly / Dig / Dive / Bounce / Phantom Force turns. It is fine as a **chosen** ability.
- **Non-volatile status on contact/hit.** Major statuses are mutually exclusive, so an
  innate Static could paralyse a target you wanted to Toxic. Static, Flame Body, Poison
  Point, Poison Touch, Poison Puppeteer, Spicy Spray. Cute Charm is wired because
  infatuation is volatile. **Toxic Chain** is the one exception wired as-is, by maintainer
  decision, for its canon carriers only ([why it is not a precedent](#ability_toxic_chain)).
  **Effect Spore** is the precedent for the rest: the fork
  [re-specced it](#ability_effect_spore) so the disqualifying half is gone, *then* wired it.
- **On-hit field / hazard setters.** Sand Spit, Seed Sower, Toxic Debris, Cotton Down,
  Screen Cleaner, Curious Medicine.
- **Hidden immunity stacking.** A second immunity the opponent can't read; several are also
  staple override picks. Volt Absorb, Water Absorb, Flash Fire, Motor Drive, Lightning Rod,
  Storm Drain, Sap Sipper, Earth Eater, Well-Baked Body, Wind Rider, Bulletproof,
  Soundproof, Damp, Wonder Guard.
- **Forced self-switch.** Wimp Out, Emergency Exit.
- **Overworld / economy.** Innates never touch the overworld. Run Away, Honey Gather, Ball
  Fetch.
- **Ally-only niche.** Plus, Minus, Symbiosis, Costar.
- **Bespoke / signature-complex.** Parental Bond, Sheer Force, Solar Power.

**`:x:` is not always permanent.** An ability rejected only because its driver or its
clone didn't exist yet can be promoted once it does. First check it isn't load-bearing as
a chosen ability in overrides or frontier sets: promoting it forces the Step 3.5 sweep to
re-point every one of them.

## What the generic tooling already gives you (no per-ability work)

- **The species → innate table** (`src/fork/innate_abilities.c`): a variable-length list per
  species, read through `SpeciesHasInnate()` and `GetSpeciesInnate()`.
- **The trait predicate** `BattlerHasAbility(battler, ability)` (`src/battle_util.c`): TRUE
  for the chosen ability **or** an active innate.
- **Suppression parity** via `IsInnateActive()`: Gastro Acid, Neutralizing Gas, Mold Breaker
  (on breakable abilities), Ability Shield and not-on-field all behave as for a real slot.
- **Identity stays the chosen ability.** Trace, Skill Swap, Role Play, the pop-up and
  `RecordAbilityBattle` read only the primary slot (`GetBattlerAbility`). Do **not** change
  that. `RecordAbilityBattle` drops a call naming an innate, so an innate block can't
  overwrite what the AI learned about the chosen ability
  (`test/fork/ai_innate_ability_knowledge.c`).
- **Message text names the innate** (`ApplyInnateMessageAbilities()`): whenever
  `gLastUsedAbility` is an innate of the battler, it replaces the chosen ability in the
  `{B_*_ABILITY}` placeholders, so new innates need no message work.
  `gBattleScripting.abilityPopupOverwrite` can't be reused for text, because
  `BattleScript_AbilityPopUp` clears it before `printstring` runs.
- **Displays.** The summary screen and the INFO viewer iterate the whole innate list.

## Recipe: "add ability X as an innate for species A/B/C"

### Step 1 — add the data (always)

Give each species a row in `sSpeciesInnates[]` (`src/fork/innate_abilities.c`), written with
`INNATES(ABILITY_X, ABILITY_Y)`, in dex order and alphabetical by in-game ability name
(both CI-enforced; `.claude/skills/line-review/tools/inn.py` handles the ordering). A
species has **one** row: lookups return the first match, so extend the existing row.

**Who gets it:**

1. **Canon users (always).** Every species with X in any slot of its real ability data, so
   the signature survives whichever slot a build picks. CI enforces this for drafted
   species; a genuine contradiction goes in `sInnateCoverageExemptions[]`. Lookup is by
   **exact species with no base fallback**, so each form needs its own row. **Megas** mirror
   the base's list even when the Mega's own ability replaced X. **Grounded Megas are the
   exception**: omit what the Mega physically can't have (Mega Gengar drops Levitate, Mega
   Mewtwo X keeps only Pressure). Other formes get X only where their own data carries it.
2. **Flavor picks (optional).** Species strongly associated with the theme. Keep the set
   small and tight. "Canon only so far" in an ability's block means *no pick has been made
   yet*, not that it is closed: a later line review may add one that passes the flavor test
   in [`LINE_REVIEW.md`](LINE_REVIEW.md), and should update the note. The only closed
   category is structural: innates are **battle-only**, so an ability whose value is out of
   battle can't be handed out as flavor.

### Step 2 — put the ability on the allowlist

In the **same edit** as the species rows, add `ABILITY_X` to `sImplementedInnates[]` in
`test/fork/innate_abilities.c` (the most-forgotten line; a row without it is a guaranteed CI
red), and to the SCOPE list in `include/fork/innate_abilities.h`.

### Step 3 — wire the effect (the only per-ability work)

**Find *every* site.** `grep -n ABILITY_X src/` and wire each *effect* site (Unaware took
four). Skip pure *identity* reads (`RecordAbilityBattle`, the pop-up's identity,
`gAiLogicData->abilities[b]` as the displayed ability). Mark edits `// FORK: innate-aware`.

**Sweep the `DETERMINISTIC_*` surfaces** (`include/config/deterministic.h`). They reroute
mechanics through fork sites a vanilla-minded grep misses. If the ability touches accuracy,
evasion, secondary effects, flinches, crits, status chances or held-item procs, grep
`DETERMINISTIC` around each effect site:

- accuracy/evasion is a PP economy (`GetDeterministicMoveTargetPPTax`,
  `GetAccEvasionStageDelta`, and `CalculatePPWithBonus`'s accuracy-scaled max PP, which also
  skews naive PP expectations in tests);
- additional effects gate on super-effective/STAB instead of rolling;
- held-item procs fire once and are consumed only if they would land (the would-it-land
  mirrors in `battle_hold_effects.c`).

**Wire the AI's *effect* reads** (`grep src/battle_ai_*.c`). Anything inside the shared
`DamageContext` calc is already right for the AI. An *event* effect (Regenerator's switch-out
heal) or a *survival* effect with its own predictor (Sturdy's endure) is reasoned about in
dedicated helpers that read `gAiLogicData->abilities[b] == ABILITY_X`, and those need
wiring. Litmus test: *"if this mon's X were innate-only, would the AI here still do the
right thing?"* Use:

- `BattlerHasAbility(b, X)` for an on-field battler;
- `SpeciesHasInnate(species, X)` off-field, e.g. the `battle_ai_switch.c` simulations;
- `AI_IsInnateOnSide()` beside `AI_IsAbilityOnSide()` for a side-level check.

Never make `gAiLogicData->abilities[]` or `AI_DecideKnownAbilityForTurn` return an innate:
that array is the chosen *identity*.

Then, by ability class:

- **Passive trait at a single site.** Change `GetBattlerAbility(b) == ABILITY_X` to
  `BattlerHasAbility(b, ABILITY_X)`. Watch for the cached-local idiom
  (`enum Ability ability = GetBattlerAbility(b)`), where you add the check alongside.
- **Passive immunity / calc modifier.** Add an `IsInnateActive(battler, X)` clause (or
  `SpeciesHasInnate(species, X)` where there is no battle state) next to the existing test.
  **Levitate** is the full-parity checklist: type calcs, off-field AI, partner immunity in
  doubles, Sky Battle eligibility and Battle Dome rating. **Unaware** is the minimal one.
  If the effect shows a pop-up, set `gBattleScripting.abilityPopupOverwrite = ABILITY_X`,
  **only when the chosen ability differs**, so the real-ability path stays untouched
  (**Sturdy** is the model).
- **Silent on-event effect** (e.g. **Regenerator**). Add a `BattlerHasAbility` clause at the
  event site, guarded against double-applying. In `Cmd_switchoutabilities`, write party data
  **directly** with `SetMonData`: a second `BtlController_EmitSetMonData` would clobber the
  one a chosen ability already queued in the single `bufferA` slot.
- **Active ability with a script.** Reuse a **driver** in `src/fork/innate_abilities.c`. Each
  scans the innate list from a re-entrant per-battler cursor and delegates to the upstream
  `AbilityBattleEffects` case, so the script and pop-up come for free and several active
  innates fire in turn. Adding an ability is usually one line in its map:

  | Timing | Driver | Add the ability to |
  |---|---|---|
  | End of turn | `TryActivateInnateEndTurnEffects` | `IsActiveEndTurnInnate` |
  | Holder was hit | `TryActivateInnateOnHitEffects` | `IsActiveOnHitInnate` |
  | Holder hit / KO'd something | `TryActivateInnateOnHitAttackerEffects` | `IsActiveOnHitAttackerInnate` |
  | Holder took damage | `TryActivateInnateOnDamageEffects` | `IsActiveOnDamageInnate` |
  | Switch-in | `TryActivateInnateSwitchInEffects` | `SwitchInInnateAbilityEffect` |

  The switch-in driver hooks only `switchinevents` (battle intro, pivots, replacements,
  forced switches). The `switchinabilities` sites (Skill Swap, Tera, form change) are
  deliberately **not** hooked, so an innate never re-fires when the holder Mega Evolves. An
  ability that runs through a *different* switch-in case at a *different* phase (Unnerve,
  Hospitality) also needs a hook at that phase.

### Step 3.5 — free the frontier roster slots (NOT optional)

A frontier set that names X as its `.ability` is wasting its slot once the species has X
innately. **Run the grep, don't assume:** the pinch abilities alone freed 55 sets.

1. `grep -n ABILITY_X src/fork/frontier_extended_mons.c`.
2. For each hit, confirm the species now carries the innate, then replace the ability with a
   complementary one. (A pinch ability is not strictly redundant in the chosen slot, but the
   chosen version is the vanilla, non-latched one, so freeing it is still an upgrade.)
3. **The replacement must be a real slot for that species** (`CreateFacilityMon` silently
   falls back to slot 0 otherwise; CI checks this) and must be **never-an-innate**, see
   [Direction](#direction-innates-get-the-innate-capable-abilities-overrides-get-the-rest).
   Skip drawback abilities such as Durant's Truant.
4. **Where the species has nothing legal to name**, add a row to
   `src/fork/species_ability_overrides.c` on an empty or innate-redundant slot, then name
   that. A species whose only ability is now innate still takes the innate *plus* an override
   if it has a frontier set.
5. The new ability may also invalidate overrides or sets on species that *don't* carry it:
   run the gate under Direction and repoint what it names.

The override table is gated by `FEATURE_INNATE_ABILITIES`, which tests force off, so
upstream tests always see vanilla slots. Only fork tests that opt in can observe a
repurposed slot.

### Step 4 — test it

Add cases to `test/fork/innate_abilities.c` with `WITH_CONFIG(FEATURE_INNATE_ABILITIES,
TRUE)`. Cover: the effect fires; it does **not** with the feature off; suppression (Gastro
Acid / Mold Breaker) and Trace/identity behave like the real ability; and **one test per
`DETERMINISTIC_*` surface the ability touches**, since the game ships with those on.

```bash
make -j$(nproc) check TESTS="FEATURE_INNATE_ABILITIES"
```

Run the **full** `make check` before pushing if Step 3 touched a shared battle file.

### Step 5 — update the indexes

- **`INNATE_LIST.md`**: add the ability's row (one-line effect, ◆ for a pure-boon
  divergence, → link to its block here) and bump the count.
- **This doc**: add its `###` block to the [wiring reference](#per-ability-wiring-reference).
- **`FORK.md`**: only if the innate row's summary or known limitations change.

## Direction: innates get the innate-capable abilities, overrides get the rest

> **If an ability can be an innate, it is given as an innate. The single observable
> ability slot is spent on something that can only ever be observable — a
> never-an-innate (`:x:`) pick.**

So an innate-capable ability is never a legal override or chosen `.ability`, *even on a
species that does not carry it*. Naming one wastes the slot's only purpose, and it collapses
into a duplicate the day that species gets the ability innately. The whole override table and
roster conform, and CI keeps it that way:

```bash
make check TESTS="no ability override or frontier set names an innate-capable ability"
```

**The trap is the other direction:** wiring a new innate makes that ability innate-capable,
which can retroactively invalidate existing rows and sets. Re-run the test after every
allowlist addition. Line reviews follow the same rule
([`LINE_REVIEW.md`](LINE_REVIEW.md) Step 2).

## Reserved abilities: welded to one line, banned everywhere else

A **reserved** ability's whole design belongs to one line or family, so no override row may
name it, and a set or innate row may only for a species that has it in *vanilla*. This is
about identity, not mechanics, so the innate-capable gate doesn't catch it.

- **`ABILITY_ILLUSION`**: the Zorua/Zoroark line. The roster machinery assumes it:
  `IllusionMonRejectsSlot` (`src/fork/frontier_draft.c`) keeps the mon out of the last party
  slot, and the INFO viewer reads the disguise species.
- **`ABILITY_PROTOSYNTHESIS`** and **`ABILITY_QUARK_DRIVE`**: the ancient and future Paradox
  mons. Giving either to an ordinary species claims it is a Paradox form. Their carriers hold
  them as **innates**, and an override fills the freed slot
  ([details](#ability_protosynthesis--ability_quark_drive)).

To reserve another, add it to `sReservedAbilities[]` (`test/fork/innate_abilities.c`) and say
why in the header comment of `src/fork/species_ability_overrides.c`. The gate:

```bash
make check TESTS="Innate abilities: no ability override"   # this gate and the one above
```

## Contradicting abilities: the observable slot may not invert its own innates

`ABILITY_CONTRARY` inverts every stat change on its holder, so a species that carries it
observably turns its own self-stat-raising innates backwards (Moxie becomes Attack **−1** on
a KO). CI fails any species pairing an ability in `sStatInvertingAbilities[]` with an innate
in `sSelfStatRaisingInnates[]`:

```bash
make check TESTS="Innate abilities: no species' chosen ability inverts"
```

**Mega Staraptor sets the precedent:** it keeps its vanilla `CONTRARY` and drops the line's
`MOXIE`, because a fork innate should not erase a vanilla ability. This is the one allowed
exception to "a Mega carries its base's innates". Abilities that move a *foe's* stats
(Intimidate) are unaffected by Contrary, so they are not in the second array.

## Sheer Force and the KO-boost innates

Upstream's `MOVEEND_SHEER_FORCE` jumps straight to `MOVEEND_ITEMS_EFFECTS_ALL`, skipping the
Moxie step too, which upstream never notices because no species has both. With innates one
can (Spectrier with Sheer Force and innate Grim Neigh), and Moxie / Chilling Neigh / Grim
Neigh / Beast Boost are KO triggers Sheer Force should not suppress.
`RedirectSheerForceSkipToInnates()` detours the skip through
`MOVEEND_ABILITY_EFFECT_FOES_FAINTED_INNATE`, which then resumes it. Innate Magician, which
Sheer Force *does* suppress, is filtered there.

## Definition of Done (pre-push checklist)

- [ ] **Step 1**: rows added or extended, on every form.
- [ ] **Step 2**: `sImplementedInnates[]` and the SCOPE list updated.
- [ ] **Step 3**: every effect site wired, including the AI's effect reads and the
  `DETERMINISTIC_*` reroutes. New battle-state fields zero-init and reset per battle.
- [ ] **Step 3.5**: roster grep run, sets freed, the innate-capable gate re-run.
- [ ] **Step 4**: tests added, including `DETERMINISTIC_*` interactions; full `make check` if
  a shared battle file changed; ROM builds with `UNUSED_ERROR=1 DEPRECATED_ERROR=1`.
- [ ] **Step 5**: `INNATE_LIST.md` row and the block below.

## Per-ability wiring reference

The **source of truth for exact semantics**: what each innate does, where it is wired, its
deliberate divergences, its AI plumbing and its species *rule*. Grep for `### ABILITY_X`
rather than reading the whole list.

**True of every block unless it says otherwise:** the innate is a 1:1 copy of the real
ability; suppression matches it through `IsInnateActive()`; the pop-up is overwritten to the
innate only when the chosen ability differs; AI damage and speed prediction already account
for it through the shared calcs; and overworld reads stay on the chosen ability.

**Which species carry an ability is not listed here**, because a prose copy only drifts.
`sSpeciesInnates[]` is the record. Expect canon users plus flavor picks; a `**Species:**`
line appears only where there is a further rule. To see the carriers:

```bash
awk -v a=ABILITY_X '/^ *SPECIES_/{s=$1} $1==a"," || $1==a {sub(",","",s); print s}' src/fork/innate_abilities.c
```

### ABILITY_LEVITATE

Ground immunity, wired in `IsBattlerUngroundedByAbilityItemOrEffect` and the type-effectiveness
calc (`src/battle_util.c`).

**Divergence:** the innate still floats over Ground moves and entry hazards, but counts as grounded
for the *beneficial* ground interactions (field terrain, Toxic Spikes absorption) through
`IsBattlerGroundedForBenefit`. A real Levitate forgoes both. This is why terrain summoners (the
Tapus, Miraidon) and Poison floaters happily carry it.

**Species:** only those that hover or fly *by design*. Grounded, legged designs don't, even when
Psychic- or Ghost-flavored: base Clefable, Alakazam, Gardevoir (and its Mega), Elgyem, Beheeyem,
Cofagrigus, Gourgeist, Palkia (both formes), Giratina Altered (Origin floats), Solgaleo, Necrozma
Dusk Mane, Dhelmise, Xurkitree, Blacephalon and Regieleki. Where a Mega's design floats and the base
doesn't, the Mega alone keeps it (Mega Clefable's wings, Mega Alakazam). On a Flying-type it is not
redundant: it keeps the Ground immunity through Roost and Tera, and the grounding above hands it
terrain benefits a plain Flying-type never gets, so it is withheld from flyers whose design doesn't
call for it (Rayquaza and its Mega, Iron Jugulis). Altaria keeps it because Mega Altaria drops the
Flying type.

### ABILITY_REGENERATOR

Silently heals 1/3 max HP on switch-out (`Cmd_switchoutabilities`, `src/battle_script_commands.c`).
1:1 copy. The AI's Regenerator switch and pivot reads (`ShouldSwitchIfAbilityBenefit`, the bad-odds
and hazard-switchin checks, `ShouldPivot`) were wired by hand, since the heal is in no shared calc.

### ABILITY_UNAWARE

Ignores the foe's stat *boosts* in the damage and accuracy calcs: four sites in `src/battle_util.c`
(offensive and defensive stat stages, `GetTotalAccuracy`, `GetAccEvasionStageDelta`), each routed
through `InnateUnawareBoonStage()`.

**Divergence:** a real Unaware blanks the foe's stage in both directions, so it also ignores a
foe's *drop*. The innate keeps the drops, always the favorable half.

AI: the "don't boost against an Unaware foe" heuristics (`ShouldRaiseAnyStat`, the Belly Drum score,
`GetAllyStatChangeScore`, the Yawn stay-in check) credit it via `AI_IsInnateOnSide` / `IsInnateActive`.

**Species:** flavor picks are creatures too dull, dazed or asleep to notice the foe's buffs.

### ABILITY_STURDY

Endures a lethal hit at full HP (`B_STURDY >= GEN_5`, `GetAdjustedDamage`) and is immune to OHKO
moves (the OHKO accuracy gate, `src/battle_util.c`). 1:1 copy; messages and pop-up flow from the
existing `MOVE_RESULT_STURDIED` / `MOVE_RESULT_ONE_HIT_KO_STURDY` flags.

AI: survival reasoning is *not* in the shared damage calc, so `CanEndureHit`, the OHKO-move
avoidance, `BattlerHasMaxHPProtection` and the switch-in KO simulation each credit it by hand.

### ABILITY_NATURAL_CURE

Silently cures the holder's status1 on switch-out, beside Regenerator in `Cmd_switchoutabilities`.
1:1 copy.

**Pitfall:** like Regenerator there, it writes the party mon's data *directly* instead of queueing a
second `BtlController_EmitSetMonData`, which would clobber the single `bufferA` slot a chosen
ability (Slowking's Regenerator) may have used on the same switch-out.

AI: `ShouldSwitchForNaturalCure`, the Yawn switch (`ShouldSwitchIfBadlyStatused`) and the
burned/frostbitten force-switch scoring (`src/battle_ai_main.c`) credit it.

### ABILITY_PRANKSTER

+1 priority on status moves (`GetBattleMovePriority`, `src/battle_main.c`).

**Divergence:** a real Prankster sets `pranksterElevated`, which makes its boosted status moves fail
against Dark-types. The innate never sets that flag, so they still land.

AI: turn order is free; the doubles Psychic Terrain heuristic (`src/battle_ai_field_statuses.c`)
credits it through `AI_IsInnateOnSide()`.

**Species:** canon tricksters, plus a tight mischief flavor set.

### ABILITY_OVERGROW / ABILITY_BLAZE / ABILITY_TORRENT / ABILITY_SWARM

The pinch abilities: +50% to the matching type's moves at low HP, in an additive block of
`CalcAttackStat` (`src/battle_util.c`) beside the chosen-ability switch.

**Divergence:** the innate LATCHES. A real one only boosts while the holder is *currently* at or
below 1/3 HP, so any healing strips it. The innate sets the per-mon `reachedPinchHp` flag in
`gBattleStruct` the first time the holder is at or below 1/3 (checked each end of turn,
`src/battle_end_turn.c`) and keeps the boost for the rest of the battle.

**Pitfall:** the block is guarded `chosen != ABILITY_X`, so a mon running its real pinch ability
gets the vanilla, non-latched version.

### ABILITY_SWIFT_SWIM / ABILITY_CHLOROPHYLL / ABILITY_SAND_RUSH / ABILITY_SLUSH_RUSH

x2 Speed in rain / harsh sun / sandstorm / snow (`GetBattlerTotalSpeedStat`, `src/battle_main.c`).
1:1 copies. Sand Rush's sandstorm-chip immunity is mirrored at the end-turn site and in the AI's
`DoesBattlerTakeSandstormDamage` and `GetSwitchinWeatherImpact`. The AI's weather-setting heuristics
(`DoesAbilityBenefitFromWeather`, `DoesAbilityBenefitFromSunOrRain`) also credit an innate doubler.

**No species may set its own matching weather.** The doubler is priced on somebody spending a turn,
a slot or a teammate on the weather. A mon that also sets it on entry is at x2 Speed every battle,
for free. So no species may hold one of these alongside a chosen ability (real slot or
`species_ability_overrides.c` row) that sets the matching weather on switch-in: Drizzle / Primordial
Sea, Drought / Desolate Land / Orichalcum Pulse, Sand Stream, or Snow Warning. Pairing them *across*
a team is the intended weather play.

Which side gives way: where the fork granted the *setter*, repoint the override (Excadrill, Kingdra,
Bellossom). Where the setter is vanilla, drop the innate (Kyogre, Politoed, Vanilluxe). A species
whose speed-doubler is its own vanilla ability must keep the innate (coverage gate), so there the
override is the only lever.

### ABILITY_FILTER

-25% damage from super-effective moves (`GetDefenderAbilitiesModifier`, `src/battle_util.c`). 1:1
copy. Filter, Solid Rock and Prism Armor each guard only against themselves, so distinct ones stack
(0.75 x 0.75). The off-field switch-in damage prediction is deliberately unwired: a 25% cut is not a
KO-flipping immunity.

### ABILITY_PRESSURE

Foes spend 1 extra PP per move used against the holder: the deduction in `CancelerPPDeduction` and
the fork's deterministic PP-refund mirror in `src/battle_util.c`. 1:1 copy. It announces itself on
entry through the switch-in driver (`SwitchInInnateAbilityEffect()`).

**Species:** every canon user, **plus every species in the `TIER_LEGENDARY` and `TIER_MYTHICAL`
lists of `src/fork/species_tiers.c`** (not `TIER_PSEUDO`), a blanket buff for the legend-grade tiers.
`test/fork/innate_abilities.c` enforces it, so adding a species to either list means adding Pressure
to its `INNATES(...)` row.

### ABILITY_STENCH

10% flinch on a damaging hit; under `DETERMINISTIC_ABILITIES`, a guaranteed flinch on the holder's
first turn out. `TryStenchFlinch` runs as a pre-check beside the chosen-ability switch in
`ABILITYEFFECT_MOVE_END_ATTACKER` (`src/battle_util.c`). 1:1 copy, no pop-up.

- It doesn't stack with King's Rock: `TryKingsRock` (`src/battle_hold_effects.c`) bows out for a
  Stench holder, so the item isn't consumed.
- It sets the flinch via `SetMoveEffect`, so it bypasses `DETERMINISTIC_FLINCH`'s anti-lock cap, like
  the real ability, King's Rock and Fake Out.

**Species:** flavor picks are a tight foul-smelling set.

### ABILITY_BATTLE_ARMOR / ABILITY_SHELL_ARMOR

The holder is never critically hit (`CalcCritChanceStage` and `CalcCritChanceStageGen1`,
`src/battle_util.c`). 1:1 copies; the innate blocks silently. The AI's Laser Focus read credits
them; its per-move crit prediction does not (see [Super Luck](#ability_super_luck--ability_sniper--ability_merciless)).

**Species:** the theme is an actual armored shell or body.

### ABILITY_SPEED_BOOST

+1 Speed at the end of every turn. 1:1 copy, and the worked example for the end-turn driver
(`TryActivateInnateEndTurnEffects`; mechanics in the recipe above). AI: `CanLowerStat` and
`CanStatChange` know that lowering the holder's Speed is pointless.

### ABILITY_LIMBER

Cannot be paralyzed: the paralysis branch of `CanSetNonVolatileStatus`, the switch-in cure in
`TryImmunityAbilityHealStatus` (both `src/battle_util.c`), and the Battle Pike status room
(`DoesAbilityPreventStatus`, `src/battle_pike.c`). 1:1 copy, and the precedent for the other
status-immunity innates: when the innate blocks, reassign `abilityDef` and overwrite the pop-up.

**Species:** flavor picks are supple, coiling or boneless bodies.

### ABILITY_CUTE_CHARM

30% to infatuate an opposite-gender contact attacker; under `DETERMINISTIC_ABILITIES`, guaranteed
and regardless of gender. Fired by the on-hit driver (`IsActiveOnHitInnate`), which delegates to
`TryCuteCharmInfatuate`. 1:1 copy.

The driver runs *after* the chosen ability's contact reaction, so Pikachu (Static + innate Cute
Charm) resolves Static first. AI: `AI_DeterministicContactAbilityPunishes` credits it.

### ABILITY_OBLIVIOUS

Cannot be infatuated or Taunted (`B_OBLIVIOUS_TAUNT >= GEN_6`) and ignores Intimidate
(`B_UPDATED_INTIMIDATE >= GEN_8`). 1:1 copy, checked at many scattered sites: `Cmd_tryinfatuating`,
`HandleSetEffectAttract`, `HandleSetEffectTaunt`, `EFFECT_CAPTIVATE` and `IsIntimidateBlocked`
(`src/battle_stat_change.c`), the attacker check in Cute Charm, and the switch-in cure
(`TryImmunityAbilityHealStatus`).

AI: `AI_CanBeInfatuated`, `CanIntimidateLowerOpponentAtk` and the Cute Charm contact predictor credit
it. Taunt scoring doesn't model Oblivious even for the real ability.

### ABILITY_SAND_VEIL / ABILITY_SNOW_CLOAK

+25% evasion (a 0.8 accuracy modifier) in sandstorm / hail or snow, plus immunity to that weather's
chip damage. Sites: `GetTotalAccuracy`, its deterministic PP-tax mirror
`GetDeterministicMoveTargetPPTax`, and the end-turn chip damage. 1:1 copies.

AI: the sandstorm/hail chip predictors, `GetSwitchinWeatherImpact` and the weather-setting heuristic
(`DoesInnateBenefitFromWeather`) credit them; off-field accuracy prediction is unwired on purpose. The
overworld encounter-rate halving reads only the chosen ability, since innates are battle-only.

### ABILITY_COMPOUND_EYES / ABILITY_KEEN_EYE / ABILITY_ILLUMINATE

Under `DETERMINISTIC_ACCURACY_EVASION` accuracy never decides hit or miss; stages are a per-use PP
economy. There:

- All three ignore the target's evasion, so the holder is never PP-taxed by an evasive foe (Compound
  Eyes' real +30% accuracy is repurposed to match). Sites: `GetTotalAccuracy` and
  `GetAccEvasionStageDelta` (`src/battle_util.c`). **Divergence:** the innate ignores only an evasion
  *boost* and keeps a foe's *drop*. That boost guard also keeps the innate lookups off the common path
  the AI runs constantly.
- Keen Eye and Illuminate also block drops to the holder's own accuracy (`IsAbilityBlocked`,
  `src/battle_stat_change.c`). AI: `CanLowerStat` credits them.

Illuminate's battle effect exists only under `B_ILLUMINATE_EFFECT >= GEN_9` (the fork's default), so
every innate Illuminate clause mirrors that gate. The overworld held-item and encounter-rate reads are
deliberately untouched.

### ABILITY_INSOMNIA / ABILITY_VITAL_SPIRIT / ABILITY_SWEET_VEIL

The holder (for Sweet Veil, its whole side) cannot be put to sleep or made drowsy. One chokepoint
covers every sleep path and the AI: the `MOVE_EFFECT_SLEEP` case of `CanSetNonVolatileStatus`
(`src/battle_util.c`), with `IsInnateOnSide()` for Sweet Veil. Two extra sites: `HandleEndTurnYawn` and,
for Insomnia / Vital Spirit, the Battle Pike sleep room.

**Divergence:** a real one also blocks the holder's own Rest. The innate does not: the `EFFECT_REST`
gate and the Sweet Veil gate in `HandleSetEffectRest` stay chosen-ability-only.

**Pitfall:** for the same reason, the innate deliberately does *not* wire the switch-in self-cure in
`TryImmunityAbilityHealStatus`. That hook also fires after a move, so it would wake the holder from a
fresh Rest the same turn: a free, sleepless Recover.

**Species:** most of Alcremie's 60+ cosmetic forms have no row, to avoid bloating the table (Sweet
Veil is their slot-0 ability anyway).

### ABILITY_EARLY_BIRD

The sleep counter drops by 2 per turn (`CancelerAsleepOrFrozen`, `src/battle_move_resolution.c`, and
`BattlePalace_TryEscapeStatus`, `src/battle_util2.c`). 1:1 copy.

This is *halving*, not immunity: against `DETERMINISTIC_SLEEP_TURNS` (3) the holder still misses one
action. See the rationale on that `#define`. AI: `IsWakeupTurn`, the Rest-value heuristic and the Yawn
stay-in heuristic credit it.

### ABILITY_IMMUNITY / ABILITY_PASTEL_VEIL

The holder (for Pastel Veil, its whole side) cannot be poisoned: the poison and toxic cases of
`CanSetNonVolatileStatus`, the self-cure in `TryImmunityAbilityHealStatus`, and the Battle Pike poison
room. 1:1 copies. AI: `IsSwitchinTSpikesAffected` and the Toxic Spikes branch of
`GetSwitchinHazardsDamage` credit them.

Pastel Veil's switch-in *ally*-cure (`BattleScript_PastelVeilActivates`) rides the switch-in driver via
`SwitchInInnateAbilityEffect`, which runs before the self-cure. It keeps an upstream quirk: a holder
poisoned at the same time as its ally clears only its own poison.

**Species:** Zangoose carries Toxic Boost instead of its own Immunity; see
[the status boosts](#ability_guts--ability_marvel_scale--ability_quick_feet--ability_toxic_boost--ability_flare_boost).

### ABILITY_THICK_FAT

Halves Fire and Ice damage taken (`CalcAttackStat`, `src/battle_util.c`). 1:1 copy. Off-field switch-in
prediction is unwired, as for Filter.

### ABILITY_TECHNICIAN

+50% to moves of base power 60 or less (`CalcMoveBasePowerAfterModifiers`, `src/battle_util.c`). 1:1 copy.

### ABILITY_IRON_FIST / ABILITY_RECKLESS / ABILITY_STRONG_JAW / ABILITY_TOUGH_CLAWS / ABILITY_SHARPNESS / ABILITY_MEGA_LAUNCHER / ABILITY_STEELWORKER / ABILITY_STEELY_SPIRIT / ABILITY_ROCKY_PAYLOAD / ABILITY_SAND_FORCE / ABILITY_ANALYTIC / ABILITY_ADAPTABILITY / ABILITY_PUNK_ROCK / ABILITY_STAKEOUT

The offensive move-power boosters, all 1:1 copies: Iron Fist +20% punching, Reckless +20%
recoil/crash, Strong Jaw +50% biting, Tough Claws +30% contact, Sharpness +50% slicing, Mega Launcher
+50% pulse, Steelworker / Steely Spirit +50% Steel, Rocky Payload +50% Rock, Sand Force +30%
Ground/Rock/Steel in sandstorm, Analytic +30% when moving last, Adaptability STAB x2 instead of x1.5,
Punk Rock +30% sound, Stakeout x2 against a just-switched-in target.

Most sit in `CalcMoveBasePowerAfterModifiers` (`src/battle_util.c`); Stakeout and Rocky Payload are in
`CalcAttackStat`, Adaptability in `GetSameTypeAttackBonusModifier`. Extra sites:

- **Steely Spirit** also boosts an *ally's* Steel moves (the partner block of the same function).
- **Mega Launcher** also boosts Heal Pulse (`src/battle_set_effect.c`).
- **Adaptability** is also credited in the Terastal STAB calc (`GetTeraMultiplier`).
- **Sand Force** also grants sandstorm-chip immunity, mirrored at the end-turn site, the AI's sandstorm
  predictors and `DoesInnateBenefitFromWeather`.

AI: the "prefer a damaging move" nudge (Stakeout / Analytic) and the Conversion nudge (Adaptability) in
`src/battle_ai_main.c` credit the innates.

### ABILITY_SERENE_GRACE

Doubles the chance of the holder's additional effects (`CalcSecondaryEffectChance`,
`src/battle_util.c`), including King's Rock / Razor Fang flinches (`src/battle_hold_effects.c`,
`B_SERENE_GRACE_BOOST >= GEN_5`). 1:1 copy.

Under `DETERMINISTIC_ADDITIONAL_EFFECTS` it makes the effect *certain* with no extra wiring:
`RollAdditionalEffectChance` (`src/fork/deterministic_moves.c`) looks for a computed chance above the
move's base, not for the ability. AI: `ShouldTryToFlinch` and `IncreaseConfusionScore` credit it.

**Species:** flavor picks are graceful, elegant creatures.

### ABILITY_MULTISCALE / ABILITY_SOLID_ROCK / ABILITY_FUR_COAT / ABILITY_ICE_SCALES / ABILITY_HEATPROOF / ABILITY_FRIEND_GUARD / ABILITY_WATER_BUBBLE

The defensive damage reducers, all 1:1 copies wired as additive clauses in the damage calc
(`src/battle_util.c`):

- **Multiscale**: halves damage at full HP (`GetDefenderAbilitiesModifier`). AI:
  `BattlerHasMaxHPProtection` credits it.
- **Solid Rock**: -25% from super-effective hits, its own clause, so it stacks with Filter.
- **Fur Coat**: doubles Defense, gated on `usesDefStat`.
- **Ice Scales**: halves special damage.
- **Heatproof**: halves Fire damage, and burn damage in `HandleEndTurnBurn`. AI: `ShouldBurn` and
  `GetSwitchinStatusDamage` credit it.
- **Friend Guard**: -25% for the holder's ally (`GetDefenderPartnerAbilitiesModifier`). Like the real
  one, it doesn't reduce confusion self-hits.
- **Water Bubble**: the full ability, not just the Fire half: halves Fire damage, doubles the holder's
  Water moves (`CalcAttackStat`), and blocks burns (`CanSetNonVolatileStatus`).

### ABILITY_GUTS / ABILITY_MARVEL_SCALE / ABILITY_QUICK_FEET / ABILITY_TOXIC_BOOST / ABILITY_FLARE_BOOST

The status-conditional stat boosts, all 1:1 copies (`src/battle_util.c` unless noted):

- **Guts**: +50% physical Attack while statused (`CalcAttackStat`), and no burn cut to physical damage
  (`GetBurnOrFrostBiteModifier`).
- **Marvel Scale**: +50% Defense while statused, gated on `usesDefStat` (`CalcDefenseStat`).
- **Quick Feet**: +50% Speed while statused (`GetBattlerTotalSpeedStat`). It is also exempt from every
  paralysis penalty: the stock Speed drop, and under `DETERMINISTIC_PARALYSIS` the priority tax
  (`GetBattleMovePriority`) and the PP tax (`CancelerPPDeduction` and its AI mirror).
- **Toxic Boost / Flare Boost**: +50% physical power while poisoned / special power while burned
  (`CalcMoveBasePowerAfterModifiers`).

AI: `DoesBattlerBenefitFromAllVolatileStatus`, `ShouldPoison`, `ShouldBurn` and the poison/burn
harmlessness checks credit the innates, so the AI won't hand a holder the status it wants.

**Zangoose carries innate Toxic Boost instead of innate Immunity.** Its vanilla data has both, but they
contradict: Immunity blocks the poison Toxic Boost needs. Toxic Boost is what its sets are built on
(Toxic Orb + Facade). The general rule for two contradictory candidates is to keep the one that matches
how the species is actually used.

### ABILITY_SUPER_LUCK / ABILITY_SNIPER / ABILITY_MERCILESS

The crit modifiers, all 1:1 copies in `src/battle_util.c`. **Super Luck** (+1 crit stage) and
**Merciless** (auto-crits a poisoned target) are in `CalcCritChanceStage` and its Gen-1 twin; **Sniper**
(crits x2.25 instead of x1.5) is in `GetAttackerAbilitiesModifier`, gated on `isCrit`.

**AI, and a pitfall for any crit work:** the crit-chance calc runs per move and target every turn, in the
code `ai_thinking_time.c` caps. The innate reads are gated on the cached `ctx->innatesEnabled`, and
`ShouldCalcCritDamage` deliberately leaves it 0, so the AI's per-move crit prediction does *not* credit an
innate Super Luck, Merciless or Battle Armor. Crediting them blew the frame ceiling for negligible
accuracy: do **not** set the flag there. Real crit rolls set it and are unaffected, Sniper's damage boost
is still predicted, and the setup heuristics (Focus Energy, Laser Focus, Dire Hit, "poison the target")
are innate-aware.

### ABILITY_SHIELD_DUST / ABILITY_TINTED_LENS / ABILITY_SCRAPPY / ABILITY_WONDER_SKIN / ABILITY_TANGLED_FEET

All 1:1 copies:

- **Shield Dust** blocks additional effects used against the holder, at one chokepoint for every source
  (move secondaries, ability riders, Fling, item flinches): `IsMoveEffectBlockedByTarget`
  (`src/battle_util.c`). Under `DETERMINISTIC_HOLD_EFFECTS` the King's Rock would-it-land mirror
  (`src/battle_hold_effects.c`) also treats the holder as a non-landing flinch, so the item isn't
  consumed. It still blocks a secondary that `DETERMINISTIC_ADDITIONAL_EFFECTS` guarantees.
- **Tinted Lens**: x2 on not-very-effective moves (`GetAttackerAbilitiesModifier`).
- **Scrappy**: Normal/Fighting hit Ghosts (`MulByTypeEffectiveness`), plus Intimidate immunity
  (`IsIntimidateBlocked`, `src/battle_stat_change.c`).
- **Wonder Skin**: incoming status moves are capped at 50% accuracy (`GetTotalAccuracy`); under
  `DETERMINISTIC_ACCURACY_EVASION` they cost +1 PP instead (`GetDeterministicMoveTargetPPTax`).
- **Tangled Feet**: evasion doubled while confused (`GetTotalAccuracy`), or +1 PP on offensive moves
  against the holder.

AI: `IsAdditionalEffectBlocked`, `ShouldTryToFlinch`, the Dynamax flinch checker, `CanLowerStat` and
`AI_ShouldSetUpHazards` credit Shield Dust; the Foresight score and the Intimidate switch check credit Scrappy.

**Performance rules** learned here:

- Gate off-field `SpeciesHasInnate` reads on `GetConfig(FEATURE_INNATE_ABILITIES)`. Ungated, they
  credit innates that don't function with the feature off.
- Use the cached `ctx->innatesEnabled` in the damage calc, not `GetConfig()` per evaluation.
- `GetSpeciesInnateList` reads a lazily built `species → row + 1` array (0 = no innates), filled in one
  linear pass, so lookups are O(1). Don't go back to a sorted index: form constants sit at high species
  ids, so sorting the dex-ordered table grew quadratically and stalled the first lookup.
- `AI_FRAME_CEILING_*` in `ai_thinking_time.c` can tip by a frame just from the ROM-layout shift of new
  species rows. Bisect before assuming a regression.

### ABILITY_GALE_WINGS / ABILITY_TRIAGE

**Gale Wings**: +1 priority to Flying moves, at full HP only (`B_GALE_WINGS >= GEN_7`). **Triage**: +3
priority to healing moves. Both in `GetBattleMovePriority` (`src/battle_main.c`), 1:1 copies; the full-HP
gate is part of the ability, not a cost, so the innate honors it. AI: the doubles Psychic Terrain
heuristic credits both, as for Prankster.

### ABILITY_SURGE_SURFER / ABILITY_GRASS_PELT

**Surge Surfer**: Speed x2 on Electric Terrain (`GetBattlerTotalSpeedStat`), in the same `else if` chain as
Quick Feet, so a statused Quick Feet holder wins the chain, as upstream. **Grass Pelt**: Defense x1.5 on
Grassy Terrain (`CalcDefenseStat`). 1:1 copies. AI: `DoesInnateBenefitFromTerrain`
(`src/battle_ai_field_statuses.c`) makes the terrain-setting heuristic value them.

### ABILITY_HUGE_POWER / ABILITY_PURE_POWER

Doubles physical Attack (`CalcAttackStat`). 1:1 copies sharing one clause, skipped when the chosen ability
is *either* one, so chosen Huge Power + innate Pure Power still doubles only once.

### ABILITY_CLEAR_BODY / ABILITY_WHITE_SMOKE / ABILITY_HYPER_CUTTER / ABILITY_BIG_PECKS

Clear Body and White Smoke block any stat drop from another mon; Hyper Cutter protects Attack, Big Pecks
Defense. 1:1 copies. `GetInnateStatDropProtector()` returns the innate that would block a given drop (Keen
Eye / Illuminate included), used by `IsAbilityBlocked` (`src/battle_stat_change.c`) when the chosen ability
doesn't already block it. Primary and secondary drops both route through there, so no `DETERMINISTIC_*`
mirror is needed. AI: `CanLowerStat` and `CanIntimidateLowerOpponentAtk` credit them.

### ABILITY_DAZZLING / ABILITY_QUEENLY_MAJESTY / ABILITY_ARMOR_TAIL

Opponents cannot use increased-priority moves against the holder or its allies. 1:1 copies.
`GetBattlerDazzlingAbility(battler, chosenAbility)` returns the blocker, chosen or innate, and serves both
`CancelerPriorityBlock` (`src/battle_move_resolution.c`) and the AI's `Ai_IsPriorityBlocked`.

**Species:** kept very tight, since blocking priority against a whole side is potent.

### ABILITY_PROPELLER_TAIL / ABILITY_STALWART

The holder's moves ignore redirection. 1:1 copies, at three sites: `IsAffectedByFollowMe`, the Lightning
Rod / Storm Drain loop in `HandleMoveTargetRedirection` (both `src/battle_move_resolution.c`), and the Ally
Switch retarget in `AnimTask_AllySwitchDataSwap` (`src/battle_anim_effects_1.c`). AI:
`IsMoveRedirectionPrevented` credits them.

**Species:** canon only; ignoring redirection is abstract and potent in doubles.

### ABILITY_SHADOW_TAG / ABILITY_ARENA_TRAP / ABILITY_MAGNET_PULL

Opposing mons can't switch or flee: any foe (Shadow Tag, except a fellow Shadow Tag holder, chosen or
innate, under `B_SHADOW_TAG_ESCAPE >= GEN_4`), grounded foes (Arena Trap), Steel-types (Magnet Pull). 1:1
copies.

`GetBattlerEscapePreventionAbility(battler, trapper)` (`src/battle_util.c`) returns the specific trapping
ability; `IsAbilityPreventingEscape` loops over it, and the can't-switch party menu names the real trapper
from it. **Known limitation, wild battles only:** the RUN-button text and the wild Teleport pop-up read the
primary slot deep in the message system, so they still name the chosen ability.

AI: `CanBattlerConsiderSwitch` and `IsBattlerTrapped` bypass that chokepoint and carry their own innate
clauses. `AI_CanSwitchinAbilityTrapOpponent` takes a `trapperSpecies`, because a benched candidate has no
battler index (`SPECIES_NONE` for the Trace branch, which copies only the chosen ability). Overworld
encounter lures stay keyed to the chosen ability.

**Species:** trapping is potent, so a non-canon carrier needs a strong case.

### ABILITY_MAGMA_ARMOR / ABILITY_WATER_VEIL / ABILITY_OWN_TEMPO / ABILITY_INNER_FOCUS / ABILITY_LEAF_GUARD / ABILITY_OVERCOAT

The status-condition immunities, all 1:1 copies (`src/battle_util.c` unless noted):

- **Magma Armor** (freeze/frostbite), **Water Veil** (burn): `CanSetNonVolatileStatus`.
- **Own Tempo** (confusion): `CanBeConfused` and the AI's `AI_CanBeConfused`. The pop-up on a confusion
  move depends on [script `jumpifability` awareness](#script-jumpifability-innate-awareness).
- **Inner Focus** (flinch): `HandleSetEffectFlinch` (`src/battle_set_effect.c`) and the `DETERMINISTIC_HOLD_EFFECTS` King's
  Rock mirror (`src/battle_hold_effects.c`). AI: `ShouldTryToFlinch` and the reliable-flinch check.
- **Leaf Guard** (all non-volatile status in harsh sun): the single helper `IsLeafGuardProtected`
  (`src/battle_script_commands.c`), which also covers the Rest gate.
- **Overcoat** (powder moves, sandstorm/hail chip): `IsAffectedByPowderMove` and the end-turn chip site,
  plus the AI's weather predictors and powder-absorb switch. It is on the `Cmd_jumpifability` allowlist, or
  the block would print the Safety Goggles text.

Inner Focus and Own Tempo also ignore Intimidate (`IsIntimidateBlocked`, `src/battle_stat_change.c`).

**Switch-in cure:** `TryImmunityAbilityHealStatus` cures the matching status, ignoring Mold Breaker
(`IsInnateActiveIgnoreMoldBreaker`) as upstream does for the real ability: a status a Mold Breaker move
forced through is cured at that move's end.

**Species:** canon plus flavor (molten bodies for Magma Armor), with two contradiction carve-outs: Spinda
drops its own Own Tempo, since blocking confusion would switch off the Tangled Feet that is the dizzy
panda's identity, and Zangoose drops its own Immunity for
[Toxic Boost](#ability_guts--ability_marvel_scale--ability_quick_feet--ability_toxic_boost--ability_flare_boost).

### ABILITY_SUCTION_CUPS / ABILITY_GUARD_DOG

Both resist being forced out. 1:1 copies. Sites: `EFFECT_HIT_SWITCH_TARGET` (Dragon Tail, Circle Throw) and
`TryRedCard` in `src/battle_move_resolution.c`, and `HandleSetEffectRoar` (`src/battle_set_effect.c`). Against
a phaze, Guard Dog simply makes it fail; Suction Cups shows its anchor pop-up.

**Guard Dog** is also immune to Intimidate and gains +1 Attack from it instead (`IsIntimidateBlocked`). AI:
the Intimidate switch checks (`src/battle_ai_switch.c`) credit Guard Dog, and the Roar scoring credits
Suction Cups.

### ABILITY_ROCK_HEAD

No recoil from the holder's own moves (`EFFECT_RECOIL` / `EFFECT_CHLOROBLAST`,
`src/battle_move_resolution.c`). 1:1 copy, silent. AI: `AI_IsDamagedByRecoil` credits it.

### ABILITY_LONG_REACH

The holder's moves never make contact. 1:1 copy at the single chokepoint `IsMoveMakingContact`
(`src/battle_util.c`), so every contact-triggered effect is covered. AI: `AI_CompareDamagingMoves` and
`AI_MoveMakesContact` credit it.

### ABILITY_SKILL_LINK

Multistrike moves always hit the maximum number of times. 1:1 copy in `CancelerMultihitMoves` and
`ShouldSkipAccuracyCalcPastFirstHit` (`src/battle_move_resolution.c`). Under `DETERMINISTIC_MOVE_RESULTS` it
forces `DETERMINISTIC_MULTI_HIT_MAX_COUNT` and guarantees Population Bomb's loaded-dice count. The AI's
three hit-count predictions (`src/battle_ai_util.c`) credit it.

### ABILITY_INFILTRATOR

Ignores the foe's screens, Safeguard, Mist and Substitute: `GetDefenderAbilitiesModifier`,
`IsSafeguardProtected`, `IsMistProtected` (`src/battle_stat_change.c`) and the Substitute resolver in
`src/battle_script_commands.c`. 1:1 copy. The `OW_INFILTRATOR` encounter lure stays keyed to the chosen
ability. AI: the Mist check and the Substitute / Shed Tail scoring credit it.

### ABILITY_CORROSION

The holder can poison Poison- and Steel-types, at the type-immunity gate in `CanSetNonVolatileStatus`. 1:1 copy.

### ABILITY_STICKY_HOLD

The holder's item can't be stolen or removed. 1:1 copy, wired at each removal site: Knock Off, Thief/Covet
and the Pickpocket steal gate (`src/battle_move_resolution.c`), Trick, Incinerate, Bug Bite and Corrosive Gas
(`src/battle_set_effect.c`), and Magician (`src/battle_util.c`). `BattleScript_Pickpocket` also relies on
[script `jumpifability` awareness](#script-jumpifability-innate-awareness). The AI's item-removal and
item-swap scoring credits it.

### ABILITY_UNSEEN_FIST / ABILITY_PIERCING_DRILL

Contact moves hit through Protect (`IsBattlerProtected`, `src/battle_util.c`). Identical 1:1 copies. AI:
`AI_CanContactBypassProtect` credits both.

### ABILITY_HEAVY_METAL / ABILITY_LIGHT_METAL

Double / halve the holder's weight in the single weight calc `GetBattlerWeight` (`src/battle_util.c`). 1:1 copies.

**Species:** Duraludon and its Gigantamax have both in vanilla, but as simultaneous innates they cancel, so
they carry only the defensively useful Light Metal.

### ABILITY_RAIN_DISH / ABILITY_ICE_BODY / ABILITY_SHED_SKIN / ABILITY_HYDRATION / ABILITY_HEALER / ABILITY_HARVEST / ABILITY_CUD_CHEW / ABILITY_PICKUP / ABILITY_BAD_DREAMS

The end-of-turn effects, all 1:1 copies fired by the Speed Boost driver (`IsActiveEndTurnInnate`). Rain Dish
and Ice Body heal 1/16 in rain / snow or hail; Shed Skin self-cures and Healer cures an ally (30%, always
under `DETERMINISTIC_ABILITIES`); Hydration cures in rain; Harvest recovers a used Berry; Cud Chew re-eats
one; Pickup grabs an item consumed this turn; Bad Dreams chips sleeping or Comatose foes for 1/8.

Pitfalls:

- `Cmd_tryrecycleitem` decides whose item Pickup takes, so it must use `BattlerHasAbility`, or an innate
  Pickup fails on its own empty slot.
- Bad Dreams' script clears its pop-up only when it hits a target, so the innate overwrite is gated on
  `BadDreamsHasValidTarget`. Otherwise it leaks onto the next pop-up.
- The driver pins `gBattlerAbility = battler` before delegating; not every upstream case sets it, and an
  earlier Berry can leave it stale.

AI: the switch-in predictions (`GetSwitchinWeatherImpact`, `GetSwitchinStatusDamage`,
`GetSwitchinRecurringHealing`), the Rest reads, the sleep-switch check and the hail predictor credit the
healing and curing ones.

**Species:** Darkrai always has Bad Dreams as its chosen ability, so the dream-eating Munna line carries the
observable innate.

### ABILITY_POISON_HEAL

Heals 1/8 per turn while poisoned instead of taking damage. 1:1 copy. **Not** a driver innate: it *replaces*
the poison-damage step, so it is wired inside `HandleEndTurnPoison` (`src/battle_end_turn.c`). AI:
`GetPoisonDamage`, `ShouldPoison`, the poison-is-harmless score and the switch-in Toxic Spikes, healing and
status sims credit it.

### ABILITY_GLUTTONY / ABILITY_RIPEN / ABILITY_CHEEK_POUCH / ABILITY_UNBURDEN

The berry and item synergies, all 1:1 copies:

- **Gluttony**: pinch Berries at 1/2 HP instead of 1/4 (`HasEnoughHpToEatBerry`, `src/battle_util.c`).
- **Ripen**: doubles every Berry effect, at about eleven sites: `src/battle_hold_effects.c`, plus the
  resist-Berry cut in the shared damage calc. AI: the berry-KO modifier and the Recycle score credit it.
- **Cheek Pouch**: heals 1/3 max HP whenever the holder eats a Berry (`TryCheekPouch`,
  `src/battle_script_commands.c`).
- **Unburden**: doubles Speed once the held item is gone. Armed in `CheckSetUnburden` at every item-loss
  point, kept through a form change by `TryBattleFormChange`, applied in `GetBattlerTotalSpeedStat`.

### ABILITY_ROUGH_SKIN / ABILITY_IRON_BARBS / ABILITY_GOOEY / ABILITY_TANGLING_HAIR

Contact reactions, 1:1 copies: Rough Skin / Iron Barbs chip a contact attacker 1/8 max HP, Gooey /
Tangling Hair lower its Speed by 1. These introduced the **target-side on-hit driver** that most
other "when hit" innates reuse:

- **Driver:** `TryActivateInnateOnHitEffects(battler, *index, move)` (`src/fork/innate_abilities.c`)
  scans the holder's innates for one listed in `IsActiveOnHitInnate` and delegates to the upstream
  `ABILITYEFFECT_MOVE_END` case. `battler` is the holder that was hit; the case bodies read
  `gBattlerAttacker` as the contact-maker. Adding an on-hit innate is one line in `IsActiveOnHitInnate`.
- **Hook:** the `DAMAGED_EFFECTS_BLOCK_TARGET_ABILITY_INNATE` step, right after the chosen-ability step,
  dispatched by `MoveEndAbilitiesInnate` (`src/battle_move_resolution.c`). It holds the step while the driver
  returns TRUE, keeping the cursor (`eventState.moveEndInnateIndex`), then resets it. `MoveEndSetValues`
  also zeroes the cursor per strike.
- **Stench stays off that list.** It is an attacker-side reaction with its own inline precheck in
  `ABILITYEFFECT_MOVE_END_ATTACKER`, so listing it would fire it twice.
- **AI:** `AI_IsMoveEffectInMinus` and `CompareMoveEffects` credit an innate Rough Skin / Iron Barbs, so the
  AI still avoids contact. Gooey / Tangling Hair have no dedicated read.

**Species:** canon users, plus flavor picks. Megas mirror the base creature.

### ABILITY_AFTERMATH / ABILITY_INNARDS_OUT

On-faint retaliation, 1:1 copies on the on-hit driver. **Aftermath** chips the attacker 1/4 max HP when a
**contact** move KOs the holder (Damp still blocks it); **Innards Out** deals the attacker the exact HP the
holder lost, from **any** move.

These fire *after the holder has fainted*. That works because the move-end loop still reaches the innate
step on a just-fainted target, and `notOnField` is still FALSE during move-end, so `IsInnateActive()`
credits it. The AI doesn't reason about on-faint retaliation, chosen or innate.

**Species:** canon users, plus Aftermath flavor picks; Innards Out is canon only.

### ABILITY_STEAM_ENGINE / ABILITY_THERMAL_EXCHANGE / ABILITY_WIND_POWER

1:1 copies on the on-hit driver. **Steam Engine**: Speed +6 when hit by a Fire or Water move. **Thermal
Exchange**: Attack +1 when hit by a Fire move, plus burn immunity. **Wind Power**: charges the next
Electric move when hit by a wind move, or when Tailwind takes effect on its side.

- **Thermal Exchange's burn immunity** is a separate, non-driver effect: a clause in
  `CanSetNonVolatileStatus` plus a switch-in burn cure in `TryImmunityAbilityHealStatus`. It is breakable, so
  Mold Breaker can burn through it, and the cure then clears the burn at that move's end, as for the real ability.
- **Wind Power's Tailwind trigger** is a second site, `BS_TryWindRiderPower`
  (`src/battle_script_commands.c`). The innate clause sits in the `default` case so it can't double-fire
  beside the chosen Wind Power / Wind Rider cases.
- **AI:** `GetWindAbilityScore`, the switch-in Tailwind sim (`SetBattlerVolatilesForSwitchin`), and the
  doubles partner-fire scoring. For the last, an ally's innate is promoted into `scoringPartnerAbility`
  (`src/battle_ai_main.c`), which other partner-trigger innates reuse.

**Species:** canon users, plus flavor picks. Zapdos carries both Wind Power and Electromorphosis, so
`FEATURE_NO_DUPLICATE_CHARGE` keeps a damaging wind move from announcing its Charge twice.

### ABILITY_CURSED_BODY

When the holder takes damage from a move (contact not required), disables that move: 30%, or always under
`DETERMINISTIC_ABILITIES`. 1:1 copy on the on-hit driver. Aroma Veil on the attacker's side and Struggle are
still exempt. No AI read exists.

**Species:** canon users, plus a broad Ghost and curse flavor set. It is not a type-wide rule: Ghosts that
already have a full kit without it (e.g. Gholdengo, Lunala, Giratina) go without.

### ABILITY_PICKPOCKET / ABILITY_MAGICIAN / ABILITY_LIQUID_OOZE

1:1 copies, each wired differently:

- **Pickpocket** (steals a contact attacker's item when the holder has none) has its own upstream move-end
  step, `MoveEndPickpocket`, that already scans every battler. The innate is a clause there; putting it on
  the on-hit driver would double-fire.
- **Magician** (steals the item of a target it damaged when the holder has none) introduced the **attacker-side
  driver**: `TryActivateInnateOnHitAttackerEffects` -> `IsActiveOnHitAttackerInnate`, delegating to
  `ABILITYEFFECT_MOVE_END_FOES_FAINTED` from the `MOVEEND_ABILITY_EFFECT_FOES_FAINTED_INNATE` step. It reuses
  the target-side `moveEndInnateIndex` cursor, which is safe only because that earlier step always resets it
  to 0 first. Adding another attacker-side innate is one line in `IsActiveOnHitAttackerInnate`.
- **Liquid Ooze** (HP-draining moves hurt the drainer) is a passive clause at each drain site: the damaging
  drain moves (`src/battle_set_effect.c`, `src/battle_move_resolution.c`), `SetUpLeechSeedDrain`
  (`src/fork/buff_leech_seed.c`, shared by the end-turn tick and the re-seed drain), and the non-`BUFF_LEECH_SEED` tick
  (`src/battle_end_turn.c`). Its drain-avoidance AI reads (`ShouldAbsorb`, `AI_IsMoveEffectInMinus`, the
  Leech Seed scoring) credit an innate.

**Species:** canon users, plus flavor picks.

### ABILITY_INTIMIDATE

On switch-in, lowers every opposing battler's Attack by 1. 1:1 copy. It introduced the **switch-in driver**:

- **Driver:** `TryActivateInnateSwitchInEffects` (`src/fork/innate_abilities.c`), re-entrant through a
  per-battler cursor (`eventState.switchInInnateIndex`). `SwitchInInnateAbilityEffect()` maps each switch-in
  innate to the upstream `ABILITYEFFECT_*` case that runs it, so adding one is one line there. Every
  reaction (Clear Body, Own Tempo, Defiant, Rattled, Adrenaline Orb, ...) follows from the upstream case.
- **Hook:** `FIRST_EVENT_BLOCK_GENERAL_ABILITIES_INNATE` (`src/battle_switch_in.c`), inside the
  `switchinevents` state machine that every normal switch-in uses.
- **The `switchinabilities` sites (ability swap, Tera, form change) are deliberately not hooked.** An innate is
  species-bound, so it must not re-fire when a foe uses Skill Swap or the holder Mega Evolves.
- The driver pins `gBattlerAbility = battler` so the pop-up lands on the holder, and skips an innate equal to
  the chosen ability, so a chosen Intimidate drops the foe once.

**AI:** the switch-in stat sim (`SetBattlerStatStagesForSwitchin`, off-field, so keyed on
`SpeciesHasInnate`), the Intimidate-cycling heuristic (`ShouldSwitchIfAbilityBenefit` ->
`ShouldSwitchIfIntimidateBenefit`), and the foe-Intimidate free-switch timing read. The ability-*value*
scorer in `battle_ai_util.c` stays keyed to the chosen ability: it scores *acquiring* an ability.

**Species:** canon users, plus flavor picks.

### ABILITY_ANTICIPATION / ABILITY_FOREWARN / ABILITY_FRISK

Switch-in information reveals, 1:1 copies on the switch-in driver. **Anticipation** warns if a foe knows a
super-effective or OHKO move, **Forewarn** reveals one of a foe's strongest moves, **Frisk** reveals the foes'
held items. No AI wiring: they change nothing the switch-in sim models.

**Species:** canon users, plus flavor picks.

### ABILITY_DOWNLOAD / ABILITY_SUPERSWEET_SYRUP

Switch-in stat changes, 1:1 copies on the switch-in driver. **Download** raises Attack or Sp. Atk, whichever
hits the foes' weaker defense (`GetDownloadStat`). **Supersweet Syrup** lowers every foe's evasiveness by 1,
**once per battle**, tracked per party mon (`GetBattlerPartyState(battler)->supersweetSyrup`) so it survives
switching out.

**AI:** `SetBattlerStatStagesForSwitchin` mirrors both for an innate holder via `SpeciesHasInnate`
(respecting the target's Contrary / Defiant / Competitive), and the Eject Pack free-switch timing read
credits an innate Supersweet Syrup foe.

**Species:** canon users only.

### ABILITY_UNNERVE / ABILITY_HOSPITALITY

**Unnerve** denies foes their Berries; **Hospitality** heals the ally 1/4 max HP on switch-in. 1:1 copies.

- **They run at different switch-in phases.** Their effects live in `ABILITYEFFECT_UNNERVE` and
  `ABILITYEFFECT_DEPENDS_ON_ALLY`, not `ABILITYEFFECT_ON_SWITCHIN`. So the driver takes an `abilityEffect`
  parameter, and each phase has its own hook after its chosen-ability counterpart:
  `SWITCH_IN_EVENTS_UNNERVE_INNATE` and `SECOND_EVENT_ABILITIES_INNATE` (`src/battle_switch_in.c`). These two
  hooks fire once and advance; they don't use the re-entrant cursor.
- **Unnerve's switch-in message is cosmetic.** The real gate is `IsUnnerveAbilityOnOpposingSide`
  (`src/battle_util.c`), read at every Berry-eat site, and that is where the innate is credited.
- **AI:** `GetSwitchinSingleUseItemHealing` credits an innate Unnerve. Hospitality needs nothing.

**Species:** canon users, plus flavor picks.

### ABILITY_DEFIANT / ABILITY_COMPETITIVE

When a foe lowers one of the holder's stats, **Defiant** raises Attack by 2 and **Competitive** Sp. Atk by 2.
1:1 copies.

Both hook the native command `BS_TryDefiantRattled` (`src/battle_script_commands.c`) directly, not a driver.
It runs from the shared stat-drop message script, so Intimidate (chosen or innate) and Sticky Web trigger it
too. An innate is credited only when the chosen ability isn't itself reactive (Defiant / Competitive /
Rattled). `TryPlayStatChangeAnimation` (`src/battle_stat_change.c`) is also innate-aware, so the holder doesn't
flash a down arrow before the raise.

**AI:** `IncreaseStatDownScore` and `ShouldSwitchIfIntimidateBenefit`. The ability-value scorer stays
chosen-only, as for Intimidate.

**Species:** canon users, plus flavor picks.

### ABILITY_JUSTIFIED / ABILITY_STAMINA / ABILITY_WATER_COMPACTION / ABILITY_ANGER_POINT

1:1 copies on the on-hit driver. **Justified**: Attack +1 when hit by a Dark move. **Stamina**: Defense +1 on
any hit. **Water Compaction**: Defense +2 when hit by a Water move. **Anger Point**: maxes Attack when hit by a
critical hit.

**AI:** a pre-switch clause in `AI_CheckBadMove` avoids feeding an innate Justified foe (upstream lists only
Justified and Rattled there). The `scoringPartnerAbility` promotion covers an innate Justified / Water
Compaction / Anger Point ally, and the self always-crit read and `ShouldBeatUpForJustified` credit an innate.

**Species:** canon users, plus flavor picks; Water Compaction is canon only.

### ABILITY_RATTLED / ABILITY_STEADFAST

Speed +1 when frightened. 1:1 copies.

- **Rattled** has two triggers: a Dark / Ghost / Bug hit (on-hit driver), and a foe's Intimidate, through
  `BS_TryDefiantRattled`. The second is gated on `intimidateActivated` and `B_UPDATED_INTIMIDATE >= GEN_8`, so
  unlike Defiant it reacts **only** to Intimidate, not to any stat drop.
- **Steadfast** reacts to flinching, at `CancelerFlinch` (`src/battle_move_resolution.c`).

**AI (Rattled only):** the `AI_CheckBadMove` clause, the partner-fire promotion, and
`ShouldSwitchIfIntimidateBenefit` (a foe's innate Rattled turns our Intimidate into Speed for it).

**Species:** canon users, plus flavor picks. **Steadfast is dropped on the Riolu / Lucario line:** its innate
Inner Focus prevents flinching outright, so Steadfast could never trigger.

### ABILITY_MOXIE / ABILITY_BERSERK / ABILITY_SOUL_HEART

1:1 copies at three different sites:

- **Moxie** (Attack +1 per foe the holder's move KOs) uses the attacker-side driver. A double KO boosts twice.
- **Berserk** (Sp. Atk +1 when an attack drops HP from above 1/2 to 1/2 or less) runs from
  `ABILITYEFFECT_COLOR_CHANGE`, which upstream loops over *every* damaged battler, not from
  `ABILITYEFFECT_MOVE_END`. So it has its own **on-damage driver**, `TryActivateInnateOnDamageEffects` ->
  `IsActiveOnDamageInnate`, hooked from `MOVEEND_COLOR_CHANGE_INNATE` and looped the same way.
- **Soul-Heart** (Sp. Atk +1 whenever any Pokémon faints) is credited directly in `ABILITYEFFECT_ON_FAINT`
  (`src/battle_util.c`), which already loops over every battler.

**AI (Moxie only):** the Protect self-faint check and the sacrifice-the-ally spread scoring, through
`IsMoxieTypeInnateActive` (`src/fork/innate_abilities.c`), which covers every Moxie-type innate.

**Species:** canon users, plus flavor picks. Moxie never goes on a species that also has Speed Boost, innate
or real, since the pair is a free Dragon Dance every KO (gated by "no species has both Moxie and Speed Boost"
in `test/fork/innate_abilities.c`).

### ABILITY_BATTERY / ABILITY_POWER_SPOT / ABILITY_TELEPATHY / ABILITY_AROMA_VEIL / ABILITY_FLOWER_VEIL

Ally support, mostly for doubles. All 1:1 copies.

- **Battery / Power Spot** boost the partner's special moves / all moves ×1.3: clauses in the
  attacker-partner block of `CalcAttackStat`, beside Steely Spirit's.
- **Telepathy** dodges the partner's damaging moves, in the shared type-effectiveness calc
  (`src/battle_util.c`), which forces `gLastUsedAbility` to Telepathy so the message names it. The AI's Wide
  Guard heuristic credits an innate.
- **Aroma Veil** shields the whole side from infatuation, Taunt, Disable, Encore, Torment and Heal Block. It
  goes through `IsInnateOnSide()`, the innate companion to `IsAbilityOnSide()`, at each blocking site: Cute
  Charm and Cursed Body (`src/battle_util.c`), `Cmd_tryinfatuating`, and the `HandleSetEffect*` handlers in
  `src/battle_set_effect.c`. **Known gap:** `HandleSetEffectDisable` and `HandleSetEffectEncore` still check only
  the chosen ability, so an innate Aroma Veil doesn't block those two. AI: `AI_CanBeInfatuated`, a side-wide
  pre-check in `AI_CheckBadMove`, and the Encore-bait read, all via `AI_IsInnateOnSide`.
- **Flower Veil** protects Grass allies from non-volatile status (`IsFlowerVeilProtected`) and stat drops
  (`StatChange_IsFlowerVeilProtected`). The AI reads for both credit an innate.

**Species:** canon users, plus flavor picks; Power Spot is canon only. Aroma Veil's canon family is creatures
defined by an emitted scent, so its picks need one too. Venusaur is the model ("The flower's aroma soothes the
emotions of people"), final stage only: Ivysaur's bud hasn't bloomed yet.

### ABILITY_CHILLING_NEIGH / ABILITY_GRIM_NEIGH / ABILITY_ELECTROMORPHOSIS

1:1 clones of wired abilities. The **neighs** are Moxie on Attack / Sp. Atk: one line each in
`IsActiveOnHitAttackerInnate`, with AI through `IsMoxieTypeInnateActive`. **Electromorphosis** is Wind Power
without the wind-move gate (the upstream cases share a fall-through): one line in `IsActiveOnHitInnate`, and
no AI wiring, since Wind Power's reads are Tailwind-specific.

**Species:** the neighs are canon only (Glastrier, Spectrier); Electromorphosis adds electric flavor picks.

### ABILITY_TRANSISTOR / ABILITY_DRAGONS_MAW

Boost the holder's Electric / Dragon moves. 1:1 clauses in the innate block of `CalcAttackStat`, guarded so
the chosen ability never double-applies. Transistor follows `B_TRANSISTOR_BOOST` (×1.3 in Gen 9+, else ×1.5);
Dragon's Maw is ×1.5.

**Species:** the sole canon carriers, Regieleki and Regidrago. Both are excluded from the innate flavor sweep, with their holders fixed by a test in `test/fork/innate_abilities.c`.

### ABILITY_PRISM_ARMOR / ABILITY_SHADOW_SHIELD / ABILITY_NEUROFORCE / ABILITY_SUPREME_OVERLORD

1:1 copies in the shared damage calc:

- **Prism Armor** (-25% from super-effective hits) has its own clause in `GetDefenderAbilitiesModifier`, so it
  stacks with Filter / Solid Rock. **Shadow Shield** (half damage at full HP) shares Multiscale's clause, so
  those two don't stack. Neither is breakable, so Mold Breaker pierces an innate Solid Rock / Multiscale but
  not these.
- **Neuroforce** (super-effective hits ×1.25) sits in `GetAttackerAbilitiesModifier`.
- **Supreme Overlord** needs both halves: a `SwitchInInnateAbilityEffect` line so the switch-in driver latches
  `supremeOverlordCounter`, and a `CalcAttackStat` clause that reads it through `GetSupremeOverlordModifier`
  (×1.0 while the counter is 0).
- **AI:** the only dedicated read is the full-HP protection check (`BattlerHasMaxHPProtection`), for Shadow Shield.

**Species:** canon users only, with Necrozma's fused forms also carrying the ability of the legendary they absorbed.

### ABILITY_FULL_METAL_BODY / ABILITY_MINDS_EYE

1:1 copies. **Full Metal Body** is an unbreakable Clear Body: a clause in `GetInnateStatDropProtector`
(`src/battle_stat_change.c`), which Mold Breaker can't pierce. AI: `CanLowerStat` and
`CanIntimidateLowerOpponentAtk`.

**Mind's Eye** is Keen Eye + Scrappy, and breakable:

- It ignores evasion **boosts** only (pure boon, like the innate Keen Eye), in `GetTotalAccuracy` and in the PP
  economy's `GetAccEvasionStageDelta` (`src/fork/deterministic_moves.c`).
- Its accuracy can't be lowered (`GetInnateStatDropProtector`), and its Normal / Fighting moves hit Ghosts
  (`MulByTypeEffectiveness`).
- Unlike Scrappy it has **no Intimidate immunity**, so it is deliberately absent from those paths.
- AI: the accuracy branch of `CanLowerStat` and the `EFFECT_FORESIGHT` score.

**Species:** canon users, plus Necrozma Dusk Mane (its Solgaleo half) and one Mind's Eye flavor pick (Golduck).

### ABILITY_PURIFYING_SALT / ABILITY_GOOD_AS_GOLD

**Purifying Salt** is immune to every non-volatile status (the catch-all Comatose / Purifying Salt block in
`CanSetNonVolatileStatus`) and halves Ghost damage (beside the innate Thick Fat in `CalcAttackStat`).
**DIVERGENCE:** a real one blocks the holder's own Rest; the innate doesn't. The Rest gate
(`GetRestFailureScript`) stays chosen-only, as for Insomnia / Vital Spirit.

**Good as Gold** blocks incoming status moves, in `CanAbilityAbsorbMove`; field moves like Stealth Rock still
land. 1:1 copy. The AI reads that name the ability directly (stat-change prevention, Helping Hand partners)
credit an innate. **Balance:** a blanket immunity to Thunder Wave, Toxic, Spore, Leech Seed and stat-lowering
moves is very strong, so it is kept to Gholdengo alone, by test.

Both are breakable.

**Species:** canon only.

### ABILITY_INTREPID_SWORD / ABILITY_DAUNTLESS_SHIELD

Attack / Defense +1 the first time the holder enters battle. 1:1 copies on the switch-in driver. The
once-per-battle latch is per-party-mon state (`intrepidSwordBoost` / `dauntlessShieldBoost`), not
ability-keyed, so it works the same chosen or innate; before `GEN_9` in `B_INTREPID_SWORD` /
`B_DAUNTLESS_SHIELD` it re-fires every switch-in.

**AI:** `SetBattlerStatStagesForSwitchin` mirrors the boost for an innate. Like the real case, it doesn't model
the latch.

**Species:** canon only, both formes of each.

### ABILITY_BEAST_BOOST

Raises the holder's highest stat by 1 for each foe its move KOs. 1:1 copy: one line in
`IsActiveOnHitAttackerInnate`, with AI through `IsMoxieTypeInnateActive`.

**Species:** canon Ultra Beasts, plus one flavor pick: base Necrozma (code-named "UB Black").

### ABILITY_TERAVOLT / ABILITY_TURBOBLAZE

Mold Breaker clones: two more clauses in `IsMoldBreakerTypeAbility`, plus their own entry announcements. See
[`ABILITY_MOLD_BREAKER`](#ability_mold_breaker).

**Species:** canon only.

### ABILITY_MEGA_SOL

The holder's own moves treat the weather as harsh sun, whatever it really is. 1:1 copy of upstream's Mega
Meganium ability. One clause in `GetAttackerWeather` (`src/battle_util.c`) covers everything: Weather Ball,
Fire / Water power, Solar Beam's charge, Growth, Thunder / Hurricane accuracy, and the AI.

**Merge hazard.** The fork added a leading `enum BattlerId battler` parameter to upstream's
`GetAttackerWeather` and all of its ~15 callers. Resolve a conflict by taking upstream's line and re-adding
the battler argument; a new upstream caller fails to build until it passes one. The off-field party-menu Weather
Ball prediction (`src/battle_main.c`) has no battler, so it uses `SpeciesHasInnate` instead.

**Species:** Mega Meganium (the sole canon carrier), plus base Meganium so the innate is observable.

### ABILITY_QUICK_DRAW

The holder's moves have a 30% chance to go first in their priority bracket; under `DETERMINISTIC_ABILITIES`
they **always go first on its entry turn**, like Quick Claw. 1:1 copy.

- Both reads in `TryChangingTurnOrderEffects` (`src/battle_main.c`) use `BattlerHasAbility`; everything
  downstream keys off `gProtectStructs[b].quickDraw`. The determinism lives in `quickDrawRandom[b]`, rolled for
  every battler regardless of ability, so it needed no change.
- `CheckChangingTurnOrderEffects` overwrites both `gLastUsedAbility` and the pop-up, or the message would name
  the chosen ability.
- **AI:** `AI_WhoStrikesFirst` models it only under the deterministic config, since the 30% roll is unpredictable.

**Species:** the sole canon carrier, Galarian Slowbro. The Galarian Farfetch'd line once had it as a flavor
pick and a line review removed it: with one canon user it is a signature, tied to Slowbro's Shellder cannon. Do
not re-add it.

### ABILITY_COMATOSE

Immune to every non-volatile status, and counts as asleep for its **own** Snore / Sleep Talk.
**DELIBERATE DIVERGENCE:** a real Comatose is "always asleep", which also hurts it. The innate keeps the
boons and drops every cost.

- **Status immunity:** the catch-all block in `CanSetNonVolatileStatus`, shared with Purifying Salt.
- **Sleep moves:** the `EFFECT_SNORE` gate and `GetSleepTalkMove` (`src/battle_move_resolution.c`), plus their
  AI scores.
- **Cost sites left chosen-only on purpose:** double power from Hex and the like
  (`EFFECT_DOUBLE_POWER_ON_ARG_STATUS`), Nightmare, Dream Eater, Bad Dreams (including its script
  `jumpifability`, see [below](#script-jumpifability-innate-awareness)), and the "already asleep" Rest gate
  (`GetRestFailureScript`), so an innate holder can still Rest.
- **Announces itself** on entry ("is drowsing!") through the switch-in driver.
- **Not suppressible:** it is `cantBeSuppressed` and not breakable, so Gastro Acid, Neutralizing Gas and Mold
  Breaker never touch the innate, unlike the breakable Purifying Salt.
- **AI:** the Toxic Spikes switch-in prediction (`GetSwitchinHazardsDamage`) credits it via `SpeciesHasInnate`.

**Species:** Komala, plus Snorlax as a flavor pick.

### ABILITY_MAGIC_GUARD

Takes damage only from direct attacks. 1:1 copy, but it touches ~40 chip-damage sites.

- **Helper:** `IsAbilityOrInnateAndRecord()` (`src/battle_util.c`) is a drop-in for `IsAbilityAndRecord()` that
  also credits an innate, without recording it (the chosen slot stays the identity). Use it for any similar
  sweep.
- **Effect sites:** end-turn chip (`battle_end_turn.c`), held-item chip (`battle_hold_effects.c`), recoil and
  crash damage plus the Gen 4 paralysis quirk (`battle_move_resolution.c`), entry hazards
  (`battle_switch_in.c`), and contact recoil, Flame Burst splash, the `BUFF_LEECH_SEED` re-drain and Bad
  Dreams (`battle_util.c`, `battle_script_commands.c`). `grep MAGIC_GUARD` finds them all.
- **AI:** chip prevention is outside the shared damage calc, so the secondary-damage, recoil, weather, contact
  and status predictors, the switch-in sims, and `DoesInnateBenefitFromWeather` each credit an innate. In
  `AI_CheckBadMove` it is a clause before the ability switch, guarded so a chosen Magic Guard isn't counted twice.
- **Left chosen-only:** ability-transfer scoring (`BattlerBenefitsFromAbilityScore`), since innates are never
  copied.
- It is breakable, but most chip damage happens with no attacker's move in play, where Mold Breaker never
  applies.

**Species:** canon users, plus flavor picks (Mew, Unown).

### ABILITY_MOLD_BREAKER

The holder's moves ignore breakable abilities. 1:1 copy, and a single clause: the whole effect and every AI
read go through `IsMoldBreakerTypeAbility` (`src/battle_util.c`), which sets
`gBattleStruct->moldBreakerActive` once per move.

It announces itself on entry ("breaks the mold!") through the switch-in driver. The innate path deliberately
doesn't call `RecordAbilityBattle`, since an innate is never the mon's identity.

**Species:** canon users, plus flavor picks.

### ABILITY_OPPORTUNIST

Copies any stat boost an **opposing** battler gains. 1:1 copy, sharing Mirror Herb's plumbing. Two sites:

- `ChangeStatBuffs` (`src/battle_stat_change.c`) queues the boost and sets `activateOpportunist`. The
  `opportunistActivation` guard stops the holder mirroring its own copied gains.
- `ABILITYEFFECT_OPPORTUNIST` (`src/battle_util.c`) applies it. Every caller passes the **chosen** ability, so
  upstream's `switch (ability)` could never match an innate and was rewritten as an `IsInnateActive` guard.

**AI:** `ShouldRaiseAnyStat` and `GetAllyStatChangeScore` credit an innate through `AI_IsInnateOnSide`, so the
AI won't feed it boosts.

**Species:** Espathra, plus Hoopa as a legendary buff.

### ABILITY_MIRROR_ARMOR

Bounces a stat drop back at whoever caused it (Intimidate, Sticky Web, Parting Shot, ...). 1:1 copy, and
breakable. Three sites:

- `IsMirrorArmorReflected` (`src/battle_stat_change.c`) is the whole effect. The AI's stat-drop prediction runs
  the same function.
- `StatChangeMirrorArmor` (`src/battle_move_resolution.c`) pre-flags each holder hit by a spread stat-lowering
  move.
- The Gooey / Tangling Hair corner case (`src/battle_util.c`): the Speed drop on a Mirror Armor *attacker*
  reflects back at the Gooey holder.

**AI:** `ShouldSwitchIfIntimidateBenefit` credits an innate on both the foe and its partner.

**Species:** the sole canon carrier, Corviknight.

### ABILITY_MAGIC_BOUNCE

Reflects a bounceable status move (Toxic, Leech Seed, Taunt, hazards, ...) back at the user. 1:1 copy, and
breakable.

- `TryMagicBounce` (`src/battle_move_resolution.c`) is the one detection site; `MoveEndBouncedMove` then points
  the pop-up at the innate.
- `CanTargetBlockPranksterMove` (`src/battle_util.c`): a Dark-type holder *bounces* a Prankster-boosted status
  move instead of just being immune to it, and an innate keeps that precedence.
- **AI:** `AI_ShouldSetUpHazards`, and clauses before both ability switches (foe and partner) in
  `src/battle_ai_main.c`.

**Species:** canon users, plus flavor picks.

### ABILITY_DANCER

Immediately copies a dance move used by **any** battler, foe or ally, and still gets its own turn. 1:1 copy.
`MoveEndQueueDancer` (`src/battle_move_resolution.c`) flags the holder through the `activateDancer` volatile;
`TryDancer` (`src/battle_util.c`) runs the copy and points the pop-up at the innate. Not breakable, and the AI
has no Dancer reads.

**Species:** canon (the Oricorio forms), plus a tight flavor set of strongly dance-themed species.

### Script `jumpifability` innate-awareness

Some ability blocks are checked in a **battle script** with `jumpifability`, whose per-battler form reads only
the chosen slot. `Cmd_jumpifability` (`src/battle_script_commands.c`) credits an innate there **only for an
explicit allowlist**: Sticky Hold, Own Tempo and Overcoat. The side forms (`BS_ATTACKER_SIDE` /
`BS_TARGET_SIDE`) fall back to `IsInnateOnSide`.

**Why an allowlist.** The same command drives a cost site the
[innate Comatose](#ability_comatose) deliberately drops (Bad Dreams). Crediting any innate would silently bring
that cost back, so add an ability only when its scripted check is purely a boon to the holder.

### ABILITY_EFFECT_SPORE

Under `DETERMINISTIC_ABILITIES`, lowers a contact attacker's accuracy by 1 stage. 1:1 copy on the on-hit
driver.

**Promoted out of the [`:x:` set](#why-some-abilities-are-never-wired-the-x-set) by a re-spec.** The vanilla
poison / paralysis / sleep roll could block the holder's own status move; the fork's version applies no status,
so that objection is gone. **This is the pattern for the rest of that bucket:** re-spec the ability first, *then*
wire it.

- **It taxes PP, not hit chance.** `DETERMINISTIC_ACCURACY_EVASION` prices accuracy in the
  [PP economy](DETERMINISM.md#deterministic_accuracy_evasion): each stack costs the attacker 1 extra PP per move.
- Powder immunity still applies (Grass types, Overcoat, Safety Goggles).
- **AI:** `AI_DeterministicContactAbilityPunishes` (`src/fork/deterministic_moves.c`) credits an innate. Its
  `CanLowerStat` call has reversed roles, because the *defender* is the one lowering the stat.
- **Accepted limitation:** with `DETERMINISTIC_ABILITIES` off, the innate falls back to the vanilla status roll,
  which the `:x:` bucket excludes. The flag is never off in this fork; if it ever becomes switchable, narrow the
  innate first.

**Species:** every canon carrier (enforced by test), plus a tight flavor set of spore / powder / fungus identities, including the line-mates of canon carriers.

Deliberately **not** given it, and pinned by test: **Bellossom** (a dancer), the **Victreebel** line (a
carnivorous pitcher plant), the **Roselia** line (thorns and poison) and the **Cottonee** line (wind mischief;
Gossifleur / Eldegoss already cover the cotton niche).

### ABILITY_PROTOSYNTHESIS / ABILITY_QUARK_DRIVE

Raises the holder's highest stat (×1.3, Speed ×1.5) in harsh sunlight / Electric Terrain, or with Booster
Energy. 1:1 copies; a transformed battler never gets the boost.

**The only [reserved](#reserved-abilities-welded-to-one-line-banned-everywhere-else) innates:** the twenty canon
Paradox mons and nobody else, enforced by the reserved-ability test. Going innate frees each one's only real
slot, so each takes a never-an-innate override in slot 1 (`src/fork/species_ability_overrides.c`) that all of its
frontier sets name. With the feature off the overrides are off too, so those sets fall back to the real ability.

**Wiring.** Every site goes through `GetInnateParadoxAbility()` (`src/fork/innate_abilities.c`), which returns
`ABILITY_NONE` when the chosen ability already is one, so nothing double-applies:

- **Activation:** `TryActivateInnateParadoxOnField()`, called after the chosen-ability switch in the
  `ABILITYEFFECT_ON_WEATHER` / `ON_TERRAIN` cases, mirrors the upstream case.
- **Booster Energy:** `TryBoosterEnergy` and `BS_TryBoosterEnergy` use `GetBattlerParadoxAbility()`.
- **Stats:** clauses after the attack- and defense-stat ability switches, and in `GetBattlerTotalSpeedStat`
  (field check first: it is a hot AI path).
- **Field end:** `ResetParadoxWeatherStat` / `ResetParadoxTerrainStat`.
- **AI:** `DoesInnateBenefitFromWeather` / `DoesInnateBenefitFromTerrain`, the Utility Umbrella read, and
  `SetBattlerVolatilesForSwitchin`.

Tests: `test/fork/innate_paradox.c`.

### ABILITY_REKINDLE

Heals 1/4 max HP for each battler the holder knocks out with a move. Fork ability; definition and rationale in
[`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-rekindle). Wired as one line in `IsActiveOnHitAttackerInnate`,
the driver Moxie uses, calling `TryActivateRekindle()` (`src/fork/rekindle.c`). Under a chosen Sheer Force the KO
step is still reached, through `RedirectSheerForceSkipToInnates()`.

**Species: a "burning fire" flavor set**, picked by reading every Pokédex entry for fire that burns with the
creature's spirit or vitality: it flares in battle or anger, dims when they tire, or is fed by what they defeat.
Fire used only as a weapon or as heat doesn't qualify. Pairings with other sustain or KO innates (Moltres and
Ho-Oh's Regenerator, Skeledirge's Healer, Litleo and Pyroar's Moxie) are deliberate. Galarian Ponyta, Rapidash,
Moltres and Darmanitan are left out (not Fire-type).

### ABILITY_WILLPOWER

Stamina's Sp. Def twin: +1 Sp. Def each time the holder is hit by a move. Fork ability; see
[`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-willpower). Wired as one line in `IsActiveOnHitInnate`, calling
`TryActivateWillpower()` (`src/fork/willpower.c`).

**Species:** a "strong will" flavor set, picked by reading every Pokédex entry for mental resilience. Species
without it were left out on purpose, whether special walls (Mantine, Goodra) or Sylveon, which it was first
proposed for: Sylveon's entry is about lowering the *foe's* guard.

### ABILITY_PACIFY

Intimidate's Sp. Atk twin: each foe loses 1 Sp. Atk stage when the holder enters battle. Fork ability; see
[`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-pacify). Wired as one line in `SwitchInInnateAbilityEffect`,
calling `TryActivatePacify()` (`src/fork/pacify.c`).

**Species:** a "calming" flavor set, picked by reading every Pokédex entry for wording about weakening a foe's
hostility or fighting spirit. Entries that soothe *people* or allies rather than foes (Venusaur, Oinkologne,
Skeledirge) were left out on purpose.

### ABILITY_MYTHICAL

Doubles the holder's max HP while it is on the field, like Dynamax, and stacks with it. Fork ability,
innate-only; see [`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-mythical). Wired as one line in
`SwitchInInnateAbilityEffect`, calling `TryActivateMythical()` (`src/fork/mythical.c`). `cantBeSuppressed` and not
breakable, so Gastro Acid, Neutralizing Gas and Mold Breaker never touch it.

**Species: every `TIER_MYTHICAL` species** (gated by `test/fork/mythical.c`), plus the Mega, Primal,
Complete, Ultra and Active forms they take in battle.

### ABILITY_LEGENDARY

Mythical's twin: raises max HP by 50% instead of doubling it. Fork ability, innate-only; see
[`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-legendary). Wired exactly like Mythical, through the same
`TryActivateMythical()`.

**Species: every `TIER_LEGENDARY` species** (gated by `test/fork/legendary.c`), plus the Mega, Pirouette,
Gigantamax and Tera forms they take in battle.

### ABILITY_PSYBUBBLE

Survives one lethal hit at 1 HP on the holder's entry turn, from any HP. Fork ability; see
[`NEW_ABILITIES.md`](NEW_ABILITIES.md#case-study-psybubble). It hooks `GetAdjustedDamage()` directly, beside
Sturdy, and is breakable. It shares the entry-turn window with the deterministic Focus Band and closes it when it
fires, so the two never both save on the same entry. AI: `CanEndureHit`, `ShouldTryOHKO` and the switch-in
hits-to-KO simulation count it.

**Species:** a "psychic bubble" flavor set (no canon carriers): species whose design or Pokédex text has them
shielded by a bubble, shell or psychic barrier. Keep it tight: on a frail sweeper it is a guaranteed free turn,
and on a Regenerator carrier (Mew, the Solosis line) each switch-in brings a fresh save.

- **Mew**: often shown floating inside a bubble.
- **Solosis, Duosion, Reuniclus**: psychic cells "enveloped in a special liquid".
- **Mr. Mime** (mimed walls that "become real") and **Mime Jr.**, for the line.
- **Jirachi**: "a tough crystalline shell envelops the body to protect it from enemies".
- **Wyrdeer**: its orbs shine "when it is erecting invisible barriers".
- **Rellor, Rabsca**: a ball made "with psychic energy", with Rabsca's "true body" inside it.
- **Dottler**: "hiding in its shell … seems to have awakened its psychic powers". Blipbug and Orbeetle have no
  shell hook.
- **Cosmoem**: a Psychic "Protostar" sealed in a hard shell. Cosmog has no shell.

Left out on purpose: Galarian Mr. Mime (its barrier is ice, not psychic), Dewpider and Araquanid (a real bubble,
but Water, with canon Water Bubble), and Gardevoir (it protects its Trainer, not itself).

### ABILITY_VICTORY_STAR

Boosts the accuracy of the holder and its partner by 10%. An innate so Victini, whose only real ability it is,
can keep it and still run a second trait. It isn't a "global field" effect like the auras: it reaches only the
holder's own partner, never a foe, like Friend Guard and Power Spot.

1:1 copy at both accuracy sites, guarded so a chosen Victory Star never applies twice: `GetTotalAccuracy`, and
the PP economy's `GetAccEvasionStageDelta` (`src/fork/deterministic_moves.c`), where it is repurposed as "ignore
the target's evasion boosts" for the holder and a living partner.

**Species:** Victini only — the ability reads as its signature.

### ABILITY_TOXIC_CHAIN

Badly poisons the target of any damaging hit, contact or not: 30%, or every hit under `DETERMINISTIC_ABILITIES`.

**Not a pure boon, and wired anyway.** It belongs in the "non-volatile status on hit" bucket: an always-on bad
poison can feed a foe's Guts / Poison Heal / Toxic Boost / Marvel Scale / Quick Feet, bounce back off
Synchronize, and fill the status slot the holder's own status move wanted. The maintainer chose to wire it as-is
(Oct 2026) because every frontier set for all three carriers already ran it as the chosen ability, so the cost
was already being paid. **That reasoning only covers canon carriers whose sets already chose it.** Do not cite it
to wire Static, Poison Point or the rest of the bucket as-is, and give Toxic Chain no flavor picks.

**Wiring**, in two halves like upstream's:

- `MoveEndQueueDancerToxicChain` (`src/battle_move_resolution.c`) sets the target's `toxicChainActivates`, which
  also blocks the move's own non-volatile secondary.
- `TryInnateToxicChain` (`src/fork/innate_abilities.c`) applies the poison from
  `ABILITYEFFECT_MOVE_END_ATTACKER`. That step runs before the Sheer Force skip, so Okidogi's chosen Sheer Force
  doesn't suppress it.

Shield Dust and Covert Cloak block it. AI: `AI_DeterministicAbilityGuaranteesStatus`
(`src/fork/deterministic_moves.c`) credits the innate.

**Species:** the Loyal Three only (Okidogi, Munkidori, Fezandipiti).
