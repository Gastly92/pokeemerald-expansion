#ifndef GUARD_CONFIG_BUFF_H
#define GUARD_CONFIG_BUFF_H

// fork-owned config file. These BUFF_* flags are an ongoing fork project
// to rebalance items and other game functionality, usually as compensation for
// other changes we make (e.g. the DETERMINISTIC_* project trades random upsides
// away, so some items get buffed to keep battles balanced). Each flag improves
// one specific thing; FALSE = stock pokeemerald-expansion behavior.
//
// These #defines are the *production* defaults. The flags are also registered
// into the runtime config system (BUFF_CONFIG_DEFINITIONS in
// constants/config_changes.h), so code reads them via GetConfig(BUFF_X) and
// battle tests can toggle them per-test with WITH_CONFIG(BUFF_X, TRUE/FALSE).
// The test baseline forces every flag off (see TestInitConfigData) so the
// inherited suite keeps exercising stock behavior; the dedicated
// test/battle/buff_*.c files opt in explicitly. To add a new flag: add a
// #define here and one line in BUFF_CONFIG_DEFINITIONS.

// When TRUE, Shell Bell recovery is buffed from the stock 1/8 of the damage dealt
// to 1/BUFF_SHELL_BELL_DENOMINATOR (1/4 by default). The toggle is registered in
// the runtime config system (BUFF_CONFIG_DEFINITIONS) so battle tests can flip it
// per-test; the magnitude lives in the plain compile-time constant below. This
// mirrors how DETERMINISTIC_DAMAGE pairs a registered toggle with unregistered
// BASE_PERCENT/TURN_INCREMENT tuning. See TryShellBell() in
// src/battle_hold_effects.c.
#define BUFF_SHELL_BELL TRUE

// Heal divisor used when BUFF_SHELL_BELL is on: HP recovered = damage dealt /
// BUFF_SHELL_BELL_DENOMINATOR (4 -> 1/4). Stock behavior (flag off) instead
// divides by the item's holdEffectParam (8 -> 1/8). Lower = more healing; must be
// nonzero. Ignored when BUFF_SHELL_BELL is FALSE.
#define BUFF_SHELL_BELL_DENOMINATOR 4

// When TRUE, Leech Seed is buffed in two ways:
//  - Multiple battlers can seed the same target ("stacking"). Each seeder drains
//    the victim independently every turn, so a doubly-seeded foe loses HP twice
//    per turn, one share going to each seeder.
//  - Using Leech Seed on a foe *you already seed* no longer just fails - it deals
//    an immediate drain (instead of wasting the turn). Seeding a foe that only
//    *another* battler has seeded stacks your seed on instead of failing.
//    That immediate drain ignores the victim's Substitute, exactly as the end-turn
//    tick does - the seed is already on the mon behind it. A *first* seed is still
//    blocked by a Substitute, as in vanilla.
// The per-tick (and immediate) drain fraction is 1/BUFF_LEECH_SEED_DENOMINATOR.
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS)
// so battle tests can flip it per-test; the magnitude lives in the plain
// compile-time constant below. Stock behavior (flag off): a single seeder, and
// re-seeding an already-seeded foe fails. See HandleSetEffectLeechSeed() in
// src/battle_script_commands.c and HandleEndTurnLeechSeed() in
// src/battle_end_turn.c.
#define BUFF_LEECH_SEED TRUE

// Drain divisor used for Leech Seed when BUFF_LEECH_SEED is on: HP drained per
// seeder per turn (and on an immediate re-drain) = victim's max HP /
// BUFF_LEECH_SEED_DENOMINATOR. Stock behavior (flag off) is always 1/8. Lower =
// more draining; must be nonzero. Kept at 8 so the per-tick rate matches vanilla
// by default - the buff is the stacking + immediate re-drain, not a bigger tick.
#define BUFF_LEECH_SEED_DENOMINATOR 8

// When TRUE, using a burn-inflicting *status* move (Will-O-Wisp) on a foe that is
// already burned no longer fails with "is already burned!" - the existing burn
// flares up for an immediate extra tick of 1/BUFF_REBURN_DENOMINATOR max HP
// (halved by Heatproof, like the end-turn tick). Every block that would stop a
// fresh burn still stops the tick: Fire type, Water Veil / Water Bubble / Thermal
// Exchange, Comatose, Purifying Salt, Leaf Guard, Flower Veil, Misty Terrain,
// Safeguard, Substitute; Magic Guard takes no tick. Damaging moves with a burn
// secondary (Scald, Flamethrower...) are unaffected. The toggle is registered in
// BUFF_CONFIG_DEFINITIONS so battle tests can flip it per-test. See
// src/fork/buff_status_reapply.c (hooked from HandleSetEffectNonVolatile).
#define BUFF_REBURN TRUE

// Divisor for the BUFF_REBURN tick: damage = target's max HP /
// BUFF_REBURN_DENOMINATOR. 8 -> 1/8, double the Gen 7+ end-turn burn tick, so a
// re-burn is worth a turn. Must be nonzero. Ignored when BUFF_REBURN is FALSE.
#define BUFF_REBURN_DENOMINATOR 8

