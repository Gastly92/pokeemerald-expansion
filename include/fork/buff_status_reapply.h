#ifndef GUARD_FORK_BUFF_STATUS_REAPPLY_H
#define GUARD_FORK_BUFF_STATUS_REAPPLY_H

#include "battle.h"

// BUFF_REBURN / BUFF_REPOISON / BUFF_REPARALYZE -- a status move that re-applies a status the target already has
// does something instead of failing. Definitions in src/fork/buff_status_reapply.c.

extern const u8 BattleScript_ReburnTick[];
extern const u8 BattleScript_RepoisonTick[];
extern const u8 BattleScript_ToxicUpgradeTick[];
extern const u8 BattleScript_ReparalyzeDrain[];

// Called from upstream's HandleSetEffectNonVolatile (src/battle_set_effect.c) before its
// checks, for a status move. When the current move re-applies a status the target already
// has and the buff for that status can land, returns TRUE; unless onlyChecking (the
// canceler's pre-animation failure pass), it also sets up the effect and calls its script,
// which returns to returnScript. Otherwise returns FALSE and the vanilla "already
// <status>" path runs.
bool32 TryStatusMoveReapply(const u8 *returnScript, bool32 onlyChecking);

// AI: TRUE when `move` would re-burn `battlerDef` for an immediate tick.
bool32 AI_CanReburn(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Ability defAbility, enum Move move);
// AI: adds the score for a re-burn (no-op when the move would not re-burn).
void IncreaseReburnScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 *score);
// The HP a re-burn tick takes from `battler`.
s32 GetReburnDamage(enum BattlerId battler);

// AI: TRUE when `move` (Poison Powder, Poison Gas, Toxic) would re-poison `battlerDef`.
bool32 AI_CanRepoison(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Ability defAbility, enum Move move);
// AI: adds the score for a re-poison (no-op when the move would not re-poison).
void IncreaseRepoisonScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 *score);
// AI: TRUE when `move` (Thunder Wave, Stun Spore, Glare) would drain a paralyzed `battlerDef`'s PP.
bool32 AI_CanReparalyze(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Ability defAbility, enum Move move);
// AI: adds the score for a paralysis PP drain (no-op when the move would not drain).
void IncreaseReparalyzeScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 *score);

#endif // GUARD_FORK_BUFF_STATUS_REAPPLY_H
