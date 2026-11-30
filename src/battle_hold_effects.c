#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_ai_record.h"
#include "battle_controllers.h"
#include "battle_util.h"
#include "battle_hold_effects.h"
#include "battle_gimmick.h"
#include "battle_script_commands.h"
#include "battle_stat_change.h"
#include "battle_scripts.h"
#include "item.h"
#include "string_util.h"
#include "data/hold_effects.h"
#include "constants/berry.h"
#include "fork/innate_abilities.h" // FORK: innate ability predicates
#include "fork/buff_berries.h" // FORK: BUFF_PINCH_BERRIES, BUFF_RETALIATION_BERRIES, BUFF_DAMAGED_STAT_BERRIES
#include "fork/buff_micle_berry.h" // FORK: BUFF_MICLE_BERRY
#include "fork/buff_type_hit_items.h" // FORK: BUFF_TYPE_HIT_STAT_ITEMS, BUFF_FIELD_STAT_ITEMS

bool32 IsOnSwitchInActivation(enum HoldEffect holdEffect)          { return gHoldEffectsInfo[holdEffect].onSwitchIn; }
bool32 IsMirrorHerbActivation(enum HoldEffect holdEffect)          { return gHoldEffectsInfo[holdEffect].mirrorHerb; }
bool32 IsMentalHerbActivation(enum HoldEffect holdEffect)          { return gHoldEffectsInfo[holdEffect].mentalHerb; }
bool32 IsWhiteHerbActivation(enum HoldEffect holdEffect)           { return gHoldEffectsInfo[holdEffect].whiteHerb; }
bool32 IsOnStatusChangeActivation(enum HoldEffect holdEffect)      { return gHoldEffectsInfo[holdEffect].onStatusChange; }
bool32 IsOnHpThresholdActivation(enum HoldEffect holdEffect)       { return gHoldEffectsInfo[holdEffect].onHpThreshold; }
bool32 IsKeeMarangaBerryActivation(enum HoldEffect holdEffect)     { return gHoldEffectsInfo[holdEffect].keeMarangaBerry; }
bool32 IsOnTargetHitActivation(enum HoldEffect holdEffect)         { return gHoldEffectsInfo[holdEffect].onTargetAfterHit; }
bool32 IsOnAttackerAfterHitActivation(enum HoldEffect holdEffect)  { return gHoldEffectsInfo[holdEffect].onAttackerAfterHit; }
bool32 IsSprayLeppaBlunderActivation(enum HoldEffect holdEffect)   { return gHoldEffectsInfo[holdEffect].sprayLeppaBlunder; }
bool32 IsLifeOrbShellBellActivation(enum HoldEffect holdEffect)    { return gHoldEffectsInfo[holdEffect].lifeOrbShellBell; }
bool32 IsLeftoversActivation(enum HoldEffect holdEffect)           { return gHoldEffectsInfo[holdEffect].leftovers; }
bool32 IsOrbsActivation(enum HoldEffect holdEffect)                { return gHoldEffectsInfo[holdEffect].orbs; }
bool32 IsOnEffectActivation(enum HoldEffect holdEffect)            { return gHoldEffectsInfo[holdEffect].onEffect; }
bool32 IsOnBerryActivation(enum HoldEffect holdEffect)             { return GetItemPocket(gLastUsedItem) == POCKET_BERRIES; }
bool32 IsOnFlingActivation(enum HoldEffect holdEffect)             { return gHoldEffectsInfo[holdEffect].onFling; }
bool32 IsBoosterEnergyActivation(enum HoldEffect holdEffect)       { return gHoldEffectsInfo[holdEffect].boosterEnergy; }
bool32 IsOrbsWhiteHerbActivation(enum HoldEffect holdEffect)       { return gHoldEffectsInfo[holdEffect].orbsWhiteHerbActivation; }
bool32 IsJabocaRowapActivation(enum HoldEffect holdEffect)         { return gHoldEffectsInfo[holdEffect].jabocaRowap; }

bool32 IsForceTriggerItemActivation(enum HoldEffect holdEffect)
{
    return gHoldEffectsInfo[holdEffect].onSwitchIn
        || gHoldEffectsInfo[holdEffect].whiteHerb
        || gHoldEffectsInfo[holdEffect].onStatusChange
        || gHoldEffectsInfo[holdEffect].onHpThreshold;
}

static enum ItemEffect TryDoublePrize(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsOnPlayerSide(battler) && !gBattleStruct->moneyMultiplierItem)
    {
        gBattleStruct->moneyMultiplier *= 2;
        gBattleStruct->moneyMultiplierItem = TRUE;
    }

    return effect;
}

enum ItemEffect TryBoosterEnergy(enum BattlerId battler, enum Ability ability)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].volatiles.boosterEnergyActivated || gBattleMons[battler].volatiles.transformed)
        return ITEM_NO_EFFECT;

    // FORK: an innate Protosynthesis / Quark Drive (FEATURE_INNATE_ABILITIES) uses Booster Energy like the
    // chosen ability; a mon with neither keeps `ability` unchanged and falls through as before.
    ability = GetBattlerParadoxAbility(battler, ability);

    if (((ability == ABILITY_PROTOSYNTHESIS) && !(GetWeather() & B_WEATHER_SUN))
     || ((ability == ABILITY_QUARK_DRIVE) && gFieldTimers.terrain != B_TERRAIN_ELECTRIC))
    {
        gBattleMons[battler].volatiles.paradoxBoostedStat = GetParadoxHighestStatId(battler);
        PREPARE_STAT_BUFFER(gBattleTextBuff1, gBattleMons[battler].volatiles.paradoxBoostedStat);
        gBattlerAbility = gBattleScripting.battler = battler;
        gBattleMons[battler].volatiles.boosterEnergyActivated = TRUE;
        RecordAbilityBattle(battler, ability);
        if (ability != GetBattlerAbility(battler)) // FORK: the pop-up and {B_SCR_ABILITY} name the innate
            gLastUsedAbility = gBattleScripting.abilityPopupOverwrite = ability;
        BattleScriptCall(BattleScript_BoosterEnergy);
        effect = ITEM_EFFECT_OTHER;
    }

    return effect;
}

static enum ItemEffect TryRoomService(enum BattlerId battler)
{
    if (gFieldStatuses & STATUS_FIELD_TRICK_ROOM && CompareStat(battler, STAT_SPEED, MIN_STAT_STAGE, CMP_GREATER_THAN, GetBattlerAbility(battler)))
    {
        gEffectBattler = gBattleScripting.battler = battler;
        gLastUsedItem = gBattleMons[battler].item;
        SetStatChange(battler, STAT_SPEED, -(s32)GetFieldStatItemStages()); // FORK: BUFF_FIELD_STAT_ITEMS (stock: -1)
        BattleScriptCall(BattleScript_ConsumableItemStatRaise);
        return ITEM_STATS_CHANGE;
    }

    return ITEM_NO_EFFECT;
}

static enum ItemEffect TryTerrainSeeds(enum BattlerId battler, enum Item item)
{
    struct TerrainInfo battleTerrain = gBattleTerrainInfo[gFieldTimers.terrain];
    if (gFieldTimers.terrain != B_TERRAIN_NONE
     && GetItemHoldEffectParam(item) == battleTerrain.seedHoldEffect
     && CompareStat(battler, battleTerrain.seedStat, MAX_STAT_STAGE, CMP_LESS_THAN, GetBattlerAbility(battler)))
    {
        gEffectBattler = gBattleScripting.battler = battler;
        SetStatChange(battler, battleTerrain.seedStat, GetFieldStatItemStages()); // FORK: BUFF_FIELD_STAT_ITEMS (stock: 1)
        BattleScriptCall(BattleScript_ConsumableItemStatRaise);
        return ITEM_STATS_CHANGE;
    }
    return ITEM_NO_EFFECT;
}