// When TRUE, a poison *status* move used on a foe that is already poisoned no
// longer fails - the poison flares for an immediate extra tick:
//  - Poison Powder / Poison Gas on any poisoned foe: a regular 1/8 max HP tick
//    (a badly poisoned foe's Toxic counter is left alone).
//  - Toxic on a badly poisoned foe: the Toxic counter advances and ticks, exactly
//    like an extra end-turn tick (n/16, n capped at 15).
//  - Toxic on a regularly poisoned foe: upgrades it to bad poison (through the normal
//    status path, so Poison Puppeteer etc. still trigger) and ticks as Toxic's first
//    turn (1/16); the end-turn tick then continues from 2/16.
// Every block that would stop a fresh poison still stops it (Poison/Steel type
// unless the user has Corrosion, Immunity, Pastel Veil, Misty Terrain, Safeguard,
// Substitute...). Magic Guard takes no tick and Poison Heal would heal from it, so
// both still fail. Damaging moves with a poison secondary are unaffected. See
// src/fork/buff_status_reapply.c (hooked from HandleSetEffectNonVolatile).
#define BUFF_REPOISON TRUE

// When TRUE, a paralysis *status* move (Thunder Wave, Stun Spore, Glare) used on a
// foe that is already paralyzed no longer fails - the paralysis flares and every one
// of the foe's moves loses BUFF_REPARALYZE_PP PP (never below 0). This leans on
// DETERMINISTIC_PARALYSIS, under which paralysis is already a PP tax. Every block
// that would stop a fresh paralysis still stops it (Electric type, Ground vs Thunder
// Wave, Limber, Misty Terrain, Safeguard, Substitute...), and it fails if the foe
// has no PP left to lose. Magic Guard does not block it (no damage is dealt).
// Damaging moves with a paralysis secondary are unaffected. See
// src/fork/buff_status_reapply.c (hooked from HandleSetEffectNonVolatile).
#define BUFF_REPARALYZE TRUE

// PP each of the foe's moves loses on a BUFF_REPARALYZE drain. Ignored when
// BUFF_REPARALYZE is FALSE.
#define BUFF_REPARALYZE_PP 1

// When TRUE, the two accuracy-boosting hold items get a purpose again under
// DETERMINISTIC_ACCURACY_EVASION. That flag removes accuracy as a hit/miss axis and
// replaces it with a PP economy, but it only carried the DEFENDER's half across:
// BrightPowder / Lax Incense still tax the attacker a PP (GetDeterministicMoveTargetPPTax),
// while Wide Lens and Zoom Lens kept multiplying an accuracy figure that nothing reads --
// DoesMoveMissTarget() returns FALSE before it ever calls GetTotalAccuracy(). Both items
// are therefore completely dead in a shipped build, exactly the hole Blunder Policy was in.
// This flag closes it from the attacker's side, mirroring how the fork repurposed the
// accuracy-boosting ABILITIES (Compound Eyes / Keen Eye / Illuminate) into evasion-ignore:
//   - Wide Lens (HOLD_EFFECT_WIDE_LENS): the holder's moves stop paying the flat evasion
//     taxes -- a target's BrightPowder / Lax Incense, Sand Veil in sand, Snow Cloak in
//     snow, Tangled Feet while confused, Wonder Skin against a status move.
//   - Zoom Lens (HOLD_EFFECT_ZOOM_LENS): the same, AND the whole stat-stage half of the
//     axis is ignored -- BOTH the target's evasion boosts and the holder's OWN accuracy
//     drops (e.g. from Sand Attack). That is the entire ignorePenalties treatment No Guard
//     and Micle Berry already get, reused wholesale rather than reimplemented, which is why
//     the accuracy-drop half comes along. Only on turns the holder moves second, its stock
//     condition, lifted verbatim from GetTotalAccuracy(). Stronger in a narrower window,
//     mirroring its bigger stock boost (holdEffectParam 20 vs Wide Lens's 10).
// PURE BOON, like every other accuracy source in the PP economy: these only ever cancel a
// penalty, never turn into a refund, so an accuracy item can reduce a move's cost to the
// base 1 PP but never below it. Against a target with no evasion trick at all they do
// nothing. See GetAccuracyItemRelief() in src/fork/deterministic_moves.c, and its two
// consumers -- CancelerPPDeduction() in src/battle_move_resolution.c and the move-info
// projection GetProjectedMovePPCost() in src/fork/deterministic_moves.c.
#define BUFF_ACCURACY_ITEMS TRUE

// When TRUE, Wide Lens and Zoom Lens additionally act as what a lens actually is -- an
// instrument for SEEING. They feed the B_FRONTIER_BATTLE_INFO viewer's reveal bits
// (fork-docs/BATTLE_INFO.md, "Reveal gating"), which normally only fill in as the player
// genuinely witnesses something, so an unseen foe's item/ability/moves read "?".
//   - Wide Lens -- BREADTH. Reveals the HELD ITEM of every foe the player has seen. Shallow,
//     unconditional, and across the whole opposing team, so it maps out items that never
//     announce themselves (Choice items, Assault Vest, Heavy-Duty Boots, type items) and
//     would otherwise stay "?" for the whole battle.
//   - Zoom Lens -- DEPTH. Reveals a single foe's CHOSEN ABILITY and FULL MOVESET, but only
//     once that foe has actually used a move: you learn it by watching it act. That is the
//     same "observe, then know" identity its moving-second PP window has, generalised from
//     one turn to the battle.
// Why this is worth an item slot HERE specifically: the roster deliberately carries several
// builds per species so a foe's set can't be read off its species (fork-docs/FRONTIER_ROSTER.md),
// and the Factory AI runs AI_FLAG_OMNISCIENT (via AI_FLAG_SMART_TRAINER in
// B_FRONTIER_HARD_AI_FLAGS) -- it already knows the player's moves, abilities and items. So the
// lenses are the player's way of closing exactly that gap. A lens on an AI mon does nothing,
// which is the point rather than an oversight.
// The lens does NOT see through Illusion: reveals are skipped for a foe whose Illusion is
// currently ON, since the viewer is showing the disguise and revealing the real ability or
// moveset would leak the Zoroark. Illusion is a projection, not concealment.
// Requires B_FRONTIER_BATTLE_INFO (Frontier facilities bar the Pyramid); outside the viewer
// there is nothing to reveal into. Implemented entirely in the fork-owned viewer --
// ApplyAccuracyItemReveals() in src/fork/frontier_battle_info.c, run when the player opens
// INFO -- so no upstream file is touched. Independent of BUFF_ACCURACY_ITEMS (the PP relief);
// either can ship without the other.
#define BUFF_ACCURACY_ITEMS_REVEAL TRUE

