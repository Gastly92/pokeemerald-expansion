#include "global.h"
#include "test/test.h"
#include "config_changes.h" // SetConfig
#include "data.h"
#include "battle_factory.h"
#include "battle_frontier.h"
#include "battle_setup.h"
#include "event_data.h"
#include "frontier_util.h"
#include "pokemon.h"
#include "constants/frontier_util.h"
#include "fork/frontier_extended_mons.h"
#include "constants/battle_factory.h"
#include "constants/battle_frontier.h"
#include "fork/frontier_draft.h"
#include "fork/species_tiers.h"
#include "constants/abilities.h"

// Guards IllusionMonRejectsSlot (src/fork/frontier_draft.c). Illusion
// disguises its holder as the team's last conscious party member, so an Illusion
// mon drafted into the final slot has nothing to copy and the disguise never
// forms (GetIllusionMonPartyId bails). The draft loops use this helper to keep
// Illusion mons out of that slot; this test pins its slot/ability logic.

static const struct TrainerMon sIllusionMon = { .species = SPECIES_ZOROARK, .ability = ABILITY_ILLUSION };
static const struct TrainerMon sPlainMon    = { .species = SPECIES_PIKACHU, .ability = ABILITY_STATIC };

TEST("Frontier draft: Illusion mon is rejected only from the last slot")
{
    // 6v6: reject in slot 5, allow in every earlier slot.
    EXPECT(IllusionMonRejectsSlot(5, 6, &sIllusionMon));
    EXPECT(!IllusionMonRejectsSlot(0, 6, &sIllusionMon));
    EXPECT(!IllusionMonRejectsSlot(4, 6, &sIllusionMon));

    // 3v3 (and shorter multi/doubles teams): "last slot" tracks partySize - 1.
    EXPECT(IllusionMonRejectsSlot(2, 3, &sIllusionMon));
    EXPECT(!IllusionMonRejectsSlot(1, 3, &sIllusionMon));
}

TEST("Frontier draft: a non-Illusion mon is never rejected for slot placement")
{
    EXPECT(!IllusionMonRejectsSlot(5, 6, &sPlainMon));
    EXPECT(!IllusionMonRejectsSlot(2, 3, &sPlainMon));
    EXPECT(!IllusionMonRejectsSlot(0, 6, &sPlainMon));
}

// Species Clause by dex number (SpeciesListHasDexNum): upstream's draft and party
// checks compare exact species ids, which let two formes with their own ids share a
// team. These pin the dex-number comparison the draft loops and the player-side
// checks now use.
TEST("Frontier draft: Species Clause treats formes as one Pokémon")
{
    static const enum Species team[] = { SPECIES_SILVALLY_FIRE, SPECIES_NINETALES, SPECIES_NIDORAN_F };

    EXPECT(SpeciesListHasDexNum(team, ARRAY_COUNT(team), SPECIES_SILVALLY_WATER));
    EXPECT(SpeciesListHasDexNum(team, ARRAY_COUNT(team), SPECIES_SILVALLY_FIRE));
    EXPECT(SpeciesListHasDexNum(team, ARRAY_COUNT(team), SPECIES_NINETALES_ALOLA));
    // Different dex numbers stay distinct, even when the names say otherwise.
    EXPECT(!SpeciesListHasDexNum(team, ARRAY_COUNT(team), SPECIES_NIDORAN_M));
    EXPECT(!SpeciesListHasDexNum(team, ARRAY_COUNT(team), SPECIES_ARCEUS_FIRE));
    // Only the first `count` entries are the team.
    EXPECT(!SpeciesListHasDexNum(team, 1, SPECIES_NINETALES_ALOLA));
}

static u16 FirstRosterIdOf(enum Species species)
{
    u32 i;
    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        if (gFrontierExtendedMons[i].species == species)
            return i;
    }
    return 0;
}