static enum ItemEffect TryBerserkGene(enum BattlerId battler)
{
    if (CompareStat(battler, STAT_ATK, MAX_STAT_STAGE, CMP_EQUAL, GetBattlerAbility(battler)))
        return ITEM_NO_EFFECT;

    if (CanBeConfused(battler, battler))
        gBattleMons[battler].volatiles.confusionTimer = PERMANENT_VOLATILE;

    SetStatChange(battler, STAT_ATK, 2);
    BattleScriptCall(BattleScript_BerserkGene);
    return ITEM_STATS_CHANGE;
}

static enum ItemEffect RestoreWhiteHerbStats(enum BattlerId battler, ActivationTiming timing)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    for (u32 i = 0; i < NUM_BATTLE_STATS; i++)
    {
        if (gBattleMons[battler].statStages[i] < DEFAULT_STAT_STAGE)
        {
            gBattleMons[battler].statStages[i] = DEFAULT_STAT_STAGE;
            effect = ITEM_STATS_CHANGE;
        }
    }

    if (effect != ITEM_NO_EFFECT)
    {
        if (timing != IsOnFlingActivation)
            BattleScriptCall(BattleScript_RemoveItem);
        BattleScriptCall(BattleScript_WhiteHerbRet);
    }

    return effect;
}

static enum ItemEffect TryConsumeMirrorHerb(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gProtectStructs[battler].eatMirrorHerb)
    {
        for (enum Stat stat = STAT_ATK; stat < NUM_BATTLE_STATS; stat++)
        {
            u32 queuedStat = stat - 1;
            if (gQueuedStatBoosts[battler].stats & (1 << queuedStat))
                SetStatChange(battler, stat, gQueuedStatBoosts[battler].statChanges[queuedStat]);

        }
        gProtectStructs[battler].eatMirrorHerb = FALSE;
        BattleScriptCall(BattleScript_MirrorHerbCopyStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryKingsRock(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!IsBattlerAlive(battlerDef)
     || !IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     || MoveIgnoresKingsRock(gCurrentMove))
        return effect;

    // FORK: DETERMINISTIC_HOLD_EFFECTS — King's Rock fills in a flinch the move itself
    // didn't deliver. Stock behavior never stacks the rock on a move that already has its
    // own flinch chance, so we keep that exclusion when the flag is off. But under the
    // DETERMINISTIC_ADDITIONAL_EFFECTS super-effective/STAB gate, a flinch move (Rock
    // Slide, Iron Head, ...) only flinches on a qualifying hit; on a neutral hit its
    // flinch is gated out, so the rock should still guarantee one. Bailing whenever the
    // move merely *has* a flinch effect leaves no flinch at all. Instead let the
    // flinchWouldLand check below decide via !volatiles.flinched: if the move already
    // flinched the target this hit the rock is a no-op (and stays unspent); otherwise it
    // provides the guaranteed flinch and is consumed.
    if (!GetConfig(DETERMINISTIC_HOLD_EFFECTS)
     && MoveHasAdditionalEffect(gCurrentMove, MOVE_EFFECT_FLINCH))
        return effect;

    u32 holdEffectParam = GetItemHoldEffectParam(item);

    if ((B_SERENE_GRACE_BOOST >= GEN_5 && BattlerHasAbility(battlerAtk, ABILITY_SERENE_GRACE)) // FORK: innate-aware
     || ((gSideStatuses[GetBattlerSide(battlerAtk)] & SIDE_STATUS_RAINBOW) && gCurrentMove != MOVE_SECRET_POWER))
        holdEffectParam *= 2;

    // FORK: DETERMINISTIC_HOLD_EFFECTS — King's Rock / Razor Fang flinch the target on
    // the holder's FIRST attack that wouldn't already flinch (the early-return guards
    // above exclude moves that ignore the item and require a damaging hit; a move that
    // delivered its own flinch is filtered by the !volatiles.flinched check below), then
    // the item is consumed at move end (MOVEEND_DETERMINISTIC_HOLD_CONSUME) so it never
    // re-triggers. The flinch is set via SetMoveEffect, which doesn't pass through the
    // DETERMINISTIC_FLINCH anti-lock cap (RollAdditionalEffectChance), so — like Fake
    // Out — it flinches even a target that flinched last turn.
    bool32 flinches;
    if (GetConfig(DETERMINISTIC_HOLD_EFFECTS))
    {
        // FORK: only flinch — and therefore only consume the item — when the flinch will
        // actually land this turn. The guaranteed deterministic flinch is otherwise
        // wasted (and the item wrongly used up) against a faster foe that has already
        // acted, a target already flinched by another source this turn (move effect /
        // Stench), Inner Focus, or a Dynamaxed target. These mirror the conditions under
        // which MOVE_EFFECT_FLINCH actually sets the flinched volatile (Cmd_*).
        bool32 flinchWouldLand = !HasBattlerActedThisTurn(battlerDef)
                              && !gBattleMons[battlerDef].volatiles.flinched
                              && GetBattlerAbility(battlerDef) != ABILITY_INNER_FOCUS
                              && !IsInnateActive(battlerDef, ABILITY_INNER_FOCUS) // FORK: innate Inner Focus blocks the flinch too
                              && GetActiveGimmick(battlerDef) != GIMMICK_DYNAMAX
                              // FORK: Shield Dust (real or innate) and Covert Cloak block the flinch at
                              // SetMoveEffect's IsMoveEffectBlockedByTarget chokepoint, so without these
                              // mirror lines the rock would be consumed for nothing. GetBattlerAbility /
                              // IsInnateActive both already read as pierced under an attacker's Mold
                              // Breaker (Shield Dust is breakable), matching the chokepoint exactly.
                              && GetBattlerAbility(battlerDef) != ABILITY_SHIELD_DUST
                              && !IsInnateActive(battlerDef, ABILITY_SHIELD_DUST)
                              && GetBattlerHoldEffect(battlerDef) != HOLD_EFFECT_COVERT_CLOAK;
        // FORK: innate-aware (FEATURE_INNATE_ABILITIES) — a Stench holder pre-empts its own
        // flinch item so the rock isn't redundantly consumed; BattlerHasAbility credits an
        // innate Stench too, so it behaves exactly like a chosen Stench here.
        flinches = !BattlerHasAbility(battlerAtk, ABILITY_STENCH) && flinchWouldLand;
    }
    else
        flinches = !BattlerHasAbility(battlerAtk, ABILITY_STENCH) && RandomPercentage(RNG_HOLD_EFFECT_FLINCH, holdEffectParam); // FORK: innate-aware

    if (flinches)
    {
        // This item effect is independent of Sheer Force; moves that natively flinch were rejected above.
        SetMoveEffectHelper(battlerAtk, battlerDef, MOVE_EFFECT_FLINCH, gBattlescriptCurrInstr, EFFECT_BYPASS_SHEER_FORCE);
        effect = ITEM_EFFECT_OTHER;
        // FORK: DETERMINISTIC_HOLD_EFFECTS — record the flinched target rather than
        // consuming outright: a later hit of a multi-hit move (Triple Axel) can KO it, and
        // a flinch on a fainted foe shouldn't spend the item (MoveEndDeterministicHoldConsume).
        if (GetConfig(DETERMINISTIC_HOLD_EFFECTS))
            gBattleStruct->battlerState[battlerAtk].flinchItemTargets |= 1u << battlerDef;
    }

    return effect;
}

static enum ItemEffect TryAirBalloon(enum BattlerId battler, ActivationTiming timing)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (timing == IsOnTargetHitActivation)
    {
        // If the holder or its substitute is hit by a damaging move (even if it has Disguise), the Air Balloon is destroyed.
        if (IsBattlerTurnDamaged(battler, INCLUDING_SUBSTITUTES))
        {
            BattleScriptCall(BattleScript_AirBalloonMsgPop);
            effect = ITEM_EFFECT_OTHER;
        }
    }
    else if (gBattleStruct->battlerState[battler].switchIn)
    {
        BattleScriptCall(BattleScript_AirBalloonMsgInRet);
        RecordItemEffectBattle(battler, HOLD_EFFECT_AIR_BALLOON);
        effect = ITEM_EFFECT_OTHER;
    }

    return effect;
}

