#ifndef GUARD_FORK_DETERMINISTIC_MOVES_H
#define GUARD_FORK_DETERMINISTIC_MOVES_H

// self-contained deterministic move-resolution predicates (config/deterministic.h).
//
// These helpers were extracted out of src/battle_util.c — a file we already diverge
// from heavily — to shrink that upstream-owned conflict surface. They qualify for the
// move because they are *pure* predicates: each takes primitive/move arguments and
// reads only public accessors (GetMove*, the type chart) and globals (gBattleStruct),
// touching no battle_util.c file-static state. The many one-line DETERMINISTIC_*/innate
// guards woven into battle_util.c's control flow stay there by necessity (they sit at
// the exact upstream branch they modify); only these standalone functions relocate.
//
// With every DETERMINISTIC_* flag off (the upstream default) these collapse to FALSE
// or the stock RNG roll, so behavior is unchanged in vanilla play.

#include "constants/battle.h"
#include "fork/innate_abilities.h" // IsInnateActive (Quick Feet exemption below)

// DETERMINISTIC_PARALYSIS -- how much priority a paralyzed battler's move loses.
// Kept `static inline` in the header because GetBattleMovePriority needs it at two points
// that cannot share a single statement: upstream's Max Guard early return near the top of
// the function, and the ordinary path at the bottom. Putting the predicate here keeps the
// edit to upstream's return line a one-term append instead of a restructure of its
// if/else chain. Quick Feet, whose niche is shrugging off the paralysis Speed drop, is
// exempt from the tax (chosen ability or innate alike). Returns 0 whenever the flag is
// off, so this is a strict no-op in vanilla play.
static inline s32 ParalysisPriorityTax(enum BattlerId battler, enum Ability ability)
{
    if (!(gBattleMons[battler].status1 & STATUS1_PARALYSIS))
        return 0;
    if (ability == ABILITY_QUICK_FEET || IsInnateActive(battler, ABILITY_QUICK_FEET))
        return 0;
    if (!GetConfig(DETERMINISTIC_PARALYSIS))
        return 0;
    return DETERMINISTIC_PARALYSIS_PRIORITY_TAX;
}

// DETERMINISTIC_ADDITIONAL_EFFECTS: given a move's (dynamic) type and the pre-computed
// facts about this hit, decide whether its chance-based additional effect lands. Shared
// by the engine (RollAdditionalEffectChance) and the AI's prediction.
bool32 DeterministicAdditionalEffectApplies(enum Type moveType, bool32 isSuperEffective, bool32 isStab);

// DETERMINISTIC_ADDITIONAL_EFFECTS / DETERMINISTIC_FLINCH: resolves whether a move's
// chance-based additional effect (percentChance > 0) triggers this hit, replacing the
// stock RNG roll with the deterministic gate when the flag is on.
bool32 RollAdditionalEffectChance(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, const struct AdditionalEffect *additionalEffect, u32 percentChance, u32 rngElement);

// DETERMINISTIC_HOLD_EFFECTS: TRUE when the battler's crit item (Scope Lens / Razor Claw,
// Lucky Punch on Chansey, Leek on Farfetch'd) guarantees its next landed attack a crit, as
// IsCriticalHit applies it. Defined in src/battle_util.c beside the static it needs.
bool32 IsDeterministicCritItemActive(enum BattlerId battler, enum HoldEffect holdEffect);

// DETERMINISTIC_ACCURACY_EVASION: TRUE when `move` locks the user into a Hyper Beam-style
// recharge turn (a damaging, non-sleep move that was exactly 50% accurate).
bool32 MoveGainsDeterministicRecharge(enum Move move);

// DETERMINISTIC_ACCURACY_EVASION: the accuracy `move` should be PRICED at by the max-PP
// scaling — its real accuracy, except for the two effects whose miss cost more than the
// wasted turn (EFFECT_TRIPLE_KICK, EFFECT_RECOIL_IF_MISS), which are discounted so the
// scaling charges them for the whole drawback the flag removes.
u32 DeterministicEffectiveAccuracy(enum Move move);

