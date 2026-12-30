# Item-free battle gimmicks (`FEATURE_FREE_GIMMICKS`)

The four battle-transformation gimmicks — Mega Evolution, Z-Moves, Terastallization
and Dynamax — normally each need a held item, a key item, and sometimes a charge flag.
This fork drops all of those requirements and gives every eligible mon a **picker** to
choose among the gimmicks it can currently use.

The restrictions that make gimmicks interesting are kept: **one gimmick per mon, and
once per type per trainer**. Dropping the item requirement means every mon on a team is
eligible, so they *compete* for that single slot rather than one mon being the
designated user. That competition is the feature.

- **Flag:** `FEATURE_FREE_GIMMICKS` (`include/config/feature.h`), registered in the
  runtime config system — tests flip it with `WITH_CONFIG`, and the test baseline
  forces it **off**. **Enabled (`TRUE`)** in real builds.
- **Code:** `src/battle_gimmick.c`, `src/battle_util.c`, `src/fork/battle_ai_gimmick.c`
- **Tests:** `test/fork/free_gimmicks.c`

> **Building Factory sets under this flag?** The set-authoring consequences — build for
> the base form, the Mega is upside; spreads steer which of two Megas you get; the Mega
> form's innate row is what's live — are in
> [`LINE_REVIEW.md`](LINE_REVIEW.md) under "Free gimmicks". This doc is the engine side.

## What the flag changes

### 1. Item-free enablement

Mega Evolution needs no Mega Stone, Z-Moves no Z-Crystal, Ultra Burst no Ultranecrozium Z,
Terastallization no Tera Orb
(nor the `B_FLAG_TERA_ORB_*` charge flags), Dynamax no Dynamax Band (nor
`B_FLAG_DYNAMAX_BATTLE`). The bag, hold-item and charge checks in `CanMegaEvolve` /
`CanUseZMove` / `CanUltraBurst` / `CanTerastallize` / `CanDynamax` are skipped.

AI battlers skip those gates **unconditionally**, flag or no flag.

Consequence worth knowing: the `B_FLAG_TERA_ORB_*` flags only gate the *player's*
side, and only in a free-gimmicks-**off** build. The same goes for the key items a new
game hands out under `START_WITH_BATTLE_GIMMICK_ITEMS` — they matter only with this
flag off.

### 2. Stat-based choice between two Megas

With no stone to disambiguate, `FindMegaStoneForStats()` (`include/fork/free_gimmicks.h`)
picks the form from the battler's own Attack and Sp. Atk: when Attack ≥ Sp. Atk it takes
the Mega whose base stats lean most physical (largest Attack minus Sp. Atk), otherwise the
one that leans most special, so a tie goes to the physical form. It does this by feeding
the matching stone into the existing item-driven form-change machinery, so eligibility,
the form change itself and the fork's Speed-Boost AI override all resolve through one
path. The INFO viewer's projected form calls the same function, so the two always agree.

Species with two Megas, and which one each kind of build gets:

| Species | Attack ≥ Sp. Atk | Sp. Atk > Attack |
| --- | --- | --- |
| Charizard | Mega X | Mega Y |
| Mewtwo | Mega X | Mega Y |
| Raichu | Mega X | Mega Y |
| Absol | **Mega Z** | Mega |
| Garchomp | Mega | Mega Z |
| Lucario | Mega | Mega Z |

Absol is the one that inverts: Mega Absol Z (154 / 75) is more physical than Mega Absol
(150 / 115), so a physical Absol becomes the Z form.

### 3. Item-free Z derivation

Any move becomes its signature Z-Move (matched on species + move) or, failing that, its
type-based Z-Move.

Ultra Burst works the same way as the Mega pick: `FindUltraBurstItem()`
(`include/fork/free_gimmicks.h`) feeds the Ultranecrozium Z that the form change is keyed on.
So Necrozma-Dusk-Mane or -Dawn-Wings Ultra Bursts with any item and then turns Photon Geyser
into Light That Burns the Sky; Ultra Burst does not use up the mon's one gimmick. Base
Necrozma has no Ultra Burst form and gets Shattered Psyche.

