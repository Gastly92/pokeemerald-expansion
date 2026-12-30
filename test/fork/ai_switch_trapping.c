#include "global.h"
#include "test/battle.h"
#include "battle_ai_util.h"
#include "fork/innate_abilities.h"

// Upstream #11217 replaced IsAbilityPreventingEscape in the AI's CanBattlerConsiderSwitch with its own
// Shadow Tag / Arena Trap / Magnet Pull checks. These guard the two things that dropped: innate
// trappers (FORK:) and the Ghost-type exemption (UPSTREAM:), both in src/battle_ai_switch.c.
// Perish Song about to land is a 100% reason to switch, so only the trapping check can stop it.

AI_SINGLE_BATTLE_TEST("AI does not consider switching out of an innate Shadow Tag")
{
    bool32 enabled;
    PARAMETRIZE { enabled = TRUE; }
    PARAMETRIZE { enabled = FALSE; }
    GIVEN {
        ASSUME(SpeciesHasInnate(SPECIES_WOBBUFFET, ABILITY_SHADOW_TAG));
        WITH_CONFIG(FEATURE_INNATE_ABILITIES, enabled);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_TELEPATHY); } // chosen Telepathy
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CROBAT) { Moves(MOVE_SCRATCH); }
    } WHEN {
        TURN { MOVE(player, MOVE_PERISH_SONG); }
        TURN {}
        TURN {}
        if (enabled)
            TURN { EXPECT_MOVE(opponent, MOVE_SCRATCH); }
        else
            TURN { EXPECT_SWITCH(opponent, 1); }
    }
}

AI_SINGLE_BATTLE_TEST("AI considers switching a Ghost-type out of Shadow Tag")
{
    enum Species species;
    PARAMETRIZE { species = SPECIES_DUSKULL; }
    PARAMETRIZE { species = SPECIES_ZIGZAGOON; }
    GIVEN {
        ASSUME(GetSpeciesType(SPECIES_DUSKULL, 0) == TYPE_GHOST);
        WITH_CONFIG(FEATURE_INNATE_ABILITIES, FALSE);
        WITH_CONFIG(B_GHOSTS_ESCAPE, GEN_6);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(species) { Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CROBAT) { Moves(MOVE_SCRATCH); }
    } WHEN {
        TURN { MOVE(player, MOVE_PERISH_SONG); }
        TURN {}
        TURN {}
        if (species == SPECIES_DUSKULL)
            TURN { EXPECT_SWITCH(opponent, 1); }
        else
            TURN { EXPECT_MOVE(opponent, MOVE_SCRATCH); }
    }
}

// Gen 3 Shadow Tag traps every foe, even another Shadow Tag holder; from Gen 4 a holder is exempt.
AI_SINGLE_BATTLE_TEST("AI follows the generation's Shadow Tag rule when considering a switch")
{
    u32 gen;
    bool32 innate, aiHasShadowTag, trapped;
    PARAMETRIZE { gen = GEN_3; innate = FALSE; aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_3; innate = FALSE; aiHasShadowTag = TRUE;  trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; innate = FALSE; aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; innate = FALSE; aiHasShadowTag = TRUE;  trapped = FALSE; }
    PARAMETRIZE { gen = GEN_3; innate = TRUE;  aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_3; innate = TRUE;  aiHasShadowTag = TRUE;  trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; innate = TRUE;  aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; innate = TRUE;  aiHasShadowTag = TRUE;  trapped = FALSE; }
    GIVEN {
        ASSUME(SpeciesHasInnate(SPECIES_WOBBUFFET, ABILITY_SHADOW_TAG));
        WITH_CONFIG(FEATURE_INNATE_ABILITIES, innate);
        WITH_CONFIG(B_SHADOW_TAG_ESCAPE, gen);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE | AI_FLAG_CHECK_VIABILITY | AI_FLAG_TRY_TO_FAINT);
        PLAYER(SPECIES_WOBBUFFET) { Ability(innate ? ABILITY_TELEPATHY : ABILITY_SHADOW_TAG); }
        if (aiHasShadowTag)
            OPPONENT(SPECIES_WOBBUFFET) { Ability(innate ? ABILITY_TELEPATHY : ABILITY_SHADOW_TAG); Moves(MOVE_SCRATCH); }
        else
            OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_SCRATCH); }
        OPPONENT(SPECIES_CROBAT) { Moves(MOVE_SCRATCH); }
    } WHEN {
        TURN { MOVE(player, MOVE_PERISH_SONG); }
        TURN {}
        TURN {}
        if (trapped)
            TURN { EXPECT_MOVE(opponent, MOVE_SCRATCH); }
        else
            TURN { EXPECT_SWITCH(opponent, 1); }
    }
}

// IsBattlerTrapped (src/battle_ai_util.c) scores moves off the same rule, so the two must agree.
AI_SINGLE_BATTLE_TEST("AI's IsBattlerTrapped follows the generation's Shadow Tag rule")
{
    u32 gen;
    bool32 aiHasShadowTag, trapped;
    PARAMETRIZE { gen = GEN_3; aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_3; aiHasShadowTag = TRUE;  trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; aiHasShadowTag = FALSE; trapped = TRUE; }
    PARAMETRIZE { gen = GEN_4; aiHasShadowTag = TRUE;  trapped = FALSE; }
    GIVEN {
        WITH_CONFIG(FEATURE_INNATE_ABILITIES, FALSE);
        WITH_CONFIG(B_SHADOW_TAG_ESCAPE, gen);
        AI_FLAGS(AI_FLAG_CHECK_BAD_MOVE);
        PLAYER(SPECIES_WOBBUFFET) { Ability(ABILITY_SHADOW_TAG); }
        OPPONENT(SPECIES_WOBBUFFET) { Ability(aiHasShadowTag ? ABILITY_SHADOW_TAG : ABILITY_TELEPATHY); Moves(MOVE_CELEBRATE); }
        OPPONENT(SPECIES_CROBAT) { Moves(MOVE_CELEBRATE); }
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE); }
    } THEN {
        EXPECT_EQ(IsBattlerTrapped(B_BATTLER_0, B_BATTLER_1), trapped);
    }
}
