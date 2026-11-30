#include "global.h"
#include "battle.h"
#include "battle_hold_effects.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "battle_controllers.h"
#include "battle_ai_record.h"
#include "battle_stat_change.h"
#include "battle_gimmick.h"
#include "battle_scripts.h"
#include "fork/innate_abilities.h" // FORK: IsInnateActive (innate sandstorm immunity)
#include "battle_move_resolution.h"
#include "constants/battle.h"
#include "constants/battle_string_ids.h"
#include "constants/abilities.h"
#include "constants/items.h"
#include "constants/moves.h"
#include "fork/buff_leech_seed.h" // FORK: BUFF_LEECH_SEED
#include "fork/dynamax_sleep.h" // FORK: DETERMINISTIC_STATUS Dynamax resists sleep

static enum BattlerId GetBattlerSideForMessage(enum BattleSide side)
{
    enum BattlerId battler;

    for (battler = 0; battler < gBattlersCount; battler++)
    {
        if (GetBattlerSide(battler) == side)
            break;
    }

    return battler;
}

static bool32 HandleEndTurnOrder(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleTurnCounter++;
    gBattleStruct->eventState.endTurn++;

    for (enum BattlerId i = 0; i < gBattlersCount; i++)
        gBattlerByTurnOrder[i] = i;
    SortBattlersBySpeed(gBattlerByTurnOrder, FALSE);

    return effect;
}

static bool32 HandleEndTurnVarious(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.fairyLockTimer > 0 && --gFieldTimers.fairyLockTimer == 0)
        gFieldStatuses &= ~STATUS_FIELD_FAIRY_LOCK;

    for (enum BattleSide i = 0; i < NUM_BATTLE_SIDES; i++)
    {
        if (gSideTimers[i].damageNonTypesTimer > 0 && --gSideTimers[i].damageNonTypesTimer == 0)
            gSideStatuses[i] &= ~SIDE_STATUS_DAMAGE_NON_TYPES;
    }

    for (enum BattlerId i = 0; i < gBattlersCount; i++)
    {
        if (gBattleMons[i].volatiles.throatChopTimer > 0)
        {
            gBattleMons[i].volatiles.throatChopTimer--;
            if (gBattleMons[i].volatiles.uproarTurns)
                gBattleMons[i].volatiles.uproarTurns = 1; // end the move this turn
        }

        if (gBattleMons[i].volatiles.lockOn > 0 && --gBattleMons[i].volatiles.lockOn == 0)
            gBattleMons[i].volatiles.battlerWithSureHit = 0;

        if (B_CHARGE < GEN_9 && gBattleMons[i].volatiles.chargeTimer > 0)
            gBattleMons[i].volatiles.chargeTimer--;

        if (gBattleMons[i].volatiles.laserFocusTimer > 0)
            gBattleMons[i].volatiles.laserFocusTimer--;

        gBattleStruct->battlerState[i].wasAboveHalfHp = gBattleMons[i].hp > gBattleMons[i].maxHP / 2;

        // FORK: latch the innate pinch boost (Overgrow/Blaze/Torrent/Swarm). Once a mon has been at
        // <= 1/3 HP it stays "in pinch" for the rest of the battle, so a later heal (an innate
        // Regenerator's switch-out heal, Leftovers, a Berry) can't strip the boost. Read in
        // CalcAttackStat (src/battle_util.c); only consulted for innate pinch holders.
        if (gBattleMons[i].hp <= (gBattleMons[i].maxHP / 3))
            GetBattlerPartyState(i)->reachedPinchHp = TRUE;
    }

    if (gBattleStruct->incrementEchoedVoice)
    {
        if (gBattleStruct->echoedVoiceCounter < 4)
            gBattleStruct->echoedVoiceCounter++;
        gBattleStruct->incrementEchoedVoice = FALSE;
    }
    else
    {
        gBattleStruct->echoedVoiceCounter = 0;
    }

    return effect;
}

static bool32 HandleEndTurnWeather(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurn++;
    return EndOrContinueWeather();
}