// Rented Pokémon whose *other* formes are in the roster, so a regression to the exact
// species-id check has something to slip through (Arceus would not do: mythicals are
// already banned from ordinary opponent slots by the tier quota).
static const enum Species sMultiFormeRentals[] =
{
    SPECIES_SILVALLY_FIRE, SPECIES_ROTOM_WASH, SPECIES_ORICORIO, SPECIES_LYCANROC,
    SPECIES_TAUROS, SPECIES_NINETALES, SPECIES_RAICHU, SPECIES_MAROWAK,
    SPECIES_SLOWBRO, SPECIES_SAMUROTT, SPECIES_TYPHLOSION, SPECIES_DECIDUEYE,
};

// End to end through the Factory's own generators: the player's rental choices never repeat
// a dex number, and an opponent never fields any forme of a rented Pokémon nor two formes of
// one Pokémon.
TEST("Frontier draft: Factory rentals and opponents obey the dex-number Species Clause")
{
    u32 run, i, j;
    u32 numRented = min(ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons), ARRAY_COUNT(sMultiFormeRentals));

    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_50;
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_FACTORY);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    gFacilityTrainerMons = gFrontierExtendedMons;

    for (run = 0; run < 100; run++)
    {
        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_RENTAL_MONS;
        CallBattleFactoryFunction();
        for (i = 0; i < PARTY_SIZE; i++)
        {
            for (j = i + 1; j < PARTY_SIZE; j++)
                EXPECT_NE(SpeciesToNationalPokedexNum(gFrontierExtendedMons[gSaveBlock2Ptr->frontier.rentalMons[i].monId].species),
                          SpeciesToNationalPokedexNum(gFrontierExtendedMons[gSaveBlock2Ptr->frontier.rentalMons[j].monId].species));
        }
    }

    for (i = 0; i < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); i++)
        gSaveBlock2Ptr->frontier.rentalMons[i].monId = FirstRosterIdOf(sMultiFormeRentals[i % ARRAY_COUNT(sMultiFormeRentals)]);

    for (run = 0; run < 300; run++)
    {
        enum Species team[FRONTIER_PARTY_SIZE];

        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_OPPONENT_MONS;
        CallBattleFactoryFunction();
        for (i = 0; i < FRONTIER_PARTY_SIZE; i++)
        {
            team[i] = gFrontierExtendedMons[gFrontierTempParty[i]].species;
            EXPECT(!SpeciesListHasDexNum(sMultiFormeRentals, numRented, team[i]));
            EXPECT(!SpeciesListHasDexNum(team, i, team[i]));
        }
    }
}

// UPSTREAM: regression test for the player-side Species Clause in AppendIfValid
// (src/frontier_util.c). Multis need two eligible Pokémon; two Rotom formes are only one,
// so the entry check must report the party ineligible (gSpecialVar_0x8004 == TRUE). With
// the old exact species-id comparison they counted as two and the party was let in.
static bool32 PartyIsIneligibleForMultis(enum Species first, enum Species second)
{
    ZeroPlayerPartyMons();
    CreateMon(&gParties[B_TRAINER_PLAYER][0], first, 50, 0, OTID_STRUCT_PRESET(0x12345678));
    CreateMon(&gParties[B_TRAINER_PLAYER][1], second, 50, 0, OTID_STRUCT_PRESET(0x12345678));
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_TOWER);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_MULTIS);
    gSpecialVar_Result = FRONTIER_LVL_50;
    gSpecialVar_0x8004 = FRONTIER_UTIL_FUNC_CHECK_INELIGIBLE;
    CallFrontierUtilFunc();
    return gSpecialVar_0x8004;
}

TEST("Frontier draft: two formes of one Pokémon don't make a party eligible")
{
    EXPECT(PartyIsIneligibleForMultis(SPECIES_ROTOM_WASH, SPECIES_ROTOM_HEAT));
    EXPECT(PartyIsIneligibleForMultis(SPECIES_NINETALES, SPECIES_NINETALES_ALOLA));
    // Control: two different Pokémon are eligible.
    EXPECT(!PartyIsIneligibleForMultis(SPECIES_ROTOM_WASH, SPECIES_NINETALES));
}