static enum ItemEffect TryRockyHelmet(enum BattlerId battlerDef, enum BattlerId battlerAtk, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Ability ability = GetBattlerAbility(battlerAtk);

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && IsBattlerAlive(battlerAtk)
     && !CanBattlerAvoidContactEffects(battlerAtk, battlerDef, ability, GetBattlerHoldEffect(battlerAtk), gCurrentMove)
     && !IsAbilityOrInnateAndRecord(battlerAtk, ability, ABILITY_MAGIC_GUARD))
    {
        SetPassiveDamageAmount(battlerAtk, GetNonDynamaxMaxHP(battlerAtk) / 6);
        PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_HURT_BY_ITEM;
        BattleScriptCall(BattleScript_RockyHelmetActivates);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryWeaknessPolicy(enum BattlerId battlerDef)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && gBattleStruct->moveResultFlags[battlerDef] & MOVE_RESULT_HIGH_EFFECTIVENESS)
    {
        SetStatChange(battlerDef, STAT_ATK, 2);
        SetStatChange(battlerDef, STAT_SPATK, 2);
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TrySnowball(enum BattlerId battlerDef)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetBattleMoveType(gCurrentMove) == TYPE_ICE)
    {
        SetStatChange(battlerDef, STAT_ATK, GetTypeHitStatItemStages()); // FORK: BUFF_TYPE_HIT_STAT_ITEMS (stock: 1)
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryLuminousMoss(enum BattlerId battlerDef)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetBattleMoveType(gCurrentMove) == TYPE_WATER)
    {
        SetStatChange(battlerDef, STAT_SPDEF, GetTypeHitStatItemStages()); // FORK: BUFF_TYPE_HIT_STAT_ITEMS (stock: 1)
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCellBattery(enum BattlerId battlerDef)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetBattleMoveType(gCurrentMove) == TYPE_ELECTRIC)
    {
        SetStatChange(battlerDef, STAT_ATK, GetTypeHitStatItemStages()); // FORK: BUFF_TYPE_HIT_STAT_ITEMS (stock: 1)
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryAbsorbBulb(enum BattlerId battlerDef)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetBattleMoveType(gCurrentMove) == TYPE_WATER)
    {
        SetStatChange(battlerDef, STAT_SPATK, GetTypeHitStatItemStages()); // FORK: BUFF_TYPE_HIT_STAT_ITEMS (stock: 1)
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryJabocaBerry(enum BattlerId battlerDef, enum BattlerId battlerAtk, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerAlive(battlerAtk)
     && IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetMoveEffect(gCurrentMove) != EFFECT_FUTURE_SIGHT
     && IsBattleMovePhysical(gCurrentMove)
     && !IsAbilityOrInnateAndRecord(battlerAtk, GetBattlerAbility(battlerAtk), ABILITY_MAGIC_GUARD))
    {
        // FORK: innate Ripen doubles the Berry's effect like the real ability (FEATURE_INNATE_ABILITIES, Batch T).
        // FORK: BUFF_RETALIATION_BERRIES -- the divisor and the Ripen doubling live in
        // GetRetaliationBerryDamage() (include/fork/buff_berries.h); on conflict keep the call.
        s32 jabocaDamage = GetRetaliationBerryDamage(GetNonDynamaxMaxHP(battlerAtk),
            GetBattlerAbility(battlerDef) == ABILITY_RIPEN || IsInnateActive(battlerDef, ABILITY_RIPEN));
        SetPassiveDamageAmount(battlerAtk, jabocaDamage);
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_HURT_BY_ITEM;
        BattleScriptCall(BattleScript_JabocaRowapBerryActivates);
        PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryRowapBerry(enum BattlerId battlerDef, enum BattlerId battlerAtk, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerAlive(battlerAtk)
     && IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && GetMoveEffect(gCurrentMove) != EFFECT_FUTURE_SIGHT
     && IsBattleMoveSpecial(gCurrentMove)
     && !IsAbilityOrInnateAndRecord(battlerAtk, GetBattlerAbility(battlerAtk), ABILITY_MAGIC_GUARD))
    {
        // FORK: innate Ripen doubles the Berry's effect (FEATURE_INNATE_ABILITIES, Batch T).
        // FORK: BUFF_RETALIATION_BERRIES -- the divisor and the Ripen doubling live in
        // GetRetaliationBerryDamage() (include/fork/buff_berries.h); on conflict keep the call.
        s32 rowapDamage = GetRetaliationBerryDamage(GetNonDynamaxMaxHP(battlerAtk),
            GetBattlerAbility(battlerDef) == ABILITY_RIPEN || IsInnateActive(battlerDef, ABILITY_RIPEN));
        SetPassiveDamageAmount(battlerAtk, rowapDamage);
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_HURT_BY_ITEM;
        BattleScriptCall(BattleScript_JabocaRowapBerryActivates);
        PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TrySetEnigmaBerry(enum BattlerId battlerDef, enum BattlerId battlerAtk)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (((IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES) && gBattleStruct->moveResultFlags[battlerDef] & MOVE_RESULT_HIGH_EFFECTIVENESS) || gBattleScripting.overrideBerryRequirements)
     && !(gBattleScripting.overrideBerryRequirements && gBattleMons[battlerDef].hp == gBattleMons[battlerDef].maxHP)
     && !(GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battlerDef].volatiles.healBlockTimer))
    {
        s32 healAmount = gBattleMons[battlerDef].maxHP * 25 / 100;
        // FORK: innate Ripen doubles the Berry's effect (FEATURE_INNATE_ABILITIES, Batch T).
        if (GetBattlerAbility(battlerDef) == ABILITY_RIPEN || IsInnateActive(battlerDef, ABILITY_RIPEN))
            healAmount *= 2;
        SetHealAmount(battlerDef, healAmount);
        BattleScriptCall(BattleScript_ItemHealHP_RemoveBerry);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryBlunderPolicy(enum BattlerId battlerAtk)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleStruct->blunderPolicy
     && gBattleStruct->battlerState[battlerAtk].originalBattlerPartyId == PARTY_SIZE
     && CompareStat(battlerAtk, STAT_SPEED, MAX_STAT_STAGE, CMP_LESS_THAN, GetBattlerAbility(battlerAtk)))
    {
        gBattleStruct->blunderPolicy = FALSE;
        SetStatChange(battlerAtk, STAT_SPEED, 2);
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    gBattleStruct->blunderPolicy = FALSE;
    return effect;
}

static enum ItemEffect TryMentalHerb(enum BattlerId battler, ActivationTiming timing)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    gBattleCommunication[MULTISTRING_CHOOSER] = 0;

    // Check infatuation
    if (gBattleMons[battler].volatiles.infatuation)
    {
        gBattleMons[battler].volatiles.infatuation = 0;
        gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_INFATUATION;
        effect = ITEM_EFFECT_OTHER;
    }
    if (B_MENTAL_HERB >= GEN_5)
    {
        // Check torment
        if (gBattleMons[battler].volatiles.torment == TRUE)
        {
            gBattleMons[battler].volatiles.torment = FALSE;
            gBattleMons[battler].volatiles.tormentTimer = 0;
            gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_TORMENT;
            effect = ITEM_EFFECT_OTHER;
        }
        // Check disable
        if (gBattleMons[battler].volatiles.disableTimer != 0)
        {
            gBattleMons[battler].volatiles.disabledMove = MOVE_NONE;
            gBattleMons[battler].volatiles.disableTimer = 0;
            gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_DISABLE;
            effect = ITEM_EFFECT_OTHER;
        }
        // Check heal block
        if (gBattleMons[battler].volatiles.healBlockTimer)
        {
            gBattleMons[battler].volatiles.healBlockTimer = 0;
            gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_HEALBLOCK;
            effect = ITEM_EFFECT_OTHER;
        }
        // Check encore
        if (gBattleMons[battler].volatiles.encoreTimer != 0)
        {
            gBattleMons[battler].volatiles.encoredMove = MOVE_NONE;
            gBattleMons[battler].volatiles.encoreTimer = 0;
            gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_ENCORE;
            effect = ITEM_EFFECT_OTHER;
        }
        // Check taunt
        if (gBattleMons[battler].volatiles.tauntTimer != 0)
        {
            gBattleMons[battler].volatiles.tauntTimer = 0;
            gBattleCommunication[MULTISTRING_CHOOSER] |= 1 << B_MSG_MENTALHERBCURE_TAUNT;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_TAUNT);
            effect = ITEM_EFFECT_OTHER;
        }
    }


    if (effect != ITEM_NO_EFFECT)
    {
        if (timing != IsOnFlingActivation)
            BattleScriptCall(BattleScript_RemoveItem);
        BattleScriptCall(BattleScript_MentalHerbCureRet);
    }

    return effect;
}

