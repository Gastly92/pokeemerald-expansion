# The extended frontier roster and the draft

Two related pieces of fork-owned data drive what Pokémon actually appear in the Battle
Frontier:

- **The roster** (`src/fork/frontier_extended_mons.c`) — modern competitive sets that
  replace upstream's `gBattleFrontierMons`, tuned around the `DETERMINISTIC_*` changes.
- **The draft** (`src/fork/frontier_draft.c`) — the rules that pick from it: uniqueness,
  tier gating, gimmick limits, and per-slot placement constraints. The loops that apply them
  to each team (Factory rentals, Factory opponents, the Factory Brain, Tower opponents) are in
  `src/fork/frontier_facility_draft.c`, hooked into upstream's `PickRandomFacilityMons`.

Plus the **species tier map** (`src/fork/species_tiers.c`) that the draft gates on.

> **Authoring or auditing sets?** The creative process — flavor rules, what the
> `DETERMINISTIC_*` regime does to set-building, the free-gimmicks caveats, the
> `EVS()` / `NATURE()` helpers — is [`LINE_REVIEW.md`](LINE_REVIEW.md) Step 3. This doc
> is the rules the engine enforces around those sets.

- **Flag:** `B_FRONTIER_EXTENDED_MONS` (`include/config/frontier.h`). Plain `#if`-gated,
  like the other `B_FRONTIER_*` flags — not the runtime-config/`WITH_CONFIG` system.
- **Tests:** `test/fork/frontier_extended_roster.c`, `test/fork/frontier_draft.c`

## The roster

Under the flag, `GetFactoryMonsTable()` / `GetFactoryMonsCount()` swap in the fork
roster on the Battle Factory's code paths, and the vanilla tier ramp in
`sInitialRentalMonRanges` / `GetFactoryMonId` is bypassed — the draw is **uniform per
National Dex number**, not per set (see "Draft weighting" below). The vanilla `FRONTIER_MONS_HIGH_TIER` (849) Level-50 gate is disabled
too, since the roster has no tier ordering, so there is no 849-entry ceiling.

The list is ordered by National Pokédex number, and carries **several distinct builds
per species**, so an opponent's exact set can't be read off its species. Each set is
tagged `FORMAT_SINGLES` / `FORMAT_DOUBLES` / `FORMAT_BOTH`, and the draft only draws sets
valid for the current battle format.

### Draft weighting

`GetRandomFrontierExtendedMonIdForSlot()` gives every National Dex number the same odds,
however many sets it has: a uniformly drawn set is kept with probability 1/n, where n is the
number of sets sharing its dex number that fit the current format **and the slot being
filled** (its tier quota, below). Without this, Silvally and Arceus (one
set per type form) were drafted ~17× as often as a single-set Pokémon. Formes and regional
variants share their dex number's weight (Ninetales and Alolan Ninetales split one share).
Counting n per slot means a dex number whose formes span tiers isn't diluted by sets the
slot can't take: formes of one dex number in different tiers each get a full share in
their own slot. This
relies on each dex number's sets being contiguous, which a roster test enforces.

### Species Clause

"One Pokémon" means one National Dex number in the duplicate checks too, as in the
official Battle Frontier. Upstream compares exact species ids, which lets two formes with
their own ids (Silvally-Fire and Silvally-Water, Rotom-Wash and Rotom-Heat) share a team.
`SpeciesListHasDexNum()` / `FactoryRentalsHaveDexNum()` (`src/fork/frontier_draft.c`) close
that in every draft loop: Factory rentals, opponents and Brain never repeat a dex number on
a team, nor field any forme of a Pokémon the player is renting. The Brain previously only
skipped the exact rented sets. Tower opponents get the same within-team rule. On the
player's side, the facility entry check (`AppendIfValid`) and the party-select check
(`CheckBattleEntriesAndGetMessage`) compare dex numbers too; those two are `UPSTREAM:` fixes.

It is named "extended" rather than "factory" or "competitive" because the other
frontier facilities will adopt the same list — the Battle Tower already has (see
[`FRONTIER_ENDLESS.md`](FRONTIER_ENDLESS.md)).

### Coverage