// When TRUE, the type-boosting hold items hit harder: instead of the stock +20%
// they multiply matching-type moves by 1 + BUFF_TYPE_BOOST_PERCENT/100 (+40% by
// default). This covers both item classes that share the effect site -- the 23
// generic HOLD_EFFECT_TYPE_POWER items (Charcoal, Mystic Water, Magnet, Black
// Glasses, Silk Scarf, Sharp Beak, ...) and the 17 HOLD_EFFECT_PLATE items, which
// are Arceus's version of the same thing. Silvally's memories and Genesect's drives
// are a different hold effect and are untouched.
//
// Why: at the stock +20% these items are dominated by every other damage item in
// the slot, so nothing has a reason to hold one. Choice Band/Specs give 1.5x for a
// move lock, Life Orb 1.3x for 10% recoil, and Expert Belt gives the *same* 1.2x on
// any super-effective move rather than on one type -- so a type item was a strictly
// narrower Expert Belt, and lost to Life Orb outright on any set that is not a pure
// mono-attacker. At +40% the item has a real identity: better than Life Orb when a
// set's damage is concentrated in one type, still worse than it on a coverage set,
// and still short of Choice Band, which keeps the Choice items' niche intact.
//
// The magnitude mirrors BUFF_SHELL_BELL's shape -- a registered toggle plus a plain
// compile-time constant for the number -- and the +20% -> +40% jump is the same
// "double the bonus" move that flag made with 1/8 -> 1/4.
//
// Note the buffed path uses BUFF_TYPE_BOOST_PERCENT directly rather than scaling the
// item's own holdEffectParam, so it also overrides the pre-Gen-4 +10% that
// I_TYPE_BOOST_POWER would otherwise select. Stock behavior (flag off) reads the
// param as usual. Only the attacker's side of CalcDamage is touched, so the AI's
// damage prediction picks the change up for free -- it runs the same calc. See the
// HOLD_EFFECT_TYPE_POWER case in CalcDamage(), src/battle_util.c.
#define BUFF_TYPE_BOOST_ITEMS TRUE

// Power bonus applied to matching-type moves when BUFF_TYPE_BOOST_ITEMS is on, as a
// percentage: 40 -> 1.4x. Stock behavior (flag off) instead uses the item's own
// holdEffectParam (TYPE_BOOST_PARAM, 20 -> 1.2x). Higher = more damage. Ignored when
// BUFF_TYPE_BOOST_ITEMS is FALSE.
#define BUFF_TYPE_BOOST_PERCENT 40

// When TRUE, the one-shot Gems are raised from the stock +30% to +BUFF_GEM_PERCENT
// (+60% by default) on the matching-type move they are spent on. The Gem is still
// consumed on use -- the magnitude is the only thing that changes.
//
// Why: BUFF_TYPE_BOOST_ITEMS raised the generic type items to +40% for good reasons, and
// knocked the Gems over as collateral. A Gem restricts by type in exactly the same way a
// Charcoal does, so at +30% it was a strictly worse Charcoal: less damage, on one move,
// and then gone. The roster shows it -- 9 of the 11 sets holding a Gem are straight damage
// sets that would hit harder today with the type item instead, and the other 2 are on
// Acrobatics, where CONSUMING the item is the actual point.
//
// Why +60% rather than a bigger number: a Gem is (boost x 1 turn) against a type item's
// (boost x every turn), so the break-even against +40% is 1.5 uses. At +60% the Gem wins
// when its type is clicked ONCE, ties at one and a half, and loses from two uses on --
// and it loses to Life Orb's +30%-on-everything from two attacks on. That makes it the
// one-turn nuke for a coverage move rather than a general damage item, which is a niche
// nothing else in the slot owns: every alternative takes back over the moment the holder
// attacks twice. A bigger number would start dominating the permanent items instead of
// sitting beside them, which is the mistake this flag exists to undo.
//
// Consequence for set authors: a Gem belongs on a COVERAGE move, not on a set's main
// STAB. A mono-attacker clicking one type all battle still wants the type item. See
// fork-docs/LINE_REVIEW.md.
//
// The Acrobatics / Unburden sets are unaffected in kind -- consumption is unchanged, and
// they simply hit harder on the turn they spend the Gem.
//
// The magnitude mirrors BUFF_SHELL_BELL and BUFF_TYPE_BOOST_ITEMS -- a registered toggle
// plus a plain compile-time constant for the number -- and +30% -> +60% is the same
// "double the bonus" move those two made with 1/8 -> 1/4 and +20% -> +40%.
//
// Implemented where the boost is ARMED rather than where it is applied: gemParam is
// latched once in SetTypeBeforeUsingMove() (src/battle_main.c) and read later by
// CalcDamage(), so overriding it at the single assignment site covers every consumer --
// including the AI, which runs the same damage calc and picks the change up for free.
#define BUFF_GEMS TRUE