static enum ItemEffect TryThroatSpray(enum BattlerId battlerAtk)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsSoundMove(gCurrentMove)
     && gBattleStruct->battlerState[battlerAtk].originalBattlerPartyId == PARTY_SIZE
     && !gBattleStruct->unableToUseMove
     && (IsAnyTargetTurnDamaged(battlerAtk, INCLUDING_SUBSTITUTES) || (GetBattleMoveCategory(gCurrentMove) == DAMAGE_CATEGORY_STATUS && IsAnyTargetAffected()))
     && CompareStat(battlerAtk, STAT_SPATK, MAX_STAT_STAGE, CMP_LESS_THAN, GetBattlerAbility(battlerAtk))
     && !NoAliveMonsForEitherParty())   // Don't activate if battle will end
    {
        SetStatChange(battlerAtk, STAT_SPATK, 1);
        BattleScriptCall(BattleScript_ItemStatChange);
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect DamagedStatBoostBerryEffect(enum BattlerId battlerDef, enum BattlerId battlerAtk, enum Stat statId, enum DamageCategory category)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!IsBattlerAlive(battlerDef) || !CompareStat(battlerDef, statId, MAX_STAT_STAGE, CMP_LESS_THAN, GetBattlerAbility(battlerDef)))
        return effect;

    if (gBattleScripting.overrideBerryRequirements
     || (GetBattleMoveCategory(gCurrentMove) == category && IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)))
    {
        // FORK: innate Ripen doubles the Berry's stat raise (FEATURE_INNATE_ABILITIES, Batch T).
        // FORK: BUFF_DAMAGED_STAT_BERRIES -- the stage counts come from GetDamagedStatBerryStages()
        // (include/fork/buff_berries.h); on conflict keep upstream's scripts and keep the calls.
        if (GetBattlerAbility(battlerDef) == ABILITY_RIPEN || IsInnateActive(battlerDef, ABILITY_RIPEN))
        {
            SetStatChange(battlerDef, statId, GetDamagedStatBerryStages(TRUE));
            BattleScriptCall(BattleScript_ConsumableBerryStatRaiseRipen);
        }
        else
        {
            SetStatChange(battlerDef, statId, GetDamagedStatBerryStages(FALSE));
            BattleScriptCall(BattleScript_ConsumableBerryStatRaise);
        }

        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryShellBell(enum BattlerId battlerAtk)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleStruct->accumulatedDamage > 0
     && !gBattleStruct->unableToUseMove
     && GetMoveEffect(gCurrentMove) != EFFECT_FUTURE_SIGHT
     && gBattleStruct->battlerState[battlerAtk].originalBattlerPartyId == PARTY_SIZE
     && !IsBattlerAtMaxHp(battlerAtk)
     && !(GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battlerAtk].volatiles.healBlockTimer))
    {
        u32 healDivisor = GetBattlerHoldEffectParam(battlerAtk);
        // FORK: BUFF_SHELL_BELL buffs recovery to 1/BUFF_SHELL_BELL_DENOMINATOR of
        // the damage dealt (1/4 by default) instead of the stock 1/holdEffectParam
        // (1/8). Divisor tunable via config/buff.h.
        if (GetConfig(BUFF_SHELL_BELL))
            healDivisor = BUFF_SHELL_BELL_DENOMINATOR;
        if (EmergencyExitCanBeTriggered(battlerAtk, GetBattlerAbility(battlerAtk)))
            gSpecialStatuses[battlerAtk].shellBellEmergencyExit = TRUE;
        SetHealAmount(battlerAtk, gBattleStruct->accumulatedDamage / healDivisor);
        BattleScriptCall(BattleScript_ItemHealHP_Ret);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryLifeOrb(enum BattlerId battlerAtk)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!gBattleStruct->unableToUseMove
     && gBattleStruct->battlerState[battlerAtk].originalBattlerPartyId == PARTY_SIZE
     && IsAnyTargetTurnDamaged(battlerAtk, INCLUDING_SUBSTITUTES)
     && !IsAbilityOrInnateAndRecord(battlerAtk, GetBattlerAbility(battlerAtk), ABILITY_MAGIC_GUARD)) // FORK: innate-aware Magic Guard
    {
        SetPassiveDamageAmount(battlerAtk, GetNonDynamaxMaxHP(battlerAtk) / 10);
        BattleScriptCall(BattleScript_LifeOrbActivates);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryStickyBarbOnTargetHit(enum BattlerId battlerDef, enum BattlerId battlerAtk, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (IsBattlerTurnDamaged(battlerDef, EXCLUDING_SUBSTITUTES)
     && !CanBattlerAvoidContactEffects(battlerAtk, battlerDef, GetBattlerAbility(battlerAtk), GetBattlerHoldEffect(battlerAtk), gCurrentMove)
     && IsBattlerAlive(battlerAtk)
     && CanStealItem(battlerAtk, battlerDef, item)
     && gBattleMons[battlerAtk].item == ITEM_NONE)
    {
        // No sticky hold checks.
        gEffectBattler = battlerDef;
        StealTargetItem(battlerAtk, battlerDef, ITEM_NONE, FALSE);  // Attacker takes target's barb
        BattleScriptCall(BattleScript_StickyBarbTransfer);
        effect = ITEM_EFFECT_OTHER;
    }

    return effect;
}

static enum ItemEffect TryStickyBarbOnEndTurn(enum BattlerId battler, enum Item item)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!IsAbilityOrInnateAndRecord(battler, GetBattlerAbility(battler), ABILITY_MAGIC_GUARD))
    {
        SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 8);
        PREPARE_ITEM_BUFFER(gBattleTextBuff1, item);
        BattleScriptCall(BattleScript_ItemHurtWithAnim);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryToxicOrb(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Ability ability = GetBattlerAbility(battler);

    gBattleStruct->ignoreOrbFailure = TRUE;
    bool32 canBePoisoned = CanBePoisoned(battler, battler, ability, ability);
    gBattleStruct->ignoreOrbFailure = FALSE;

    if (canBePoisoned) // Corrosion bypasses Poison/Steel-type poison immunity
    {
        gBattleMons[battler].status1 = STATUS1_TOXIC_POISON;
        gEffectBattler = battler;
        gBattleCommunication[MULTISTRING_CHOOSER] = 0;
        BattleScriptCall(BattleScript_ToxicOrbActivates);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryFlameOrb(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Ability ability = GetBattlerAbility(battler);

    gBattleStruct->ignoreOrbFailure = TRUE;
    bool32 canBeBurned = CanBeBurned(battler, battler, ability);
    gBattleStruct->ignoreOrbFailure = FALSE;

    if (canBeBurned)
    {
        gBattleMons[battler].status1 = STATUS1_BURN;
        gEffectBattler = battler;
        gBattleCommunication[MULTISTRING_CHOOSER] = 0;
        BattleScriptCall(BattleScript_FlameOrbActivates);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryLeftovers(enum BattlerId battler, enum HoldEffect holdEffect)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].hp < gBattleMons[battler].maxHP
     && !(GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battler].volatiles.healBlockTimer))
    {
        SetHealAmount(battler, GetNonDynamaxMaxHP(battler) / 16);
        RecordItemEffectBattle(battler, holdEffect);
        BattleScriptCall(BattleScript_ItemHealHP_Ret);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryBlackSludgeDamage(enum BattlerId battler, enum HoldEffect holdEffect)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!IsAbilityOrInnateAndRecord(battler, GetBattlerAbility(battler), ABILITY_MAGIC_GUARD))
    {
        SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 8);
        RecordItemEffectBattle(battler, holdEffect);
        BattleScriptCall(BattleScript_ItemHurtWithAnim);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCureParalysis(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].status1 & STATUS1_PARALYSIS)
    {
        gBattleMons[battler].status1 &= ~STATUS1_PARALYSIS;
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_PARALYSIS;
        BattleScriptCall(BattleScript_BerryCureStatusRet);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCurePoison(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].status1 & STATUS1_PSN_ANY)
    {
        gBattleMons[battler].status1 &= ~(STATUS1_PSN_ANY | STATUS1_TOXIC_COUNTER);
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_POISON;
        BattleScriptCall(BattleScript_BerryCureStatusRet);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCureBurn(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].status1 & STATUS1_BURN)
    {
        gBattleMons[battler].status1 &= ~STATUS1_BURN;
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_BURN;
        BattleScriptCall(BattleScript_BerryCureStatusRet);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCureFreezeOrFrostbite(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].status1 & STATUS1_FREEZE)
    {
        gBattleMons[battler].status1 &= ~STATUS1_FREEZE;
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_FREEZE;
        effect = ITEM_STATUS_CHANGE;
    }
    else if (gBattleMons[battler].status1 & STATUS1_FROSTBITE)
    {
        gBattleMons[battler].status1 &= ~STATUS1_FROSTBITE;
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_FROSTBITE;
        effect = ITEM_STATUS_CHANGE;
    }

    if (effect == ITEM_STATUS_CHANGE)
    {
        GetBattlerPartyState(battler)->freezeTurns = 0;
        BattleScriptCall(BattleScript_BerryCureStatusRet);
    }

    return effect;
}