**Generations I–IX are comprehensively built out — every fully-evolved species has at
least one build**, and that is enforced (see "Coverage is CI-gated" below): 1–2
flavor/utility sets for niche mons, ~2–4 for stronger ones, Mega and non-Mega. There is a deliberate **offense/defense balance** — Eviolite / Assault
Vest / Rocky Helmet / Heavy-Duty Boots tanks and hazard/Defog/cleric/Trick-Room support
sets alongside the sweepers.

**All regional forms** (Alolan, Galarian, Paldean, Hisuian) and their cross-gen
evolutions appear as their own entries, slotted at their base species' National Dex
number — alongside Paradox Pokémon (Booster Energy, innate Protosynthesis/Quark Drive),
Ultra Beasts, and notable formes (Therian, Necrozma, Origin Dialga/Palkia, Urshifu,
Calyrex riders, Ogerpon masks, Bloodmoon Ursaluna, the appliance Rotoms).
Every Paradox species keeps at least one Booster Energy set, since the draft rarely gives it
sun or Electric Terrain. `TEST("Frontier extended roster: every Paradox species has at least one
Booster Energy set")` enforces this.

**Held items are deliberately varied** — Leftovers, berries, Assault Vest, Rocky Helmet,
Heavy-Duty Boots, type-boost items and screens/utility items are favored over
defaulting everything to Choice items and Life Orb.

#### Coverage is CI-gated

`test/fork/frontier_extended_roster.c` sweeps every species in the build and fails if a
fully-evolved one has no set, so a species arriving with an upstream sync can't sit
unbuilt unnoticed. Three rules excuse a species mechanically — it's compiled out, it
still evolves, or it's a temporary in-battle shape (Mega/Primal/Ultra Burst/Gigantamax/
Tera/Totem, or a forme its own form-change table enters mid-battle or at battle start like
Aegislash-Blade, Palafin-Hero or Crowned Zacian). Everything else must be covered or listed.
The roster always names the forme you **rent** — Hero Zacian holding the Rusted Sword,
Terapagos with Tera Shift — never the shape the battle turns it into, and a test fails on any
set that names a battle-only forme.

Coverage is also judged **per format**, because the draft is: the Factory only draws a set
whose `.tags` include the current battle mode, so a species with only `FORMAT_DOUBLES`
sets does not exist in a singles challenge. The gate runs for the whole roster, for
singles and for doubles, so every required profile needs a set in each format. An exception
row answers for every format, since it says the profile cannot or need not be built at all.

**Depth on top of coverage.** One set guarantees a species can be drafted, but it plays the same
way every time, so every required profile needs **two singles sets**, and a test enforces it.
`sSinglesDepthExceptions[]` holds the profiles that structurally cannot field a second distinct
set (Ditto, whose only move is Transform), with a stale-row check like the coverage exceptions.
Doubles depth comes after.

Coverage is judged per **battle profile** — formes sharing a National Dex number, base
stat spread and ability set count as one requirement, satisfied by any one of them having
a set. That's why Vivillon's 19 patterns, Unown's 27 letters and the cap Pikachus are one
line of work each. Typing is deliberately left out of the profile, so Arceus' plates and
Silvally's memories are one requirement too; the price is that Tauros' Paldean breeds and
Urshifu's styles collapse together as well (build them anyway — the test just won't
insist).

What's left goes in `sCoverageExceptions[]`, one row per profile with a **structural**
reason — an unrentable event forme like Pikachu-Starter or Floette-Eternal, or a sibling
profile that stands in, like Gourgeist-Super for the other three sizes. A row is not a
place to park a species nobody has got to yet: the thirteen genuine gaps the sweep first
turned up (Unown, Mothim, Cherrim, the three Wormadam cloaks, both Basculin stripes,
Vivillon, Furfrou, Alcremie and both Oinkolognes) were built rather than excused, and the
next one should be too. A companion test fails on any row that has stopped excusing
something, so dead rows can't accumulate and hide the next real gap.

### Roster rules

