# Determinism: removing RNG

A central goal of this fork is to **strip as much random chance out of the game
as possible**, so that what happens in a battle follows from the player's
choices and the state on the field rather than from luck. It is done through a
family of **`DETERMINISTIC_*`** flags, each of which removes one specific source
of randomness. A flag set to `FALSE` is stock `pokeemerald-expansion` behavior.

## Why, given this is a single-player game

This isn't a competitive rebalance: there's no human opponent to keep things fair
for. What is protected is the *single player's* experience against the AI,
especially in the Battle Frontier, where the appeal is **building a long win streak
through your own skill and Pokémon knowledge**. In stock play a great run can end
to pure hax with no counterplay: a surprise critical hit, a Quick Claw into a Sheer
Cold OHKO, a flinch you never get to act through. Determinism cuts both the lucky
*and* the unlucky variance, so a streak is won or lost on decisions, not dice. (The
player losing their own lucky breaks is intentional; the `BUFF_*` systems
compensate.)

A random *upside* (a lucky crit, burn or full paralysis) is replaced by something
the player can read off the board and plan around.

## The flags

All of them are **enabled** in the shipped ROM. The flag comments and tuning
`#define`s in [`config/deterministic.h`](../include/config/deterministic.h) are the
source of truth for defaults and for where each rule is hooked; this section is the
player-facing rules, the reasons, and the edge cases. Each flag has a
`test/fork/deterministic_*.c`; the suite baseline forces every flag **off** and
tests opt in with `WITH_CONFIG(...)` (see the **Test harness** note in
[`FORK.md`](FORK.md)).

The battle AI is taught every rule, so it values moves by what will actually happen.
Only the exceptions are noted below.

### `DETERMINISTIC_CRITICAL_HITS`

Removes the random crit roll. Crits land only when *guaranteed*: always-crit moves,
Laser Focus, Merciless vs. a poisoned target, or crit stages that reach 1/1 odds.
Boosts that would otherwise do nothing get a guaranteed trigger instead:

- **Focus Energy / Dragon Cheer** arm one guaranteed crit on the battler's next attack.
- **Super Luck** crits on the holder's first turn on the field.
- **High-crit-ratio moves** (Slash, Leaf Blade, …) crit on the same super
  effective / STAB condition as
  [additional effects](#deterministic_additional_effects). The AI's damage
  prediction does not credit this one.

Battle Armor, Shell Armor and Lucky Chant still block crits.

### `DETERMINISTIC_DAMAGE`

Tuning: `DETERMINISTIC_DAMAGE_BASE_PERCENT`, `DETERMINISTIC_DAMAGE_TURN_INCREMENT`.

Replaces the random 85%–100% damage roll with a fixed multiplier that climbs with
the battle's turn count: 92% on turn 1, +1% per elapsed turn. **Intentionally
uncapped**: from turn 10 on it exceeds 100%, so prolonged battles deal more than the
stock maximum. Player-facing text calls it the battle's **intensity** (the Battle
Info Field page and the Escalate ability's message). The **Escalate** ability adds a
running bonus on top; see [NEW_ABILITIES.md](NEW_ABILITIES.md#case-study-escalate).

### `DETERMINISTIC_FLINCH`

An **anti flinch-lock cap** layered on `DETERMINISTIC_ADDITIONAL_EFFECTS`, which
requires it: a flinch is first gated on super effective / STAB like any other effect,
and then can't be applied to a foe that was flinched the previous turn, so a fast
flincher can't chain it into a lock. Guaranteed flinches (chance ≥ 100%) and
**Fake Out** / any first-turn-only flincher are exempt from both. Inner Focus, Shield
Dust and Covert Cloak are unchanged.

### `DETERMINISTIC_ADDITIONAL_EFFECTS`

A move's chance-based additional effect (burn, paralysis, a stat drop, flinch, …)
lands on a fixed condition:

- If the move's type **can** be super effective (every type but Normal), only on a
  super effective hit: Fire Punch burns only a Fire-weak target.
- If it **never** can (Normal), only when the move is **STAB**: Body Slam paralyzes
  only from a Normal user.

Guaranteed (≥ 100%) and chance-less primary effects always land.

**Serene Grace** and the **Pledge Rainbow** would be near-useless here, so they make
the effect *certain* instead, bypassing the gate. That includes flinch, which still
keeps the anti-lock cap. They are detected as "computed chance > base chance", so any
source of a chance boost qualifies.

**G-Max Replenish**'s own 50% berry-recovery flip always succeeds.

### `DETERMINISTIC_PARALYSIS`

Tuning: `DETERMINISTIC_PARALYSIS_PP_TAX`, `DETERMINISTIC_PARALYSIS_PRIORITY_TAX`.

Paralysis no longer costs turns (the 25% roll) or Speed. Instead every move the
paralyzed battler uses costs **1 extra PP** and has **1 less priority**. **Quick
Feet** is exempt from both. Dynamax moves are taxed like anything else: a damaging Max
Move's priority 0 and **Max Guard**'s +4 both take the drop.

The full-paralysis roll still consults `RNG_PARALYSIS` with a guaranteed pass, so
`PASSES_RANDOMLY` tests stay valid.

### `DETERMINISTIC_HOLD_EFFECTS`

Turns chance-to-trigger hold items into guaranteed one-shot **entry items**: the
effect always fires, but only in the holder's opening window, and the item is then
consumed with a message.

- **Attacking items** (Quick Claw, crit and flinch items) use `IsBattlersFirstTurn`:
  leads and mid-battle switch-ins each get one window.
- **Defending items** (Focus Band) use `IsBattlersEntryTurn`: the first turn the holder
  actually faces an attack, and not the turn after. `IsBattlersFirstTurn` is wrong here
  because it is true for *two* turns after a mid-battle switch. A faint replacement,
  sent in after the foe already acted, still gets its window on its first playable turn.

The items:

- **Focus Band**: a Focus Sash that works from **any** HP. A multi-hit move still gets
  around it.
- **Quick Claw**: always moves first in its bracket on the entry turn.
- **Scope Lens / Razor Claw / Lucky Punch (Chansey) / Leek (Farfetch'd)**: the first
  *landed* attack is a guaranteed crit (crit-blockers still apply).
- **Lansat Berry**: at its HP threshold, the holder's next attack is a guaranteed crit,
  not a crit stage that determinism could never cash in.
- **King's Rock / Razor Fang**: flinch on the first attack that didn't itself flinch
  the target, including one whose own flinch was gated out by
  `DETERMINISTIC_ADDITIONAL_EFFECTS`. If the flinched target faints before the move
  ends, the item stays unspent. Like Fake Out, this bypasses the anti-lock cap.
- **Blunder Policy** is not an entry item. Its stock trigger (the holder's move
  missing) is unreachable under `DETERMINISTIC_ACCURACY_EVASION`, so it arms whenever a
  target avoids the attack outright: Protect and the guard moves, semi-invulnerability,
  Psychic Terrain, a type immunity, a blocking ability or an Air Balloon. In doubles
  **any** avoiding target arms it. The payout is stock (+2 Speed, one-shot). With the
  accuracy flag off, the stock miss trigger works as well.
- **Starf Berry** raises the holder's highest stat instead of a random one.

Evasion items (BrightPowder, Lax Incense) belong to `DETERMINISTIC_ACCURACY_EVASION`.

### `DETERMINISTIC_ACCURACY_EVASION`

Tuning: `DETERMINISTIC_OHKO_MAX_HP_PERCENT`, `DETERMINISTIC_EXTRA_MISS_COST_PERCENT`.

Accuracy and evasion stop being a coin flip and become a **PP economy**. Every move
that reaches the accuracy roll hits; semi-invulnerability, Protect and immunities are
resolved earlier and still avoid it.

**Max PP scaling.** A move with accuracy between 50 and 100 (exclusive) has its max PP
scaled down by that accuracy, rounded down: 5 PP at 80% becomes 4, 10 PP at 85%
becomes 8. Two effects are priced at 72% of their real accuracy, because their miss
cost more than a wasted turn:

- `EFFECT_TRIPLE_KICK` (Triple Kick, Triple Axel) rolled accuracy per *strike*, and
  now always lands all three.
- `EFFECT_RECOIL_IF_MISS` (Jump Kick, High Jump Kick, Axe Kick, Supercell Slam) staked
  half the user's HP on the roll. The crash still fires into Protect or a type
  immunity, so the counterplay stays.

72 is **tuned**, not derived: it puts Triple Axel's lifetime-output cut (−28%) level
with what plain scaling does to Focus Blast (−29%). `EFFECT_POPULATION_BOMB` also rolls
per strike but is deliberately not discounted: it already pays in strike count (see
[move results](#deterministic_move_results)).

**Per-use PP.** For moves targeting opponents, each net stage of accuracy/evasion in
the user's favor recovers 1 PP and each stage against costs 1. Doubles sums both foes.
A use always spends at least 1 PP, spends the last PP if it can't pay in full, and
never recovers past max. It reads the same net stage as the stock hit calc, so Keen Eye,
Unaware, Foresight, Mind's Eye, Compound Eyes and Victory Star (a living partner's
too) carry over.

**Flat taxes** of 1 PP stack on top: BrightPowder / Lax Incense, Sand Veil, Snow Cloak
and Tangled Feet on offensive moves into the holder; Wonder Skin on status moves; Hustle
on the user's own physical moves.

**Exemptions.** **No Guard** applies for *and against* its holder: a move used by or
against one pays no stage or flat tax, but still recovers PP from favorable stages.
Known gap: Hustle's tax sits outside the per-target loop, so a Hustle attacker into a No
Guard defender still pays it. **Micle Berry** gives its next move the same treatment for
stages plus a flat 1 PP, but only with `BUFF_MICLE_BERRY` off; by default the Berry
revives a fainted ally instead.

**OHKO moves** always hit for 40% of the target's max HP. Sturdy, Dynamax, a
higher-level target and type immunity still block them.

**Exactly-50% moves** (Zap Cannon, Inferno, DynamicPunch) require a recharge turn like
Hyper Beam.

**Move info.** The in-battle move submenu (L on move select) shows the move's projected
net PP cost this turn in place of `ACC`. `GetProjectedMovePPCost` mirrors
`CancelerPPDeduction`, so a change to one needs the other; single-target moves are
projected against the first live foe.

### `DETERMINISTIC_ABILITIES`

Abilities that roll dice pay off on board state instead.

- **Contact and on-hit abilities always attempt their effect** (the usual immunity,
  Substitute and contact checks still gate it): Static, Poison Point, Poison Touch,
  Flame Body, Toxic Chain, Cursed Body, and Cute Charm, which also drops the
  opposite-gender requirement.
- **Effect Spore** stops being a status ability: it always lowers the contact
  attacker's accuracy one stage. Grass types, Overcoat and Safety Goggles are still
  immune. Since moves never miss, that stage costs the attacker 1 extra PP per move in
  the [PP economy](#deterministic_accuracy_evasion).
- **Stench** always flinches on the holder's first turn out, and only then. It
  resolves before attacker hold items, so it precedes a King's Rock flinch.
- **Quick Draw** always moves first in its bracket on the holder's first turn out, and
  only then.
- **Shed Skin** and **Healer** always cure. **Harvest** always recovers a used berry,
  and in sun also heals 1/16 max HP.
- **Moody** *sets* all seven stat stages, accuracy and evasion included (ignoring
  `B_MOODY_ACC_EVASION`), each end of turn to the next step of a fixed swing: −1, +1,
  −2, +2, −3, +3, −6, +6, then alternating −6/+6. It is a direct set like Haze, so
  Contrary, Simple and stat-change reactions don't apply, and it restarts on switch-in.
  Both sides can plan around the alternating windows of strength and weakness.
- **Pickup** takes the first valid used item in a fixed order: self, partner,
  directly opposing foe, across foe.
- **Trace** in doubles copies the directly opposing foe when traceable, else the other.
- **Forewarn** breaks ties by battler/move-slot order. Under `FEATURE_FOREWARN_MATCHUP`
  the pick never draws RNG, whatever this flag says.
- **Rivalry** keys off shared type instead of gender: +25% sharing a type, −25%
  sharing none.

The AI treats Shed Skin and rained-on Hydration as wasting any status it inflicts.
**Healer is deliberately not modelled**: it cures the partner, not the holder, so it
would need a doubles-only partner lookup.

**Out of scope:** overworld ability RNG (post-battle Pickup finds; Cute Charm,
Synchronize and other encounter biases), deferred to the Battle Pyramid survival rework.

### `DETERMINISTIC_STATUS`

Tuning: `DETERMINISTIC_INFATUATION_TURNS`, `DETERMINISTIC_INFATUATION_DMG_PERCENT`,
`DETERMINISTIC_SLEEP_TURNS`.

- **Infatuation** ignores gender. The battler always acts, but its moves **against the
  loved target deal 50% damage**, for 2 of its actions.
- **Sleep** always lasts 3 turns, which costs **two actions**: the counter drops when
  the sleeper *tries to act*, and on the turn it reaches 0 the mon wakes and still
  acts. That matches the expected value of vanilla's 1–3 missed actions.
  - A faster attacker still sees a sleeping target on the wake turn, so sleep-gated
    moves (Dream Eater, Nightmare) get two windows per application.
  - **Rest is not governed by this flag**; it hardcodes its own 3.
  - **Early Bird** subtracts 2 per attempt, so it halves sleep rather than shedding it.
- **Dynamax resists sleep** (`src/fork/dynamax_sleep.c`): a fixed sleep would eat two of
  its three turns, so a Dynamaxed battler is immune, and Dynamaxing wakes a sleeping
  battler and clears pending Yawn drowsiness.
- **Confusion** is a one-time tax. On its first confused action the battler takes
  **one** guaranteed typeless self-hit (40 BP, or 60 under `BUFF_CONFUSION_SELF_DAMAGE`)
  but **still carries out its move**; it snaps out on its next action. The volatile
  lingers in between on purpose, so a faster foe can neither chain confusion into an
  action lock nor refresh it. A self-hit that would KO ends the move. Infinite
  confusion never snaps out and self-hits on every action.

Freeze is out of scope (the frostbite-over-freeze config handles it). The AI risk
heuristics that treat a confused foe as possibly incapacitated (Focus Punch and Counter
safety) are not retuned.

### `DETERMINISTIC_MOVE_RESULTS`

Tuning: the counts below, listed under the flag in
[`config/deterministic.h`](../include/config/deterministic.h).

- **Multi-hit** 2–5 moves always hit 3 times; Skill Link and Loaded Dice guarantee 5.
- **Population Bomb** would land all 10 strikes now that every strike hits, so it is
  toned down to 5; Loaded Dice or Skill Link restore 10. Other fixed-count moves are
  untouched.
- **Protect**-family moves always fail on consecutive use.
- **Rampage** moves (Thrash, Outrage, Petal Dance) always last 2 turns.
- **Speed ties** follow a fixed ladder, inverted under Trick Room: higher raw base
  Speed, then lighter weight, then higher remaining HP%, and only then random.
- **Binding** moves last 4 turns, or 7 with Grip Claw.
- **Tri Attack** burns a target whose Attack is higher, frostbites one whose Sp. Atk is
  higher, and paralyzes on a tie.
- **Dire Claw** paralyzes if the target's Speed beats either defense, sleeps on a
  three-way Speed/Def/SpD tie, else poisons.
- **Magnitude**'s power follows the attacker:target weight ratio (like Heavy Slam),
  within its 10–150 range.
- **Present** always damages a foe (80 BP) and always heals an ally (1/4 HP).
- **Fickle Beam** doubles only on a super effective hit.
- **Shell Side Arm** is physical on a projected-damage tie.
- **Roar, Whirlwind, Dragon Tail and Red Card** drag out the next living party member
  in slot order (wrapping), so party order matters.