// Power bonus a Gem gives when BUFF_GEMS is on, as a percentage: 60 -> 1.6x on the move
// it is spent on. Stock behavior (flag off) instead uses the item's own holdEffectParam
// (GEM_BOOST_PARAM, 30 in Gen 6+ and 50 before it). Higher = more damage. Ignored when
// BUFF_GEMS is FALSE.
#define BUFF_GEM_PERCENT 60

// When TRUE, the species-signature type items are locked to their own species AND put on
// the same scale as the generic type items (+BUFF_TYPE_BOOST_PERCENT, +40% by default).
// Two halves of one rule:
//
//   Arceus's 17 Plates      -- stock lets ANY holder take the boost; this locks it to Arceus.
//   Silvally's 17 Memories  -- stock gives NO multiplier at all; this grants one.
//   Genesect's 4 Drives     -- stock gives NO multiplier at all; this grants one.
//   Soul Dew, Adamant Orb, Lustrous Orb, Griseous Orb/Core -- already species-locked
//                              upstream; this only raises them off the stock +20%.
//
// Why the boost: BUFF_TYPE_BOOST_ITEMS took the generic items (Charcoal, Mystic Water, ...)
// to +40% and left these behind, which inverted the point of a signature item. A Memory or
// Drive gives no damage bonus whatever, so every Silvally and Genesect set holding one was
// playing a permanent item down. (An earlier version of this comment added that Silvally
// "cannot even decline one" because FORM_CHANGE_ITEM_HOLD reverts the forme. That is not true
// in a frontier battle: nothing on the battle path invokes FORM_CHANGE_ITEM_HOLD -- only the
// party menu, the PC and givemon do -- so a set naming a forme keeps it whatever it holds.
// The reason to fix the Memories was the dead item itself, not a forced hold.) The orbs were beaten by a generic item
// on their own signature types: Latios hits harder with Dragon Fang (+40% Dragon) than with
// Soul Dew (+20% Dragon AND Psychic), which is why the roster gave it Dragon Fang.
//
// Why one number for both the one-type and two-type items: each of these boosts exactly its
// holder's STAB package and nothing else. Arceus is mono-typed, so its Plate covers its whole
// identity; Latios is Dragon/Psychic and Dialga Steel/Dragon, so Soul Dew and Adamant Orb
// cover theirs. "One type" and "two types" are the same rule read on different mons, so there
// is no second magnitude to pick.
//
// Why the lock: without it the boost hands out 21 more Charcoal-clones to the whole roster,
// which is a capacity change dressed up as a fix -- and it costs Arceus, Silvally and Genesect
// the one thing that makes their item theirs. Note Genesect is the odd member: a Drive re-types
// Techno Blast but NOT Genesect, which stays Bug/Steel on every forme, so a Drive is +40% on a
// non-STAB type where a Memory is +40% on top of STAB.
//
// Depends on BUFF_TYPE_BOOST_ITEMS for its magnitude: this flag says signature items sit on
// the same scale as the generic ones, so with BUFF_TYPE_BOOST_ITEMS off they follow the generic
// items back down to stock (and a Memory/Drive, which has no stock multiplier, gives nothing).
// The species LOCK half applies either way. Both on is the shipping configuration.
//
// Site: the attacker's hold-effect switch in CalcDamage(), src/battle_util.c -- Memory and
// Drive join the shared HOLD_EFFECT_TYPE_POWER / HOLD_EFFECT_PLATE body, which the
// SignatureTypeItemAllowed() helper guards. Only the attacker's side is touched, so the AI's
// damage prediction picks the change up for free; it runs the same calc.
#define BUFF_SIGNATURE_TYPE_ITEMS TRUE

// When TRUE, the two FLAT-healing hold items heal maxHP/BUFF_FLAT_HP_DENOMINATOR instead of
// the stock flat 10 HP (Oran Berry) and 20 HP (Berry Juice).
//
// Why: a flat number does not survive the jump to the frontier's Level 50. Ten HP is roughly
// 5-7% of a typical Level 50 pool and twenty is 10-13%, against Sitrus Berry's 25% in the same
// slot -- so both were strictly worse Sitrus Berries, and the roster held neither on a single
// set. Scaling fixes the level-dependence at the root rather than picking a bigger flat number
// that breaks again at another level.
//
// Why the SAME denominator as Sitrus, rather than a smaller one for Oran and a bigger one for
// Berry Juice: because a duplicate is the point. Only one of each item can appear per team
// (src/battle_frontier.c), so an item on many sets is drafted LESS often -- and Sitrus sits on
// 103 sets, the third most crowded item in the roster. Two more items that heal exactly what
// Sitrus heals are two more uncontested draft slots its sets can move onto, which is the same
// reasoning that put Sea and Wave Incense on the roster as Mystic Water clones and Lax Incense
// as a byte-identical Bright Powder.
//
// Giving Berry Juice a BIGGER heal was considered and rejected. The drawback that would have
// paid for it -- that Ripen cannot double it and Harvest cannot regrow it -- applies to 34 of
// the 1492 species carrying innates, 2.3%. For the other 97.7% a bigger Berry Juice is simply
// a strictly better Sitrus, which is power creep against a 103-set staple rather than an
// identity. At an equal number it keeps a real identity for free, because it is not a Berry:
// innate Unnerve (44 species) blocks Sitrus but not Berry Juice, while innate Ripen/Harvest
// (34 species) amplify Sitrus but not Berry Juice. Same power, opposite matchups -- a
// sidegrade rather than an upgrade.
//
// Keyed on the two ITEMS rather than on HOLD_EFFECT_RESTORE_HP, deliberately. Sitrus shares
// that hold effect whenever I_SITRUS_BERRY_HEAL < GEN_4 (config/item.h), and this build only
// escapes that because it sits at GEN_LATEST, which routes Sitrus through
// HOLD_EFFECT_RESTORE_PCT_HP instead. Keying on the hold effect would mean silently
// rebalancing Sitrus -- the roster's third most-used item -- if that config ever moved.
//
// Site: ItemHealHp() in src/battle_hold_effects.c, the FIXED_HEAL_AMOUNT branch.
#define BUFF_FLAT_HP_ITEMS TRUE