// The endless Factory's swap after a Frontier Brain match drafts from rentalMons[3..5],
// which factory_setopponentmons fills from gFrontierTempParty. GenerateOpponentMons seeds
// that with a regular team before the Brain's real one is built (FillTrainerParty ->
// TryForkDraftFactoryBrainParty), so the Brain has to overwrite it, or the player is offered
// a team they never fought.
TEST("Factory: the swap after the Frontier Brain offers the Brain's team")
{
    u32 run, i;

    // The roster's abilities resolve through the fork's override table, gated by
    // FEATURE_INNATE_ABILITIES (force-disabled in tests); the real frontier runs with it on,
    // and SetCorrectAbilityNum asserts on an ability the species cannot have.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_50;
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_FACTORY);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    gFacilityTrainerMons = gFrontierExtendedMons;

    for (run = 0; run < 20; run++)
    {
        bool32 hasLegendary = FALSE;

        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_RENTAL_MONS;
        CallBattleFactoryFunction();
        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_OPPONENT_MONS;
        CallBattleFactoryFunction();
        TRAINER_BATTLE_PARAM.opponentA = TRAINER_FRONTIER_BRAIN;
        FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_SET_OPPONENT_MONS;
        CallBattleFactoryFunction();

        for (i = 0; i < FRONTIER_PARTY_SIZE; i++)
        {
            enum Species offered = gFrontierExtendedMons[gSaveBlock2Ptr->frontier.rentalMons[FRONTIER_PARTY_SIZE + i].monId].species;
            EXPECT_EQ(offered, GetMonData(&gParties[B_TRAINER_OPPONENT_A][i], MON_DATA_SPECIES));
            if (GetSpeciesTier(offered) == TIER_LEGENDARY)
                hasLegendary = TRUE;
        }
    #if B_FRONTIER_EXTENDED_MONS
        EXPECT(hasLegendary);
    #else
        (void)hasLegendary;
    #endif
    }
}

// A regular (non-boss) Battle Tower opponent drafts from the competitive roster. Its draft
// once reserved a slot that only a Mega Stone holder could fill; once free gimmicks took
// the stones off every roster set, nothing could, and the draft looped forever. Any rule
// that no roster set can satisfy hangs the same way, so fill a party in both formats.
TEST("Frontier draft: a regular Battle Tower opponent's party fills")
{
    u32 i, mode;

    // The roster's abilities resolve through the fork's override table, gated by
    // FEATURE_INNATE_ABILITIES (force-disabled in tests); the real frontier runs with it on,
    // and SetCorrectAbilityNum asserts on an ability the species cannot have.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    PARAMETRIZE { mode = FRONTIER_MODE_SINGLES; }
    PARAMETRIZE { mode = FRONTIER_MODE_DOUBLES; }

    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_TOWER);
    VarSet(VAR_FRONTIER_BATTLE_MODE, mode);
    TRAINER_BATTLE_PARAM.opponentA = 0;
    FillFrontierTrainerParty(FRONTIER_PARTY_SIZE);
    for (i = 0; i < FRONTIER_PARTY_SIZE; i++)
        EXPECT_NE(GetMonData(&gParties[B_TRAINER_OPPONENT_A][i], MON_DATA_SPECIES), SPECIES_NONE);
}

// Whether the dex run around roster index `id` holds a `format` set that a `slotTier` slot
// rejects: those are the dex numbers the draft used to underweight in that slot (a dex
// number whose formes sit in different tiers).
static bool32 DexRunHasRejectedSet(u32 id, u32 format, enum SpeciesTier slotTier, u32 pseudoCount)
{
    enum NationalDexOrder dexNum = SpeciesToNationalPokedexNum(gFrontierExtendedMons[id].species);
    u32 i = id;

    while (i > 0 && SpeciesToNationalPokedexNum(gFrontierExtendedMons[i - 1].species) == dexNum)
        i--;
    for (; i < gFrontierExtendedMonsCount && SpeciesToNationalPokedexNum(gFrontierExtendedMons[i].species) == dexNum; i++)
    {
        if ((gFrontierExtendedMons[i].tags & format)
         && TierRejectsCandidate(slotTier, GetSpeciesTier(gFrontierExtendedMons[i].species), pseudoCount))
            return TRUE;
    }
    return FALSE;
}

