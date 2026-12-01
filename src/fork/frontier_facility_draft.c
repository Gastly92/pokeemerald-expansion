#include "global.h"
#include "battle_factory.h"
#include "battle_frontier.h"
#include "config_changes.h"
#include "event_data.h"
#include "pokemon.h"
#include "random.h"
#include "fork/frontier_draft.h"
#include "fork/frontier_extended_mons.h"
#include "fork/frontier_facility_draft.h"
#include "fork/species_tiers.h"
#include "constants/battle_frontier.h"
#include "constants/items.h"

// See include/fork/frontier_facility_draft.h. Before upstream #10913 each facility had its
// own inline draft loop (GenerateOpponentMons, GenerateInitialRentalMons,
// FillFactoryBrainParty in battle_factory.c; FillTrainerParty in battle_frontier.c) and the
// fork's rules sat inside them. Upstream folded those loops into one PickRandomFacilityMons,
// so the fork's rules now live here as one loop with the per-draft differences as params.

#if B_FRONTIER_EXTENDED_MONS

#define MAX_DRAFT_SLOTS (PARTY_SIZE > MAX_FRONTIER_PARTY_SIZE ? PARTY_SIZE : MAX_FRONTIER_PARTY_SIZE)

struct ForkDraft
{
    enum SpeciesTier slotTiers[MAX_DRAFT_SLOTS];
    u32 pseudoCount;
    u32 partySize;
    bool8 banUnown;
    bool8 avoidRentals;   // no Pokémon the player is renting (by dex number), and no exact rental set
    bool8 illusionRule;   // keep Illusion mons out of the last slot, where the disguise can't form
};

static bool32 IsRentedMonId(u16 monId)
{
    for (u32 i = 0; i < ARRAY_COUNT(gSaveBlock2Ptr->frontier.rentalMons); i++)
    {
        if (gSaveBlock2Ptr->frontier.rentalMons[i].monId == monId)
            return TRUE;
    }
    return FALSE;
}

// The shared draft loop: draw each slot among the sets its tier quota accepts, uniform per
// dex number (GetRandomFrontierExtendedMonIdForSlot), then apply Species Clause by dex
// number, no duplicate held items, at most one Mega Stone and one Z-Crystal, the tier quota,
// and the Illusion last-slot rule.
static void RunForkDraft(const struct TrainerMon *roster, struct ForkDraft *draft, u16 *dest)
{
    enum Species species[MAX_DRAFT_SLOTS];
    u16 heldItems[MAX_DRAFT_SLOTS];
    u32 i = 0;

    while (i != draft->partySize)
    {
        u16 monId = GetRandomFrontierExtendedMonIdForSlot(draft->slotTiers[i], draft->pseudoCount);
        const struct TrainerMon *fmon = &roster[monId];

        if (draft->banUnown && fmon->species == SPECIES_UNOWN)
            continue;
        if (draft->avoidRentals && (IsRentedMonId(monId) || FactoryRentalsHaveDexNum(fmon->species)))
            continue;
        if (SpeciesListHasDexNum(species, i, fmon->species))
            continue;

        u32 j;
        for (j = 0; j < i; j++)
        {
            if (heldItems[j] != ITEM_NONE && heldItems[j] == fmon->heldItem)
                break;
        }
        if (j != i)
            continue;

        if (TeamHasGimmickItemConflict(heldItems, i, fmon->heldItem))
            continue;
        if (TierRejectsCandidate(draft->slotTiers[i], GetSpeciesTier(fmon->species), draft->pseudoCount))
            continue;
        if (draft->illusionRule && IllusionMonRejectsSlot(i, draft->partySize, fmon))
            continue;

        species[i] = fmon->species;
        heldItems[i] = fmon->heldItem;
        dest[i] = monId;
        if (GetSpeciesTier(fmon->species) == TIER_PSEUDO)
            draft->pseudoCount++;
        i++;
    }
}

// The player's initial rentals: no legendaries or mythicals and exactly one pseudo, at a
// random slot. Always PARTY_SIZE of them (the old GenerateInitialRentalMons); upstream asks
// for 2 * FRONTIER_PARTY_SIZE, which is 12 in the 6v6 sandbox, so the rest are left empty
// (0xFFFF) as they were before. In the 6v6 sandbox these rentals ARE the player's party,
// in generated order, so the Illusion last-slot rule applies; with the 3v3 select screen
// they are six candidates and the party order is the player's pick, so it does not.
static void DraftFactoryRentals(const struct TrainerMon *roster, u32 partySize, u16 *dest)
{
    struct ForkDraft draft = {0};
    u32 i;

    draft.partySize = min(partySize, PARTY_SIZE);
    draft.banUnown = TRUE;
    draft.illusionRule = B_FRONTIER_PARTY_SIZE_6V6;
    for (i = 0; i < ARRAY_COUNT(draft.slotTiers); i++)
        draft.slotTiers[i] = TIER_NORMAL;
    draft.pseudoCount = ReserveFactoryRentalPseudoSlot(draft.slotTiers);
    RunForkDraft(roster, &draft, dest);
    for (i = draft.partySize; i < partySize; i++)
        dest[i] = 0xFFFF;
}