// Heal divisor used when BUFF_FLAT_HP_ITEMS is on: HP recovered = max HP / this. 4 matches
// Sitrus Berry's 25% on purpose -- see the note above on why a duplicate is the goal. Lower =
// more healing; must be non-zero. Ignored when BUFF_FLAT_HP_ITEMS is FALSE, which restores the
// items' own flat holdEffectParam (10 and 20).
#define BUFF_FLAT_HP_DENOMINATOR 4

// When TRUE, the self-hit a confused battler takes is raised from the stock 40 BP to
// BUFF_CONFUSION_SELF_DAMAGE_POWER (60 by default). Nothing else about confusion moves:
// it is the same typeless, never-critical, no-random-factor physical hit calculated off the
// battler's own Attack and Defense, with the same duration, messages and interactions
// (Focus Sash, Ice Face, Disguise, Rage Fist, no Gem consumption).
//
// Why: DETERMINISTIC_STATUS turned confusion from a 2-5 turn chain of 50/33% self-hit rolls
// into a ONE-TIME tax -- the battler self-hits on its first confused action, still carries out
// its chosen move, and snaps out on its next action (fork-docs/DETERMINISM.md, "Confusion").
// That deliberately removed the action denial that was confusion's whole threat, and what it
// left behind is a single 40-BP typeless hit: at the frontier's Level 50 that is roughly 8-12%
// of a bulky target's HP, which a Sitrus Berry pays back in one turn. So a turn spent on
// Confuse Ray, Supersonic, Swagger or Flatter bought almost nothing, and the AI's own valuation
// was cut to WEAK_EFFECT to say so. At 60 BP the one guaranteed hit is worth the turn that
// applied it -- confusion becomes a damage tool with a delivery the target cannot dodge or
// resist, rather than a status that no longer does what its name implies.
//
// Why a damage raise rather than restoring the lockout: the lockout is exactly what
// DETERMINISTIC_STATUS exists to remove (a faster foe could chain confusion into an action
// lock, decided by a coin flip). Paying for it in guaranteed damage keeps the determinism.
// Why +50% (60) rather than doubling (80): 80 was tried first and felt too strong in play.
//
// One interaction worth knowing: under DETERMINISTIC_STATUS a self-hit that WOULD KO falls back
// to the stock behavior (the move is denied and the battler faints). A bigger self-hit reaches
// that branch more often, so confusion on an already-worn battler is closer to vanilla.
//
// Applies to both confusion paths -- the DETERMINISTIC_STATUS one-time tax and the stock
// per-action roll -- so the flag is meaningful whichever way DETERMINISTIC_STATUS is set. The
// separate DISOBEYS_HITS_SELF self-hit in CancelerObedience() shares the stock 40 BP and is
// deliberately NOT touched: that is a disobedience penalty on an over-levelled traded mon, not
// the confusion status. The AI's valuation is raised in step (IncreaseConfusionScore,
// src/battle_ai_util.c).
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS) so battle
// tests can flip it per-test; the magnitude lives in the plain compile-time constant below.
// See GetConfusionSelfDamagePower() in include/fork/buff_confusion.h and its two call sites in
// CancelerConfused(), src/battle_move_resolution.c.
#define BUFF_CONFUSION_SELF_DAMAGE TRUE

// Base power of the confusion self-hit when BUFF_CONFUSION_SELF_DAMAGE is on. Stock behavior
// (flag off) is 40; 80 was tried and found too strong. Higher = more self-damage. Must fit in DamageContext's fixedBasePower,
// which is a u32:8 bitfield -- keep it <= 255. Ignored when BUFF_CONFUSION_SELF_DAMAGE is FALSE.
#define BUFF_CONFUSION_SELF_DAMAGE_POWER 60

