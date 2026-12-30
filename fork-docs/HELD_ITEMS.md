# Held items: what the roster uses, and why

The reasoning behind each held item's place in the extended frontier roster
(`src/fork/frontier_extended_mons.c`): why each `BUFF_*` flag exists, where an item is worth
placing, and why a few are deliberately on nobody. Every held item was audited and the audit
is closed, so this is a reference for line reviews and upstream syncs, not a queue.

Counterparts: [`FRONTIER_ROSTER.md`](FRONTIER_ROSTER.md) (what the roster *is*) and
[`LINE_REVIEW.md`](LINE_REVIEW.md) (how to author a set).

> **Placing an item on a set?** Read
> [Decisions already settled](#decisions-already-settled--do-not-re-litigate) first: it holds
> the screens that stop a dead placement.

## Status lives in the tracker, not here

`test/fork/held_item_tracker.c` is the **source of truth for where each item stands**. Every
item that does something when held is on exactly one list, and CI fails if one is on neither
(so a new item from an upstream sync has to be judged):

| List | Meaning | Gate |
| --- | --- | --- |
| `sDoneItems[]` | Balance is right **and** the roster uses it | At least two sets hold it (one, if one is its ceiling), and it stays under `HELD_ITEM_MAX_ROSTER_SHARE_PERCENT` of the roster |
| `sIgnoredItems[]` | **No set holds it, on purpose**: its effect is unreachable in a frontier battle, or it works and we decided not to draft it | No set may hold one |

Mega Stones and Z-Crystals are excluded by hold effect. Don't record status or counts in this
doc: the prose copy is the one that goes stale. To measure usage:

```bash
grep -oP '\.heldItem = \KITEM_\w+' src/fork/frontier_extended_mons.c | sort | uniq -c | sort -rn
make check TESTS="Held item tracker"
```

**The gates count per format, because the draft does.** They run for the whole roster, for
singles and for doubles, with **no per-format exemptions**. The cheapest fix for a shortfall
is a **retag**, not a new set: a doubles set with no Follow Me, Rage Powder, Helping Hand, Wide
Guard or Ally Switch is `FORMAT_BOTH` in all but name, and so is a singles set with no move
that hits its own partner and nothing built around Perish Song.

**One set can be the ceiling.** Form-change enablers (Adamant Crystal, Rusted Sword, the
Ogerpon masks) unlock one forme on one species. The gate derives this from the form change
tables, and also exempts an item sharing an enabler's hold effect
(`ItemSharesHoldEffectWithAFormeUnlocker()`), since an orb and its crystal are the same item in
battle. That helper's `HOLD_EFFECT_NONE` guard is load-bearing: Rusted Sword and Shield have no
hold effect, so without it every effectless item would match them.

**Is the item *live* on the set holding it?** The tracker can't ask that. The roster test
`no set holds an item none of its moves can activate` does, for these classes:

| Class | The item is dead when… |
| --- | --- |
| Type-boost items, Plates, Drives, Memories | the set has no damaging move of the item's type |
| Gems | same, **after** an -ate ability is applied |
| Resist berries | the holder is immune (by typing, ability or innate) or **not weak** to the type, Chilan excepted |
| Throat Spray | the set has no sound move |

Judgment, Techno Blast and Multi-Attack always satisfy it, because they become the item's
type. A set with a move whose type is only known in battle (Weather Ball, Hidden Power, Tera
Blast...) is skipped rather than guessed at.

### Why concentration matters

The Factory draft rejects any candidate whose item is already on the team (`RunForkDraft`,
`src/fork/frontier_facility_draft.c`), so **only one of each item can appear per team**. A set
on a crowded item loses every roll where another mon already took it, and moving it to an
uncrowded item makes it appear more often at no balance cost. Line reviews don't apply this: a
set picks the item it wants, and the tracker gates the distribution.

## Never expected — the structural exclusions

Correctly at zero; do not re-litigate.

| Group | Why zero is right |
| --- | --- |
| Mega Stones, Z-Crystals | [`FEATURE_FREE_GIMMICKS`](FREE_GIMMICKS.md) drops the item requirement, so one would waste the slot. |
| Lucky Punch (Chansey) | It gives a guaranteed crit, but Chansey attacks with Seismic Toss, whose fixed damage a crit does not scale. |
| Metal Powder, Quick Powder (Ditto) | Both need an *untransformed* Ditto, and the roster's runs Imposter. |
| Out-of-battle utility (Exp. Share, Amulet Coin, Everstone, the Power items...) | Nothing they do is reachable. The Power items' Speed halving is, but a Trick Room set gets it for free with `IVS(SPE, 0)`. |

**Undrafted on purpose** (the item works, the cost is too high):

- **Deep Sea Tooth, Deep Sea Scale**: genuinely 2x, but locked to Clamperl, an NFE with no set,
  while Huntail and Gorebyss already have sets. Graduating both would take four Clamperl
  entries. A line review that wants an NFE gimmick may still promote them.
- **Ring Target**: a pure drawback to its own holder, meant to be passed on with Trick or
  Fling, which no set does.

## How each class was settled

### Group A — already fixed, just not drafted (no code, roster work) — **shipped**

Good items that only needed homes. What makes a home good:

| Item(s) | Placement rule |
| --- | --- |
| **Wide Lens, Zoom Lens** | [Their INFO-viewer reveals](BATTLE_INFO.md#held-item-and-depth-reveals-from-a-lens-buff_accuracy_items_reveal) only work for the **player**, so use rentable sets. Zoom Lens's PP relief needs a holder that moves second. A lens cancels the *flat* PP taxes and Keen Eye / Illuminate the evasion *stages*, so the two compose. |
| **Blunder Policy** | Fires on deterministic blunders (Protect, immunities, semi-invulnerability), so use a set whose own STAB runs into a hard immunity. In doubles any one avoiding target arms it. |
| **Razor Fang, King's Rock** | Identical guaranteed one-shot flinches: fast attackers that turn one free turn into something. |
| **Lansat Berry** | A guaranteed-crit trigger; best on Harvest holders, which re-arm it every turn. |
| **Leppa Berry** | PP is the currency accuracy is paid in, so use a holder whose moves are short on PP. |
| **Odd / Rock / Rose / Sea / Wave Incense** | Clones of the +40% type items: a set whose damage is concentrated in that type. |
| **Lax Incense** | Identical to Bright Powder (+1 PP tax on every attacker): bulky holders that expect repeated hits. |
| **Resist berries** | A holder **weak** to the type and not immune to it. **Haban** has no 4x home anywhere, since nothing is 4x weak to Dragon. **Chilan** fires on *any* Normal hit, so it wants a holder that expects Normal damage. |
| **Wiki, Mago, Iapapa, Figy, Aguav** | The holder's nature must not lower the stat the flavor tracks (`gPokeblockFlavorCompatibilityTable`), or the berry confuses it. |
| **Single-status berries** | The holder must be able to get the status at all. |
| **Pinch berries** | The raised stat matches what the set attacks with. Starf raises the **currently highest** stat. |
| **The situational tail** (Eject Pack, Room Service, Metronome, Utility Umbrella...) | Placed by "this can work here", not "this is its best home", so a line review may re-home them freely. **Berserk Gene** needs Own Tempo, since its permanent confusion otherwise KOs the holder. |

When placing by rule, **count damaging moves by category and tell a physical wall from a
special one**: Absorb Bulb (+Sp. Atk) once landed on a physical Luxray, and Jaboca (punishes
*physical* attackers) on Blissey.

### Group B — dominated by our own buffs — **shipped**

`BUFF_TYPE_BOOST_ITEMS` raised the generic type items to **+40%**, which left several other
classes strictly worse than a Charcoal.

| Item(s) | Settlement |
| --- | --- |
| **Gems** | `BUFF_GEMS`: **+60%**. Against a permanent +40%, break-even is 1.5 uses, so a Gem wins on a move clicked **once**. |
| **Plates, Memories, Drives, Soul Dew, Adamant / Lustrous Orb, Griseous Core** | `BUFF_SIGNATURE_TYPE_ITEMS`: on the +40% scale and locked to their own species. The holder is read by **base** species, so a Mega Lati@s keeps its Soul Dew. A Drive re-types Techno Blast but not Genesect, so its boost is off-STAB. |
| **Muscle Band, Wise Glasses, Punching Glove** | `BUFF_BROAD_BOOST_ITEMS`: **+20%**, half a type item with no drawback, which restores the stock ratio. |

### Group C — weak in stock, still weak here — **shipped**

**When a new buff moves a goalpost, re-check the *drafted* items it outclasses too**, not just
the undrafted ones: several weak items slipped through the audit because a set already held
them.

| Item(s) | The problem | Settlement |
| --- | --- | --- |
| **Oran Berry, Berry Juice** | Flat 10 and 20 HP does not scale with level. | `BUFF_FLAT_HP_ITEMS`: `maxHP/4`, **matching Sitrus** on purpose, since one item per team makes a duplicate valuable. A bigger Berry Juice was rejected as a strictly better Sitrus. It keeps an identity by **not being a Berry**: Unnerve doesn't block it, Ripen and Harvest don't help it. |
| **Resist berries** | Halving one hit rarely changes whether the holder survives. | `BUFF_RESIST_BERRIES`: cut to **1/4** (**1/8** with Ripen). |
| **Liechi, Ganlon, Salac, Petaya, Apicot, Starf** | +1 at 1/4 HP, with about one action left to use it. | `BUFF_PINCH_BERRIES`: **+3** (+6 with Ripen). The 1/4 threshold stays, so Gluttony still matters. Starf trades control of the stat for adaptability. |
| **Jaboca, Rowap** | 1/8 once is less than one Rocky Helmet hit. | `BUFF_RETALIATION_BERRIES`: **1/4** (1/2 with Ripen). |
| **Kee, Maranga** | +1 after the hit has already landed. | `BUFF_DAMAGED_STAT_BERRIES`: **+2** (+4 with Ripen). Less than the pinch berries because these fire at any HP. |
| **Cell Battery, Absorb Bulb, Snowball, Luminous Moss** | The same, with a narrower trigger. | `BUFF_TYPE_HIT_STAT_ITEMS`: **+2**. Not Berries, so no Ripen. |
| **Terrain seeds, Room Service** | One stage rarely changes the next exchange. | `BUFF_FIELD_STAT_ITEMS`: **±2**. |
| **Adrenaline Orb** | +1 Speed, only off a foe's Intimidate. | `BUFF_ADRENALINE_ORB`: fires on **any stat drop an opponent lands**, for **+2**. The drop must *land*, so Clear Body, Mist or Contrary leave the orb unused. Self- and partner-inflicted drops don't count. |
| **Micle Berry** | Moves already always hit. | `BUFF_MICLE_BERRY` ("miracle"): **revives the most recently fainted ally at 50% HP** (full with Ripen), waiting if nobody has fainted. Repeat revives through Harvest are **uncapped on purpose**. |

#### A forme set is NOT compelled to hold its item

`FORM_CHANGE_ITEM_HOLD` (Arceus's Plates, Silvally's Memories, Genesect's Drives, the Origin
formes) is **never invoked from a battle or frontier path**, only from the party menu, the PC
and `givemon`. A set naming `SPECIES_GIRATINA_ORIGIN` stays Giratina-Origin whatever it holds,
so its item slot is free. Zacian and Zamazenta are different: they change through
`FORM_CHANGE_BEGIN_BATTLE` and do need their Rusted Sword and Shield.

#### Items that only look like drawbacks

| Item(s) | Why it is draftable |
| --- | --- |
| **Binding Band** | Boosts the holder's *own* binding move. |
| **Lagging Tail, Full Incense** | Identical. Moving last helps priority-0 moves that reward it (Metal Burst, Payback, Comeuppance) and **Analytic**. Counter, Mirror Coat and Avalanche already move last. *Not* a Trick Room synergy: the item forces last regardless. |
| **Sticky Barb** | Only for species with **innate Magic Guard**. It transfers only to an attacker holding no item, so any other holder just pays 1/8 a turn. |

#### Assessed and rejected as buff candidates

**Determinism silently re-prices items nobody touched.** Re-measure against the current flags
before calling anything underpowered. These need homes, not bigger numbers:

- **Safety Goggles**: already buffed by the fork, since Sleep Powder never misses here and the
  roster is full of powder moves.
- **Power Herb**: narrow, not weak. On a semi-invulnerable move it *discards* the
  invulnerability, and Solar Beam is free in sun. Its homes are Geomancy, Electro Shot, Solar
  Blade and off-sun Solar Beam.
- **Mirror Herb**: reactive but well fed, given how many sets carry a setup move.
- **Custap Berry**: not broken by the Quick Claw rework. It was already a plain HP threshold,
  and innate Gluttony moves it to 1/2.

### Group D — the 17 Plates — **shipped**

Every Plate is on a set of its own Arceus forme; Arceus-Normal's sets hold none. A Plate boosts
**any** move of its type, so the sets mix special and physical builds. These are
**not** 17 free draft slots, which applies to any species-locked class: Arceus is legend-tier,
so the player can never rent one fresh, and one species per team means one Plate per team.

## Decisions already settled — do not re-litigate

**Gems**

- **A Gem is burst, not defense.** Granting type *immunity* was rejected: it obsoletes Air
  Balloon and the resist berries.
- **It goes on a move the set fires ONCE**: a self-debuffing nuke (Overheat, Leaf Storm, Make
  It Rain), Explosion, an Acrobatics set, or true coverage. Never the main STAB, and never a
  **Contrary** user, who spams the nuke.
- **An -ate ability re-types the move out from under it.** Check Galvanize, Pixilate,
  Refrigerate, Aerilate and Normalize, on innates too. Golem-Alola's Explosion is Electric, so
  plain Golem holds the Normal Gem.

**Can it fire at all?**

- **Check the holder isn't immune** to the type a defensive item keys on, by chosen ability
  **or innate**: Flash Fire and Well-Baked Body (Fire); Water Absorb, Storm Drain and Dry Skin
  (Water); Volt Absorb, Lightning Rod and Motor Drive (Electric); Sap Sipper (Grass); Levitate
  and Earth Eater (Ground).
- **A terrain seed wants a holder that sets its own terrain.** The draft is random, so a
  partner can't be relied on.
- **Power Herb is dead next to sun.**

**Berries**

- **A niche berry goes on a Harvest, Ripen or Cheek Pouch holder** (chosen or innate). Every
  berry except **Sitrus and Lum** counts as niche. Harvest regrows it every turn under
  `DETERMINISTIC_ABILITIES` and Ripen doubles it, so those two take the strong berries (resist,
  pinch, Jaboca/Rowap, Kee/Maranga) first; Cheek Pouch holders take the healing and status
  ones. Gluttony alone doesn't qualify. This is a convention, not a CI gate.
- **Exception: a move built around eating the berry** keeps it on any holder: Endure, Belly
  Drum, Recycle, and Rest with a Chesto.
- **Short of legal homes:** no eligible species is weak to Psychic, so **Payapa** stays on its
  old holders; **Rindo** and **Babiri** have one each (Diggersby, Shuckle).
- **Shuckle is no pinch-berry home**: its Contrary turns the boost into a drop.

**Re-iteming a set**

- **Check whether the item IS the set.** Hard vetoes: a **Trick** set (the Choice item is the
  payload) and a **Belly Drum** set (the berry pays for it). **Sheer Force + Life Orb** is a
  partial synergy, covering only moves with a secondary effect. Say which you concluded.
- **Check the innates before taking a berry off.** Harvest and Ripen make the berry the set's
  engine, so they block. Gluttony and Cheek Pouch are weaker claims and can be outbid.
- **Prefer re-iteming to appending a new set.** Saved rentals key on array index, so an
  inserted set invalidates an in-progress team
  ([`FRONTIER_ROSTER.md`](FRONTIER_ROSTER.md), "Save compatibility").
- **Taking an item off a set can strand it** on one set. CI fails when it does: give it a second
  home or demote it.

**Signature items**

- **Locked to their own species.** Letting anyone hold a Bug Memory as a +40% Bug item was
  rejected: it adds 21 Charcoal clones and costs three species what makes their item theirs.
- **One number covers one-type and two-type items**, because each boosts exactly its holder's
  STAB package.

## Changing something

- **One kind of work per PR.** A buff PR ships one `BUFF_*` flag; a roster PR moves items onto
  sets, 8–15 at a time unless the placements are mechanical.
- **Graduating an item to `sDoneItems[]` is what arms its gates**, so do it only when balance is
  right *and* it has its sets, and bump `HELD_ITEM_DONE_FLOOR` by the number promoted.
- **Adding a `BUFF_*` flag**: a `#define` in [`config/buff.h`](../include/config/buff.h) whose
  comment gives the stock behavior, the change, **why the item needed it** and the effect site;
  a line in `BUFF_CONFIG_DEFINITIONS`; magnitudes as plain constants beside it; a
  `test/fork/buff_x.c`; and a row in [`FORK.md`](FORK.md). See
  [the harness](FORK.md#the-fork-flag-test-harness).
- **Verify** with `make check TESTS="Held item tracker"`, plus `TESTS="Frontier extended
  roster"` if you touched the roster.