static enum ItemEffect TryCureSleep(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].status1 & STATUS1_SLEEP)
    {
        gBattleMons[battler].status1 &= ~STATUS1_SLEEP;
        gBattleMons[battler].volatiles.nightmare = FALSE;
        gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_SLEEP;
        TryDeactivateSleepClause(battler, gBattlerPartyIndexes[battler]);
        BattleScriptCall(BattleScript_BerryCureStatusRet);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TryCureConfusion(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (gBattleMons[battler].volatiles.confusionTimer > 0)
    {
        gBattleMons[battler].volatiles.confusionTimer = 0;
        BattleScriptCall(BattleScript_BerryCureConfusionRet);
        effect = ITEM_EFFECT_OTHER;
    }

    return effect;
}

static enum ItemEffect TryCureAnyStatus(enum BattlerId battler)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    bool32 curedStatus = FALSE;
    bool32 curedConfusion = FALSE;

    if (gBattleMons[battler].status1 & STATUS1_ANY || gBattleMons[battler].volatiles.confusionTimer > 0)
    {
        if (gBattleMons[battler].status1 & STATUS1_PSN_ANY)
        {
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_POISON;
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].status1 & STATUS1_SLEEP)
        {
            gBattleMons[battler].volatiles.nightmare = FALSE;
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_SLEEP;
            TryDeactivateSleepClause(battler, gBattlerPartyIndexes[battler]);
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].status1 & STATUS1_PARALYSIS)
        {
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_PARALYSIS;
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].status1 & STATUS1_BURN)
        {
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_BURN;
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].status1 & STATUS1_FREEZE)
        {
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_FREEZE;
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].status1 & STATUS1_FROSTBITE)
        {
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_CURED_FROSTBITE;
            curedStatus = TRUE;
        }
        if (gBattleMons[battler].volatiles.confusionTimer > 0)
            curedConfusion = TRUE;
        gBattleMons[battler].status1 = 0;
        gBattleMons[battler].volatiles.confusionTimer = 0;
        if (curedStatus && curedConfusion)
            BattleScriptCall(BattleScript_BerryCureStatusAndConfusionRet);
        else if (curedConfusion)
            BattleScriptCall(BattleScript_BerryCureConfusionRet);
        else
            BattleScriptCall(BattleScript_BerryCureStatusRet);
        effect = ITEM_STATUS_CHANGE;
    }

    return effect;
}

enum HealAmount
{
    FIXED_HEAL_AMOUNT,
    PERCENT_HEAL_AMOUNT,
};