// When TRUE, No Guard turns the accuracy a move gave up into power ("wild swings"). Under
// DETERMINISTIC_ACCURACY_EVASION every move already hits, which left vanilla No Guard with
// almost nothing to do: its whole point was letting a mon run the strong-but-inaccurate moves
// (Dynamic Punch, Stone Edge, Focus Blast, Hurricane) without the risk, and that risk no longer
// exists. This gives the trade back in a form that still means something here. A damaging move
// used BY or AGAINST a No Guard battler has its power multiplied by
//     (BUFF_NO_GUARD_POWER_BASE - accuracy) / 100
// so at the default base of 200: a 90% move hits 1.1x, 80% 1.2x, 70% 1.3x, 50% 1.5x. Moves that
// are 100% accurate or never miss (accuracy 0) are unchanged, as are OHKO moves (a fixed
// percentage of max HP under the deterministic flag).
//   - Two-sided, like vanilla No Guard: the foe's Stone Edge into a No Guard holder is boosted
//     too. Applied once even when both battlers have No Guard.
//   - Reads the move's BASE accuracy, the same figure the max-PP scaling prices it at, so the
//     inaccurate move still costs its reduced PP and now buys more power with it. Weather that
//     would make Thunder / Hurricane / Blizzard sure-hit does not cancel the boost.
//   - Only active together with DETERMINISTIC_ACCURACY_EVASION. With accuracy rolls on, No
//     Guard's stock sure-hit is already the benefit, and this would double-pay it.
//   - Lives in the base-power modifier chain, so the AI's damage estimates and the
//     B_MOVE_DAMAGE_PREVIEW readout pick it up from the same calc (a foe's No Guard counts in
//     the preview only once the player has seen it).
// See GetNoGuardWildSwingModifier() in include/fork/buff_no_guard.h and its one call site in
// CalcMoveBasePowerAfterModifiers(), src/battle_util.c.
#define BUFF_NO_GUARD TRUE

// The "200" in BUFF_NO_GUARD's (base - accuracy) / 100 multiplier. Raise it to make every
// inaccurate move hit harder under No Guard (and make 100% moves gain too once it passes 200),
// lower it toward 100 to shrink the bonus. Ignored when BUFF_NO_GUARD is FALSE.
#define BUFF_NO_GUARD_POWER_BASE 200

// When TRUE, the 18 resist Berries (Occa, Yache, Chople, ... and Chilan) cut the hit they fire
// on to 1/BUFF_RESIST_BERRY_DIVISOR (1/4 by default) instead of the stock 1/2. Ripen -- as the
// ability or an innate -- still doubles the reduction, so it reads 1/8 instead of 1/4. Nothing
// else changes: the Berry still fires once, only on a super-effective hit of its type (any
// Normal hit for Chilan), and is still blocked by Unnerve.
//
// Why: at 0.5x a resist Berry only turns a 4x weakness into 2x or a 2x one into neutral for a
// single hit, which rarely changes whether the holder survives it -- and the slot it costs is
// one a Sitrus Berry or a type item would have used every turn. At 1/4 a 2x hit lands at half
// damage and a 4x hit at neutral, so the Berry reliably buys the holder a turn. Ripen keeps its
// edge by still doubling the cut (a 4x hit at half damage).
//
// Lives in the shared damage calc, so the AI's damage estimates and the B_MOVE_DAMAGE_PREVIEW
// readout pick it up for free. The toggle is registered in the runtime config system
// (BUFF_CONFIG_DEFINITIONS); the magnitude lives in the plain constant below. See
// GetResistBerryModifier() in include/fork/buff_berries.h and its one call site in
// GetDefenderItemsModifier(), src/battle_util.c.
#define BUFF_RESIST_BERRIES TRUE

// Divisor used when BUFF_RESIST_BERRIES is on: damage = hit / this, or / (2 * this) with Ripen.
// Stock behavior (flag off) is 2. Default 4. Higher = stronger Berry; must be nonzero. Ignored when
// BUFF_RESIST_BERRIES is FALSE.
#define BUFF_RESIST_BERRY_DIVISOR 4

// When TRUE, the stat pinch Berries (Liechi, Ganlon, Salac, Petaya, Apicot and Starf) raise
// their stat by BUFF_PINCH_BERRY_STAGES (+3 by default) instead of the stock +1 (+2 for Starf),
// still at 1/4 max HP (1/2 with Gluttony). Ripen still doubles it, to +6 (the cap).
// Starf keeps raising the holder's highest stat (random without DETERMINISTIC_HOLD_EFFECTS); at
// equal stages it trades control of the stat for adaptability, rather than losing outright.
//
// Why: a pinch Berry only fires once the holder is down to 1/4 HP, which usually leaves it one
// action before it faints, and one +1 stage on that action is rarely worth the item slot. At +3
// that one action is a real threat, and a faster foe has to finish the holder before it moves.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the
// magnitude lives in the plain constant below. See GetPinchBerryStatStages() in
// include/fork/buff_berries.h and its call site in StatRaiseBerry(), plus GetStarfBerryStatStages()
// in RandomStatRaiseBerry(), src/battle_hold_effects.c.
#define BUFF_PINCH_BERRIES TRUE

// Stat stages raised when BUFF_PINCH_BERRIES is on (Ripen doubles it; the stat stage cap still
// applies). Stock behavior (flag off) is 1. Ignored when BUFF_PINCH_BERRIES is FALSE.
#define BUFF_PINCH_BERRY_STAGES 3

// When TRUE, Jaboca Berry (hit by a physical move) and Rowap Berry (hit by a special move) cost
// the attacker 1/BUFF_RETALIATION_BERRY_DENOMINATOR of its max HP (1/4 by default) instead of
// the stock 1/8. Ripen -- as the ability or an innate -- still doubles it, to 1/2. Nothing else
// changes: the Berry still fires once, still needs the holder to have taken damage, and Magic
// Guard still blocks the recoil.
//
// Why: 1/8 once, after the holder has already taken the hit, is less than a single Rocky Helmet
// hit (1/6, every contact hit, never consumed), so the Berry only ever won against non-contact
// physical moves. At 1/4 it is about one and a half Rocky Helmet hits paid out at once -- worth
// the slot, without obsoleting Rocky Helmet -- and it keeps pace with BUFF_RESIST_BERRIES and
// BUFF_PINCH_BERRIES, the other once-only reactive Berries.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the
// magnitude lives in the plain constant below. See GetRetaliationBerryDamage() in
// include/fork/buff_berries.h and its call sites in TryJabocaBerry() and TryRowapBerry(),
// src/battle_hold_effects.c.
#define BUFF_RETALIATION_BERRIES TRUE

