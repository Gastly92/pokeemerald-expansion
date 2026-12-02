# New abilities — how to add a custom ability

Fork feature (**no flag; always compiled**). We define our own abilities on top of
upstream's, give them real in-battle effects, and hand them to species — either through the
fork's [ability-override table](#step-5--give-a-species-the-ability) or a normal `gSpeciesInfo`
slot. This doc is the extension playbook; the in-code comments (`src/data/abilities.h`, the
hooks in `src/battle_util.c`, `src/fork/type_affinity.c`) stay the source of truth for exact
semantics.

The worked example throughout is the **Affinity** family — the fork's first custom ability
mechanic — whose members are **`Psychic Affinity`** (a latent Psychic type in battle, on
**Butterfree**) and **`Water Affinity`** (a latent Water type, on **Lugia**). The second member
cost four lines of engine code: the family's machinery is shared, so [adding
one](#adding-a-family-member) is a data change.

A second worked example, **`Halo`** (assigned to **Clefable**), is written up in its own
[case study](#case-study-halo) below. It is worth reading alongside Affinity because it shows
a different shape of effect: where an Affinity ability changes only its *holder*, Halo is an
**aura** whose effect applies to every battler on the field, and where Affinity pays for
itself with a type weakness, Halo pays for itself in **PP**.

A third, **`Rekindle`** (an innate of Charizard and other Fire lines), is the
exception to the design rule below: it has no downside and was built to be an
**innate**. See its [case study](#case-study-rekindle). A fourth, **`Willpower`**
(Stamina's Sp. Def twin, an innate of Azelf and the Medicham line), was built the same way; see its
[case study](#case-study-willpower). A fifth, **`Pacify`** (Intimidate's Sp. Atk twin, an innate of
Sylveon), followed; see its [case study](#case-study-pacify).

## Design first: is this an ability, or an innate?

Before writing any code, decide which fork mechanism you want — they are **opposites**, and
the choice is what makes the feature coherent:

- An **innate** ([`INNATE_ABILITIES.md`](INNATE_ABILITIES.md)) is a **pure boon** layered
  *on top of* a mon's chosen ability. It may only ever help its holder; if the real ability
  has a cost, the innate keeps the upside and **drops the cost**.
- A **custom ability** (this doc) is a mon's **single chosen ability**, so it can carry a
  genuine **downside**. An ability that is all upside could just be an innate; giving it a
  drawback is exactly what makes it interesting *as a chosen ability* and impossible *as an
  innate*.

So the sweet spot for a new custom ability is a **decent upside paired with a real
downside** — a trade the player opts into. An Affinity ability fits perfectly: gaining a
type brings that type's STAB and resistances **but also its weaknesses**. That built-in
downside disqualifies it as an innate, which conversely makes it a maximally **stable** pick
for the ability-override table — the innate sweeps that periodically re-point override
abilities never have to touch it (see the stability rule in
`src/fork/species_ability_overrides.c`).

**The exception: a new ability built to be an innate.** When no existing ability expresses the
pure boon you want for a line, define a new one and put it on the innate allowlist instead of an
override. It has to pass the innate gates ([`INNATE_ABILITIES.md`](INNATE_ABILITIES.md)) instead
of having a downside, and it gets both recipes: this doc's Steps 1-4 for the ability itself, and
the innate doc's Steps 2-5 for the allowlist, the driver hook and the species rows. Rekindle is
the worked example.

## Where custom ability ids live

Upstream's abilities run `0 … ABILITIES_COUNT_GEN9`. **The fork's own abilities live in a
separate block based at `FORK_ABILITY_BASE` (400)**, appended after that count in
`include/constants/abilities.h`, with matching `gAbilitiesInfo[]` rows in a block at the end
of `src/data/abilities.h`.

This used to be the opposite advice: the fork squatted on upstream's reserved numeric
placeholders (`ABILITY_314`, `ABILITY_317`) and on the next free slot, on the theory that it
kept `ABILITIES_COUNT` small. That was wrong. Upstream allocates **upward** and fills its own
placeholders, so every one of those ids was on a collision course — and in the 1.17.0 sync
`ABILITY_AURA_GUARD` took 319, one slot below us. Squatting bought a smaller `ABILITIES_COUNT`
and paid for it with a guaranteed conflict every single sync.

The block costs 2,212 bytes of zeroed ROM for the gap (28 bytes per `gAbilitiesInfo` entry ×
79 unused slots) and no RAM. That is the whole price, and it buys a region that upstream can
never reach into.

Two consequences worth knowing:

- **`gAbilitiesInfo[]` is sparse.** Entries between `ABILITIES_COUNT_GEN9` and the fork block
  are zeroed, so `.description` is `NULL` there. Anything that *iterates* the ability space
  (rather than indexing a known ability) must skip empty entries — `test/text.c` is the only
  place that does today.
- **`src/fork/fork_id_guards.c` watches the base.** `UpstreamAbilitiesReachedForkBlock` fails
  the build if upstream's run ever grows as far as `FORK_ABILITY_BASE`. If that fires, raise
  the base — never renumber back down into upstream's range.

## Recipe: "add ability X"

### Step 1 — declare the constant

In `include/constants/abilities.h`, **append to the fork block** at the end of the enum — never
into upstream's run, and never onto one of upstream's `ABILITY_NNN` placeholders:

```c
    ABILITY_HALO = FORK_ABILITY_BASE, // FORK: …
    ABILITY_PSYCHIC_AFFINITY,         // FORK: "Affinity" family — grants a latent 3rd type in battle.
    ABILITY_WATER_AFFINITY,           // FORK: …
    ABILITY_YOUR_NEW_ABILITY,         // FORK: … (add here)
```

The block must stay contiguous — `fork_id_guards.c` asserts it, because `ABILITIES_COUNT` has
to span all of it.

### Step 2 — add the data entry

In `src/data/abilities.h`, add the matching `[ABILITY_X] = { … }` initializer **to the fork
block at the end of the table**, with a `.name`, `.description`, and `.aiRating`. **Both strings go through `charmap.txt`** — stick to
ASCII punctuation (no em-dash `—`; see the charmap note in [`SCRIPTS.md`](agents/SCRIPTS.md)). Keep the description
to one short line (it renders in a small box). `aiRating` is a coarse team-building / switch
heuristic; if the effect lives in the shared damage/type calc (Step 3), the AI already sees the
real numbers, so this is only a tiebreaker.

### Step 3 — wire the effect (the part that varies)

How much work this is depends entirely on the *kind* of effect. The cheapest and most
AI-friendly effects hook a **single shared chokepoint** that the on-field AI already reuses,
so its predictions stay correct for free. Two examples of that pattern in the fork:

- **Damage multipliers** → `GetAttackerAbilitiesModifier` / `GetDefenderAbilitiesModifier`
  (inside `GetOtherModifiers`) in `src/battle_util.c`.
- **Type identity** → `GetBattlerTypes()` in `src/battle_util.c` — the one accessor that
  STAB, defensive matchups, `IS_BATTLER_OF_TYPE`, and the whole AI funnel through. This is
  what the Affinity family uses (see the [case study](#case-study-the-affinity-family) below),
  mirroring how `FEATURE_NEW_TYPES` injects at `GetSpeciesType()`.

Other effect kinds hook elsewhere — an attack-stat boost goes in the attacker stat-modifier
switch (near `ABILITY_SOLAR_POWER`/`HUSTLE`), a switch-in or end-turn effect is scripted
through the battle-script drivers (see the `ABILITYEFFECT_ON_SWITCHIN` switch), an on-contact
reaction hooks the contact-effect path, and so on. Grep an existing ability with the shape you
want and copy its hook site. Keep the fork logic in a `src/fork/` file and register it at the
smallest possible hook point in the upstream file (`FORK:`-tagged).

### Step 4 — test it

Add `test/battle/ability/<ability>.c`. A custom ability is a **real ability**, not gated by
any `FEATURE_*` flag, so a plain battle test works with **no `WITH_CONFIG`** (unlike innate /
new-type tests). `Ability(...)` force-assigns any ability even if it is not one of the species'
real slots (via `forcedAbilities`), so you can put it on a flavourful holder directly. Probe
the mechanic from each angle it touches — for Psychic Affinity that's the STAB it grants
(offense), the weakness it adds (defense), its suppression under Tera, and the switch-in
message. Run just this file:

```bash
make -j$(nproc) check TESTS="Psychic Affinity"
```

### Step 5 — give a species the ability

Two ways:

1. **Fork ability-override table** (preferred, conflict-free) — add a row to
   `src/fork/species_ability_overrides.c` so the species presents the ability in a chosen slot
   **without editing upstream `gSpeciesInfo`**. This is what Butterfree uses:

   ```c
   { // 0012
       // Butterfree's real abilities are both innate, so its empty slot 1 takes Psychic Affinity …
       SPECIES_BUTTERFREE, 1,
       ABILITY_PSYCHIC_AFFINITY
   },
   ```

   If the species is a Battle Factory / extended-roster mon, also set the matching `.ability`
   on its set in `src/fork/frontier_extended_mons.c` (and retool its moves to actually use the
   ability — for Butterfree, swapping in `MOVE_PSYCHIC` to cash in the new STAB). The roster
   legality test (`test/fork/frontier_extended_roster.c`) fails CI if a set's `.ability`
   doesn't resolve to a real slot through the override hook, so keep the two in sync:

   ```bash
   make -j$(nproc) check TESTS="Frontier extended roster"
   ```

2. **Stock `gSpeciesInfo` slot** — edit the species' `.abilities = { … }` in
   `src/data/pokemon/species_info/*.h` (how `ABILITY_MEGA_SOL` etc. are attached). Touches
   upstream-owned data, so reserve it for cases the override table can't express.

### Step 6 — update the index

Add/extend the row in [`FORK.md`](FORK.md) (which ability, its effect, which species carry it,
any limitation).

## Case study: the Affinity family

An **Affinity** ability grants its holder a **latent third type in battle** — the mon gets
that type's STAB and resistances, but also its weaknesses. It's the fork's answer to
"lean a species into a flavour type it isn't officially" (Butterfree → Psychic; Lugia →
Water).

**The engine already supports a third type.** `gBattleMons[battler].types[2]` is a real slot
(normally `TYPE_MYSTERY`), the same one the moves Trick-or-Treat and Forest's Curse write to.
The damage calc folds it into both STAB and the defensive matchup.

**One hook.** `src/fork/type_affinity.c` maps each Affinity ability to a type
(`GetAbilityAffinityType`) and injects it into an empty third slot (`TryApplyTypeAffinity`),
called from `GetBattlerTypes()`. Because every type-identity read funnels through that
accessor, the added type flows to STAB, matchups, `IS_BATTLER_OF_TYPE`, and the AI from that
single site. A switch-in case in the `ABILITYEFFECT_ON_SWITCHIN` handler announces it with an
ability popup + the message *"{mon}'s affinity awakened its latent {type} type!"*
(`STRINGID_TYPEAFFINITYAWAKENED`, `BattleScript_TypeAffinityActivates`).

**How it composes** (all handled by the one hook's placement + guards):

- **Terastal** — the Tera branch of `GetBattlerTypes` returns *before* the injection, so a
  Terastallized mon shows only its Tera type; the latent type returns when Tera ends.
- **`FEATURE_NEW_TYPES`** — independent slots: new-types rewrites the *base* types, Affinity
  fills the *third*. They stack.
- **Type-changing moves** (Trick-or-Treat, Soak, Reflect Type, Roost) — the injection only
  fills an **empty** third slot, so a move that writes `types[2]` keeps precedence.
- **Ability suppression** (Gastro Acid, Neutralizing Gas) — the type is read via
  `GetBattlerAbility`, so a suppressed Affinity ability drops its type too.
- **In-battle only** — like Trick-or-Treat, it changes battle types, not the Pokédex/summary.

### Adding a family member

Once the machinery exists a new member is a data change — this is exactly what
`Water Affinity` did:

1. New constant `ABILITY_WATER_AFFINITY` (Step 1) + data entry (Step 2).
2. One line in `GetAbilityAffinityType`: `case ABILITY_WATER_AFFINITY: return TYPE_WATER;`.
3. Fall the new ability into the family's shared `case` in the `ABILITYEFFECT_ON_SWITCHIN`
   switch, which reuses `BattleScript_TypeAffinityActivates` — the message template fills the
   type name from the ability, so it needs no new string.
4. Assign it (Step 5) and test it (Step 4). The family's composition rules (Tera suppression,
   an already-occupied third slot) are shared, so they're covered once for the family in
   `test/battle/ability/psychic_affinity.c`; a new member's own test only needs the angles
   that are specific to *its* type — for Water Affinity, the Water STAB it grants, the
   Electric weakness and the Ice resistance it adds, and its switch-in message.

**Picking holders.** An Affinity is a trade, so it should land on species whose flavour asks
for the type *and* whose learnset can cash the STAB — that's what makes the added weaknesses a
choice rather than a tax. Water Affinity's six holders are all sea-dwellers that aren't
officially Water: **Lugia** (guardian of the sea), **Masquerain** (Surskit loses its Water half
on evolution), **Beartic** (swims the frigid seas), **Dhelmise** (a sunken anchor in seaweed),
**Cursola** (coral) and **Cetitan** (a whale).

## Scope / known limitations

- **Effect must be wired by hand.** Unlike innates (an allowlist with shared drivers), a
  custom ability's behaviour only exists where you add a hook. An id with a data entry but no
  engine hook is inert (that's what the `-------` / "Unimplemented." placeholders are).
- **AI is automatic only for shared-chokepoint effects.** Type/damage effects placed in
  `GetBattlerTypes` / `GetOtherModifiers` are predicted for free; an effect elsewhere may need
  explicit AI handling to be valued correctly.
- **Affinity is in-battle only** by design (matches Trick-or-Treat) — the summary screen and
  Pokédex still show the species' normal types.

## Case study: Halo

**`Halo`** (`ABILITY_HALO`, on **Clefable**) is the fork's second custom ability, and it is
deliberately a different *shape* from Affinity — worth reading as a contrast.

> While a Halo holder is on the field, **no single hit may take more than
> `HALO_DAMAGE_CAP_PERCENT`% (40) of its target's max HP** — for *every* battler present, foes,
> allies and the holder alike. The holder alone pays for it: each move it uses costs
> `HALO_PP_TAX` (1) extra PP.

**It is an aura, not armour.** The cap keys off "is a Halo holder anywhere on the field", not
"is the target the holder", so it protects the holder's opponents too. This is what makes it
balanced enough to be interesting: the holder cannot use the cap to win a damage race, because
its own attacks are bounded by exactly the same ceiling.

**Why 40.** It is the same ceiling the fork already applies to (formerly one-hit-KO) OHKO moves
via `DETERMINISTIC_OHKO_MAX_HP_PERCENT`, so the number is not new to the engine. It also makes
the ability legible in one sentence: 40 × 2 < 100 but 40 × 3 > 100, so **a battler under a Halo
can never be knocked out in fewer than three hits**.

**Why the downside is PP.** A custom ability needs a real cost (see the design note at the top).
Two constraints picked this one:

- Clefable carries **innate Magic Guard**, so any cost expressed as recoil or chip damage would
  simply be erased. The cost had to be non-HP.
- This fork already prices two separate mechanics in PP — `DETERMINISTIC_PARALYSIS_PP_TAX` and
  the whole `DETERMINISTIC_ACCURACY_EVASION` PP economy — so PP is the fork's established
  currency for drawbacks rather than a bolted-on one.

At +1 PP the holder's effective PP is halved, which matters most where it should: a Gen-9
recovery move has 5 base PP (8 with PP Ups), so a Halo'd staller gets **4 heals, not 8**. The
cap stops it being burst down; the PP tax puts it on a clock.

**One hook each.** The clamp is the last step of `ApplyModifiersAfterDmgRoll()`
(`src/battle_util.c`), which both the live calc and the AI's simulation
(`AI_ApplyModifiersAfterDmgRoll`, `src/battle_ai_util.c`) funnel through — so the AI predicts
capped damage for free, exactly as Affinity gets correct AI type reads for free. The PP tax is
one clause in the existing `ppToDeduct` accumulator (`src/battle_move_resolution.c`), stacking
additively with Pressure and the paralysis tax. A switch-in popup + *"A halo appears above
{mon}!"* (`STRINGID_HALOAPPEARED`, `BattleScript_HaloActivates`) announces it.

**Deliberate exemptions — both are counterplay, not oversights:**

- **Fixed-damage moves** (Seismic Toss, Night Shade, Endeavor, Super Fang, Psywave) run through
  `DoFixedDamageMoveCalc()` and never reach the clamp.
- **The cap is per hit, not per turn**, because it lives in the per-hit calc. A multi-hit move
  (always 3 hits under `DETERMINISTIC_MOVE_RESULTS`, 5 with Skill Link / Loaded Dice) can take
  several caps' worth in one turn.

**Composition.** Gastro Acid / Neutralizing Gas put the aura out (the holder is resolved via
`GetBattlerAbility`); the cap is idempotent, so two holders on the field cannot stack it; and
the aura ends when the holder leaves the field, like Cloud Nine or Fairy Aura.

**Assignment: Mega Clefable and Wigglytuff.** Mega Clefable takes it on **all three**
`SPECIES_CLEFABLE_MEGA` slots (base Clefable is untouched and keeps its slot-1 Magic Bounce
override); **Wigglytuff** takes it on slot 0 alone, replacing a redundant Cute Charm.

The two are deliberately different shapes, and the contrast is the thing to understand. Mega
Clefable needs all three slots because of the transformation mechanic below; Wigglytuff has no
Mega, so one slot is enough and its Factory sets name Halo directly. That also makes Wigglytuff
the **first unconditional Halo** — Mega Clefable must win the one-gimmick-per-trainer slot to
get its aura, while Wigglytuff has it from turn one of every battle — and the first roster set
anywhere to actually select the ability. Weigh that before adding a third non-Mega holder.

This is worth understanding, because it is a pattern future abilities can reuse. Factory sets
are authored on the *base* species, so a Clefable set selects Magic Bounce (its only real,
non-innate slot — slots 0 and 2 are Cute Charm and Unaware, both innates, and a set may not
name an ability the species already has innately). On Mega Evolving, `abilityNum` is preserved
and re-resolved against the new species (`CopyMonAbilityAndTypesToBattleMon`), so whichever
slot the set picked lands on Halo — which is why **all three** Mega slots carry it. Nothing is
lost in the swap either: Magic Bounce is an *innate* on the Mega form, so a transformed
Clefable keeps it while gaining Halo as its chosen ability.

The trade-off is deliberate. On Clefable, Halo is **upside on transformation** rather than a
turn-one trait,
and under `FEATURE_FREE_GIMMICKS` a given mon often will not Mega (see the free-gimmicks note in
[`LINE_REVIEW.md`](LINE_REVIEW.md)). That is the cost of keeping the base form's identity
intact; in exchange the aura reads as something the creature *ascends* into. Note this is not
the same failure mode as an ability that is inert for a given moveset — when Halo does come up
it works regardless of what the set is holding or clicking.

Covered by `test/battle/ability/halo.c`.

**Halo is a shared ability, not a family** — it takes no parameter, so other gentle/"cute"
species (Togekiss, Comfey, Blissey, Audino, Sylveon, Alcremie) can simply be given the same
ability rather than a variant of it. Wigglytuff was the first such addition, via the Jigglypuff
line review.

## Case study: Rekindle

**`Rekindle`** (`ABILITY_REKINDLE`) is the fork's first ability designed to be an
**innate**: a pure boon with no downside.

> Each battler the holder knocks out with a move restores **1/4 of its max HP**
> (`REKINDLE_HEAL_FRACTION`). A double KO heals twice as much.

**Flavor.** It completes a set: Venusaur has an innate Regenerator and Blastoise an innate Rain
Dish, so with Rekindle on the Charmander line all three Kanto starters can heal through
an innate. The name is about fighting spirit, not fire, so it can go on non-Fire lines.

**Trigger.** It is Moxie's trigger with a heal in place of a stat boost. The
`ABILITYEFFECT_MOVE_END_FOES_FAINTED` case in `src/battle_util.c` calls
`TryActivateRekindle()` (`src/fork/rekindle.c`) with `NumFaintedBattlersByAttacker()`, so it
counts exactly what Moxie and Beast Boost count, the holder's own ally included. As an innate
it goes through the attacker-side on-hit driver (`IsActiveOnHitAttackerInnate`), which
delegates to that same case.

**It does not fire** at full HP, under Heal Block, or when the KO ends the battle. The heal is
based on the non-Dynamax max HP, like Rain Dish, and never overshoots max HP. There is no
randomness and no AI wiring yet.

**Script.** It reuses upstream's `BattleScript_AbilityHpHeal` (pop-up, heal animation, HP bar),
like Rain Dish. Like Moxie and the other HP-healing abilities, it has no message of its own;
the pop-up says what happened.

Covered by `test/fork/rekindle.c`. It is carried by a "burning fire" set of Fire lines; the list
and rationale are in [`INNATE_ABILITIES.md`](INNATE_ABILITIES.md#ability_rekindle).

## Case study: Willpower

**`Willpower`** (`ABILITY_WILLPOWER`) is the fork's second ability designed to be an
**innate**, and the Sp. Def twin of upstream's Stamina.

> Each time the holder is hit by a move, its **Sp. Def rises by 1 stage**.

**Flavor.** Stamina toughens the body; Willpower toughens the mind, the way Sp. Def is usually
framed as mental resilience. It goes only on species whose Pokédex text is about a strong will,
starting with Azelf, the "Willpower Pokémon"; a species that merely has the stats for it does not
qualify. The one exception is Landorus, the Forces of Nature member that holds the other two in
check (see its carrier note).

**Trigger.** Stamina's, word for word. The `ABILITYEFFECT_MOVE_END` case in `src/battle_util.c`
has an `ABILITY_WILLPOWER` arm right beside `ABILITY_STAMINA` that calls
`TryActivateWillpower()` (`src/fork/willpower.c`) with the same conditions: a move that
damaged the holder (not its Substitute), not the holder hitting itself, and room left below +6.
It fires on physical and special hits alike, and once per hit of a multi-hit move. As an innate
it goes through the on-hit driver (`IsActiveOnHitInnate`), which delegates to that same case.

**Script.** It reuses upstream's `BattleScript_AbilityStatChange`, like Stamina. There is no
randomness and no AI wiring, matching Stamina, which has no AI avoid-read upstream either.

Covered by `test/fork/willpower.c`. Its carriers are listed in
[`INNATE_ABILITIES.md`](INNATE_ABILITIES.md#ability_willpower).

## Case study: Pacify

**`Pacify`** (`ABILITY_PACIFY`) is the fork's third ability designed to be an **innate**, and
the Sp. Atk twin of upstream's Intimidate, which has no special counterpart in the main games.

> When the holder enters battle, every opposing battler's **Sp. Atk drops by 1 stage**.

**Flavor.** It calms the foe's will to fight. It was made for **Sylveon**, whose entry says its
feelers give off "an aura that weakens hostility in its prey".

**Why it can be an innate.** It touches foes only, so the holder's partner in doubles is never
affected. A foe's Defiant or Competitive can still answer it, which is the same trade the
innate Intimidate already makes.

**An ordinary stat drop, not an Intimidate.** The `ABILITYEFFECT_ON_SWITCHIN` case in
`src/battle_util.c` has an `ABILITY_PACIFY` arm beside Halo's that calls `TryActivatePacify()`
(`src/fork/pacify.c`). It queues Intimidate's loop with Sp. Atk in place of Attack and runs
upstream's `BattleScript_AbilityStatChange`, the script upstream's own comment recommends for
Intimidate-like abilities. So Clear Body, Clear Amulet, Mirror Armor, Contrary, Defiant and
Competitive react to it as to any drop, while the reactions upstream keys on Intimidate by name
(Rattled, Guard Dog, Adrenaline Orb, and the Gen 8 Inner Focus / Own Tempo / Oblivious / Scrappy
immunity) do not. As an innate it goes through the switch-in driver
(`SwitchInInnateAbilityEffect`), exactly like an innate Intimidate.

**No AI wiring yet.** The AI does not simulate the drop when it scores a switch-in, the way it
does for Intimidate, and does not switch out to re-trigger it. There is no randomness.

Covered by `test/fork/pacify.c`. Its carriers are listed in
[`INNATE_ABILITIES.md`](INNATE_ABILITIES.md#ability_pacify).

## Case study: Mythical

**`Mythical`** (`ABILITY_MYTHICAL`) is an **innate-only** ability carried by every species in the
fork's `TIER_MYTHICAL` band (`src/fork/species_tiers.c`): the restricted box legends and the strongest
Mythicals, which the Factory only ever fields as the Frontier Brain's one guaranteed mythical.

> When the holder enters battle its presence is announced ("{mon}'s mythical presence fills the
> battlefield!") and its **max HP doubles** while it stays on the field.

**It behaves like Dynamax's HP boost:**

- The HP fraction is kept: a mon entering at 60% stays at 60% of the doubled max.
- The boost is undone whenever the holder leaves the field (switch, U-turn, Baton Pass, Roar,
  Red Card, Eject items, faint) and at the end of battle, keeping the fraction and rounding up so a
  living mon never drops to 0. It is re-applied on every entry.
- It **stacks with Dynamax** multiplicatively, and survives Dynamax ending.
- Effects upstream scales off `GetNonDynamaxHP` / `GetNonDynamaxMaxHP` divide the boost back out,
  exactly as they do Dynamax's: residual damage and healing (Leftovers, hazards, weather, status),
  Super Fang, Endeavor, and the HP-fraction moves: Recover, Roost, Synthesis and the like heal half
  the *regular* max HP, and Substitute, Shed Tail and Belly Drum cost a fraction of it. Rest still
  heals to the full doubled max.
- Unlike Dynamax it gives no immunity to OHKO moves, weight-based moves or forced switching.

**Nothing can switch it off.** It is `cantBeSuppressed` and not `breakable`, so Gastro Acid,
Neutralizing Gas and Mold Breaker never reach it, and innates are never copied or swapped, so
Skill Swap, Role Play and Entrainment don't either. A transformed battler (Ditto, Imposter) never
gets the boost: the presence belongs to the species itself.

**Wiring.** `TryActivateMythical()` (`src/fork/mythical.c`) runs from the `ABILITYEFFECT_ON_SWITCHIN`
case. The boost is tracked per party slot in `gBattleStruct->mythicalHPBoosted`, so Ally Switch
can't misplace it. Undo happens in `Cmd_getswitchedmondata`, which every switch goes through while
the battler's party index still names the outgoing mon, plus `FaintClearSetData` and the end-of-battle
stat recalculation. `RecalcBattlerStats` (form changes, Mega Evolution, Primal Reversion) and
`UndoDynamax` re-double the max HP after `CalculateMonStats` rebuilds it.

**Carriers.** Every `TIER_MYTHICAL` species, enforced by `TEST("Mythical: every TIER_MYTHICAL
species carries the Mythical innate")`, plus the forms they take in battle (Mega Mewtwo X/Y, Mega
Rayquaza, Mega Darkrai, Mega Zygarde, Primal Kyogre/Groudon, Complete Zygarde, Ultra Necrozma, Active
Xerneas). A species that changes form on entry needs the innate on that form, or the switch-in check
never sees it.

**Regenerator.** The boost comes off at the start of `Cmd_switchoutabilities`, before Regenerator
heals, so a Mythical with Regenerator (Ho-Oh, Shaymin-Sky, Xerneas, Zygarde) still recovers a full
third of its regular max HP.

**AI.** The AI's switch-in simulations (`InitializeSwitchinCandidate`, and the predicted player
switch-in in `battle_ai_main.c`) copy a benched mon in at its party HP, which is never boosted.
`SimulateMythicalSwitchIn` doubles a would-be Mythical's simulated HP there, so "survives the hit" and
"hits to KO" see the real numbers, and `FreeRestoreBattleMons` clears it. The switch-in estimates for
weather, recurring healing and damage, and status damage now scale off `GetNonDynamaxMaxHP`, matching
what the battle really does.

**Known limit.** A level-up in the middle of battle rebuilds the max HP without the boost. The
Frontier has no Exp., so this is not wired.

Covered by `test/fork/mythical.c`.

## Case study: Legendary

**`Legendary`** (`ABILITY_LEGENDARY`) is Mythical's twin for the fork's `TIER_LEGENDARY` band: the
same innate-only HP boost, at **x1.5 instead of x2** ("{mon}'s legendary presence fills the
battlefield!"). Everything in the Mythical case study above applies unchanged (Dynamax stacking,
undo on leaving the field, nothing can suppress it, Regenerator, the AI's switch-in simulations).

**One engine.** Both run through `src/fork/mythical.c`: `TryActivateMythical()` picks the multiplier
from the ability that fired, and `gBattleStruct->legendaryHPBoosted` marks which boosted party slots
are x1.5. A boosted value is `floor(x * 3/2)` or `ceil(x * 3/2)`, and rounding `boosted * 2/3` to the
nearest gets `x` back exactly from either, so a switch-out returns the same HP and max HP the mon came
in with, even when the value is odd. On entry the boost uses that freedom to keep the healthbox's HP %:
flooring both values of an odd x1.5 can shift the fraction by a point (68% read 67%), so it rounds the
HP or max HP up instead where that keeps the %, and is the plain floor otherwise.

**Carriers.** Every `TIER_LEGENDARY` species, enforced by `TEST("Legendary: every TIER_LEGENDARY
species carries the Legendary innate")`, plus the forms they take in battle (Mega Latias/Latios,
Heatran, Diancie, Magearna and Zeraora, Pirouette Meloetta, Gigantamax Melmetal and Urshifu, the
four Tera Ogerpon, Terastal and Stellar Terapagos). No species carries both Legendary and Mythical.

**Zygarde.** Complete and Mega Zygarde carry Mythical, and a Power Construct Zygarde reaches
both mid-battle (Mega through free gimmicks). So the only Power Construct Zygarde is the
`TIER_MYTHICAL` 50% forme. The legendary-tier Zygarde-10% is the Aura Break forme, which never
changes shape. A 10% Power Construct would keep x1.5 through its first stay as Complete, then
come back in at x2.

Covered by `test/fork/legendary.c`.

## Case study: Psybubble

**`Psybubble`** (`ABILITY_PSYBUBBLE`) is a fork ability designed to be an **innate**,
crossing Sturdy with Focus Band.

> On the turn the holder enters the field, it survives **one** lethal hit with 1 HP, **from any HP**.

**Flavor.** A psychic bubble that shields the holder as it arrives and pops after one hit. Any
species whose design or Pokédex text fits that image can carry it, starting with **Mew**, which is
often shown floating inside a bubble. The name follows the games' "Psy-"
compounds (Psybeam, Psyshock).

**The window.** It uses `IsBattlersEntryTurn()`, the window `DETERMINISTIC_HOLD_EFFECTS` already
gives Focus Band. For a lead it is turn 1. For a chosen switch it is the switch turn itself, and for a
faint replacement it is the next turn. The window closes once any foe has acted while the holder is on
the field, so a faster foe hitting the holder's partner in doubles also closes it. The window is
tracked even when that config is off, so the ability works either way.

**Once per entry.** Enduring closes the window straight away. A multi-hit move's next strike, a
Parental Bond second hit, or a second attacker the same turn still KOs. A held Focus Band is never
spent on the same entry, since the ability triggers first and closes the band's window too. OHKO
moves and confusion self-hits go through the same endure, so it survives those as well.

**Wiring.** One `else if` in `GetAdjustedDamage()` (`src/battle_util.c`), right after Sturdy, calls
`HasPsybubbleProtection()` / `ActivatePsybubble()` in `src/fork/psybubble.c`. It
sets Sturdy's `MOVE_RESULT_STURDIED`, so the pop-up and "endured the hit!" message come for free. It
is **breakable**, like Sturdy: Mold Breaker gets through it. Gastro Acid and Neutralizing Gas suppress it.

**AI.** `CanEndureHit()` and `ShouldTryOHKO()` (`src/battle_ai_util.c`) and the switch-in hits-to-KO
simulation (`src/battle_ai_switch.c`) count it, through the helpers in the same fork file.

Covered by `test/fork/psybubble.c`. Its carriers are listed in
[`INNATE_ABILITIES.md`](INNATE_ABILITIES.md#ability_psybubble).

## Case study: Escalate

**`Escalate`** (`ABILITY_ESCALATE`) is a fork ability for the **override table**, built on the
fork's [`DETERMINISTIC_DAMAGE`](DETERMINISM.md#deterministic_damage) ramp.

> At the end of each turn, the battle's damage multiplier, which players see as its
> **intensity**, rises by an extra **2%**
> (`ESCALATE_BONUS_PERCENT`) for each holder on the field, on top of the usual 1% a turn.

**Flavor.** The battle heating up. It goes on species whose Bulbapedia Biology is about
fights that keep escalating: Crawdaunt ("its constant challenges to battle"), Kingambit ("a
battle-hungry disposition, and will not stop until it gets what it desires"), Camerupt ("releases
a particularly strong eruption once its rage culminates"), and Dragapult, whose Mach-speed
strikes turn the race to the first KO into the whole battle.

**Why it needs no downside.** The multiplier is shared, so Escalate raises **every** battler's
damage, foes' hits on the holder included. That puts it in the global-field bucket of
[`INNATE_ABILITIES.md`](INNATE_ABILITIES.md#why-some-abilities-are-never-wired-the-x-set), like
weather: override-only, never an innate. In practice it favours whoever hits first.

**A running total.** The bonus lives in `gBattleStruct->escalateDamageBonus` and only grows. A
holder that enters on turn 10 does not back-date it, and what a holder added stays after it
leaves: the battle has already heated up. `DETERMINISTIC_DAMAGE_PERCENT`
(`include/constants/battle_util.h`) adds it in, and that macro is the only way anything reads the
multiplier, so the damage calc, the AI's damage prediction and the Battle Info Field page all see
it.

**Timing.** It runs in the end-turn ability block beside Speed Boost (`src/battle_end_turn.c`,
`ABILITYEFFECT_ENDTURN` in `src/battle_util.c`, logic in `src/fork/escalate.c`) and follows Speed
Boost's rule: a holder knocked out during the turn, or one that switched in this turn, adds
nothing. Two holders stack, each with its own pop-up and "{mon} raised the battle's intensity!". Without
`DETERMINISTIC_DAMAGE` there is no multiplier to raise, so it does nothing. Gastro Acid and
Neutralizing Gas suppress it.

**AI.** No dedicated wiring. The AI predicts this turn's damage with the escalated multiplier,
but it does not plan around the multiplier rising on later turns.

Covered by `test/fork/escalate.c`.