- **Only fully-evolved Pokémon appear**, except NFEs with a genuine niche their
  evolution doesn't dominate — currently Eviolite Chansey, Porygon2 and Dusclops,
  plus Light Ball Pikachu (the item doubles both of its attacking stats, which lifts
  them past Raichu's). That list (`sNicheNfes[]` in the roster test) is enforced
  exactly in both directions, so an unlisted NFE in the roster fails: it's almost always
  a pre-evolution typed in place of its evolution.
- **Cross-gen evolutions replace their pre-evos** — Magnezone / Electivire / Magmortar /
  Rhyperior / Tangrowth stand in for Magneton / Electabuzz / Magmar / Rhydon / Tangela.
- **Movesets are not restricted to the species' learnset.** Flavorful and powerful
  coverage is allowed; see `LINE_REVIEW.md`.
- **Innate abilities are respected.** A species with an innate Levitate
  (`src/fork/innate_abilities.c`) is never given a redundant Air Balloon, nor a Skill Link
  one (innate or chosen) a Loaded Dice (roster-tested), and a set's
  `.ability` carries a **complementary** ability that runs alongside the innate — e.g.
  Slowbro `OWN_TEMPO` + innate Regenerator, Rotom `LIGHTNING_ROD` + innate Levitate,
  Clefable `MAGIC_GUARD` + innate Unaware.
- **At most one non-volatile status move per set** (Spore, Toxic, Thunder Wave,
  Will-O-Wisp, …) — a target holds only one status, so a second is a dead slot
  (roster-tested).
- **No set uses `ABILITY_NONE`** — banned by the roster test. For *ability-locked*
  species whose only real ability is now granted innately, the complementary ability is
  made selectable through the fork-owned **species ability overrides** table
  (`src/fork/species_ability_overrides.c`), never by editing upstream species data. See
  [`INNATE_ABILITIES.md`](INNATE_ABILITIES.md) for that table's rules.

Every set's `.ability` is verified legal through that hook by
`test/fork/frontier_extended_roster.c`, so a typo can't silently downgrade to slot 0.

### Save compatibility ⚠️

Saved rentals reference the roster by **array index** — there is no stable-ID layer. So:

> **Appending entries is save-safe. Inserting or removing mid-list invalidates an
> in-progress rented team in an existing save.**

## The species tier map

`src/fork/species_tiers.c` + `include/fork/species_tiers.h` provide a species→tier
table with `GetSpeciesTier(species)` / `SpeciesIsTier(species, tier)` accessors, so
facility logic can control what appears where. Data lives in a fork-owned file, never in
`gSpeciesInfo` — modeled on `src/fork/innate_abilities.c`.

These are **this fork's own groupings, not the official Game Freak categories**. The arrays
in `src/fork/species_tiers.c` are the only list of members; this table describes the bands.

| Tier | Contents |
|---|---|
| `TIER_MYTHICAL` | The strongest band: restricted legends and the strongest Mythicals. Exactly one per Frontier Brain battle |
| `TIER_LEGENDARY` | Everything else legend-grade, plus any non-legend strong enough to share the quota. Exactly one per boss battle |
| `TIER_PSEUDO` | Non-legendary standouts. At most one per draft team |
| `TIER_NORMAL` | Everything else — species simply absent from the table |

Derived from the upstream `isRestrictedLegendary` / `isSubLegendary` / `isMythical` /
`isUltraBeast` / `isParadox` flags with those groupings layered on top.

**Keyed by exact species id, so formes are classified on their own merits** rather than
inheriting one tier from the base's dex number: a powerful forme can outrank its base, and
a weak base can sit below its formes.

It lists **only species the roster rents** — never a battle shape like Crowned Zacian or
Terapagos-Terastal, since the draft looks up the rented forme — and a test fails on any row
no roster set rents. Anything unlisted returns `TIER_NORMAL`.

Because an unlisted forme returns `TIER_NORMAL` rather than inheriting its base's tier,
**every draftable forme of a restricted species has to be listed in its own right** — the
17 Arceus plate formes were missing, which put a `TIER_MYTHICAL` mon in the ordinary draft
pool. Deliberate divergences only ever make a forme *more* restricted than its base, so
`test/fork/species_tiers.c` walks the roster and fails on any forme less restricted than
its base forme.

Each array is kept in **ascending National Dex order**, with a dex-number comment per row,
so a new row has one obvious home and a near-duplicate is visible when reading the diff.
`test/fork/species_tiers.c` gates this too, comparing real dex numbers (sibling formes tie,
which passes) rather than the row comments.

## Draft rules

Applied to player rentals, ordinary opponents and the Frontier Brain alike.

### Uniqueness

- **Unique species** — the vanilla `currSpecies` one-dup quirk is closed under the flag.
- **Unique held item.**

### Gimmick items

**At most one Mega Stone and one Z-Crystal per generated team**
(`TeamHasGimmickItemConflict`). Post-win swaps can exceed this, which is fine — the
per-battle Mega/Z limit still applies. Neutralized under `FEATURE_FREE_GIMMICKS` (see
[`FREE_GIMMICKS.md`](FREE_GIMMICKS.md)).

### Tier gating

Via `TierRejectsCandidate`, using the tier map above:

| Team | Rule |
|---|---|
| Player's initial Factory rentals | No legendaries or mythicals; **exactly one pseudo**, at a random slot |
| Factory opponents up to and including the first boss (battles 1 to `FRONTIER_STAGES_PER_CHALLENGE` of a run) | No pseudos; the boss still gets its one legendary, the rest no legendaries or mythicals |
| Later ordinary opponents, Tower opponents | No legendaries or mythicals; **at most one pseudo** |
| Every `FRONTIER_STAGES_PER_CHALLENGE`-th opponent (the last of each set) | **One guaranteed legendary** at a random slot; the rest drafted normally |
| Frontier Brain | **One legendary + one mythical** at two random slots; the other four drafted normally |

Forced slots are reserved with `ReserveForcedTierSlot` **before** drafting, so the
special mon's party position is randomized rather than always landing last. Every slot,
forced or ordinary, draws only among sets its quota accepts (see "Draft weighting"), so all
the Pokémon a slot can take are equally likely in it.

### Illusion stays functional

A drafted Illusion mon — the Zorua/Zoroark line, the only species the fork gives
Illusion — is never placed in the team's **last** slot. There it would have no
party member behind it to disguise as —
`GetIllusionMonPartyId` bails on a last-slot Illusion mon, so the disguise silently
never forms. `IllusionMonRejectsSlot` rejects such a candidate from `partySize - 1`.

Applied to Factory opponents, the Frontier Brain, Tower opponents, and the player's
own Factory rentals. The rental case only matters in the 6v6 sandbox, where the
generated rentals *are* the party in generated order (`AutoRentFullParty`); with the
3v3 select screen they are candidates and the party order is the player's pick order,
so there is no last slot to guard at generation time. Covered by
`test/fork/frontier_draft.c`.

## Gimmick readiness at draft time

`ApplyDraftGimmickReadiness` (`src/fork/frontier_draft.c`) is called once from
`CreateFacilityMon`, so the only upstream edit is a single additive call line. Every
facility mon gets:

- The **maximum Dynamax Level** (`MAX_DYNAMAX_LEVEL`, 10), so a Dynamaxed mon gets the
  full HP boost.
- The **Gigantamax Factor**, if its species has a G-Max form
  (`DoesSpeciesHaveFormChangeMethod(species, FORM_CHANGE_BATTLE_GIGANTAMAX)`) — so it
  Gigantamaxes instead of plain Dynamaxing.

No per-entry annotation is needed, but both honor an explicit override
(`.dynamaxLevel` / `.gigantamaxFactor`). Covered by
`test/fork/frontier_extended_roster.c`.

### Tera types are live, not cosmetic

Each set's `.teraType` is real. Under `FEATURE_FREE_GIMMICKS` (on by default),
`CanTerastallize` (`src/battle_terastal.c`) skips the Tera Orb bag check and the
`B_FLAG_TERA_ORB_*` charge flags entirely, and AI battlers skip them unconditionally —
so drafted mons on both sides can Terastallize into the recorded type, competing for
the one-gimmick-per-trainer slot like any other gimmick. Covered by
`FREE_GIMMICKS: the player can Terastallize without a Tera Orb` in
`test/fork/free_gimmicks.c`.

## Post-battle rental swap reverts battle forms

A defeated opponent's in-battle form change — e.g. Palafin's Zero to Hero →
`PALAFIN_HERO` — is only undone on the *player's* party at battle end. So renting that
mon carried the changed form into the next battle, with Zero to Hero firing on send-out.
`CopySwappedMonData` (`src/battle_factory_screen.c`) now reverts the swapped-in mon to
its base form.

## Scope

Roster swap is **Factory + Tower** so far, via `GetFactoryMonsTable()` /
`GetFactoryMonsCount()`. Dome, Palace, Arena, Pyramid and Pike keep
`gBattleFrontierMons` until they adopt the list — see
[`FRONTIER_ENDLESS.md`](FRONTIER_ENDLESS.md).