static bool32 SlotAcceptsSet(u32 id, u32 format, enum SpeciesTier slotTier, u32 pseudoCount)
{
    return (gFrontierExtendedMons[id].tags & format)
        && !TierRejectsCandidate(slotTier, GetSpeciesTier(gFrontierExtendedMons[id].species), pseudoCount);
}

// Every draft slot must give each Pokémon it can take the same chance, whatever that
// Pokémon's other formes are. The old draw weighed a dex number by all its sets and
// rejected the ones the slot couldn't take, so Kyurem, with four mythical and two
// legendary sets, won its mythical-slot draws only 4/6 of the time. Measured over the
// slot's straddling dex numbers together: equal weighting gives them their head-count
// share of the draws; the old draw gave the forced slots roughly 70% of it. The ordinary
// slots have too few straddlers for a sampling test this size, so they only check that
// every draw is one the slot accepts (the weighting is the same code path).
TEST("Frontier draft: each slot weighs every dex number it accepts equally")
{
    u32 i, draws = 3000, slotDexNums = 0, mixedDexNums = 0, mixedDraws = 0, rejected = 0;
    enum SpeciesTier slotTier;
    u32 pseudoCount;
    bool32 checkWeights;

    PARAMETRIZE { slotTier = TIER_MYTHICAL;  pseudoCount = 0; checkWeights = TRUE; }
    PARAMETRIZE { slotTier = TIER_LEGENDARY; pseudoCount = 0; checkWeights = TRUE; }
    PARAMETRIZE { slotTier = TIER_NORMAL;    pseudoCount = 0; checkWeights = FALSE; }
    PARAMETRIZE { slotTier = TIER_NORMAL;    pseudoCount = 1; checkWeights = FALSE; }

    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    // Count the slot's dex numbers once each, at the first accepted set of each dex run.
    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        enum NationalDexOrder dexNum = SpeciesToNationalPokedexNum(gFrontierExtendedMons[i].species);
        u32 j = i;
        bool32 firstAccepted = TRUE;

        if (!SlotAcceptsSet(i, FORMAT_SINGLES, slotTier, pseudoCount))
            continue;
        while (j > 0 && SpeciesToNationalPokedexNum(gFrontierExtendedMons[j - 1].species) == dexNum)
        {
            j--;
            if (SlotAcceptsSet(j, FORMAT_SINGLES, slotTier, pseudoCount))
                firstAccepted = FALSE;
        }
        if (!firstAccepted)
            continue;
        slotDexNums++;
        if (DexRunHasRejectedSet(i, FORMAT_SINGLES, slotTier, pseudoCount))
            mixedDexNums++;
    }
    // Vacuous unless the roster still has dex numbers that straddle the slot's quota.
    if (checkWeights)
        ASSUME(mixedDexNums > 0);

    for (i = 0; i < draws; i++)
    {
        u16 id = GetRandomFrontierExtendedMonIdForSlot(slotTier, pseudoCount);
        if (!SlotAcceptsSet(id, FORMAT_SINGLES, slotTier, pseudoCount))
            rejected++;
        else if (DexRunHasRejectedSet(id, FORMAT_SINGLES, slotTier, pseudoCount))
            mixedDraws++;
    }
    EXPECT_EQ(rejected, 0);
    // Expected share is draws * mixed / slot; allow 15% under it for sampling noise.
    if (checkWeights)
        EXPECT_GT(mixedDraws * slotDexNums * 100, draws * mixedDexNums * 85);
}