// A regular Factory opponent: the last battle of each set seeds one guaranteed legendary at a
// random slot, and no pseudo appears until after the first boss battle
// (GetFactoryOpponentStartingPseudoCount). Reads curChallengeBattleNum, which the endless
// Factory keeps in sync with the win streak (GenerateOpponentMons, src/battle_factory.c).
static void DraftFactoryOpponent(const struct TrainerMon *roster, struct FacilityMonGenerator *generator, u16 *dest)
{
    struct ForkDraft draft = {0};
    u32 winStreak = gSaveBlock2Ptr->frontier.factoryWinStreaks[generator->battleMode][generator->lvlMode];

    draft.partySize = generator->partySize;
    draft.banUnown = TRUE;
    draft.avoidRentals = TRUE;
    draft.illusionRule = TRUE;
    for (u32 i = 0; i < ARRAY_COUNT(draft.slotTiers); i++)
        draft.slotTiers[i] = TIER_NORMAL;
    if (gSaveBlock2Ptr->frontier.curChallengeBattleNum == FRONTIER_STAGES_PER_CHALLENGE - 1)
        ReserveForcedTierSlotInParty(draft.slotTiers, draft.partySize, TIER_LEGENDARY);
    draft.pseudoCount = GetFactoryOpponentStartingPseudoCount(winStreak);
    RunForkDraft(roster, &draft, dest);
}

// A regular Battle Tower opponent fields its team from the shared competitive roster instead
// of its fixed trainer's themed monSet, at max IVs (the sets are tuned for them): every slot
// a normal one (no legendaries or mythicals, at most one pseudo). Bosses and the Brain build
// their own fixed teams before reaching here.
static void DraftTowerOpponent(struct FacilityMonGenerator *generator, u16 *dest)
{
    struct ForkDraft draft = {0};

    generator->facilityMonList = GetFactoryMonsTable();
    generator->fixedIV = MAX_PER_STAT_IVS;
    draft.partySize = generator->partySize;
    draft.illusionRule = TRUE;
    for (u32 i = 0; i < ARRAY_COUNT(draft.slotTiers); i++)
        draft.slotTiers[i] = TIER_NORMAL;
    RunForkDraft(generator->facilityMonList, &draft, dest);
}

#endif // B_FRONTIER_EXTENDED_MONS

void ForkAdjustFacilityMonGenerator(struct FacilityMonGenerator *generator, u16 trainerId)
{
    (void)trainerId;
    // Every Battle Factory party (rentals, opponents, the Brain, the select screen) indexes
    // the Factory roster, which is the competitive list under B_FRONTIER_EXTENDED_MONS. The
    // Tent keeps its own. The Tower switches only inside its opponent draft, because its
    // multi-battle partners are saved as indices into upstream's list (battle_partner.c).
    if (generator->facility == FRONTIER_FACILITY_FACTORY && generator->lvlMode != FRONTIER_LVL_TENT)
        generator->facilityMonList = GetFactoryMonsTable();
}

bool32 TryForkPickFacilityMons(struct FacilityMonGenerator *generator, u16 trainerId, u16 *dest)
{
#if B_FRONTIER_EXTENDED_MONS
    if (generator->lvlMode == FRONTIER_LVL_TENT)
        return FALSE;

    if (generator->facility == FRONTIER_FACILITY_FACTORY)
    {
        if (trainerId == 0xFFFF)
            DraftFactoryRentals(generator->facilityMonList, generator->partySize, dest);
        else
            DraftFactoryOpponent(generator->facilityMonList, generator, dest);
        return TRUE;
    }

    if (generator->facility == FRONTIER_FACILITY_TOWER && trainerId < FRONTIER_TRAINERS_COUNT)
    {
        DraftTowerOpponent(generator, dest);
        return TRUE;
    }
#else
    (void)generator, (void)trainerId, (void)dest;
#endif
    return FALSE;
}

void TryForkDraftFactoryBrainParty(struct FacilityMonGenerator *generator)
{
#if B_FRONTIER_EXTENDED_MONS
    struct ForkDraft draft = {0};

    if (generator->lvlMode == FRONTIER_LVL_TENT)
        return;

    // Overwrites the regular team GenerateOpponentMons drafted into gFrontierTempParty.
    // factory_setopponentmons copies gFrontierTempParty into the swap pool after the battle,
    // so the endless Factory then offers the Brain's real team (and its legendary).
    // Test: "Factory: the swap after the Frontier Brain offers the Brain's team".
    draft.partySize = generator->partySize;
    draft.banUnown = TRUE;
    draft.avoidRentals = TRUE;
    draft.illusionRule = TRUE;
    for (u32 i = 0; i < ARRAY_COUNT(draft.slotTiers); i++)
        draft.slotTiers[i] = TIER_NORMAL;
    ReserveForcedTierSlotInParty(draft.slotTiers, draft.partySize, TIER_MYTHICAL);
    ReserveForcedTierSlotInParty(draft.slotTiers, draft.partySize, TIER_LEGENDARY);
    RunForkDraft(generator->facilityMonList, &draft, gFrontierTempParty);
#else
    (void)generator;
#endif
}

// The pre-1.18.0 CreateFacilityMon shape, for fork callers that build one mon from a set they
// hold (the Tower's boss teams, tests): wraps it in a one-entry FacilityMonGenerator.
// FLAG_FRONTIER_MON_FACTORY marks a Factory mon, which upstream builds with Frustration.
void CreateFacilityMonFromSet(const struct TrainerMon *fmon, u16 level, u8 fixedIV, u32 otId, u32 flags, struct Pokemon *dst)
{
    struct FacilityMonGenerator generator = {0};

    generator.facilityMonList = fmon;
    generator.otId = otId;
    generator.fixedIV = fixedIV;
    generator.partyLevel = level;
    generator.facility = (flags & FLAG_FRONTIER_MON_FACTORY) ? FRONTIER_FACILITY_FACTORY : FRONTIER_FACILITY_TOWER;
    generator.lvlMode = gSaveBlock2Ptr->frontier.lvlMode;
    CreateFacilityMon(dst, &generator, 0);
}