static bool32 HandleEndTurnWeatherDamage(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    enum Ability ability = cv->abilities[battler];
    enum BattleWeather currBattleWeather = GetBattleWeather(gBattleWeather);

    if (currBattleWeather == BATTLE_WEATHER_NONE)
    {
        // If there is no weather on the field, no need to check other battlers so go to next state
        gBattleStruct->eventState.endTurnBattler = 0;
        gBattleStruct->eventState.endTurn++;
        return effect;
    }

    gBattleStruct->eventState.endTurnBattler++;

    if (!IsBattlerPresent(battler) || !HasWeatherEffect())
        return effect;


    switch (currBattleWeather)
    {
    case BATTLE_WEATHER_FOG:
    case BATTLE_WEATHER_STRONG_WINDS:
        break;
    case BATTLE_WEATHER_RAIN:
    case BATTLE_WEATHER_RAIN_PRIMAL:
    case BATTLE_WEATHER_RAIN_DOWNPOUR:
        if (ability == ABILITY_DRY_SKIN || ability == ABILITY_RAIN_DISH)
        {
            if (AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
        }
        break;
    case BATTLE_WEATHER_SUN:
    case BATTLE_WEATHER_SUN_PRIMAL:
        if (ability == ABILITY_DRY_SKIN || ability == ABILITY_SOLAR_POWER)
        {
            if (AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
        }
        break;
    case BATTLE_WEATHER_SANDSTORM:
        if (ability != ABILITY_SAND_VEIL
         && ability != ABILITY_SAND_FORCE
         && ability != ABILITY_SAND_RUSH
         && !IsInnateActive(battler, ABILITY_SAND_RUSH) // FORK: an innate Sand Rush also shrugs off sandstorm (pure boon)
         && !IsInnateActive(battler, ABILITY_SAND_VEIL) // FORK: an innate Sand Veil also shrugs off sandstorm (pure boon)
         && !IsInnateActive(battler, ABILITY_SAND_FORCE) // FORK: an innate Sand Force also shrugs off sandstorm (pure boon)
         && ability != ABILITY_OVERCOAT
         && !IsInnateActive(battler, ABILITY_OVERCOAT) // FORK: an innate Overcoat also shrugs off sandstorm (pure boon)
         && !IS_BATTLER_ANY_TYPE(battler, TYPE_ROCK, TYPE_GROUND, TYPE_STEEL)
         && gBattleMons[battler].volatiles.semiInvulnerable != STATE_UNDERGROUND
         && gBattleMons[battler].volatiles.semiInvulnerable != STATE_UNDERWATER
         && cv->holdEffects[battler] != HOLD_EFFECT_SAFETY_GOGGLES
         && !IsAbilityOrInnateAndRecord(battler, ability, ABILITY_MAGIC_GUARD))
        {
            SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 16);
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_SANDSTORM;
            BattleScriptCall(BattleScript_DamagingWeather);
            effect = TRUE;
        }
        break;
    case BATTLE_WEATHER_HAIL:
    case BATTLE_WEATHER_SNOW:
        if (ability == ABILITY_ICE_BODY)
        {
            if (AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
        }
        else if (currBattleWeather == BATTLE_WEATHER_HAIL)
        {
            if (ability != ABILITY_SNOW_CLOAK
             && !IsInnateActive(battler, ABILITY_SNOW_CLOAK) // FORK: an innate Snow Cloak also shrugs off hail (pure boon)
             && ability != ABILITY_OVERCOAT
             && !IsInnateActive(battler, ABILITY_OVERCOAT) // FORK: an innate Overcoat also shrugs off hail (pure boon)
             && !IS_BATTLER_OF_TYPE(battler, TYPE_ICE)
             && gBattleMons[battler].volatiles.semiInvulnerable != STATE_UNDERGROUND
             && gBattleMons[battler].volatiles.semiInvulnerable != STATE_UNDERWATER
             && cv->holdEffects[battler] != HOLD_EFFECT_SAFETY_GOGGLES
             && !IsAbilityOrInnateAndRecord(battler, ability, ABILITY_MAGIC_GUARD))
            {
                SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 16);
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_HAIL;
                BattleScriptCall(BattleScript_DamagingWeather);
                effect = TRUE;
            }
        }
        break;
    case BATTLE_WEATHER_NONE:
    case BATTLE_WEATHER_COUNT:
        break;
    }

    return effect;
}

static bool32 HandleEndTurnSendOutReplacements(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurnBattler++;

    switch (gSpecialStatuses[battler].queuedSwitch)
    {
    case NO_QUEUED_SWITCH:
        break;
    case QUEUED_SWITCH_SEND_REPLACEMENT:
        gBattleScripting.battler = battler;
        BattleScriptCall(BattleScript_QueuedSwitch);
        return TRUE;
    case QUEUED_SWITCH_OPEN_PARTY_SCREEN:
        gBattleScripting.battler = battler;
        BattleScriptCall(BattleScript_QueuedSwitchOpenPartyScreen);
        return TRUE;
    default:
        errorf("Invalid value - queuedSwitch");
        break;
    }
    return FALSE;
}

static bool32 HandleEndTurnAffection(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (!B_AFFECTION_MECHANICS
     || !IsOnPlayerSide(battler))
        return effect;

    if (GetBattlerAffectionHearts(gBattlerAttacker) >= AFFECTION_FOUR_HEARTS && (Random() % 100 < 20))
    {
        gBattleCommunication[MULTISTRING_CHOOSER] = 1;
        BattleScriptCall(BattleScript_AffectionBasedStatusHeal);
        effect = TRUE;
    }

    return effect;
}

// Note: Technically Future Sight, Doom Desire and Wish need a queue but
// I think we should accept this slight inconsistency so custom moves don't have to touch this code
static bool32 HandleEndTurnFutureSight(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    struct FutureSight *futureSightTarget = &gBattleStruct->futureSight[battler];

    if (futureSightTarget->counter > 0 && --futureSightTarget->counter == 0)
    {
        if (futureSightTarget->move == MOVE_FUTURE_SIGHT)
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_FUTURE_SIGHT;
        else
            gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_DOOM_DESIRE;

        PREPARE_MOVE_BUFFER(gBattleTextBuff1, futureSightTarget->move);

        bool32 isOnField = FALSE;
        enum BattlerId originalAttacker = futureSightTarget->battlerIndex;
        gBattlerAttacker = originalAttacker; // initialize with original attacker
        gBattlerTarget = battler;
        gCurrentMove = futureSightTarget->move;
        u32 monPartySlot = futureSightTarget->partyIndex;

        for (enum BattlerId fieldAttacker = 0; fieldAttacker < gBattlersCount; fieldAttacker++)
        {
            if (!BattlersShareParty(originalAttacker, fieldAttacker)) continue;

            if (gBattlerPartyIndexes[fieldAttacker] == monPartySlot)
            {
                isOnField = TRUE;
                gBattlerAttacker = fieldAttacker;
                break;
            }
        }

        if (!IsBattlerPresent(gBattlerTarget))
        {
            gBattlerTarget = GetPartnerBattler(gBattlerTarget);
            if (!IsBattlerPresent(gBattlerTarget))
                return effect;
        }

        gBattleStruct->eventState.atkCanceler = CANCELER_NO_TARGET;
        SetTargetMoveFailureFlags(gBattlerAttacker, GetMoveTarget(gCurrentMove));

        if (isOnField)
            SetTypeBeforeUsingMove(gCurrentMove, gBattlerAttacker, GetBattlerAbility(gBattlerAttacker), GetBattlerHoldEffect(gBattlerAttacker));
        else
            gSpecialStatuses[gBattlerAttacker].attackerInParty = TRUE;

        gBattleScripting.animTurn = 1; // to play correct anim
        BattleScriptCall(BattleScript_MonTookFutureAttack);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnWish(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleStruct->wish[battler].counter > 0
     && --gBattleStruct->wish[battler].counter == 0
     && IsBattlerPresent(battler))
    {
        s32 wishHeal = 0;
        gBattlerTarget = battler;
        PREPARE_MON_NICK_WITH_PREFIX_BUFFER(gBattleTextBuff1, battler, gBattleStruct->wish[battler].partyId)
        if (GetConfig(B_WISH_HP_SOURCE) >= GEN_5)
            wishHeal = GetMonData(&GetBattlerParty(battler)[gBattleStruct->wish[battler].partyId], MON_DATA_MAX_HP) / 2;
        else
            wishHeal = GetNonDynamaxMaxHP(battler) / 2;

        SetHealAmount(battler, wishHeal);

        if (gBattleMons[battler].volatiles.healBlockTimer)
            BattleScriptCall(BattleScript_WishButHealBlocked);
        else if (gBattleMons[battler].hp == gBattleMons[battler].maxHP)
            BattleScriptCall(BattleScript_WishButFullHp);
        else
            BattleScriptCall(BattleScript_WishComesTrue);

        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnFirstEventBlock(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;
    enum BattleSide side;

    if (gSpecialStatuses[battler].queuedSwitch != NO_QUEUED_SWITCH)
    {
        // Grassy Terrain still heals when Emergency Exit/Wimp Out activate
        if (gBattleStruct->eventState.endTurnBlock <= FIRST_EVENT_BLOCK_GRASSY_TERRAIN_HEAL)
        {
            gBattleStruct->eventState.endTurnBlock = FIRST_EVENT_BLOCK_GRASSY_TERRAIN_HEAL;
        }
        else
        {
            gBattleStruct->eventState.endTurnBlock = 0;
            gBattleStruct->eventState.endTurnBattler++;
            return effect;
        }
    }
    else if (!IsBattlerAlive(battler))
    {
        gBattleStruct->eventState.endTurnBlock = 0;
        gBattleStruct->eventState.endTurnBattler++;
        return effect;
    }

    switch (gBattleStruct->eventState.endTurnBlock)
    {
    case FIRST_EVENT_BLOCK_GMAX_MOVE_RESIDUAL: // TODO: Has to be split into 3 statuses and needs a queue
        side = GetBattlerSide(battler);
        if (gSideStatuses[side] & SIDE_STATUS_DAMAGE_NON_TYPES)
        {
            if (!IS_BATTLER_OF_TYPE(battler, gSideTimers[side].damageNonTypesType)
             && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
            {
                SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 6);
                ChooseDamageNonTypesString(gSideTimers[side].damageNonTypesType);
                BattleScriptCall(BattleScript_DamageNonTypesContinues);
                effect = TRUE;
            }
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case FIRST_EVENT_BLOCK_SEA_OF_FIRE_DAMAGE:
        side = GetBattlerSide(battler);
        if ((gSideStatuses[side] & SIDE_STATUS_SEA_OF_FIRE)
         && !IS_BATTLER_OF_TYPE(battler, TYPE_FIRE)
         && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
        {
            gBattlerAttacker = battler;
            SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 8);
            BtlController_EmitStatusAnimation(battler, B_COMM_TO_CONTROLLER, FALSE, STATUS1_BURN);
            MarkBattlerForControllerExec(battler);
            BattleScriptCall(BattleScript_HurtByTheSeaOfFire);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case FIRST_EVENT_BLOCK_THRASH:
        if (B_RAMPAGE_CONFUSION < GEN_5
         && gBattleMons[battler].volatiles.rampageTurns
         && gBattleMons[battler].volatiles.semiInvulnerable != STATE_SKY_DROP_TARGET)
        {
            gBattleMons[battler].volatiles.rampageTurns--;
            if (gBattleMons[battler].volatiles.unableToUseMove)
            {
                CancelMultiTurnMoves(battler);
            }
            else if (!gBattleMons[battler].volatiles.rampageTurns && gBattleMons[battler].volatiles.multipleTurns)
            {
                gBattleMons[battler].volatiles.multipleTurns = FALSE;
                if (!gBattleMons[battler].volatiles.confusionTimer)
                {
                    SetMoveEffectHelper(battler, battler, MOVE_EFFECT_CONFUSION, gBattlescriptCurrInstr, EFFECT_PRIMARY);
                    if (gBattleMons[battler].volatiles.confusionTimer)
                        BattleScriptCall(BattleScript_ThrashConfuses);
                    effect = TRUE;
                }
            }
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case FIRST_EVENT_BLOCK_GRASSY_TERRAIN_HEAL:
        if (gFieldTimers.terrain == B_TERRAIN_GRASSY
         && !IsBattlerAtMaxHp(battler)
         && !gBattleMons[battler].volatiles.healBlockTimer
         && !IsSemiInvulnerable(battler, CHECK_ALL)
         // FORK: IsBattlerGroundedForBenefit (not IsBattlerGrounded) so an innate Levitate, a
         // pure boon, still heals from Grassy Terrain. No change with the feature off.
         && IsBattlerGroundedForBenefit(battler, cv->abilities[battler], cv->holdEffects[battler]))
        {
            SetHealAmount(battler, GetNonDynamaxMaxHP(battler) / 16);
            BattleScriptCall(BattleScript_GrassyTerrainHeals);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case FIRST_EVENT_BLOCK_ABILITIES:
    {
        enum Ability ability = cv->abilities[battler];
        switch (ability)
        {
        case ABILITY_HEALER:
        case ABILITY_HYDRATION:
        case ABILITY_SHED_SKIN:
            if (AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
            break;
        default:
            break;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    }
    case FIRST_EVENT_BLOCK_HEAL_ITEMS:
        if (ItemBattleEffects(battler, 0, cv->holdEffects[battler], IsLeftoversActivation))
            effect = TRUE;
        gBattleStruct->eventState.endTurnBlock = 0;
        gBattleStruct->eventState.endTurnBattler++;
        break;
    }

    return effect;
}

static bool32 HandleEndTurnAquaRing(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.aquaRing
     && !gBattleMons[battler].volatiles.healBlockTimer
     && !IsBattlerAtMaxHp(battler)
     && IsBattlerPresent(battler))
    {
        SetHealAmount(battler, GetDrainedBigRootHp(battler, GetNonDynamaxMaxHP(battler) / 16));
        BattleScriptCall(BattleScript_AquaRingHeal);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnIngrain(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.root
     && !gBattleMons[battler].volatiles.healBlockTimer
     && !IsBattlerAtMaxHp(battler)
     && IsBattlerPresent(battler))
    {
        SetHealAmount(battler, GetDrainedBigRootHp(battler, GetNonDynamaxMaxHP(battler) / 16));
        BattleScriptCall(BattleScript_IngrainTurnHeal);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnLeechSeed(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    if (!GetConfig(BUFF_LEECH_SEED))
    {
        enum BattlerId drainedBattler = battler;
        enum BattlerId receiverBattler = gBattleMons[drainedBattler].volatiles.leechSeed;

        gBattleStruct->eventState.endTurnBattler++;

        if (receiverBattler == 0)
            return effect;

        receiverBattler = receiverBattler - 1;

        if (IsBattlerPresent(drainedBattler)
         && IsBattlerPresent(receiverBattler)
         && !IsAbilityOrInnateAndRecord(drainedBattler, cv->abilities[drainedBattler], ABILITY_MAGIC_GUARD)) // FORK: innate-aware Magic Guard
        {
            gBattlerAttacker = receiverBattler;
            gBattlerAbility = gBattleScripting.battler = drainedBattler;
            gBattleScripting.animArg1 = receiverBattler;
            gBattleScripting.animArg2 = drainedBattler;

            s32 drainAmount = GetNonDynamaxMaxHP(drainedBattler) / 8;
            s32 healAmount = GetDrainedBigRootHp(receiverBattler, drainAmount);

            if (BattlerHasAbility(drainedBattler, ABILITY_LIQUID_OOZE)) // FORK: innate-aware Liquid Ooze (FEATURE_INNATE_ABILITIES)
            {
                // FORK: show the innate in the pop-up when the chosen ability differs (Speed Boost precedent).
                if (GetBattlerAbility(drainedBattler) != ABILITY_LIQUID_OOZE)
                    gBattleScripting.abilityPopupOverwrite = ABILITY_LIQUID_OOZE;
                SetPassiveDamageAmount(drainedBattler, drainAmount);
                SetPassiveDamageAmount(receiverBattler, healAmount);
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_LEECH_SEED_OOZE;
                BattleScriptCall(BattleScript_LeechSeedTurnDrainLiquidOoze);
            }
            else if (gBattleMons[receiverBattler].volatiles.healBlockTimer)
            {
                BattleScriptCall(BattleScript_LeechSeedTurnDrainHealBlock);
            }
            else
            {
                SetPassiveDamageAmount(drainedBattler, drainAmount);
                SetHealAmount(receiverBattler, healAmount);
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_LEECH_SEED_DRAIN;
                BattleScriptCall(BattleScript_LeechSeedTurnDrainRecovery);
            }
            effect = TRUE;
        }

        return effect;
    }

    // FORK: BUFF_LEECH_SEED - a target may be seeded by several battlers at once
    // (leechSeededBy is a per-battler bitmask). The end-turn engine processes one
    // (victim) battler per step, so we drain a single seeder per call and hold
    // endTurnBattler in place - tracking which seeders are already done this step
    // in leechSeedDrainProcessed - until every seeder of this victim has drained,
    // then reset and advance. Seeders drain low-index-first for determinism.
    if (gBattleMons[battler].volatiles.leechSeededBy
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, GetBattlerAbility(battler), ABILITY_MAGIC_GUARD))
    {
        u32 remaining = gBattleMons[battler].volatiles.leechSeededBy
                      & ~gBattleStruct->eventState.leechSeedDrainProcessed;

        while (remaining != 0)
        {
            enum BattlerId seeder = 0;
            while (!(remaining & LEECH_SEED_BIT(seeder)))
                seeder++;

            remaining &= ~LEECH_SEED_BIT(seeder);
            gBattleStruct->eventState.leechSeedDrainProcessed |= LEECH_SEED_BIT(seeder);

            if (IsBattlerPresent(seeder))
            {
                // NB: upstream's 1.17.0 rewrite of the drain scripts addresses the victim as
                // BS_SCRIPTING and the receiver as BS_ATTACKER (it no longer uses BS_TARGET),
                // so the BUFF path has to set the same globals its stock path above does.
                gBattlerAttacker = seeder;                                  // receiver: gains HP
                gBattlerAbility = gBattleScripting.battler = battler;        // victim: loses HP
                gBattlerTarget = seeder; // leech seed receiver
                gBattleScripting.animArg1 = seeder;
                gBattleScripting.animArg2 = battler;
                CallLeechSeedTurnDrainScript(SetUpLeechSeedDrain(battler, seeder));
                return TRUE; // hold endTurnBattler; resume at the next seeder after this drain runs
            }
        }
    }

    // No (more) seeders to drain for this victim: clear the per-step tracker and
    // advance to the next battler.
    gBattleStruct->eventState.leechSeedDrainProcessed = 0;
    gBattleStruct->eventState.endTurnBattler++;
    return effect;
}

static bool32 HandleEndTurnPoison(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    enum Ability ability = cv->abilities[battler];
    bool32 isToxicPoison = gBattleMons[battler].status1 & STATUS1_TOXIC_POISON;

    gBattleStruct->eventState.endTurnBattler++;

    if (IsBattlerPresent(battler) && (gBattleMons[battler].status1 & STATUS1_POISON || isToxicPoison))
    {
        if (IsAbilityOrInnateAndRecord(battler, ability, ABILITY_MAGIC_GUARD))
        {
            if (isToxicPoison && (gBattleMons[battler].status1 & STATUS1_TOXIC_COUNTER) != STATUS1_TOXIC_TURN(15)) // not 16 turns
                gBattleMons[battler].status1 += STATUS1_TOXIC_TURN(1);
        }
        else if (BattlerHasAbility(battler, ABILITY_POISON_HEAL)) // FORK: innate-aware (1:1 clean-upside copy)
        {
            if (isToxicPoison && (gBattleMons[battler].status1 & STATUS1_TOXIC_COUNTER) != STATUS1_TOXIC_TURN(15)) // not 16 turns
                gBattleMons[battler].status1 += STATUS1_TOXIC_TURN(1);

            if (!IsBattlerAtMaxHp(battler) && !gBattleMons[battler].volatiles.healBlockTimer)
            {
                SetHealAmount(battler, GetNonDynamaxMaxHP(battler) / 8);
                // FORK: innate Poison Heal — pop-up shows Poison Heal, not the chosen ability.
                if (ability != ABILITY_POISON_HEAL)
                    gBattleScripting.abilityPopupOverwrite = ABILITY_POISON_HEAL;
                BattleScriptCall(BattleScript_PoisonHealActivates);
                effect = TRUE;
            }
        }
        else if (isToxicPoison)
        {
            SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 16);
            if ((gBattleMons[battler].status1 & STATUS1_TOXIC_COUNTER) != STATUS1_TOXIC_TURN(15)) // not 16 turns
                gBattleMons[battler].status1 += STATUS1_TOXIC_TURN(1);
            gBattleStruct->passiveHpUpdate[battler] *= (gBattleMons[battler].status1 & STATUS1_TOXIC_COUNTER) >> 8;
            BattleScriptCall(BattleScript_PoisonTurnDmg);
            effect = TRUE;
        }
        else
        {
            SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 8);
            BattleScriptCall(BattleScript_PoisonTurnDmg);
            effect = TRUE;
        }
    }

    return effect;
}

static bool32 HandleEndTurnBurn(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    enum Ability ability = cv->abilities[battler];

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].status1 & STATUS1_BURN
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, ability, ABILITY_MAGIC_GUARD))
    {
        s32 burnDamage = GetNonDynamaxMaxHP(battler) / ((GetConfig(B_BURN_DAMAGE) >= GEN_7 || GetConfig(B_BURN_DAMAGE) == GEN_1) ? 16 : 8);
        // FORK: an innate Heatproof (FEATURE_INNATE_ABILITIES) halves burn damage exactly like the real
        // ability — a 1:1 clean upside. Only the real ability is recorded (the innate is silent, matching
        // the fork's other silent calc modifiers); the halving itself applies for an innate holder too.
        if (ability == ABILITY_HEATPROOF || BattlerHasAbility(battler, ABILITY_HEATPROOF))
        {
            if (ability == ABILITY_HEATPROOF && burnDamage > (burnDamage / 2) + 1) // Record ability if the burn takes less damage than it normally would.
                RecordAbilityBattle(battler, ABILITY_HEATPROOF);
            burnDamage /= 2;
        }
        SetPassiveDamageAmount(battler, burnDamage);
        BattleScriptCall(BattleScript_BurnTurnDmg);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnFrostbite(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].status1 & STATUS1_FROSTBITE
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
    {
        SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / ((GetConfig(B_BURN_DAMAGE) >= GEN_7 || GetConfig(B_BURN_DAMAGE) == GEN_1) ? 16 : 8));
        BattleScriptCall(BattleScript_FrostbiteTurnDmg);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnNightmare(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.nightmare
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
    {
        if (IsAsleepOrComatose(battler, cv->abilities[battler]))
        {
            SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 4);
            BattleScriptCall(BattleScript_NightmareTurnDmg);
            effect = TRUE;
        }
        else
        {
            gBattleMons[battler].volatiles.nightmare = FALSE;
        }
    }

    return effect;
}

static bool32 HandleEndTurnCurse(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.cursed
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
    {
        SetPassiveDamageAmount(battler, GetNonDynamaxMaxHP(battler) / 4);
        BattleScriptCall(BattleScript_CurseTurnDmg);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnWrap(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.wrapped
     && IsBattlerPresent(battler))
    {
        if (gBattleMons[battler].volatiles.wrapTurns != 0)
        {
            gBattleMons[battler].volatiles.wrapTurns--;
            if (IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
                return effect;

            gBattleScripting.animArg1 = gBattleMons[battler].volatiles.wrappedMove;
            gBattleScripting.animArg2 = gBattleMons[battler].volatiles.wrappedMove >> 8;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, gBattleMons[battler].volatiles.wrappedMove);
            BattleScriptCall(BattleScript_WrapTurnDmg);
            s32 bindDamage = 0;
            if (gBattleMons[battler].volatiles.wrappedBindingBand)
                bindDamage = GetNonDynamaxMaxHP(battler) / (GetConfig(B_BINDING_DAMAGE) >= GEN_6 ? 6 : 8);
            else
                bindDamage = GetNonDynamaxMaxHP(battler) / (GetConfig(B_BINDING_DAMAGE) >= GEN_6 ? 8 : 16);
            SetPassiveDamageAmount(battler, bindDamage);
        }
        else  // broke free
        {
            gBattleMons[battler].volatiles.wrapped = FALSE;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, gBattleMons[battler].volatiles.wrappedMove);
            BattleScriptCall(BattleScript_WrapEnds);
        }
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnSaltCure(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.saltCure
     && IsBattlerPresent(battler)
     && !IsAbilityOrInnateAndRecord(battler, cv->abilities[battler], ABILITY_MAGIC_GUARD))
    {
        s32 saltCureDamage = 0;
        if (IS_BATTLER_ANY_TYPE(battler, TYPE_STEEL, TYPE_WATER))
            saltCureDamage = GetNonDynamaxMaxHP(battler) / (GetConfig(B_SALT_CURE_DAMAGE) >= GEN_CHAMPIONS ? 8 : 4);
        else
            saltCureDamage = GetNonDynamaxMaxHP(battler) / (GetConfig(B_SALT_CURE_DAMAGE) >= GEN_CHAMPIONS ? 16 : 8);
        SetPassiveDamageAmount(battler, saltCureDamage);
        PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_SALT_CURE);
        BattleScriptCall(BattleScript_SaltCureExtraDamage);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnOctolock(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.octolock && IsBattlerAlive(battler))
    {
        gBattlerTarget = battler;
        gBattlerAttacker = gBattleMons[battler].volatiles.battlerPreventingEscape;
        SetStatChange(battler, STAT_DEF, -1);
        SetStatChange(battler, STAT_SPDEF, -1);
        BattleScriptCall(BattleScript_EndTurnStatChange);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnSyrupBomb(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.syrupBomb
     && IsBattlerPresent(battler))
    {
        if (gBattleMons[battler].volatiles.syrupBombTimer > 0 && --gBattleMons[battler].volatiles.syrupBombTimer == 0)
            gBattleMons[battler].volatiles.syrupBomb = FALSE;
        PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_SYRUP_BOMB);
        gBattlerTarget = battler;
        gBattlerAttacker = gBattleMons[battler].volatiles.stickySyrupedBy;
        SetStatChange(battler, STAT_SPEED, -1);
        BattleScriptCall(BattleScript_SyrupBombEndTurn);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnTaunt(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.tauntTimer && --gBattleMons[battler].volatiles.tauntTimer == 0)
    {
        gBattleScripting.battler = battler;
        BattleScriptCall(BattleScript_BufferEndTurn);
        PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_TAUNT);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnTorment(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.tormentTimer > 0 && --gBattleMons[battler].volatiles.tormentTimer == 0)
    {
        gBattleMons[battler].volatiles.torment = FALSE;
        gBattleScripting.battler = battler;
        BattleScriptCall(BattleScript_TormentEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnEncore(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.encoreTimer != 0)
    {
        if (gBattleMons[battler].moves[gBattleMons[battler].volatiles.encoredMovePos] != gBattleMons[battler].volatiles.encoredMove)  // Pokémon does not have the encored move anymore
        {
            gBattleMons[battler].volatiles.encoredMove = 0;
            gBattleMons[battler].volatiles.encoreTimer = 0;
        }
        else if (--gBattleMons[battler].volatiles.encoreTimer == 0
         || gBattleMons[battler].pp[gBattleMons[battler].volatiles.encoredMovePos] == 0)
        {
            gBattleMons[battler].volatiles.encoredMove = 0;
            gBattleMons[battler].volatiles.encoreTimer = 0;
            gBattleScripting.battler = battler;
            BattleScriptCall(BattleScript_EncoredNoMore);
            effect = TRUE;
        }
    }

    return effect;
}

static bool32 HandleEndTurnDisable(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    u32 moveIndex = 0;
    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.disabledMove != MOVE_NONE)
    {
        for (moveIndex = 0; moveIndex < MAX_MON_MOVES; moveIndex++)
        {
            if (gBattleMons[battler].volatiles.disabledMove == gBattleMons[battler].moves[moveIndex])
                break;
        }
        if (GetConfig(B_DISABLE_TURNS) >= GEN_3 && gBattleMons[battler].volatiles.disableTimer != 0)
            gBattleMons[battler].volatiles.disableTimer--;
        if (moveIndex == MAX_MON_MOVES)  // Pokémon does not have the disabled move anymore
        {
            gBattleMons[battler].volatiles.disabledMove = 0;
            gBattleMons[battler].volatiles.disableTimer = 0;
        }
        else if (gBattleMons[battler].volatiles.disableTimer == 0)  // disable ends
        {
            gBattleMons[battler].volatiles.disabledMove = 0;
            gBattleScripting.battler = battler;
            BattleScriptCall(BattleScript_DisabledNoMore);
            effect = TRUE;
        }
    }

    return effect;
}

static bool32 HandleEndTurnMagnetRise(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.magnetRiseTimer > 0 && --gBattleMons[battler].volatiles.magnetRiseTimer == 0)
    {
        BattleScriptCall(BattleScript_BufferEndTurn);
        PREPARE_STRING_BUFFER(gBattleTextBuff1, STRINGID_ELECTROMAGNETISM);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnTelekinesis(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.telekinesisTimer > 0 && --gBattleMons[battler].volatiles.telekinesisTimer == 0)
    {
        gBattleMons[battler].volatiles.telekinesis = FALSE;
        BattleScriptCall(BattleScript_TelekinesisEndTurn);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnHealBlock(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.healBlockTimer > 0 && --gBattleMons[battler].volatiles.healBlockTimer == 0)
    {
        gBattleScripting.battler = battler;
        BattleScriptCall(BattleScript_HealBlockEndTurn);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnEmbargo(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.embargoTimer > 0 && --gBattleMons[battler].volatiles.embargoTimer == 0)
    {
        BattleScriptCall(BattleScript_EmbargoEndTurn);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnYawn(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    enum Ability ability = cv->abilities[battler];

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.yawn > 0)
    {
        gBattleMons[battler].volatiles.yawn--;
        if (!gBattleMons[battler].volatiles.yawn
         && !(gBattleMons[battler].status1 & STATUS1_ANY)
         && !BattlerHasAbility(battler, ABILITY_VITAL_SPIRIT) // FORK: innate-aware (FEATURE_INNATE_ABILITIES)
         && !BattlerHasAbility(battler, ABILITY_INSOMNIA)     // FORK: innate-aware
         && !UproarWakeUpCheck(battler)
         && !IsDynamaxSleepImmune(battler) // FORK: DETERMINISTIC_STATUS (src/fork/dynamax_sleep.c)
         && !IsLeafGuardProtected(battler, ability))
        {
            gEffectBattler = gBattlerTarget = battler;
            enum HoldEffect holdEffect = cv->holdEffects[battler];
            if (IsElectricTerrainAffected(battler, ability, holdEffect, gFieldTimers.terrain))
            {
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_TERRAINPREVENTS_ELECTRIC;
                BattleScriptCall(BattleScript_TerrainPrevents);
            }
            else if (IsMistyTerrainAffected(battler, ability, holdEffect, gFieldTimers.terrain))
            {
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_TERRAINPREVENTS_MISTY;
                BattleScriptCall(BattleScript_TerrainPrevents);
            }
            else if (IsSleepClauseActiveForSide(GetBattlerSide(battler)))
            {
                BattleScriptCall(BattleScript_SleepClausePrevents);
            }
            // FORK: an innate Sweet Veil on the side (FEATURE_INNATE_ABILITIES) blocks the Yawn sleep like
            // the real ability. The real ability is checked first; only then is an innate holder sought.
            // When the holder's chosen ability differs, overwrite the pop-up to Sweet Veil (the pop-up reads
            // the primary slot); RecordAbilityBattle still records Sweet Veil so the foe "learns" the block.
            else if ((gBattleScripting.battler = IsAbilityOnSide(battler, ABILITY_SWEET_VEIL))
                  || (gBattleScripting.battler = IsInnateOnSide(battler, ABILITY_SWEET_VEIL)))
            {
                gBattleScripting.battler--;
                gLastUsedAbility = ABILITY_SWEET_VEIL;
                gBattlerAbility = gBattleScripting.battler;
                if (GetBattlerAbility(gBattleScripting.battler) != ABILITY_SWEET_VEIL)
                    gBattleScripting.abilityPopupOverwrite = ABILITY_SWEET_VEIL;
                RecordAbilityBattle(gBattleScripting.battler, ABILITY_SWEET_VEIL);
                BattleScriptCall(BattleScript_AbilityProtectedTarget);
            }
            else
            {
                // FORK: DETERMINISTIC_STATUS fixes sleep at DETERMINISTIC_SLEEP_TURNS turns.
                if (GetConfig(DETERMINISTIC_STATUS))
                    gBattleMons[battler].status1 |= DETERMINISTIC_SLEEP_TURNS;
                else if (GetConfig(B_SLEEP_TURNS) >= GEN_CHAMPIONS)
                {
                    if (Random() % 3 == 0)
                        gBattleMons[battler].status1 |= STATUS1_SLEEP_TURN(2);
                    else
                        gBattleMons[battler].status1 |= STATUS1_SLEEP_TURN(3);
                }
                else if (GetConfig(B_SLEEP_TURNS) >= GEN_5)
                    gBattleMons[battler].status1 |= (RandomUniform(RNG_SLEEP_TURNS, 2, 4));
                else if (GetConfig(B_SLEEP_TURNS) >= GEN_3)
                    gBattleMons[battler].status1 |= (RandomUniform(RNG_SLEEP_TURNS, 2, 5));
                else
                    gBattleMons[battler].status1 |= (RandomUniform(RNG_SLEEP_TURNS, 2, 8));

                CancelMultiTurnMoves(battler);
                TryActivateSleepClause(battler, gBattlerPartyIndexes[battler]);
                BtlController_EmitSetMonData(battler, B_COMM_TO_CONTROLLER, REQUEST_STATUS_BATTLE, 0, 4, &gBattleMons[battler].status1);
                MarkBattlerForControllerExec(battler);
                BattleScriptCall(BattleScript_YawnMakesAsleep);
            }
            effect = TRUE;
        }
    }

    return effect;
}

static bool32 HandleEndTurnPerishSong(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.perishSong
     && IsBattlerPresent(battler))
    {
        PREPARE_BYTE_NUMBER_BUFFER(gBattleTextBuff1, 1, gBattleMons[battler].volatiles.perishSongTimer);
        if (gBattleMons[battler].volatiles.perishSongTimer == 0)
        {
            gBattleMons[battler].volatiles.perishSong = FALSE;
            SetPassiveDamageAmount(battler, gBattleMons[battler].hp);
            BattleScriptCall(BattleScript_PerishSongTakesLife);
        }
        else
        {
            gBattleMons[battler].volatiles.perishSongTimer--;
            BattleScriptCall(BattleScript_PerishSongCountGoesDown);
        }
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnRoost(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (gBattleMons[battler].volatiles.roostActive)
        gBattleMons[battler].volatiles.roostActive = FALSE;

    return effect;
}

static bool32 HandleEndTurnSecondEventBlock(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    enum BattleSide side = gBattleStruct->eventState.battlerSide;

    switch (gBattleStruct->eventState.endTurnBlock)
    {
    case SECOND_EVENT_BLOCK_REFLECT:
        if (gSideTimers[side].reflectTimer > 0 && --gSideTimers[side].reflectTimer == 0)
        {
            gBattleScripting.battler = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_REFLECT;
            BattleScriptCall(BattleScript_SideStatusWoreOff);
            gBattleCommunication[MULTISTRING_CHOOSER] = side;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_REFLECT);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_LIGHT_SCREEN:
        if (gSideTimers[side].lightscreenTimer > 0 && --gSideTimers[side].lightscreenTimer == 0)
        {
            gBattleScripting.battler = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_LIGHTSCREEN;
            BattleScriptCall(BattleScript_SideStatusWoreOff);
            gBattleCommunication[MULTISTRING_CHOOSER] = side;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_LIGHT_SCREEN);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_SAFEGUARD:
        if (gSideTimers[side].safeguardTimer > 0 && --gSideTimers[side].safeguardTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_SAFEGUARD;
            BattleScriptCall(BattleScript_SafeguardEnds);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_MIST:
        if (gSideTimers[side].mistTimer > 0 && --gSideTimers[side].mistTimer == 0)
        {
            gBattleScripting.battler = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_MIST;
            BattleScriptCall(BattleScript_SideStatusWoreOff);
            gBattleCommunication[MULTISTRING_CHOOSER] = side;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_MIST);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_TAILWIND:
        if (gSideTimers[side].tailwindTimer > 0 && --gSideTimers[side].tailwindTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_TAILWIND;
            BattleScriptCall(BattleScript_TailwindEnds);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_LUCKY_CHANT:
        if (gSideTimers[side].luckyChantTimer > 0 && --gSideTimers[side].luckyChantTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_LUCKY_CHANT;
            BattleScriptCall(BattleScript_LuckyChantEnds);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_RAINBOW:
        if (gSideTimers[side].rainbowTimer > 0 && --gSideTimers[side].rainbowTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_RAINBOW;
            BattleScriptCall(BattleScript_TheRainbowDisappeared);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
            break;
    case SECOND_EVENT_BLOCK_SEA_OF_FIRE:
        if (gSideTimers[side].seaOfFireTimer > 0 && --gSideTimers[side].seaOfFireTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_SEA_OF_FIRE;
            BattleScriptCall(BattleScript_TheSeaOfFireDisappeared);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_SWAMP:
        gBattlerAttacker = GetBattlerSideForMessage(side);
        if (gSideTimers[side].swampTimer > 0 && --gSideTimers[side].swampTimer == 0)
        {
            gBattlerAttacker = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_SWAMP;
            BattleScriptCall(BattleScript_TheSwampDisappeared);
            effect = TRUE;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case SECOND_EVENT_BLOCK_AURORA_VEIL:
        if (gSideTimers[side].auroraVeilTimer > 0 && --gSideTimers[side].auroraVeilTimer == 0)
        {
            gBattleScripting.battler = GetBattlerSideForMessage(side);
            gSideStatuses[side] &= ~SIDE_STATUS_AURORA_VEIL;
            BattleScriptCall(BattleScript_SideStatusWoreOff);
            gBattleCommunication[MULTISTRING_CHOOSER] = side;
            PREPARE_MOVE_BUFFER(gBattleTextBuff1, MOVE_AURORA_VEIL);
            effect = TRUE;
        }
        gBattleStruct->eventState.battlerSide++;
        gBattleStruct->eventState.endTurnBlock = 0;
        break;
    }

    return effect;
}

static bool32 HandleEndTurnTrickRoom(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.trickRoomTimer > 0 && --gFieldTimers.trickRoomTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_TRICK_ROOM;
        BattleScriptCall(BattleScript_TrickRoomEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnGravity(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.gravityTimer > 0 && --gFieldTimers.gravityTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_GRAVITY;
        BattleScriptCall(BattleScript_GravityEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnWaterSport(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.waterSportTimer > 0 && --gFieldTimers.waterSportTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_WATERSPORT;
        BattleScriptCall(BattleScript_WaterSportEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnMudSport(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.mudSportTimer > 0 && --gFieldTimers.mudSportTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_MUDSPORT;
        BattleScriptCall(BattleScript_MudSportEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnWonderRoom(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.wonderRoomTimer > 0 && --gFieldTimers.wonderRoomTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_WONDER_ROOM;
        BattleScriptCall(BattleScript_WonderRoomEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnMagicRoom(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.magicRoomTimer > 0 && --gFieldTimers.magicRoomTimer == 0)
    {
        gFieldStatuses &= ~STATUS_FIELD_MAGIC_ROOM;
        BattleScriptCall(BattleScript_MagicRoomEnds);
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnTerrain(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurn++;

    if (gFieldTimers.terrainTimer > 0 && --gFieldTimers.terrainTimer == 0)
    {
        TryToRevertMimicryAndFlags();
        gBattleCommunication[MULTISTRING_CHOOSER] = gBattleTerrainInfo[gFieldTimers.terrain].endMessage;
        gBattleScripting.battler = gBattlerAttacker;
        BattleScriptCall(BattleScript_TerrainEnds);
        gFieldTimers.terrain = B_TERRAIN_NONE;
        return TRUE;
    }

    return FALSE;
}

static bool32 HandleEndTurnThirdEventBlock(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    if (!IsBattlerPresent(battler))
    {
        gBattleStruct->eventState.endTurnInnateIndex = 0; // FORK: don't carry a stale innate cursor to the next battler
        gBattleStruct->eventState.endTurnBattler++;
        return effect;
    }

    switch (gBattleStruct->eventState.endTurnBlock)
    {
    case THIRD_EVENT_BLOCK_UPROAR:
        if (gBattleMons[battler].volatiles.uproarTurns)
        {
            for (gEffectBattler = 0; gEffectBattler < gBattlersCount; gEffectBattler++)
            {
                if (GetConfig(B_UPROAR) >= GEN_5) // This effect is only present in pre-Gen 5 Uproar
                    break;

                bool32 hasSoundproof = GetConfig(B_UPROAR_IGNORE_SOUNDPROOF) < GEN_5 && cv->abilities[gEffectBattler] == ABILITY_SOUNDPROOF;

                if ((gBattleMons[gEffectBattler].status1 & STATUS1_SLEEP)
                 && !hasSoundproof)
                {
                    gBattleMons[gEffectBattler].status1 &= ~STATUS1_SLEEP;
                    gBattleMons[gEffectBattler].volatiles.nightmare = FALSE;
                    gBattleCommunication[MULTISTRING_CHOOSER] = 1;
                    BattleScriptCall(BattleScript_MonWokeUpInUproar);
                    BtlController_EmitSetMonData(gEffectBattler, B_COMM_TO_CONTROLLER, REQUEST_STATUS_BATTLE, 0, 4, &gBattleMons[gBattlerAttacker].status1);
                    MarkBattlerForControllerExec(gEffectBattler);
                    effect = TRUE;
                    break;
                }
            }
            if (effect == FALSE)
            {
                gBattlerAttacker = battler;
                gBattleMons[battler].volatiles.uproarTurns--; // uproar timer goes down
                if (gBattleMons[battler].volatiles.unableToUseMove)
                {
                    CancelMultiTurnMoves(battler);
                    gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_UPROAR_ENDS;
                }
                else if (gBattleMons[battler].volatiles.uproarTurns)
                {
                    gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_UPROAR_CONTINUES;
                    gBattleMons[battler].volatiles.multipleTurns = TRUE;
                }
                else
                {
                    gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_UPROAR_ENDS;
                    CancelMultiTurnMoves(battler);
                }
                BattleScriptCall(BattleScript_PrintUproarOverTurns);
                effect = TRUE;
            }
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    case THIRD_EVENT_BLOCK_ABILITIES:
    {
        enum Ability ability = cv->abilities[battler];
        switch (ability)
        {
        case ABILITY_TRUANT:
            if (GetConfig(B_TRUANT) <= GEN_4
             && AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
            break;
        case ABILITY_CUD_CHEW:
        case ABILITY_SLOW_START:
        case ABILITY_BAD_DREAMS:
        case ABILITY_BALL_FETCH:
        case ABILITY_HARVEST:
        case ABILITY_MOODY:
        case ABILITY_PICKUP:
        case ABILITY_SPEED_BOOST:
        case ABILITY_ESCALATE: // FORK: Escalate ability, src/fork/escalate.c
            if (AbilityBattleEffects(ABILITYEFFECT_ENDTURN, battler, ability, MOVE_NONE, TRUE))
                effect = TRUE;
            break;
        default:
            break;
        }
        gBattleStruct->eventState.endTurnBlock++;
        break;
    }
    case THIRD_EVENT_BLOCK_ABILITIES_INNATE: // FORK: active end-turn innates (Speed Boost)
    {
        // Re-entrant: fire one active end-turn innate per pass, resuming from the per-battler
        // cursor. Hold this block (keeping the cursor) while effects keep firing; once the list
        // is exhausted, reset the cursor and advance to the next block.
        u32 innateIndex = gBattleStruct->eventState.endTurnInnateIndex;
        if (TryActivateInnateEndTurnEffects(battler, &innateIndex))
        {
            gBattleStruct->eventState.endTurnInnateIndex = innateIndex;
            effect = TRUE;
        }
        else
        {
            gBattleStruct->eventState.endTurnInnateIndex = 0;
            gBattleStruct->eventState.endTurnBlock++;
        }
        break;
    }
    case THIRD_EVENT_BLOCK_ITEMS:
        if (ItemBattleEffects(battler, 0, cv->holdEffects[battler], IsOrbsWhiteHerbActivation))
            effect = TRUE;
        gBattleStruct->eventState.endTurnBlock = 0;
        gBattleStruct->eventState.endTurnBattler++;
        break;
    }

    return effect;
}

static bool32 HandleEndTurnOpportunist(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    if (IsBattlerPresent(battler) && AbilityBattleEffects(ABILITYEFFECT_OPPORTUNIST, battler, cv->abilities[battler], MOVE_NONE, TRUE))
        effect = TRUE;

    gBattleStruct->eventState.endTurnBattler++;
    return effect;
}

static bool32 HandleEndTurnMirrorHerb(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    if (IsBattlerPresent(battler) && ItemBattleEffects(battler, 0, cv->holdEffects[battler], IsMirrorHerbActivation))
        effect = TRUE;

    gBattleStruct->eventState.endTurnBattler++;
    return effect;
}

static bool32 HandleEndTurnFormChange(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (!IsBattlerAlive(battler))
        return FALSE;

    enum Ability ability = cv->abilities[battler];

    if (TryBattleFormChange(battler, FORM_CHANGE_BATTLE_TURN_END, ability)
        || TryBattleFormChange(battler, FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END, ability))
    {
        gBattleScripting.battler = battler;
        gBattleScripting.abilityPopupOverwrite = ability; // To prevent the new form's ability from pop up
        switch (ability)
        {
        case ABILITY_POWER_CONSTRUCT:
            BattleScriptCall(BattleScript_PowerConstruct);
            break;
        case ABILITY_HUNGER_SWITCH:
            BattleScriptCall(BattleScript_BattlerFormChangeNoPopup);
            break;
        case ABILITY_ZEN_MODE:
            if (gBattleMons[battler].species == SPECIES_DARMANITAN_ZEN
            || gBattleMons[battler].species == SPECIES_DARMANITAN_GALAR_ZEN)
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_ZEN_MODE_TRIGGERED;
            else
                gBattleCommunication[MULTISTRING_CHOOSER] = B_MSG_ZEN_MODE_ENDED;
            BattleScriptCall(BattleScript_ZenMode);
            break;
        default:
            BattleScriptCall(BattleScript_BattlerFormChange); // Generic animation
            break;
        }
        effect = TRUE;
    }

    return effect;
}

static bool32 HandleEndTurnEjectPack(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurn++;
    return TrySwitchInEjectPack(END_TURN);
}

static bool32 TryEndTurnTrainerSlide(enum BattlerId battler)
{
    return ((ShouldDoTrainerSlide(battler, TRAINER_SLIDE_SELF_LAST_LOW_HP) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_OPPONENT_LAST_LOW_HP) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_SELF_LAST_HALF_HP) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_OPPONENT_LAST_HALF_HP) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_DEFENDER_TAKES_FIRST_CRITICAL_HIT) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_ATTACKER_LANDS_FIRST_CRITICAL_HIT) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_DEFENDER_TAKES_FIRST_SUPER_EFFECTIVE_HIT) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_ATTACKER_LANDS_FIRST_SUPER_EFFECTIVE_HIT) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_DEFENDER_TAKES_FIRST_STAB_MOVE) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_ATTACKER_LANDS_FIRST_STAB_MOVE) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_ATTACKER_LANDS_FIRST_INEFFECTIVE) != TRAINER_SLIDE_TARGET_NONE)
         || (ShouldDoTrainerSlide(battler, TRAINER_SLIDE_DEFENDER_TAKES_FIRST_INEFFECTIVE) != TRAINER_SLIDE_TARGET_NONE));
}

static bool32 HandleEndTurnTrainerASlides(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurnBattler++;
    bool32 slide = TryEndTurnTrainerSlide(B_BATTLER_1);
    if (slide == TRUE)
        BattleScriptCall(BattleScript_TrainerASlideMsgRet);
    return slide;
}

static bool32 HandleEndTurnTrainerBSlides(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurnBattler++;

    if (!IsDoubleBattle())
        return FALSE;

    bool32 slide = TryEndTurnTrainerSlide(B_BATTLER_3);

    if (slide == TRUE)
    {
        if ((TRAINER_BATTLE_PARAM.opponentB == TRAINER_BATTLE_PARAM.opponentA)
        || (TRAINER_BATTLE_PARAM.opponentB == TRAINER_NONE)
        || (TRAINER_BATTLE_PARAM.opponentB == 0xFFFF))
            BattleScriptCall(BattleScript_TrainerASlideMsgRet);
        else
            BattleScriptCall(BattleScript_TrainerBSlideMsgRet);
    }

    return slide;
}

static bool32 HandleEndTurnTrainerPartnerSlides(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurnBattler++;

    if (!IsDoubleBattle())
        return FALSE;

    bool32 slide = TryEndTurnTrainerSlide(B_BATTLER_2);

    if (slide == TRUE)
        BattleScriptCall(BattleScript_TrainerPartnerSlideMsgRet);

    return slide;
}

/*
 * Various end turn effects that happen after all battlers moved.
 * Each Case will apply the effects for each battler. Moving to the next case when all battlers are done.
 * If an effect is going to be applied on a better, the bool effect will be set to TRUE and a script set.
 * The script is set with `BattleScriptCall` and should have the ending `return`
   Example:
        BattleScriptCall(BattleScript_X);

        (in battle_scripts_1.s)
        BattleScript_X:
            some commands
            return
 */

static bool32 HandleEndTurnArenaTurnEnd(struct BattleCalcValues *cv, enum BattlerId battler)
{
    gBattleStruct->eventState.endTurn++;

    if (HasAnyBattleFlags(BATTLE_TYPE_ARENA)
     && gBattleStruct->eventState.arenaTurn == 2
     && IsBattlerAlive(GetBattlerAtPosition(B_POSITION_PLAYER_LEFT)) && IsBattlerAlive(GetBattlerAtPosition(B_POSITION_OPPONENT_LEFT)))
    {
        for (enum BattlerId battler = 0; battler < 2; battler++)
            CancelMultiTurnMoves(battler);

        BattleScriptCall(BattleScript_ArenaDoJudgment);
        return TRUE;
    }
    return FALSE;
}

static bool32 HandleEndTurnFaintedMonActions(struct BattleCalcValues *cv, enum BattlerId battler)
{
    if (HandleFaintedMonActions())
        return TRUE;
    gBattleStruct->eventState.endTurn++;
    return FALSE;
}

static bool32 HandleEndTurnDynamax(struct BattleCalcValues *cv, enum BattlerId battler)
{
    bool32 effect = FALSE;

    gBattleStruct->eventState.endTurnBattler++;

    if (GetActiveGimmick(battler) == GIMMICK_DYNAMAX
     && gBattleStruct->dynamax.dynamaxTurns[battler] > 0)
    {
        if (--gBattleStruct->dynamax.dynamaxTurns[battler] == 0
         || (gBattleOutcome == B_OUTCOME_WON && IsOnPlayerSide(battler) && !HasAnyBattleFlags(BATTLE_TYPE_LINK)))
        {
            gBattleScripting.battler = battler;
            gBattleStruct->dynamax.dynamaxTurns[battler] = 0;
            UndoDynamax(battler);
            BattleScriptCall(BattleScript_DynamaxEnds);
            effect = TRUE;
        }
    }

    return effect;
}

static bool32 (*const sEndTurnEffectHandlers[])(struct BattleCalcValues *cv, enum BattlerId battler) =
{
    [ENDTURN_ORDER] = HandleEndTurnOrder,
    [ENDTURN_VARIOUS] = HandleEndTurnVarious,
    [ENDTURN_WEATHER] = HandleEndTurnWeather,
    [ENDTURN_WEATHER_DAMAGE] = HandleEndTurnWeatherDamage,
    [ENDTURN_SEND_OUT_REPLACEMENTS_1] = HandleEndTurnSendOutReplacements,
    [ENDTURN_AFFECTION] = HandleEndTurnAffection,
    [ENDTURN_FUTURE_SIGHT] = HandleEndTurnFutureSight,
    [ENDTURN_WISH] = HandleEndTurnWish,
    [ENDTURN_FIRST_EVENT_BLOCK] = HandleEndTurnFirstEventBlock,
    [ENDTURN_SEND_OUT_REPLACEMENTS_2] = HandleEndTurnSendOutReplacements,
    [ENDTURN_AQUA_RING] = HandleEndTurnAquaRing,
    [ENDTURN_INGRAIN] = HandleEndTurnIngrain,
    [ENDTURN_LEECH_SEED] = HandleEndTurnLeechSeed,
    [ENDTURN_POISON] = HandleEndTurnPoison,
    [ENDTURN_BURN] = HandleEndTurnBurn,
    [ENDTURN_FROSTBITE] = HandleEndTurnFrostbite,
    [ENDTURN_NIGHTMARE] = HandleEndTurnNightmare,
    [ENDTURN_CURSE] = HandleEndTurnCurse,
    [ENDTURN_WRAP] = HandleEndTurnWrap,
    [ENDTURN_SALT_CURE] = HandleEndTurnSaltCure,
    [ENDTURN_OCTOLOCK] = HandleEndTurnOctolock,
    [ENDTURN_SYRUP_BOMB] = HandleEndTurnSyrupBomb,
    [ENDTURN_TAUNT] = HandleEndTurnTaunt,
    [ENDTURN_TORMENT] = HandleEndTurnTorment,
    [ENDTURN_ENCORE] = HandleEndTurnEncore,
    [ENDTURN_DISABLE] = HandleEndTurnDisable,
    [ENDTURN_MAGNET_RISE] = HandleEndTurnMagnetRise,
    [ENDTURN_TELEKINESIS] = HandleEndTurnTelekinesis,
    [ENDTURN_HEAL_BLOCK] = HandleEndTurnHealBlock,
    [ENDTURN_EMBARGO] = HandleEndTurnEmbargo,
    [ENDTURN_YAWN] = HandleEndTurnYawn,
    [ENDTURN_PERISH_SONG] = HandleEndTurnPerishSong,
    [ENDTURN_ROOST] = HandleEndTurnRoost,
    [ENDTURN_SEND_OUT_REPLACEMENTS_3] = HandleEndTurnSendOutReplacements,
    [ENDTURN_SECOND_EVENT_BLOCK] = HandleEndTurnSecondEventBlock,
    [ENDTURN_TRICK_ROOM] = HandleEndTurnTrickRoom,
    [ENDTURN_GRAVITY] = HandleEndTurnGravity,
    [ENDTURN_WATER_SPORT] = HandleEndTurnWaterSport,
    [ENDTURN_MUD_SPORT] = HandleEndTurnMudSport,
    [ENDTURN_WONDER_ROOM] = HandleEndTurnWonderRoom,
    [ENDTURN_MAGIC_ROOM] = HandleEndTurnMagicRoom,
    [ENDTURN_TERRAIN] = HandleEndTurnTerrain,
    [ENDTURN_THIRD_EVENT_BLOCK] = HandleEndTurnThirdEventBlock,
    [ENDTURN_OPPORTUNIST] = HandleEndTurnOpportunist,
    [ENDTURN_MIRROR_HERB] = HandleEndTurnMirrorHerb,
    [ENDTURN_SEND_OUT_REPLACEMENTS_4] = HandleEndTurnSendOutReplacements,
    [ENDTURN_FORM_CHANGE] = HandleEndTurnFormChange,
    [ENDTURN_EJECT_PACK] = HandleEndTurnEjectPack,
    [ENDTURN_SEND_OUT_REPLACEMENTS_5] = HandleEndTurnSendOutReplacements,
    [ENDTURN_ARENA_TURN_END] = HandleEndTurnArenaTurnEnd,
    [ENDTURN_FAINTED_MON_ACTIONS] = HandleEndTurnFaintedMonActions,
    [ENDTURN_DYNAMAX] = HandleEndTurnDynamax,
    [ENDTURN_TRAINER_A_SLIDES] = HandleEndTurnTrainerASlides,
    [ENDTURN_TRAINER_B_SLIDES] = HandleEndTurnTrainerBSlides,
    [ENDTURN_TRAINER_PARTNER_SLIDES] = HandleEndTurnTrainerPartnerSlides,
};

static bool32 HandleEndTurnEmergencyExit(enum BattlerId battler, enum Ability ability)
{
    bool32 effect = FALSE;

    if (EmergencyExitCanBeTriggered(battler, ability))
    {
        gBattleScripting.battler = gBattlerAbility = battler;
        gLastUsedAbility = ability;
        gSpecialStatuses[battler].queuedSwitch = QUEUED_SWITCH_OPEN_PARTY_SCREEN;
        BattleScriptCall(BattleScript_EmergencyExit);
        effect = TRUE;
    }

    return effect;
}

bool32 DoEndTurnEffects(void)
{
    enum BattlerId battler = MAX_BATTLERS_COUNT;

    if (gBattleOutcome != 0 && gBattleStruct->eventState.endTurn < ENDTURN_TRAINER_A_SLIDES) // Skip most stuff if battle's outcome is determined
        gBattleStruct->eventState.endTurn = ENDTURN_TRAINER_A_SLIDES;

    struct BattleCalcValues cv = {0};
    for (battler = 0; battler < gBattlersCount; battler++)
    {
        cv.abilities[battler] = GetBattlerAbility(battler);
        cv.holdEffects[battler] = GetBattlerHoldEffect(battler);
    }

    for (;;)
    {
        // Activate any battler's Emergency Exit if possible (otherwise reset wasAboveHalfHp bit)
        if (gBattleStruct->eventState.endTurn > ENDTURN_VARIOUS)
        {
            for (u32 i = 0; i < gBattlersCount; i++)
            {
                battler = gBattlerByTurnOrder[i];

                if (!IsBattlerPresent(battler))
                    continue;

                bool32 effect = HandleEndTurnEmergencyExit(battler, cv.abilities[battler]);

                gBattleStruct->battlerState[battler].wasAboveHalfHp = gBattleMons[battler].hp > gBattleMons[battler].maxHP / 2;

                if (effect)
                    return TRUE;
            }
        }
        // If either turnEffectsBattlerId or turnSideTracker are at max count, reset values and go to the next state
        if (gBattleStruct->eventState.endTurnBattler == gBattlersCount || gBattleStruct->eventState.battlerSide == NUM_BATTLE_SIDES)
        {
            gBattleStruct->eventState.endTurnBattler = 0;
            gBattleStruct->eventState.battlerSide = 0;
            gBattleStruct->eventState.endTurnBlock = 0;
            gBattleStruct->eventState.endTurn++;
        }

        // Jump out if possible after endTurnEventsCounter was increased in the above code block
        if (gBattleStruct->eventState.endTurn == ENDTURN_COUNT)
            return FALSE;

        battler = gBattlerAttacker = gBattlerByTurnOrder[gBattleStruct->eventState.endTurnBattler];

        if (sEndTurnEffectHandlers[gBattleStruct->eventState.endTurn](&cv, battler))
            return TRUE;
    }
}
