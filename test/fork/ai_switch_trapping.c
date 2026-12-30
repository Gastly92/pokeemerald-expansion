#include "global.h"
#include "test/battle.h"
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