// Divisor used when BUFF_RETALIATION_BERRIES is on: recoil = attacker's max HP / this, doubled
// with Ripen. Stock behavior (flag off) is 8. Default 4. Lower = more recoil; must be nonzero.
// Ignored when BUFF_RETALIATION_BERRIES is FALSE.
#define BUFF_RETALIATION_BERRY_DENOMINATOR 4

// When TRUE, Kee Berry (hit by a physical move: +Def) and Maranga Berry (hit by a special move:
// +Sp. Def) raise their stat by BUFF_DAMAGED_STAT_BERRY_STAGES (+2 by default) instead of the
// stock +1. Ripen -- as the ability or an innate -- still doubles it, to +4. Nothing else
// changes: the Berry still fires once, on the first damaging hit of its category.
//
// Why: +1 once, after the hit has already landed, rarely changes the next exchange -- the same
// complaint BUFF_PINCH_BERRIES answered for the pinch Berries. These get a smaller number than
// the pinch Berries' +3 because they fire at any HP, not only at 1/4, so the holder usually has
// several turns left to use the boost.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the
// magnitude lives in the plain constant below. See GetDamagedStatBerryStages() in
// include/fork/buff_berries.h and its call site in DamagedStatBoostBerryEffect(),
// src/battle_hold_effects.c.
#define BUFF_DAMAGED_STAT_BERRIES TRUE

// Stat stages raised when BUFF_DAMAGED_STAT_BERRIES is on (Ripen doubles it; the stat stage cap
// still applies). Stock behavior (flag off) is 1. Ignored when BUFF_DAMAGED_STAT_BERRIES is FALSE.
#define BUFF_DAMAGED_STAT_BERRY_STAGES 2

// When TRUE, Adrenaline Orb fires the first time an opponent actually lowers any of the holder's
// stats -- Intimidate, Pacify, Icy Wind, Snarl, Parting Shot, a foe's Sticky Web, and so on -- and
// raises Speed by BUFF_ADRENALINE_ORB_STAGES (+2 by default) instead of the stock +1. It is still
// consumed when it fires.
//
// It fires only on a drop that lands. A drop that is blocked (Clear Body, Clear Amulet, Mist,
// Flower Veil, a stat already at -6), turned into a raise by Contrary, or bounced by Mirror Armor
// does not trigger the orb and does not use it up. That reverses stock, where the orb fires on
// any Intimidate, even one that didn't lower anything. Self-inflicted drops (Close Combat, Draco
// Meteor) and drops caused by a partner don't count either.
//
// Why: in stock the orb only triggers on Intimidate. In the Frontier no set chooses Intimidate,
// so it only shows up as an innate, and a 3-mon opposing team carries it about a fifth of the
// time. Widening the trigger makes the orb fire in most battles. The +2 makes it worth the slot
// against White Herb, Eject Pack and Clear Amulet, which answer the same drops, and it matches
// BUFF_DAMAGED_STAT_BERRIES: a one-shot reaction that usually fires early with turns left to use it.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the magnitude
// lives in the plain constant below. See include/fork/buff_adrenaline_orb.h, its marker in
// DecreaseStat() (src/battle_stat_change.c) and its check in BS_TryAdrenalineOrb()
// (src/battle_script_commands.c).
#define BUFF_ADRENALINE_ORB TRUE

// Speed stages Adrenaline Orb raises when BUFF_ADRENALINE_ORB is on (the stat stage cap still
// applies). Stock behavior (flag off) is 1. Ignored when BUFF_ADRENALINE_ORB is FALSE.
#define BUFF_ADRENALINE_ORB_STAGES 2

// When TRUE, the four items that fire once when the holder is hit by one move type -- Cell
// Battery (Electric: +Atk), Absorb Bulb (Water: +Sp. Atk), Snowball (Ice: +Atk) and Luminous
// Moss (Water: +Sp. Def) -- raise their stat by BUFF_TYPE_HIT_STAT_ITEM_STAGES (+2 by default)
// instead of the stock +1. Nothing else changes: the item still fires once, on the first damaging
// hit of its type, and is consumed. Simple and Contrary still apply on top.
//
// Why: the same complaint BUFF_DAMAGED_STAT_BERRIES answered for Kee and Maranga Berry -- +1 once,
// after the hit has already landed, rarely changes the next exchange. These trigger on one type
// rather than a whole damage category, so they fire less often than Kee/Maranga, and a 3-mon
// Frontier team may never carry the type at all. They get +2 rather than the pinch Berries' +3
// because, like Kee/Maranga, they fire at any HP. Not Berries, so Ripen does not apply.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the magnitude
// lives in the plain constant below. See GetTypeHitStatItemStages() in
// include/fork/buff_type_hit_items.h and its call sites in TrySnowball(), TryLuminousMoss(),
// TryCellBattery() and TryAbsorbBulb(), src/battle_hold_effects.c.
#define BUFF_TYPE_HIT_STAT_ITEMS TRUE

