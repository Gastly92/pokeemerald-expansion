#include "global.h"
#include "test/battle.h"
#include "fork/innate_abilities.h"

// Upstream #11213 made a form change run RemoveAbilityFlags for the old chosen ability, which also
// clears unburdenActive. An innate Unburden survives the form change, so its boost must too.
// Guards the FORK: restore in TryBattleFormChange (src/battle_util.c).

SINGLE_BATTLE_TEST("FEATURE_INNATE_ABILITIES: Mega Evolving keeps an innate Unburden's active boost")
{
    bool32 enabled;
    PARAMETRIZE { enabled = TRUE; }
    PARAMETRIZE { enabled = FALSE; }
    GIVEN {
        ASSUME(SpeciesHasInnate(SPECIES_SCEPTILE, ABILITY_UNBURDEN));
        ASSUME(SpeciesHasInnate(SPECIES_SCEPTILE_MEGA, ABILITY_UNBURDEN));
        WITH_CONFIG(FEATURE_INNATE_ABILITIES, enabled);
        PLAYER(SPECIES_SCEPTILE) { Ability(ABILITY_OVERGROW); Item(ITEM_SCEPTILITE); }
        OPPONENT(SPECIES_WOBBUFFET);
    } WHEN {
        TURN { MOVE(player, MOVE_CELEBRATE, gimmick: GIMMICK_MEGA); }
    } SCENE {
        ANIMATION(ANIM_TYPE_GENERAL, B_ANIM_MEGA_EVOLUTION, player);
    } THEN {
        // A Mega holder can't lose its stone first, so replay the form change with the boost armed.
        struct Pokemon *mon = &PLAYER_PARTY[0];
        enum Species base = SPECIES_SCEPTILE;
        EXPECT_EQ(player->species, SPECIES_SCEPTILE_MEGA);
        SetMonData(mon, MON_DATA_SPECIES, &base);
        gBattleMons[B_BATTLER_0].species = base;
        gBattleMons[B_BATTLER_0].ability = ABILITY_OVERGROW;
        gBattleMons[B_BATTLER_0].volatiles.unburdenActive = TRUE;
        EXPECT(TryBattleFormChange(B_BATTLER_0, FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM, ABILITY_OVERGROW));
        EXPECT_EQ(gBattleMons[B_BATTLER_0].species, SPECIES_SCEPTILE_MEGA);
        bool32 unburdenActive = gBattleMons[B_BATTLER_0].volatiles.unburdenActive;
        EXPECT_EQ(unburdenActive, enabled);
    }
}