### 4. The picker

Candidate gimmicks are tracked per battler as a **set** (`gimmick.gimmickCandidates[]`)
alongside the selected one (`usableGimmick`). During move selection, **Start cycles**
through every gimmick the mon can currently use, then off
(`CycleGimmickSelection` / `RefreshGimmickTriggerSprite`).

Menu-state rules the picker depends on:

- **It always opens unarmed, on the base moves.** `PlayerHandleChooseMove` clears
  `playerSelect` before the initial move-name paint, so a stale armed selection — e.g.
  Dynamax's Max-move names — cannot leak into a fresh menu.
- **A stale trigger-sprite id can never touch a sprite that isn't ours.** Cycling means
  the trigger sprite is destroyed and recreated on every Start press (each gimmick has its
  own sheet under one shared tile tag), so `gimmick.triggerSpriteId` changes mid-menu and
  can outlive the sprite it names. Read it only through `IsTriggerSpriteIdValid`
  (`src/battle_gimmick.c`), which requires the slot to be in range, in use, and running
  `SpriteCb_GimmickTrigger`; testing against `0xFF` alone, as upstream does, would touch a
  recycled slot holding a healthbox or Pokémon sprite.
- **The last-move cursor survives a Dynamax.** The begin animation reuses the switch-in
  animation, so `BtlController_HandleSwitchInAnim` clears the action/move cursors only on a
  genuine switch (`dontClearTransform` is `TRUE` for the Dynamax one).

### 5. Restrictions are unchanged

One gimmick per mon and once per type per trainer fall straight out of the existing
`GetActiveGimmick` / `HasTrainerUsedGimmick` checks. A trainer can still use e.g. one
Mega *and* one Z across a battle — but each mon picks one.

**A transformed mon (Ditto/Imposter) cannot Mega Evolve.** `CanMegaEvolve` mirrors
`CanBattlerFormChange`'s `B_TRANSFORM_FORM_CHANGES >= GEN_5` transform guard; without it a
transformed Ditto could *arm* Mega, spend the gimmick, and have the form change refused. Z-Move, Dynamax and Tera stay available to a transformed Ditto.

### 6. A blocked mon still reaches the picker

Upstream sends FIGHT straight to Struggle when every move is blocked (e.g. choice-locked
into a move that Cursed Body then disables). For a player-controlled mon that can still
Z-Move or Dynamax, and where that gimmick would unlock at least one move, the menu opens
instead
(`src/fork/free_gimmick_struggle.c`, hooked in `src/battle_main.c`):

- **Z-Move / Dynamax armed** — the move goes through. These gimmicks lift Disable,
  Encore, Torment, Taunt and the rest exactly as `TrySetCantSelectMoveBattleScript`
  already lets them (a Z-Move still respects the choice lock, so it's the Z of the
  locked move).
- **Nothing armed** — picking any move Struggles.
- **Mega or Tera armed** — these don't lift the blocks, so the mon Struggles and the
  gimmick isn't spent. Mega/Tera alone never opens the menu.

The AI and Battle Palace keep upstream's straight-to-Struggle behaviour.

## AI

### It uses everything

`ShouldTrainerBattlerUseGimmick` returns TRUE for all gimmicks for AI battlers, so every eligible AI mon gimmicks (except regular
Battle Factory opponents, below). With the
per-type-once tracking, the team spreads its gimmicks across mons by priority (the
existing `ShouldUseZMove` / `DecideTerastal` reconsideration still applies).

### Boss-only gimmicks in the Battle Factory