// Stat stages the four items above raise when BUFF_TYPE_HIT_STAT_ITEMS is on (the stat stage cap
// still applies). Stock behavior (flag off) is 1. Ignored when BUFF_TYPE_HIT_STAT_ITEMS is FALSE.
#define BUFF_TYPE_HIT_STAT_ITEM_STAGES 2

// When TRUE, the terrain seeds (Electric / Grassy Seed: +Def, Misty / Psychic Seed: +Sp. Def,
// when their terrain is up) and Room Service (-Speed under Trick Room) change their stat by
// BUFF_FIELD_STAT_ITEM_STAGES (2 by default) instead of the stock 1. Nothing else changes: the
// item still fires once, when its field condition is up, and is consumed.
//
// Why: the same one-stage, one-shot shape BUFF_DAMAGED_STAT_BERRIES and BUFF_TYPE_HIT_STAT_ITEMS
// answered. These fire more reliably than those -- the roster places seeds on holders that set
// their own terrain and Room Service on Trick Room sets -- but a single stage is still rarely
// the difference in the next exchange: -1 Speed seldom flips a Trick Room speed order, and +1
// Def is one hit's worth of bulk. Kept at +2 to match the other once-only stat items.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the magnitude
// lives in the plain constant below. See GetFieldStatItemStages() in
// include/fork/buff_type_hit_items.h and its call sites in TryRoomService() and
// TryTerrainSeeds(), src/battle_hold_effects.c.
#define BUFF_FIELD_STAT_ITEMS TRUE

// Stat stages the items above change when BUFF_FIELD_STAT_ITEMS is on (the stat stage cap
// still applies). Stock behavior (flag off) is 1. Ignored when BUFF_FIELD_STAT_ITEMS is FALSE.
#define BUFF_FIELD_STAT_ITEM_STAGES 2

// When TRUE, Muscle Band (physical moves), Wise Glasses (special moves) and Punching Glove
// (punching moves) boost by BUFF_BROAD_BOOST_ITEM_PERCENT (+20% by default) instead of the
// stock +10%. Punching Glove keeps its contact removal.
//
// Why: collateral of BUFF_TYPE_BOOST_ITEMS. In stock, +10% on a whole category was a fair trade
// against a type item's +20% on one type. With type items at +40% and Life Orb at +30%, +10% is
// dominated by both. +20% -- half a type item, no drawback -- restores the stock ratio and
// stays clearly under Life Orb. Punching Glove moves with them so it matches Iron Fist (1.2x).
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the magnitude
// lives in the plain constant below. See GetBroadBoostItemModifier() in
// include/fork/buff_broad_boost_items.h and its call sites in the attacker hold-effect switch,
// src/battle_util.c.
#define BUFF_BROAD_BOOST_ITEMS TRUE

// Percent boost the three items above give when BUFF_BROAD_BOOST_ITEMS is on. Stock behavior
// (flag off) is 10. Ignored when BUFF_BROAD_BOOST_ITEMS is FALSE.
#define BUFF_BROAD_BOOST_ITEM_PERCENT 20

// When TRUE, Z-Moves and Max Moves ignore the target's positive Defense / Sp. Def stat stages
// when dealing damage, exactly as a critical hit does. Drops still count, and nothing else about
// a crit carries over (no 1.5x, screens still apply, the attacker's own stages are untouched).
//
// Why: a gimmick move is a once-per-battle (or three-turn) investment, and a single Iron Defense
// or Calm Mind could halve it. Ignoring boosts makes the gimmick a reliable answer to a set-up
// wall, which is the job it should be best at.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS). See
// GimmickMoveIgnoresDefenseBoosts() in include/fork/buff_gimmick_moves.h and its call site in
// CalcDefenseStat(), src/battle_util.c.
#define BUFF_GIMMICK_MOVES_IGNORE_DEF_BOOSTS TRUE

// When TRUE, Micle Berry ("miracle") stops boosting accuracy and instead revives the holder's most
// recently fainted ally at BUFF_MICLE_BERRY_REVIVE_PERCENT of its max HP (50% by default). Ripen,
// as the ability or an innate, doubles it, to full HP. It still fires at 1/4 max HP (1/2 with
// Gluttony), but only once an ally has fainted. Until then the Berry waits rather than being
// wasted, and fires on the holder's next switch-in or the next time its HP is checked after a hit.
// The revived mon goes back to the bench, or, in doubles, onto the field when it fainted there
// and its slot is still empty, exactly like Revival Blessing.
//
// Why: under DETERMINISTIC_ACCURACY_EVASION every move already hits, which left the Berry with
// nothing but a 1 PP refund and a skipped evasion tax, on a mon with one action left. A revive is
// a real reward for reaching 1/4 HP. 50% (Revival Blessing's figure) pays for the holder not
// getting to choose who comes back and having to drop to 1/4 first.
//
// The toggle is registered in the runtime config system (BUFF_CONFIG_DEFINITIONS); the magnitude
// lives in the plain constant below. See include/fork/buff_micle_berry.h, its faint record in
// SetValuesOnFaint() (src/battle_util.c), its trigger in TrySetMicleBerry()
// (src/battle_hold_effects.c) and BS_MicleBerryRevive() (src/battle_script_commands.c).
#define BUFF_MICLE_BERRY TRUE

// Percent of the revived ally's max HP restored when BUFF_MICLE_BERRY is on (Ripen doubles it,
// capped at 100). Ignored when BUFF_MICLE_BERRY is FALSE.
#define BUFF_MICLE_BERRY_REVIVE_PERCENT 50

#endif // GUARD_CONFIG_BUFF_H