// The Factory's pseudo rules: the player's initial rentals hold exactly one pseudo, and an
// opponent fields none up to and including the first boss battle (the last of the first
// set); from the battle after it the usual at-most-one rule applies.
TEST("Frontier draft: an opponent may field a pseudo only after the first boss battle")
{
    EXPECT_EQ(GetFactoryOpponentStartingPseudoCount(0), 1);
    EXPECT_EQ(GetFactoryOpponentStartingPseudoCount(FRONTIER_STAGES_PER_CHALLENGE - 2), 1);
    EXPECT_EQ(GetFactoryOpponentStartingPseudoCount(FRONTIER_STAGES_PER_CHALLENGE - 1), 1); // the boss
    EXPECT_EQ(GetFactoryOpponentStartingPseudoCount(FRONTIER_STAGES_PER_CHALLENGE), 0);
    EXPECT_EQ(GetFactoryOpponentStartingPseudoCount(FRONTIER_STAGES_PER_CHALLENGE * 5), 0);
}

static u32 CountPseudos(const u16 *monIds, u32 count)
{
    u32 i, n = 0;
    for (i = 0; i < count; i++)
    {
        if (GetSpeciesTier(gFrontierExtendedMons[monIds[i]].species) == TIER_PSEUDO)
            n++;
    }
    return n;
}

TEST("Frontier draft: Factory rentals hold exactly one pseudo, early opponents none")
{
    u32 run, i, winStreak;
    u16 rentals[PARTY_SIZE];
    u32 maxPseudosAfterBoss = 0;

    PARAMETRIZE { winStreak = 0; }
    PARAMETRIZE { winStreak = FRONTIER_STAGES_PER_CHALLENGE - 2; }
    PARAMETRIZE { winStreak = FRONTIER_STAGES_PER_CHALLENGE - 1; } // the first boss
    PARAMETRIZE { winStreak = FRONTIER_STAGES_PER_CHALLENGE; }
    PARAMETRIZE { winStreak = FRONTIER_STAGES_PER_CHALLENGE + 3; }

    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_50;
    VarSet(VAR_FRONTIER_FACILITY, FRONTIER_FACILITY_FACTORY);
    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    gFacilityTrainerMons = gFrontierExtendedMons;
    gSaveBlock2Ptr->frontier.factoryWinStreaks[FRONTIER_MODE_SINGLES][FRONTIER_LVL_50] = winStreak;
    gSaveBlock2Ptr->frontier.curChallengeBattleNum = winStreak % FRONTIER_STAGES_PER_CHALLENGE;

    for (run = 0; run < 100; run++)
    {
        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_RENTAL_MONS;
        CallBattleFactoryFunction();
        for (i = 0; i < PARTY_SIZE; i++)
            rentals[i] = gSaveBlock2Ptr->frontier.rentalMons[i].monId;
    #if B_FRONTIER_EXTENDED_MONS
        EXPECT_EQ(CountPseudos(rentals, PARTY_SIZE), 1);
    #endif

        gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_GENERATE_OPPONENT_MONS;
        CallBattleFactoryFunction();
    #if B_FRONTIER_EXTENDED_MONS
        if (winStreak < FRONTIER_STAGES_PER_CHALLENGE)
            EXPECT_EQ(CountPseudos(gFrontierTempParty, FRONTIER_PARTY_SIZE), 0);
        else
            EXPECT_LE(CountPseudos(gFrontierTempParty, FRONTIER_PARTY_SIZE), 1);
        maxPseudosAfterBoss = max(maxPseudosAfterBoss, CountPseudos(gFrontierTempParty, FRONTIER_PARTY_SIZE));
    #endif
    }
#if B_FRONTIER_EXTENDED_MONS
    // Control: once past the first boss, a pseudo does turn up on some opponent.
    if (winStreak >= FRONTIER_STAGES_PER_CHALLENGE)
        EXPECT_EQ(maxPseudosAfterBoss, 1);
#else
    (void)maxPseudosAfterBoss;
#endif
}