static enum ItemEffect ItemHealHp(enum BattlerId battler, enum Item itemId, enum HealAmount percentHeal)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Ability ability = GetBattlerAbility(battler);

    if (!(gBattleScripting.overrideBerryRequirements && gBattleMons[battler].hp == gBattleMons[battler].maxHP)
     && !(GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battler].volatiles.healBlockTimer)
     && HasEnoughHpToEatBerry(battler, ability, 2, itemId))
    {
        s32 healAmount = 0;
        if (percentHeal == PERCENT_HEAL_AMOUNT)
            healAmount = (GetNonDynamaxMaxHP(battler) * GetItemHoldEffectParam(itemId) / 100);
        // FORK: BUFF_FLAT_HP_ITEMS scales the two flat healers to a fraction of max HP, since a
        // flat 10/20 HP does not survive the jump to Level 50 (config/buff.h). Keyed on the ITEMS
        // rather than on HOLD_EFFECT_RESTORE_HP on purpose: Sitrus Berry shares that hold effect
        // whenever I_SITRUS_BERRY_HEAL < GEN_4, and rebalancing Sitrus here would be silent.
        // Clamped to at least 1 so a small max HP cannot round the heal away entirely.
        else if (GetConfig(BUFF_FLAT_HP_ITEMS) && (itemId == ITEM_ORAN_BERRY || itemId == ITEM_BERRY_JUICE))
            healAmount = max(1, GetNonDynamaxMaxHP(battler) / BUFF_FLAT_HP_DENOMINATOR);
        else
            healAmount = GetItemHoldEffectParam(itemId);

        // FORK: innate Ripen doubles the Berry's effect (FEATURE_INNATE_ABILITIES, Batch T).
        if ((ability == ABILITY_RIPEN || IsInnateActive(battler, ABILITY_RIPEN)) && GetItemPocket(itemId) == POCKET_BERRIES)
            healAmount *= 2;

        SetHealAmount(battler, healAmount);
        if (GetItemPocket(itemId) == POCKET_BERRIES)
            BattleScriptCall(BattleScript_ItemHealHP_RemoveBerry);
        else
            BattleScriptCall(BattleScript_ItemHealHP_RemoveItem);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect ItemRestorePp(enum BattlerId battler, enum Item itemId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    struct Pokemon *mon = GetBattlerMon(battler);
    u32 changedPP = 0;
    u32 restoreMove = MAX_MON_MOVES;
    u32 missingMove = MAX_MON_MOVES;
    u32 ppBonuses = GetMonData(mon, MON_DATA_PP_BONUSES);
    bool32 override = gBattleScripting.overrideBerryRequirements;
    enum Ability ability = GetBattlerAbility(battler);

    for (u32 i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = GetMonData(mon, MON_DATA_MOVE1 + i);
        u32 currentPP = GetMonData(mon, MON_DATA_PP1 + i);
        if (move == MOVE_NONE)
            continue;

        if (currentPP == 0)
        {
            restoreMove = i;
            break;
        }

        if (override && missingMove == MAX_MON_MOVES)
        {
            u32 maxPP = CalculatePPWithBonus(move, ppBonuses, i);

            if (currentPP < maxPP)
                missingMove = i;
        }
    }

    if (restoreMove == MAX_MON_MOVES && override)
        restoreMove = missingMove;

    if (restoreMove != MAX_MON_MOVES)
    {
        enum Move move = GetMonData(mon, MON_DATA_MOVE1 + restoreMove);
        u32 currentPP = GetMonData(mon, MON_DATA_PP1 + restoreMove);
        u32 maxPP = CalculatePPWithBonus(move, ppBonuses, restoreMove);
        u32 ppRestored = GetItemHoldEffectParam(itemId);

        // FORK: innate Ripen doubles the Berry's PP restore (FEATURE_INNATE_ABILITIES, Batch T).
        if (ability == ABILITY_RIPEN || IsInnateActive(battler, ABILITY_RIPEN))
        {
            ppRestored *= 2;
            gBattlerAbility = battler;
        }
        changedPP = currentPP + ppRestored;
        if (changedPP > maxPP)
            changedPP = maxPP;

        PREPARE_MOVE_BUFFER(gBattleTextBuff1, move);

        BattleScriptCall(BattleScript_BerryPPHeal);

        gBattleScripting.battler = battler;
        BtlController_EmitSetMonData(battler, B_COMM_TO_CONTROLLER, restoreMove + REQUEST_PPMOVE1_BATTLE, 0, 1, &changedPP);
        MarkBattlerForControllerExec(battler);
        if (MOVE_IS_PERMANENT(battler, restoreMove))
            gBattleMons[battler].pp[restoreMove] = changedPP;
        effect = ITEM_PP_CHANGE;
    }
    return effect;
}

static enum ItemEffect HealConfuseBerry(enum BattlerId battler, enum Item itemId, enum Flavor flavorId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    u32 hpFraction = B_CONFUSE_BERRIES_HEAL >= GEN_7 ? 4 : 2;
    enum Ability ability = GetBattlerAbility(battler);

    if (HasEnoughHpToEatBerry(battler, ability, hpFraction, itemId)
     && !(GetConfig(B_HEAL_BLOCKING) >= GEN_5 && gBattleMons[battler].volatiles.healBlockTimer))
    {
        s32 healAmount = GetNonDynamaxMaxHP(battler) / GetItemHoldEffectParam(itemId);
        // FORK: innate Ripen doubles the Berry's effect (FEATURE_INNATE_ABILITIES, Batch T).
        if (ability == ABILITY_RIPEN || IsInnateActive(battler, ABILITY_RIPEN))
            healAmount *= 2;
        SetHealAmount(battler, healAmount);
        if (GetFlavorRelationByPersonality(gBattleMons[battler].personality, flavorId) < 0)
            BattleScriptCall(BattleScript_BerryConfuseHeal);
        else
            BattleScriptCall(BattleScript_ItemHealHP_RemoveBerry);
        effect = ITEM_HP_CHANGE;
    }

    return effect;
}

static enum ItemEffect StatRaiseBerry(enum BattlerId battler, enum Item itemId, enum Stat statId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Ability ability = GetBattlerAbility(battler);

    if (CompareStat(battler, statId, MAX_STAT_STAGE, CMP_LESS_THAN, ability)
     && HasEnoughHpToEatBerry(battler, ability, GetItemHoldEffectParam(itemId), itemId))
    {
        gEffectBattler = gBattleScripting.battler = battler;
        // FORK: innate Ripen doubles the Berry's stat raise (FEATURE_INNATE_ABILITIES, Batch T).
        // FORK: BUFF_PINCH_BERRIES -- the stage counts come from GetPinchBerryStatStages()
        // (include/fork/buff_berries.h); on conflict keep upstream's scripts and keep the calls.
        if (ability == ABILITY_RIPEN || IsInnateActive(battler, ABILITY_RIPEN))
        {
            SetStatChange(battler, statId, GetPinchBerryStatStages(TRUE));
            BattleScriptCall(BattleScript_ConsumableBerryStatRaiseRipen);
        }
        else
        {
            SetStatChange(battler, statId, GetPinchBerryStatStages(FALSE));
            BattleScriptCall(BattleScript_ConsumableBerryStatRaise);
        }
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect CriticalHitRatioUp(enum BattlerId battler, enum Item itemId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    if (!gBattleMons[battler].volatiles.criticalHitBoost
     // FORK: DETERMINISTIC_HOLD_EFFECTS arms Laser Focus below instead of a crit boost, so a
     // second Lansat (e.g. regrown by Harvest) must not fire while that crit is still pending
     // -- it would be wasted. Test: test/fork/deterministic_hold_effects.c ("Harvested Lansat").
     && !(GetConfig(DETERMINISTIC_HOLD_EFFECTS) && gBattleMons[battler].volatiles.laserFocusTimer > 0)
     && HasEnoughHpToEatBerry(battler, GetBattlerAbility(battler), GetItemHoldEffectParam(itemId), itemId))
    {
        // FORK: DETERMINISTIC_HOLD_EFFECTS — once the (deterministic) HP threshold is
        // reached the berry is consumed and the holder's next attack is a guaranteed
        // critical hit, mirroring the crit-item family. A plain crit-stage boost (stock
        // behavior) never lands under DETERMINISTIC_CRITICAL_HITS, so reuse Laser Focus's
        // "next move always crits" volatile instead, which the AI already reads.
        if (GetConfig(DETERMINISTIC_HOLD_EFFECTS))
            gBattleMons[battler].volatiles.laserFocusTimer = B_LASER_FOCUS_TIMER;
        else
            gBattleMons[battler].volatiles.criticalHitBoost = CRIT_BOOST_TWO_STAGES;
        BattleScriptCall(BattleScript_BerryFocusEnergy);
        effect = ITEM_EFFECT_OTHER;
    }

    return effect;
}

static enum ItemEffect RandomStatRaiseBerry(enum BattlerId battler, enum Item itemId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Stat stat;
    enum Ability ability = GetBattlerAbility(battler);

    for (stat = STAT_ATK; stat < NUM_STATS; stat++)
    {
        if (CompareStat(battler, stat, MAX_STAT_STAGE, CMP_LESS_THAN, ability))
            break;
    }

    if (stat == NUM_STATS)
        return effect;

    if (HasEnoughHpToEatBerry(battler, ability, GetItemHoldEffectParam(itemId), itemId))
    {
        u32 savedAttacker = gBattlerAttacker;
        // MoodyCantRaiseStat requires that the battler is set to gBattlerAttacker
        gBattlerAttacker = gBattleScripting.battler = battler;
        // FORK: DETERMINISTIC_HOLD_EFFECTS — Starf Berry raises the holder's currently
        // highest raiseable stat instead of a random one (the only randomness here is
        // which stat, not whether it activates).
        if (GetConfig(DETERMINISTIC_HOLD_EFFECTS))
        {
            u32 bestValue = 0;
            enum Stat bestStat = NUM_STATS;
            for (enum Stat s = STAT_ATK; s < NUM_STATS; s++)
            {
                if (MoodyCantRaiseStat(s))
                    continue;
                u32 value = GetStatValueWithStages(battler, s);
                if (value > bestValue)
                {
                    bestValue = value;
                    bestStat = s;
                }
            }
            // bestStat is always set: stat != NUM_STATS above guarantees a raiseable stat.
            stat = bestStat;
        }
        else
        {
            stat = RandomUniformExcept(RNG_RANDOM_STAT_UP, STAT_ATK, NUM_STATS - 1, MoodyCantRaiseStat);
        }
        gBattlerAttacker = savedAttacker;

        // FORK: innate Ripen doubles the Berry's stat raise (FEATURE_INNATE_ABILITIES, Batch T).
        // FORK: BUFF_PINCH_BERRIES -- the stage counts come from GetStarfBerryStatStages()
        // (include/fork/buff_berries.h); on conflict keep upstream's scripts and keep the calls.
        if (ability == ABILITY_RIPEN || IsInnateActive(battler, ABILITY_RIPEN))
        {
            BattleScriptCall(BattleScript_ConsumableBerryStatRaiseRipen);
            SetStatChange(battler, stat, GetStarfBerryStatStages(TRUE));
        }
        else
        {
            BattleScriptCall(BattleScript_ConsumableBerryStatRaise);
            SetStatChange(battler, stat, GetStarfBerryStatStages(FALSE));
        }
        effect = ITEM_STATS_CHANGE;
    }

    return effect;
}

static enum ItemEffect TrySetMicleBerry(enum BattlerId battler, enum Item itemId)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;

    // FORK: BUFF_MICLE_BERRY -- revive the most recently fainted ally instead of the accuracy
    // boost. With no fainted ally the Berry waits (no effect, not consumed). The revive runs in
    // BS_MicleBerryRevive; see src/fork/buff_micle_berry.c. Tests: test/fork/buff_micle_berry.c.
    if (GetConfig(BUFF_MICLE_BERRY))
    {
        if (HasEnoughHpToEatBerry(battler, GetBattlerAbility(battler), 4, itemId)
         && MicleBerry_GetReviveTarget(battler) != PARTY_SIZE)
        {
            BattleScriptCall(BattleScript_MicleBerryRevive);
            effect = ITEM_EFFECT_OTHER;
        }
        return effect;
    }

    if (HasEnoughHpToEatBerry(battler, GetBattlerAbility(battler), 4, itemId))
    {
        gBattleStruct->battlerState[battler].usedMicleBerry = TRUE;
        BattleScriptCall(BattleScript_MicleBerryActivate);
        effect = ITEM_EFFECT_OTHER;
    }
    return effect;
}

enum ItemEffect ItemBattleEffects(enum BattlerId itemBattler, enum BattlerId battler, enum HoldEffect holdEffect, ActivationTiming timing)
{
    enum ItemEffect effect = ITEM_NO_EFFECT;
    enum Item item;

    if (timing == IsOnBerryActivation || timing == IsOnFlingActivation)
        item = gLastUsedItem;
    else
        item = gBattleMons[itemBattler].item;

    if (holdEffect == HOLD_EFFECT_NONE
     || !timing(holdEffect)
     || IsUnnerveBlocked(itemBattler, item))
        return effect;

    if (!IsBattlerAlive(itemBattler)
     && holdEffect != HOLD_EFFECT_ROWAP_BERRY // Hacky workaround for them right now
     && holdEffect != HOLD_EFFECT_JABOCA_BERRY
     && holdEffect != HOLD_EFFECT_ROCKY_HELMET
     && holdEffect != HOLD_EFFECT_AIR_BALLOON)
        return effect;

    switch (holdEffect)
    {
    case HOLD_EFFECT_DOUBLE_PRIZE:
        effect = TryDoublePrize(itemBattler);
        break;
    case HOLD_EFFECT_ROOM_SERVICE:
        effect = TryRoomService(itemBattler);
        break;
    case HOLD_EFFECT_TERRAIN_SEED:
        effect = TryTerrainSeeds(itemBattler, item);
        break;
    case HOLD_EFFECT_BERSERK_GENE:
        effect = TryBerserkGene(itemBattler);
        break;
    case HOLD_EFFECT_BOOSTER_ENERGY:
        effect = TryBoosterEnergy(itemBattler, GetBattlerAbility(itemBattler));
        break;
    case HOLD_EFFECT_WHITE_HERB:
        effect = RestoreWhiteHerbStats(itemBattler, timing);
        break;
    case HOLD_EFFECT_MIRROR_HERB:
        effect = TryConsumeMirrorHerb(itemBattler);
        break;
    case HOLD_EFFECT_FLINCH: // Kings Rock
        effect = TryKingsRock(itemBattler, battler, item);
        break;
    case HOLD_EFFECT_AIR_BALLOON:
        effect = TryAirBalloon(itemBattler, timing);
        break;
    case HOLD_EFFECT_ROCKY_HELMET:
        effect = TryRockyHelmet(itemBattler, battler, item);
        break;
    case HOLD_EFFECT_WEAKNESS_POLICY:
        effect = TryWeaknessPolicy(itemBattler);
        break;
    case HOLD_EFFECT_SNOWBALL:
        effect = TrySnowball(itemBattler);
        break;
    case HOLD_EFFECT_LUMINOUS_MOSS:
        effect = TryLuminousMoss(itemBattler);
        break;
    case HOLD_EFFECT_CELL_BATTERY:
        effect = TryCellBattery(itemBattler);
        break;
    case HOLD_EFFECT_ABSORB_BULB:
        effect = TryAbsorbBulb(itemBattler);
        break;
    case HOLD_EFFECT_JABOCA_BERRY:
        effect = TryJabocaBerry(itemBattler, battler, item);
        break;
    case HOLD_EFFECT_ROWAP_BERRY:
        effect = TryRowapBerry(itemBattler, battler, item);
        break;
    case HOLD_EFFECT_ENIGMA_BERRY: // consume and heal if hit by super effective move
        effect = TrySetEnigmaBerry(itemBattler, battler);
        break;
    case HOLD_EFFECT_BLUNDER_POLICY:
        effect = TryBlunderPolicy(itemBattler);
        break;
    case HOLD_EFFECT_MENTAL_HERB:
        effect = TryMentalHerb(itemBattler, timing);
        break;
    case HOLD_EFFECT_THROAT_SPRAY:
        effect = TryThroatSpray(itemBattler);
        break;
    case HOLD_EFFECT_KEE_BERRY:  // consume and boost defense if used physical move
        effect = DamagedStatBoostBerryEffect(itemBattler, battler, STAT_DEF, DAMAGE_CATEGORY_PHYSICAL);
        break;
    case HOLD_EFFECT_MARANGA_BERRY:  // consume and boost sp. defense if used special move
        effect = DamagedStatBoostBerryEffect(itemBattler, battler, STAT_SPDEF, DAMAGE_CATEGORY_SPECIAL);
        break;
    case HOLD_EFFECT_SHELL_BELL:
        effect = TryShellBell(itemBattler);
        break;
    case HOLD_EFFECT_LIFE_ORB:
        effect = TryLifeOrb(itemBattler);
        break;
    case HOLD_EFFECT_STICKY_BARB:
        if (timing == IsOnTargetHitActivation)
            effect = TryStickyBarbOnTargetHit(itemBattler, battler, item);
        else
            effect = TryStickyBarbOnEndTurn(itemBattler, item);
        break;
    case HOLD_EFFECT_TOXIC_ORB:
        effect = TryToxicOrb(itemBattler);
        break;
    case HOLD_EFFECT_FLAME_ORB:
        effect = TryFlameOrb(itemBattler);
        break;
    case HOLD_EFFECT_LEFTOVERS:
        effect = TryLeftovers(itemBattler, holdEffect);
        break;
    case HOLD_EFFECT_BLACK_SLUDGE:
        if (IS_BATTLER_OF_TYPE(itemBattler, TYPE_POISON))
            effect = TryLeftovers(itemBattler, holdEffect);
        else
            effect = TryBlackSludgeDamage(itemBattler, holdEffect);
        break;
    case HOLD_EFFECT_CURE_PAR: // Cheri Berry
        effect = TryCureParalysis(itemBattler);
        break;
    case HOLD_EFFECT_CURE_PSN: // Pecha Berry
        effect = TryCurePoison(itemBattler);
        break;
    case HOLD_EFFECT_CURE_BRN: // Rawst Berry
        effect = TryCureBurn(itemBattler);
        break;
    case HOLD_EFFECT_CURE_FRZ: // Aspear Berry
        effect = TryCureFreezeOrFrostbite(itemBattler);
        break;
    case HOLD_EFFECT_CURE_SLP: // Chesto Berry
        effect = TryCureSleep(itemBattler);
        break;
    case HOLD_EFFECT_CURE_CONFUSION: // Persim Berry
        effect = TryCureConfusion(itemBattler);
        break;
    case HOLD_EFFECT_CURE_STATUS: // Lum Berry
        effect = TryCureAnyStatus(itemBattler);
        break;
    case HOLD_EFFECT_RESTORE_HP: // Oran / Sitrus Berry / Berry Juice
        effect = ItemHealHp(itemBattler, item, FIXED_HEAL_AMOUNT);
        break;
    case HOLD_EFFECT_RESTORE_PCT_HP: // Sitrus Berry
        effect = ItemHealHp(itemBattler, item, PERCENT_HEAL_AMOUNT);
        break;
    case HOLD_EFFECT_RESTORE_PP: // Leppa Berry
        effect = ItemRestorePp(itemBattler, item);
        break;
    case HOLD_EFFECT_CONFUSE_FLAVOR: // Figy Berry etc.
        effect = HealConfuseBerry(itemBattler, item, GetItemSecondaryId(item));
        break;
    case HOLD_EFFECT_ATTACK_UP: // Liechi Berry
        effect = StatRaiseBerry(itemBattler, item, STAT_ATK);
        break;
    case HOLD_EFFECT_DEFENSE_UP: // Ganlon Berry
        effect = StatRaiseBerry(itemBattler, item, STAT_DEF);
        break;
    case HOLD_EFFECT_SPEED_UP: // Salac Berry
        effect = StatRaiseBerry(itemBattler, item, STAT_SPEED);
        break;
    case HOLD_EFFECT_SP_ATTACK_UP: // Petaya Berry
        effect = StatRaiseBerry(itemBattler, item, STAT_SPATK);
        break;
    case HOLD_EFFECT_SP_DEFENSE_UP: // Apicot Berry
        effect = StatRaiseBerry(itemBattler, item, STAT_SPDEF);
        break;
    case HOLD_EFFECT_CRITICAL_UP: // Lansat Berry
        effect = CriticalHitRatioUp(itemBattler, item);
        break;
    case HOLD_EFFECT_RANDOM_STAT_UP: // Starf Berry
        effect = RandomStatRaiseBerry(itemBattler, item);
        break;
    case HOLD_EFFECT_MICLE_BERRY:
        effect = TrySetMicleBerry(itemBattler, item);
        break;
    default:
        break;
    }

    if (effect == ITEM_STATUS_CHANGE)
    {
        BtlController_EmitSetMonData(itemBattler, B_COMM_TO_CONTROLLER, REQUEST_STATUS_BATTLE, 0, 4, &gBattleMons[itemBattler].status1);
        MarkBattlerForControllerExec(itemBattler);
    }

    if (effect)
    {
        gLastUsedItem = item;
        gBattleScripting.battler = gPotentialItemEffectBattler = itemBattler;
        // FORK: B_FRONTIER_BATTLE_INFO — a hold effect that visibly activated (Life Orb
        // recoil, Leftovers/berry heal, Black Sludge, a status orb, a stat-boost berry,
        // …) reveals the item to the player, so mark it seen for the viewer. Silent
        // effects (e.g. Amulet Coin) return ITEM_NO_EFFECT and never reach here. A later
        // consumed/removed item then reads as "None" rather than "?".
        gBattleStruct->infoItemRevealed[GetBattlerSide(itemBattler)] |= 1u << gBattlerPartyIndexes[itemBattler];
    }

    if (GetItemPocket(item) == POCKET_BERRIES && (effect || gBattleScripting.overrideBerryRequirements > 0))
    {
        GetBattlerPartyState(itemBattler)->belchActive = TRUE;
        gSpecialStatuses[itemBattler].ateBerry = TRUE;
    }

    return effect;
}