// BUFF_ACCURACY_ITEMS: how far the ATTACKER's accuracy hold item neutralises the
// DETERMINISTIC_ACCURACY_EVASION PP economy against one target. Wide Lens cancels the flat
// evasion taxes; Zoom Lens cancels those AND the whole stat-stage half -- the target's
// evasion boosts and the holder's own accuracy drops alike -- but only on turns its holder
// moves second. Ordered so that a caller can test `>= ACCURACY_ITEM_RELIEF_TAXES` for
// "cancels the flat taxes".
enum AccuracyItemRelief
{
    ACCURACY_ITEM_RELIEF_NONE = 0, // no accuracy item, or Zoom Lens outside its window
    ACCURACY_ITEM_RELIEF_TAXES,    // Wide Lens: flat item/ability evasion taxes only
    ACCURACY_ITEM_RELIEF_FULL,     // Zoom Lens (moving second): taxes + BOTH stat-stage halves
};

// BUFF_ACCURACY_ITEMS: the relief `battlerAtk`'s held accuracy item grants against
// `battlerDef` this turn. Returns ACCURACY_ITEM_RELIEF_NONE whenever BUFF_ACCURACY_ITEMS or
// DETERMINISTIC_ACCURACY_EVASION is off, so stock behavior is untouched.
u32 GetAccuracyItemRelief(enum BattlerId battlerAtk, enum BattlerId battlerDef);

// DETERMINISTIC_ACCURACY_EVASION accuracy/evasion + PP economy, moved here from
// include/battle_util.h with their definitions (src/fork/deterministic_moves.c).
s32 GetAccEvasionStageDelta(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, enum Ability atkAbility, enum Ability defAbility, bool32 ignorePenalties); // DETERMINISTIC_ACCURACY_EVASION PP economy
u32 GetDeterministicMoveTargetPPTax(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, enum Ability defAbility, enum HoldEffect defHoldEffect); // DETERMINISTIC_ACCURACY_EVASION PP economy
s32 GetProjectedMovePPCost(enum BattlerId battlerAtk, enum Move move, u32 strikes); // DETERMINISTIC_ACCURACY_EVASION move-info PP cost (strikes: NERF_MULTI_HIT_PP_PER_HIT)
enum BattlerId GetProjectedMoveTarget(enum BattlerId battlerAtk); // the foe a move-select-time projection prices against
void GetProjectedMovePPCostParts(enum BattlerId battlerAtk, enum BattlerId primaryDef, enum Move move, s32 *cost, s32 *refundPerHit, s32 *oneTimeRefund); // one use's PP cost, split

// DETERMINISTIC_MOVE_RESULTS speed ties (moved from include/battle_main.h).
s32 DeterministicSpeedTieWins(enum BattlerId battlerAtk, enum BattlerId battlerDef); // DETERMINISTIC_MOVE_RESULTS

// MOVEEND deterministic handlers and AI deterministic predictions (see the matching .c).
enum MoveEndResult MoveEndDeterministicHoldConsume(struct BattleCalcValues *cv);
enum MoveEndResult MoveEndDeterministicRecharge(struct BattleCalcValues *cv);
bool32 AI_DeterministicAbilityGuaranteesStatus(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move);
bool32 AI_DeterministicContactAbilityPunishes(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move);
bool32 StatusWillBeCuredDeterministically(enum BattlerId battlerDef, enum Ability defAbility);

// TRUE when the battler's next Protect / Endure would continue a consecutive-use streak,
// reading consecutiveMoveUses the way the engine will after its lazy reset.
bool32 AI_IsProtectStreakActive(enum BattlerId battler);

// DETERMINISTIC_MOVE_RESULTS: TRUE when `move` is a Protect-family move or Endure that
// the engine will fail because it continues a consecutive-use streak.
bool32 AI_DeterministicProtectWillFail(enum BattlerId battler, enum Move move);

// DETERMINISTIC_CRITICAL_HITS: Focus Energy / Dragon Cheer just set a crit boost on `battler`.
void ArmDeterministicCritAfterPumping(enum BattlerId battler);

#endif // GUARD_FORK_DETERMINISTIC_MOVES_H