Regular Battle Factory opponents get **no free gimmicks at all** — no Mega Evolution,
Ultra Burst, Z-Move, Dynamax or Terastallization. All of them are reserved for the fights meant to be a
wall: the Factory Head and the Factory's milestone opponent (every 10th win). The
restriction is Factory-only because the player fights there with rentals; in the Battle
Tower the player brings their own team, so **regular Tower opponents use every gimmick**,
as do its gym-leader bosses and the Salon Maiden. The Factory's milestone is a regular trainer id seeded with a legendary,
so it is recognised by its slot in the set (`IsFactoryMilestoneBattle`) rather than by
`IsFrontierBossTrainer`. The player's side is never restricted, and battles outside the
Factory are unaffected. A regular Factory opponent's mon still carrying a now-inert Mega Stone or
Z-Crystal is withheld too: the gate sits above the per-gimmick checks. The full per-battle balance (AI tier plus gimmicks) is tabled
in [`FRONTIER_ENDLESS.md`](FRONTIER_ENDLESS.md#opponent-tiers).

The set is `B_FRONTIER_BOSS_ONLY_GIMMICKS` (`include/config/frontier.h`), a
`(1u << GIMMICK_*)` mask; `0` gives every opponent every gimmick again. It is enforced in
`CanActivateGimmick`, the one place the candidate set is built, via
`IsGimmickWithheldFromFrontierOpponent` (`src/fork/frontier_ai.c`), so the AI's picker
never sees a withheld gimmick. Tests: `test/fork/frontier_boss_gimmicks.c`.

### It picks among its candidates

`AssignUsableGimmicks` only seeds `usableGimmick` to the enum-first candidate, which
would let Z-Move, which almost every mon can use, permanently preempt Dynamax and Tera.
`AI_SelectBestGimmick` (`src/fork/battle_ai_gimmick.c`) therefore chooses from the full
candidate set **before** move scoring, using the tunable `AI_GIMMICK_PREFERENCE_ORDER`
list — persistent gimmicks first, one-shot Z-Move last. Ultra Burst is left alone when
available, since it only unlocks Necrozma's Z-Move.

### It picks its moment

Z-Moves and Tera wait for a good turn through `ShouldUseZMove` and `DecideTerastal`. A Mega
or Dynamax picked by the preference list commits only on a per-turn roll, so the lead doesn't
fire it on turn 1 of every battle, and is otherwise held (the turn is scored as if no gimmick existed):

- **Always commits** when the gimmick turns this turn into a KO the plain moves could not
  get, when a foe threatens to KO the mon this turn and the gimmick would stop it, or when no
  teammate is left who could use it later. For Dynamax "would stop it" means the raised HP
  outlasts every such hit; a mon that falls either way does not spend the team's Dynamax.
  Mega is used whenever the mon is threatened, since it is lost with the mon.
- **Mega** otherwise commits `AI_FREE_MEGA_COMMIT_CHANCE` (60%) of the time. It belongs to
  one species, so there is nobody to save it for; this is only a short hesitation.
- **Dynamax** is shared by the team, so it is held `AI_FREE_DYNAMAX_HOLD_CHANCE_PER_MON`
  (15%) per teammate that could still use it: 25% to commit with five in reserve, 85%
  with one. It tends to come out mid-to-late battle, often on whichever mon is in trouble.

Both chances live in `include/fork/battle_ai_gimmick.h`. Tests:
`test/fork/ai_gimmick_timing.c`.

### Knock Off keeps its utility

`ShouldUseZMove` does not upgrade Knock Off into Black Hole Eclipse when the target
holds a worth-removing item and the Z-Move would not secure a KO the regular hit
cannot. The AI strips the item and saves its one-shot Z-Move instead
(`src/battle_ai_util.c`, covered by `test/fork/ai_zmove_knock_off.c`).

## Related fix: Max Move priority

Damaging Max Moves are priority 0. `GetBattleMovePriority` (`src/battle_main.c`) must not
read the *base* move's priority for them, or a Dynamaxed Sucker Punch keeps its +1. Regression test in `test/battle/gimmick/dynamax.c`.

## Known limitations

- **The AI's gimmick choice is a fixed preference order** (`AI_GIMMICK_PREFERENCE_ORDER`),
  not situationally scored; only its *timing* varies. A Mega-capable mon still always
  picks Mega over Dynamax/Tera — it just may not fire it on turn 1.
- **The draft restriction `TeamHasGimmickItemConflict` is neutralized** under the flag
  (see [`FRONTIER_ROSTER.md`](FRONTIER_ROSTER.md)).

Trainer battles are noticeably tougher with this on, by design. The Mega message reuses
the item-neutral "fervent wish" line.
