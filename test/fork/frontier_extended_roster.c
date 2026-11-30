#include "global.h"
#include "test/test.h"
#include "data.h"
#include "event_data.h" // VarSet (draft-weighting test)
#include "battle_frontier.h"
#include "battle_factory.h" // CallBattleFactoryFunction (rental rebuild test)
#include "constants/battle_factory.h"
#include "constants/battle_frontier.h" // FLAG_FRONTIER_MON_FACTORY
#include "fork/frontier_facility_draft.h" // CreateFacilityMonFromSet
#include "config_changes.h"
#include "item.h" // gItemsInfo (accuracy-item redundancy test)
#include "fork/frontier_extended_mons.h"
#include "fork/frontier_draft.h" // ApplySwappedMonFriendship
#include "fork/innate_abilities.h"
#include "fork/species_ability_overrides.h"
#include "constants/abilities.h"
#include "constants/items.h" // ITEM_WIDE_LENS / ITEM_ZOOM_LENS
#include "constants/species.h"
#include "constants/items.h"
#include "move.h"
#include "battle.h"
#include "battle_main.h"   // gTypesInfo (item-activation gate names the type)
#include "battle_util.h"   // GetTypeModifier (resist-berry weakness check)
#include "constants/hold_effects.h"
#include "constants/battle_move_effects.h"

// Guards the fork-owned competitive Battle Factory roster
// (gFrontierExtendedMons, src/frontier_extended_mons.c). A set's .ability is
// resolved by CreateFacilityMon (src/battle_frontier.c) into a 2-bit ability
// *slot* on the mon, so it must be one of the species' real abilities. An
// off-list ability has no slot to live in and silently falls back to slot 0,
// quietly running a different ability than the set intends (this is how the
// Munkidori "Regenerator pivot" was actually battling as Toxic Chain). This
// test loops the whole roster and fails loudly on any such illegal entry.
TEST("Frontier extended roster: every set's ability is legal for its species")
{
    u32 i, slot;
    u32 illegalCount = 0;

    // The fork ability layer (innates + the species ability-override table) is gated by
    // FEATURE_INNATE_ABILITIES, which TestInitConfigData force-disables by default. The real
    // frontier (CreateFacilityMon) runs with it on, so opt in to resolve overridden slots.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum Ability ability = set->ability;
        bool32 isLegal = FALSE;

        // ABILITY_NONE means "let the Factory pick", which is always valid.
        if (ability == ABILITY_NONE)
            continue;

        for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
        {
            if (GetSpeciesAbility(set->species, slot) == ability)
            {
                isLegal = TRUE;
                break;
            }
        }

        if (!isLegal)
        {
            illegalCount++;
            Test_MgbaPrintf("roster[%d] %S: illegal %S | slots %S/%S/%S | innL=%d innR=%d",
                            i,
                            gSpeciesInfo[set->species].speciesName,
                            gAbilitiesInfo[ability].name,
                            gAbilitiesInfo[GetSpeciesAbility(set->species, 0)].name,
                            gAbilitiesInfo[GetSpeciesAbility(set->species, 1)].name,
                            gAbilitiesInfo[GetSpeciesAbility(set->species, 2)].name,
                            SpeciesHasInnate(set->species, ABILITY_LEVITATE),
                            SpeciesHasInnate(set->species, ABILITY_REGENERATOR));
        }
    }

    EXPECT_EQ(illegalCount, 0);
}

// A frontier set's .ability is the mon's single CHOSEN (observable) ability,
// layered ON TOP of that species' always-on innates (fork/innate_abilities.c). When the
// chosen ability is ITSELF one of the species' innates, the chosen slot is REDUNDANT: the
// mon would already have that ability from its innate, so the one observable pick is wasted
// (the set intends a second, visible trait and gets a duplicate instead).
//
// Every such set has been given a real, non-innate chosen ability -- repointed to a free real
// slot, or handed a stable pick via a fork-owned override in src/fork/species_ability_overrides.c
// (an ability absent from sImplementedInnates[] -- never itself an innate -- or an
// already-implemented innate the species does not carry). Species that once had NO repurposable
// slot (every real ability innate AND every slot pinned by a battle test -- Snorlax, Kangaskhan,
// Pinsir, Sableye, Clefable, Slowbro, Camerupt, ...) are now convertible too: the override table
// is gated by FEATURE_INNATE_ABILITIES and thus invisible to upstream tests (see
// GetSpeciesAbilityOverride), so a row can repurpose a slot an upstream test pins without
// perturbing it -- only flag-on fork tests observe the override, and each species kept a free slot
// clear of those. So the whole roster now carries a real chosen ability; ABILITY_NONE is banned
// (see the next test).
//
// This test asserts the invariant holds for the WHOLE roster with no exceptions: a chosen
// ability is either ABILITY_NONE or NOT one of the species' innates. It fails loudly if a new
// set ever reintroduces redundancy.
TEST("Frontier extended roster: no set's chosen ability duplicates a species innate")
{
    u32 i;
    u32 redundant = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum Ability ability = set->ability;

        // ABILITY_NONE lets the Factory pick; a chosen ability that is NOT an innate is the
        // goal (a real, observable second trait), so both are fine.
        if (ability == ABILITY_NONE)
            continue;
        if (!SpeciesHasInnate(set->species, ability))
            continue;

        redundant++;
        Test_MgbaPrintf("roster[%d] %S: chosen %S duplicates a species innate -- give it a non-innate chosen ability (fork override / repoint) or ABILITY_NONE",
                        i,
                        gSpeciesInfo[set->species].speciesName,
                        gAbilitiesInfo[ability].name);
    }

    EXPECT_EQ(redundant, 0);
}

// The same redundancy invariant as the test above, but checked at its SOURCE -- the
// fork-owned override table (src/fork/species_ability_overrides.c) rather than the roster that
// consumes it. An override row exists to hand a species a real, OBSERVABLE second trait alongside
// its always-on innates, so a row granting an ability the species already has innately defeats its
// own purpose: the chosen slot resolves to a duplicate and the mon shows one trait instead of two.
//
// The roster test above only sees a bad row once some set actually selects that slot, so a
// redundant row could sit in the table indefinitely -- and would then be inherited by the next set
// authored on that species (exactly the trap a line review walks into: propose an override against
// an innate, then build a set on it). This test sweeps EVERY species x slot through
// GetSpeciesAbilityOverride and fails on any row that duplicates an innate, independent of roster
// coverage. Species with no override row return ABILITY_NONE and are skipped.
TEST("Frontier extended roster: no species ability override duplicates a species innate")
{
    u32 species, slot;
    u32 redundant = 0;
    u32 rowsSeen = 0;

    // GetSpeciesAbilityOverride returns ABILITY_NONE for every species while the flag is off
    // (TestInitConfigData force-disables it), which would make this test vacuously pass.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    for (species = 1; species < NUM_SPECIES; species++)
    {
        for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
        {
            enum Ability ability = GetSpeciesAbilityOverride(species, slot);

            if (ability == ABILITY_NONE)
                continue;

            rowsSeen++;
            if (!SpeciesHasInnate(species, ability))
                continue;

            redundant++;
            Test_MgbaPrintf("override %S slot %d: %S is already an innate of this species -- the chosen slot would resolve to a duplicate; pick a non-innate ability for the row or drop it",
                            gSpeciesInfo[species].speciesName,
                            slot,
                            gAbilitiesInfo[ability].name);
        }
    }

    // Guard against a vacuous pass: if the flag gating on GetSpeciesAbilityOverride ever changes
    // so that it stops resolving here, the sweep above would silently check nothing.
    EXPECT_GT(rowsSeen, 0);
    EXPECT_EQ(redundant, 0);
}

// ABILITY_NONE on a set means "let the Factory pick the ability at draft", which yields a
// non-deterministic, unlabeled ability -- and for the fork's all-innate species it can only ever
// land on a redundant innate. Every set must instead name a real, deliberate chosen ability. This
// was previously impossible for species whose every real slot was pinned by an upstream battle test
// (the override that would free a slot also rewrote it inside that test); gating the override table
// behind FEATURE_INNATE_ABILITIES fixed that (the override is invisible to flag-off upstream tests),
// so the escape hatch is gone. This test bans ABILITY_NONE outright and fails loudly if a new set
// reintroduces it -- give the set a fork override (src/fork/species_ability_overrides.c) instead.
// BUFF_ACCURACY_ITEMS (config/buff.h) gives Wide Lens and Zoom Lens a job inside the
// DETERMINISTIC_ACCURACY_EVASION PP economy: Wide Lens cancels the flat evasion taxes a target
// imposes (BrightPowder / Lax Incense, Sand Veil in sand, Snow Cloak in snow, Tangled Feet while
// confused, Wonder Skin vs a status move), and Zoom Lens cancels those AND the whole stat-stage
// half while its holder moves second.
//
// Some abilities already do that job for free, which makes THAT HALF of the item worthless -- the
// same authoring trap as handing an innate-Levitate mon an Air Balloon. Two distinct wastes exist,
// and this test fails on both:
//
//   1. NO GUARD kills both items outright. GetDeterministicMoveTargetPPTax() returns 0 outright
//      for a No Guard attacker, and GetAccEvasionStageDelta() forces its ignorePenalties path, so
//      there is no penalty left for either lens to cancel. The item does literally nothing.
//   2. An ability that already ignores the target's EVASION STAGES -- Compound Eyes, Keen Eye,
//      Mind's Eye, Unaware, Victory Star, and (at B_ILLUMINATE_EFFECT >= GEN_9) Illuminate --
//      covers exactly Zoom Lens's differentiator. Zoom Lens then relieves nothing Wide Lens
//      would not, while still being restricted to the turns its holder moves second, so it is
//      strictly worse than Wide Lens on that mon and the set should just hold Wide Lens.
//
// Both the set's CHOSEN ability and the species' always-on innates count, since either grants
// the effect in battle. Rule 2 deliberately does not fire on Wide Lens: the flat-tax half is
// still live for a Compound Eyes holder, so Wide Lens there is a real (if narrow) pick.
//
// SCOPE -- why this only runs with BUFF_ACCURACY_ITEMS_REVEAL off. That flag gives the lenses a
// SECOND, ability-independent job: feeding the INFO viewer's reveal bits (Wide Lens = every seen
// foe's held item, Zoom Lens = a watched foe's ability and full moveset). No ability neutralises
// that, so with the reveal on a lens ALWAYS does something and neither rule below is a real
// error any more -- a No Guard mon holding one still gets the reveal, and Zoom Lens still buys
// depth where Wide Lens buys breadth, so it is not "strictly worse" either. Failing those sets
// would reject legitimate authoring, so the sweep is scoped to the configuration where the PP
// relief is the item's whole job. It stays a live guard if the reveal is ever turned off, and
// documents exactly what the reveal is carrying. Do not widen it back without re-checking that
// premise.
TEST("Frontier extended roster: no set holds an accuracy item its ability already makes redundant")
{
    static const enum Ability sEvasionStageIgnorers[] =
    {
        ABILITY_COMPOUND_EYES,
        ABILITY_KEEN_EYE,
        ABILITY_MINDS_EYE,
        ABILITY_UNAWARE,
        ABILITY_VICTORY_STAR,
    };

    u32 i, j;
    u32 wasted = 0;

    // The innate layer is gated by FEATURE_INNATE_ABILITIES, which TestInitConfigData
    // force-disables by default; the real frontier runs with it on, so opt in.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);
    // Judge the roster as if the PP relief were the lenses' only job -- see SCOPE above.
    SetConfig(CONFIG_BUFF_ACCURACY_ITEMS_REVEAL, FALSE);

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        bool32 isWideLens = (set->heldItem == ITEM_WIDE_LENS);
        bool32 isZoomLens = (set->heldItem == ITEM_ZOOM_LENS);
        bool32 ignoresStages = FALSE;

        if (!isWideLens && !isZoomLens)
            continue;

        // Rule 1: No Guard leaves neither lens anything to cancel.
        if (set->ability == ABILITY_NO_GUARD || SpeciesHasInnate(set->species, ABILITY_NO_GUARD))
        {
            wasted++;
            Test_MgbaPrintf("roster[%d] %S: %S buys no PP relief next to No Guard (no accuracy penalty is ever charged) -- pick another item",
                            i,
                            gSpeciesInfo[set->species].speciesName,
                            gItemsInfo[set->heldItem].name);
            continue;
        }

        if (!isZoomLens)
            continue;

        // Rule 2: Zoom Lens's stage half, already covered by an ability.
        for (j = 0; j < ARRAY_COUNT(sEvasionStageIgnorers); j++)
        {
            if (set->ability == sEvasionStageIgnorers[j] || SpeciesHasInnate(set->species, sEvasionStageIgnorers[j]))
            {
                ignoresStages = TRUE;
                break;
            }
        }
        // Illuminate only ignores evasion from Gen 9 on; below that it is not in this club.
        if (!ignoresStages
         && GetConfig(B_ILLUMINATE_EFFECT) >= GEN_9
         && (set->ability == ABILITY_ILLUMINATE || SpeciesHasInnate(set->species, ABILITY_ILLUMINATE)))
            ignoresStages = TRUE;

        if (ignoresStages)
        {
            wasted++;
            Test_MgbaPrintf("roster[%d] %S: Zoom Lens is strictly worse than Wide Lens here -- its ability already ignores the target's evasion stages, so only the flat-tax half is left and Zoom Lens pays a moving-second condition for it",
                            i,
                            gSpeciesInfo[set->species].speciesName);
        }
    }

    EXPECT_EQ(wasted, 0);
}

// Loaded Dice does two things: a 2-5 hit move hits 4-5 times (10 for Population Bomb), and a
// multi-hit move only rolls accuracy on its first hit. Skill Link does both of those already
// (5 hits, and ShouldSkipAccuracyCalcPastFirstHit treats the two identically), so on a Skill
// Link mon -- chosen ability or innate -- the item does nothing. Ambipom (innate Skill Link)
// shipped holding one; this keeps it from coming back.
TEST("Frontier extended roster: no Skill Link set holds Loaded Dice")
{
    u32 i;
    u32 wasted = 0;

    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];

        if (gItemsInfo[set->heldItem].holdEffect != HOLD_EFFECT_LOADED_DICE)
            continue;
        if (set->ability != ABILITY_SKILL_LINK && !SpeciesHasInnate(set->species, ABILITY_SKILL_LINK))
            continue;

        wasted++;
        Test_MgbaPrintf("roster[%d] %S: Loaded Dice does nothing next to Skill Link -- pick another item",
                        i,
                        gSpeciesInfo[set->species].speciesName);
    }

    EXPECT_EQ(wasted, 0);
}

// A Choice item locks the holder into its first move. A move that only works on the
// holder's first turn out (First Impression, Fake Out, Mat Block) then fails every turn
// after, and the holder is stuck clicking it until it switches. Golisopod's banded set
// shipped like that; this keeps it from coming back.
TEST("Frontier extended roster: no Choice-item set carries a first-turn-only move")
{
    u32 i, j;
    u32 bad = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum HoldEffect holdEffect = GetItemHoldEffect(set->heldItem);

        if (holdEffect != HOLD_EFFECT_CHOICE_BAND
         && holdEffect != HOLD_EFFECT_CHOICE_SPECS
         && holdEffect != HOLD_EFFECT_CHOICE_SCARF)
            continue;

        for (j = 0; j < MAX_MON_MOVES; j++)
        {
            enum BattleMoveEffects effect = GetMoveEffect(set->moves[j]);
            if (effect == EFFECT_FIRST_TURN_ONLY || effect == EFFECT_MAT_BLOCK)
            {
                bad++;
                Test_MgbaPrintf("roster[%d] %S: %S locks it into %S, which fails after its first turn out -- change the item or the move",
                                i,
                                gSpeciesInfo[set->species].speciesName,
                                gItemsInfo[set->heldItem].name,
                                GetMoveName(set->moves[j]));
            }
        }
    }

    EXPECT_EQ(bad, 0);
}

TEST("Frontier extended roster: no set uses ABILITY_NONE (every set names a real chosen ability)")
{
    u32 i;
    u32 noneCount = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];

        if (set->ability != ABILITY_NONE)
            continue;

        noneCount++;
        Test_MgbaPrintf("roster[%d] %S: uses ABILITY_NONE -- give it a real chosen ability via a fork override (species_ability_overrides.c)",
                        i,
                        gSpeciesInfo[set->species].speciesName);
    }

    EXPECT_EQ(noneCount, 0);
}

// Sheer Force deletes a move's additional effect outright. For most moves that is
// the intended trade (the move keeps 1.3x power instead), but Fake Out is 40 BP: the flinch
// IS the move, and 52 BP buys nothing back. So a set must never end up holding both.
//
// The trap is that a set can ACQUIRE Sheer Force it never asked for. Mega Evolution re-reads
// the species' ability at the mon's existing slot, so a Mega form whose override row names
// Sheer Force hands it to every set that resolves to that slot -- whatever it chose as its
// base ability. That is exactly how the Klutz/Toxic Orb/Switcheroo Lopunny lost its Fake Out
// flinch: LOPUNNY_MEGA had Sheer Force in all three slots, so Mega Evolving silently swapped
// Klutz for Sheer Force. Slot 1 now mirrors the base form's Klutz; slot 2 mirrors the base
// form's Fluffy for the other set.
//
// This sweeps both halves: the set's own chosen ability, and the ability its slot resolves to
// on every Mega form it can turn into.
TEST("Frontier extended roster: no Fake Out set is (or Mega Evolves into) Sheer Force")
{
    u32 i, slot, f;
    u32 offenders = 0;

    // The override table is gated by FEATURE_INNATE_ABILITIES, which TestInitConfigData
    // force-disables; the real frontier runs with it on, so opt in to see the real slots.
    SetConfig(CONFIG_FEATURE_INNATE_ABILITIES, TRUE);

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        const struct FormChange *formChanges;
        u32 chosenSlot = NUM_ABILITY_SLOTS;
        bool32 hasFakeOut = FALSE;

        for (f = 0; f < MAX_MON_MOVES; f++)
        {
            if (set->moves[f] == MOVE_FAKE_OUT)
                hasFakeOut = TRUE;
        }
        if (!hasFakeOut)
            continue;

        for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
        {
            if (GetSpeciesAbility(set->species, slot) == set->ability)
            {
                chosenSlot = slot;
                break;
            }
        }
        // An unresolvable ability is already reported by the "every set's ability is legal"
        // test above; nothing more to say about it here.
        if (chosenSlot == NUM_ABILITY_SLOTS)
            continue;

        if (set->ability == ABILITY_SHEER_FORCE)
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S: carries Fake Out with Sheer Force, which deletes its flinch -- repoint the set or drop Fake Out",
                            i, gSpeciesInfo[set->species].speciesName);
        }

        formChanges = GetSpeciesFormChanges(set->species);
        if (formChanges == NULL)
            continue;

        for (f = 0; formChanges[f].method != FORM_CHANGE_TERMINATOR; f++)
        {
            enum Species mega = formChanges[f].targetSpecies;

            if (formChanges[f].method != FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM)
                continue;
            if (GetSpeciesAbility(mega, chosenSlot) != ABILITY_SHEER_FORCE)
                continue;

            offenders++;
            // gSpeciesInfo names carry no "Mega" prefix, so print the species id too.
            Test_MgbaPrintf("roster[%d] %S: carries Fake Out and Mega Evolves into species %d, whose slot %d is Sheer Force -- that deletes the flinch; repoint that Mega's override row in species_ability_overrides.c",
                            i, gSpeciesInfo[set->species].speciesName, mega, chosenSlot);
        }
    }

    EXPECT_EQ(offenders, 0);
}

// CreateFacilityMon grants the Gigantamax Factor at draft time to any mon
// whose species has a G-Max form, so gmax-capable Factory/Tower mons Gigantamax
// instead of plain Dynamaxing (without annotating each roster entry). A species
// with no G-Max form must NOT receive the factor.
TEST("Frontier extended roster: drafted mon gets Gigantamax Factor iff its species has a G-Max form")
{
    struct Pokemon mon;
    // Minimal sets; CreateFacilityMon reads species/moves, the rest may stay 0.
    const struct TrainerMon gmaxSet = { .species = SPECIES_CHARIZARD, .moves = { MOVE_TACKLE } };
    const struct TrainerMon plainSet = { .species = SPECIES_SALAMENCE, .moves = { MOVE_TACKLE } };

    CreateFacilityMonFromSet(&gmaxSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT(GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR));

    CreateFacilityMonFromSet(&plainSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT(!GetMonData(&mon, MON_DATA_GIGANTAMAX_FACTOR));
}

// CreateFacilityMon grants the maximum Dynamax Level at draft time so a
// Dynamaxed mon gets the full HP boost. An explicit per-entry .dynamaxLevel
// still overrides the default.
TEST("Frontier extended roster: drafted mon gets the maximum Dynamax Level by default")
{
    struct Pokemon mon;
    // Upstream marks sets that don't opt in to Dynamax/Tera as "AI must not"; the fork
    // undoes that only under FEATURE_FREE_GIMMICKS (force-disabled in tests, on in game).
    SetConfig(CONFIG_FEATURE_FREE_GIMMICKS, TRUE);
    const struct TrainerMon defaultSet = { .species = SPECIES_SALAMENCE, .moves = { MOVE_TACKLE } };
    const struct TrainerMon explicitSet = { .species = SPECIES_SALAMENCE, .moves = { MOVE_TACKLE }, .dynamaxLevel = 5 };

    CreateFacilityMonFromSet(&defaultSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), MAX_DYNAMAX_LEVEL);

    CreateFacilityMonFromSet(&explicitSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_DYNAMAX_LEVEL), 5);
}

// B_FRONTIER_PREFER_RETURN -- facility mons carry Return at max friendship,
// never Frustration at zero, including the Battle Factory whose vanilla builder
// swaps Return for Frustration.
TEST("Frontier extended roster: drafted mon uses Return at max friendship instead of Frustration")
{
    struct Pokemon mon;
    const struct TrainerMon frustrationSet = { .species = SPECIES_SNORLAX, .moves = { MOVE_FRUSTRATION, MOVE_TACKLE } };
    const struct TrainerMon returnSet = { .species = SPECIES_SNORLAX, .moves = { MOVE_RETURN, MOVE_TACKLE } };

    CreateFacilityMonFromSet(&frustrationSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE1), MOVE_RETURN);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), MAX_FRIENDSHIP);

    CreateFacilityMonFromSet(&returnSet, 50, MAX_PER_STAT_IVS, 0, FLAG_FRONTIER_MON_FACTORY, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE1), MOVE_RETURN);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), MAX_FRIENDSHIP);
}

// B_FRONTIER_PREFER_RETURN -- the Factory swap screen (CopySwappedMonData) zeroes
// a swapped-in mon's friendship, assuming upstream's Frustration. This replays that
// step on a Factory-built Return mon: without ApplySwappedMonFriendship it would
// battle with a 1 BP Return until the party is next rebuilt.
TEST("Frontier extended roster: a Factory swapped-in mon keeps max friendship for Return")
{
    struct Pokemon mon;
    u32 zero = 0;
    const struct TrainerMon returnSet = { .species = SPECIES_LOPUNNY, .moves = { MOVE_RETURN, MOVE_FAKE_OUT } };

    CreateFacilityMonFromSet(&returnSet, 100, MAX_PER_STAT_IVS, 0, FLAG_FRONTIER_MON_FACTORY, &mon);
    SetMonData(&mon, MON_DATA_FRIENDSHIP, &zero); // what CopySwappedMonData does upstream
    ApplySwappedMonFriendship(&mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_MOVE1), MOVE_RETURN);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_FRIENDSHIP), MAX_FRIENDSHIP);
}

// Per-set .iv (Trick Room 0-Speed sets, 0-Atk sets) must reach the drafted mon.
// Upstream #10906 deleted this from CreateFacilityMon; the fork keeps it.
TEST("Frontier extended roster: drafted mon gets its set's per-stat IVs")
{
    struct Pokemon mon;
    const u32 ivs = TRAINER_PARTY_IVS(31, 0, 31, 0, 31, 31);
    const struct TrainerMon ivSet = { .species = SPECIES_SNORLAX, .moves = { MOVE_TACKLE }, .iv = ivs };

    CreateFacilityMonFromSet(&ivSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_IVS), ivs);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_SPEED_IV), 0);
}

// Upstream #10910 marks a facility mon with no .teraType as TYPE_MYSTERY ("AI must
// not Tera"). With FEATURE_FREE_GIMMICKS every AI mon may Tera, so that marker would
// Terastallize it into no type at all; ApplyDraftGimmickReadiness clears it.
TEST("Frontier extended roster: drafted mon without a set Tera Type keeps a real one")
{
    struct Pokemon mon;
    // Upstream marks sets that don't opt in to Dynamax/Tera as "AI must not"; the fork
    // undoes that only under FEATURE_FREE_GIMMICKS (force-disabled in tests, on in game).
    SetConfig(CONFIG_FEATURE_FREE_GIMMICKS, TRUE);
    const struct TrainerMon set = { .species = SPECIES_SNORLAX, .moves = { MOVE_TACKLE } };
    const struct TrainerMon teraSet = { .species = SPECIES_SNORLAX, .moves = { MOVE_TACKLE }, .teraType = TYPE_GHOST };

    CreateFacilityMonFromSet(&set, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_TERA_TYPE), TYPE_NORMAL);
    CreateFacilityMonFromSet(&teraSet, 50, MAX_PER_STAT_IVS, 0, 0, &mon);
    EXPECT_EQ(GetMonData(&mon, MON_DATA_TERA_TYPE), TYPE_GHOST);
}

// Upstream #10906 rebuilds the Factory parties from the save with its own
// CreateRentalMon instead of CreateFacilityMon, so none of CreateFacilityMon's fork
// edits ran on that path. ApplyRentalMonForkExtras re-applies them; this drives the
// real BATTLE_FACTORY_FUNC_SET_PARTIES with a roster set that has a per-set .iv and
// one that carries Return.
TEST("Frontier extended roster: Factory party rebuild keeps the fork's facility-mon extras")
{
    const struct TrainerMon *roster = GetFactoryMonsTable();
    u32 ivSet = 0xFFFF, returnSet = 0xFFFF, i, j;

    for (i = 0; i < gFrontierExtendedMonsCount && (ivSet == 0xFFFF || returnSet == 0xFFFF); i++)
    {
        if (ivSet == 0xFFFF && roster[i].iv)
            ivSet = i;
        for (j = 0; j < MAX_MON_MOVES; j++)
        {
            if (returnSet == 0xFFFF && roster[i].moves[j] == MOVE_RETURN && !roster[i].iv)
                returnSet = i;
        }
    }
    ASSUME(ivSet != 0xFFFF);
    ASSUME(returnSet != 0xFFFF);

    gSaveBlock2Ptr->frontier.lvlMode = FRONTIER_LVL_OPEN;
    for (i = 0; i < FRONTIER_PARTY_SIZE * 2; i++)
    {
        gSaveBlock2Ptr->frontier.rentalMons[i].monId = (i % 2 == 0) ? ivSet : returnSet;
        gSaveBlock2Ptr->frontier.rentalMons[i].personality = 0;
        gSaveBlock2Ptr->frontier.rentalMons[i].ivs = MAX_PER_STAT_IVS;
        gSaveBlock2Ptr->frontier.rentalMons[i].abilityNum = 0;
    }
    gSpecialVar_0x8004 = BATTLE_FACTORY_FUNC_SET_PARTIES;
    CallBattleFactoryFunction();

    for (i = 0; i < 2; i++)
    {
        struct Pokemon *ivMon = (i == 0) ? &gParties[B_TRAINER_PLAYER][0] : &gParties[B_TRAINER_OPPONENT_A][0];
        struct Pokemon *returnMon = (i == 0) ? &gParties[B_TRAINER_PLAYER][1] : &gParties[B_TRAINER_OPPONENT_A][1];

        EXPECT_EQ(GetMonData(ivMon, MON_DATA_IVS), roster[ivSet].iv);
        if (B_FRONTIER_MAX_PP)
            EXPECT_EQ(GetMonData(ivMon, MON_DATA_PP_BONUSES), 0xFF);
        if (B_FRONTIER_PREFER_RETURN)
        {
            for (j = 0; j < MAX_MON_MOVES; j++)
                EXPECT_NE(GetMonData(returnMon, MON_DATA_MOVE1 + j), MOVE_FRUSTRATION);
            EXPECT_EQ(GetMonData(returnMon, MON_DATA_FRIENDSHIP), MAX_FRIENDSHIP);
        }
    }
}

// ============================================================================
// Roster coverage
// ============================================================================
//
// The roster's headline promise (fork-docs/FRONTIER_ROSTER.md, "Coverage") is that
// EVERY fully-evolved species -- alternate formes included -- has at least one build. That
// promise was prose only, so a species arriving with an upstream sync (a new generation, a
// new regional forme) could sit unbuilt forever with nothing failing. The tests below make
// it a CI gate: every species is either built or *accounted for* by a reasoned row here.
//
// A species must have a set unless one of these derived rules excuses it. They are
// mechanical, so species the fork has never seen classify themselves:
//
//  - COVERAGE_UNIMPLEMENTED  compiled out of this build (a disabled generation/family).
//  - COVERAGE_NOT_FULLY_EVOLVED  it still evolves. Overridden by sNicheNfes[], the NFEs the
//        roster deliberately DOES build (Eviolite Chansey and friends).
//  - COVERAGE_TRANSFORMED_FORM  a temporary in-battle shape: Mega/Primal/Ultra Burst/
//        Gigantamax/Tera/Totem by species flag, or a non-base forme its own form-change
//        table enters mid-battle or at battle start (Aegislash-Blade, Darmanitan-Zen,
//        Mimikyu-Busted, Palafin-Hero, Minior's cores, Crowned Zacian / Zamazenta). You never
//        rent these -- you rent the base forme and the engine swaps to them.
//
// The rest must be covered, and coverage is judged per *battle profile* rather than per
// species id: formes sharing a National Dex number, base stat spread and ability set are one
// requirement, satisfied by any one of them having a set. That is what makes Vivillon's 19
// patterns, Unown's 27 letters and the cap Pikachus one line of work each instead of sixty.
// Typing is deliberately NOT part of the profile, so Arceus' plates and Silvally's memories
// are one requirement too (a Factory rental is "an Arceus", whatever it holds); the cost is
// that Tauros' Paldean breeds and Urshifu's styles also collapse into one -- build them
// anyway, the test just will not insist.
//
// Anything still uncovered must be listed in sCoverageExceptions[], one row per profile, with a
// structural reason: the forme cannot be rented (unobtainable event formes, battle-only shapes
// the derived rules miss) or a sibling profile the roster does build stands in for it
// (Gourgeist-Super covers the other three sizes). A row is not a place to park a species you
// have not got to yet -- the thirteen genuine gaps this sweep first turned up were built, and
// the next one should be too.

// NFEs the roster builds on purpose -- Eviolite (and friends) give these a role their
// evolution does not dominate, so they are roster-required despite still evolving. The list is
// exact in both directions (see "the roster's NFEs are exactly the niche NFEs"): a set for an
// unlisted NFE fails, which is what catches a pre-evolution typo'd in place of its evolution
// (SPECIES_GRAVELER where SPECIES_GOLEM was meant).
static const u16 sNicheNfes[] =
{
    SPECIES_CHANSEY,   // Eviolite wall; Blissey trades that bulk for raw HP.
    SPECIES_PORYGON2,  // Eviolite Trace/Download tank; Porygon-Z is the frail nuke instead.
    SPECIES_DUSCLOPS,  // Eviolite Ghost wall; Dusknoir gains offense but loses the item.
    SPECIES_PIKACHU,   // Light Ball doubles both attacking stats, putting it above Raichu's.
};

struct RosterCoverageException
{
    u16 species;
    const char *why;
};

static const struct RosterCoverageException sCoverageExceptions[] =
{
    // ---- In the data, but never a rentable Pokémon ----
    { SPECIES_MELTAN,              "no evolution data (its candy evolution is unimplemented), so it reads as fully evolved; it is Melmetal's pre-evo, and Melmetal is built" },
    { SPECIES_PICHU_SPIKY_EARED,   "event-only forme, and a pre-evo besides" },
    { SPECIES_PIKACHU_STARTER,     "LGPE partner-only forme; cannot be obtained or rented" },
    { SPECIES_EEVEE_STARTER,       "LGPE partner-only forme; cannot be obtained or rented" },
    { SPECIES_FLOETTE_ETERNAL,     "unreleased event forme; cannot be obtained or rented" },
    { SPECIES_ETERNATUS_ETERNAMAX, "battle-only shape with no legal encounter; its stats are not balanceable against anything" },
    { SPECIES_GRENINJA_ASH,        "Battle Bond transformation, entered mid-battle; the roster builds Greninja and Greninja-Battle-Bond" },
    { SPECIES_ZYGARDE_COMPLETE,    "Power Construct shape, entered mid-battle from the 50% forme" },

    // ---- A sibling profile the roster does build stands in ----
    { SPECIES_DEOXYS_NORMAL,       "the Attack/Defense/Speed formes carry Deoxys" },
    { SPECIES_GOURGEIST_AVERAGE,   "Gourgeist-Super carries the size formes" },
    { SPECIES_GOURGEIST_SMALL,     "Gourgeist-Super carries the size formes" },
    { SPECIES_GOURGEIST_LARGE,     "Gourgeist-Super carries the size formes" },
    { SPECIES_SQUAWKABILLY_YELLOW, "plumage variant differing from Green only in its hidden ability; Squawkabilly-Green carries the line" },
    { SPECIES_ZYGARDE_50,          "Aura Break variant; the roster builds Zygarde-50%-Power-Construct" },
    { SPECIES_ZYGARDE_10_POWER_CONSTRUCT, "Power Construct variant; the roster builds Zygarde-10%-Aura-Break. A legendary-tier 10% that turns Complete (and, with free gimmicks, Mega) would pick up the Mythical forms' x2 HP" },
};

enum RosterCoverage
{
    COVERAGE_REQUIRED,           // must be covered by a set (or a row in sCoverageExceptions)
    COVERAGE_UNIMPLEMENTED,      // species compiled out of this build
    COVERAGE_NOT_FULLY_EVOLVED,  // still evolves, and is not one of sNicheNfes
    COVERAGE_TRANSFORMED_FORM,   // temporary in-battle shape; the base forme is what you rent
};

// Coverage is per FORMAT, because the draft is: the Factory only draws a set whose .tags
// include the current battle mode, so a species whose only sets are FORMAT_DOUBLES does not
// exist in a singles challenge. A scope is a FORMAT_* mask and a set counts when its tags
// overlap it, so FORMAT_BOTH means "any set" (the whole roster).
static bool32 RosterHasSpeciesInFormat(u32 species, u32 format)
{
    for (u32 i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        if (gFrontierExtendedMons[i].species == species && (gFrontierExtendedMons[i].tags & format))
            return TRUE;
    }
    return FALSE;
}

static bool32 RosterHasSpecies(u32 species)
{
    return RosterHasSpeciesInFormat(species, FORMAT_BOTH);
}

// The scopes the coverage gate runs in: every required profile needs a set in each format.
static const u32 sCoverageGatedFormats[] =
{
    FORMAT_BOTH,    // the whole roster
    FORMAT_SINGLES,
    FORMAT_DOUBLES,
};

static const u8 *GetCoverageScopeName(u32 format)
{
    switch (format)
    {
    case FORMAT_SINGLES: return COMPOUND_STRING("singles");
    case FORMAT_DOUBLES: return COMPOUND_STRING("doubles");
    default:             return COMPOUND_STRING("the whole roster");
    }
}

static bool32 IsNicheNfe(u32 species)
{
    for (u32 i = 0; i < ARRAY_COUNT(sNicheNfes); i++)
    {
        if (sNicheNfes[i] == species)
            return TRUE;
    }
    return FALSE;
}

static const char *CoverageExceptionReason(u32 species)
{
    for (u32 i = 0; i < ARRAY_COUNT(sCoverageExceptions); i++)
    {
        if (sCoverageExceptions[i].species == species)
            return sCoverageExceptions[i].why;
    }
    return NULL;
}

static bool32 SpeciesStillEvolves(u32 species)
{
    const struct Evolution *evolutions = GetSpeciesEvolutions(species);

    if (evolutions == NULL)
        return FALSE;

    for (u32 i = 0; evolutions[i].method != EVOLUTIONS_END; i++)
    {
        // A family switched off by a P_GEN_x_POKEMON/P_FAMILY_x flag leaves its evolution rows
        // behind; a dangling row does not make this species a pre-evolution in THIS build.
        if (IsSpeciesEnabled(evolutions[i].targetSpecies))
            return TRUE;
    }
    return FALSE;
}

// A non-base forme that its own form-change table enters through a mid-battle trigger is a
// transformation, not a rentable Pokémon: the Factory drafts the base forme and the engine
// swaps to this shape during the fight. Reading the species' OWN table (rather than sweeping
// every table looking for it as a target) is enough, because a family shares one table across
// its formes -- and it is what keeps base formes like Castform and Palafin-Zero, which the same
// table also targets, on the required list.
static bool32 IsTransformedBattleForm(u32 species)
{
    const struct FormChange *formChanges;

    if (gSpeciesInfo[species].isMegaEvolution
     || gSpeciesInfo[species].isPrimalReversion
     || gSpeciesInfo[species].isUltraBurst
     || gSpeciesInfo[species].isGigantamax
     || gSpeciesInfo[species].isTeraForm
     || gSpeciesInfo[species].isTotem)
        return TRUE;

    if (GetBaseSpecies(species) == species)
        return FALSE;

    formChanges = GetSpeciesFormChanges(species);
    if (formChanges == NULL)
        return FALSE;

    // A forme the battle restores when it ends, and does not put in place when it starts, is the
    // forme you rent, however often the fight also returns to it: Galarian Darmanitan's table
    // targets Galar-Standard from Zen mode at turn end, but END_BATTLE restores Galar-Standard,
    // so it is the resting shape and must stay on the required list. Crowned and
    // Terapagos-Terastal are not restored -- the battle ends on Hero and Normal -- and Minior's
    // cores are restored but also entered at BEGIN_BATTLE (the roster rents the Meteor base
    // forme and Shields Down swaps by HP), so all three still classify as transformations below.
    {
        bool32 restoredAtEnd = FALSE, enteredAtStart = FALSE;

        for (u32 i = 0; formChanges[i].method != FORM_CHANGE_TERMINATOR; i++)
        {
            if (formChanges[i].targetSpecies != species)
                continue;
            if (formChanges[i].method == FORM_CHANGE_END_BATTLE)
                restoredAtEnd = TRUE;
            else if (formChanges[i].method == FORM_CHANGE_BEGIN_BATTLE)
                enteredAtStart = TRUE;
        }
        if (restoredAtEnd && !enteredAtStart)
            return FALSE;
    }

    for (u32 i = 0; formChanges[i].method != FORM_CHANGE_TERMINATOR; i++)
    {
        if (formChanges[i].targetSpecies != species)
            continue;

        switch (formChanges[i].method)
        {
        case FORM_CHANGE_BATTLE_SWITCH_OUT:
        case FORM_CHANGE_BATTLE_SWITCH_IN:
        case FORM_CHANGE_BATTLE_HP_PERCENT_TURN_END:
        case FORM_CHANGE_BATTLE_HP_PERCENT_SEND_OUT:
        case FORM_CHANGE_BATTLE_HP_PERCENT_DURING_MOVE:
        case FORM_CHANGE_BATTLE_WEATHER:
        case FORM_CHANGE_BATTLE_TURN_END:
        case FORM_CHANGE_BATTLE_HIT_BY_MOVE_CATEGORY:
        case FORM_CHANGE_BATTLE_HIT_BY_CONFUSION_SELF_DMG:
        case FORM_CHANGE_BATTLE_TERASTALLIZATION:
        case FORM_CHANGE_BATTLE_BEFORE_MOVE:
        case FORM_CHANGE_BATTLE_BEFORE_MOVE_CATEGORY:
        case FORM_CHANGE_BATTLE_AFTER_MOVE:
        case FORM_CHANGE_STATUS:
        case FORM_CHANGE_BEGIN_WILD_ENCOUNTER:
        // Entered when the battle starts, from the base forme and (for Zacian / Zamazenta) its
        // held item: Crowned is Hero + Rusted Sword / Shield, so the roster builds the Hero forme
        // holding the item and the engine converts it (Iron Head -> Behemoth Blade / Bash).
        case FORM_CHANGE_BEGIN_BATTLE:
            return TRUE;
        default:
            break;
        }
    }
    return FALSE;
}

static enum RosterCoverage ClassifySpeciesForRoster(u32 species)
{
    if (!IsSpeciesEnabled(species))
        return COVERAGE_UNIMPLEMENTED;
    if (IsNicheNfe(species))
        return COVERAGE_REQUIRED;
    if (SpeciesStillEvolves(species))
        return COVERAGE_NOT_FULLY_EVOLVED;
    if (IsTransformedBattleForm(species))
        return COVERAGE_TRANSFORMED_FORM;
    return COVERAGE_REQUIRED;
}

// Two formes are the same requirement when they are the same Pokémon in the same shape: one
// National Dex number, one base stat spread, one ability set. Typing is left out on purpose --
// see the header comment.
static bool32 SameBattleProfile(u32 a, u32 b)
{
    if (!IsSpeciesEnabled(a) || !IsSpeciesEnabled(b))
        return FALSE;
    if (SpeciesToNationalPokedexNum(a) != SpeciesToNationalPokedexNum(b))
        return FALSE;

    for (u32 stat = 0; stat < NUM_STATS; stat++)
    {
        if (GetSpeciesBaseStat(a, stat) != GetSpeciesBaseStat(b, stat))
            return FALSE;
    }
    // Read the abilities straight out of gSpeciesInfo rather than through GetSpeciesAbility:
    // that accessor applies the fork's per-species ability overrides, which are keyed by exact
    // species id, so a base forme carrying an override would look like a different Pokémon from
    // its own skins (Zarude vs Zarude-Dada).
    for (u32 slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
    {
        if (gSpeciesInfo[a].abilities[slot] != gSpeciesInfo[b].abilities[slot])
            return FALSE;
    }
    return TRUE;
}

// FORMAT_* bits each species has a set in, built once per sweep: the coverage gate asks this
// for every forme of every profile, and walking the roster each time blows the test's timeout.
static EWRAM_DATA u8 sRosterFormatsBySpecies[NUM_SPECIES] = {0};

static void BuildRosterFormatsBySpecies(void)
{
    memset(sRosterFormatsBySpecies, 0, sizeof(sRosterFormatsBySpecies));
    for (u32 i = 0; i < gFrontierExtendedMonsCount; i++)
        sRosterFormatsBySpecies[gFrontierExtendedMons[i].species] |= gFrontierExtendedMons[i].tags;
}

// The FORMAT_* bits this species' profile is answered for -- by a set on any forme sharing it,
// or by an exception row on any of them. An exception row answers for every format: it says
// the profile cannot, or need not, be built at all. One sweep returns every format at once,
// because the profile comparison is the expensive part and the gate asks about several scopes.
static u32 ProfileAccountedForFormats(u32 species)
{
    u32 formats = sRosterFormatsBySpecies[species];

    for (u32 other = 1; other < NUM_SPECIES && (formats & FORMAT_BOTH) != FORMAT_BOTH; other++)
    {
        if (!SameBattleProfile(species, other))
            continue;
        if (CoverageExceptionReason(other) != NULL)
            return FORMAT_BOTH;
        formats |= sRosterFormatsBySpecies[other];
    }
    return formats;
}

// One complaint per profile: the lowest-numbered required forme speaks for the rest, so a
// missing Vivillon is one line naming Vivillon-Icy-Snow, not twenty naming every pattern.
static bool32 IsProfileSpokesman(u32 species)
{
    for (u32 other = 1; other < species; other++)
    {
        if (SameBattleProfile(species, other) && ClassifySpeciesForRoster(other) == COVERAGE_REQUIRED)
            return FALSE;
    }
    return TRUE;
}

TEST("Frontier extended roster: every fully-evolved species has at least one set")
{
    u32 required = 0;
    u32 uncovered = 0;

    BuildRosterFormatsBySpecies();
    for (u32 species = 1; species < NUM_SPECIES; species++)
    {
        if (ClassifySpeciesForRoster(species) != COVERAGE_REQUIRED)
            continue;

        required++;
        u32 covered = ProfileAccountedForFormats(species);
        if ((covered & FORMAT_BOTH) == FORMAT_BOTH || !IsProfileSpokesman(species))
            continue;

        for (u32 f = 0; f < ARRAY_COUNT(sCoverageGatedFormats); f++)
        {
            // FORMAT_BOTH is the whole-roster scope: any set at all answers it.
            if (covered & sCoverageGatedFormats[f])
                continue;

            uncovered++;
            Test_MgbaPrintf("uncovered %S (species %d): fully evolved, no set in %S on any forme of this profile -- add a build to gFrontierExtendedMons (retagging a format-neutral set to FORMAT_BOTH counts), or a reasoned row to sCoverageExceptions[]",
                            gSpeciesInfo[species].speciesName, species, GetCoverageScopeName(sCoverageGatedFormats[f]));
        }
    }

    // Guard against a vacuous pass: if the classifier ever starts excusing everything (a renamed
    // species flag, a form-change method reshuffle), the sweep above would check nothing.
    EXPECT_GT(required, 600);
    EXPECT_EQ(uncovered, 0);
}

// An exception row promises a profile genuinely cannot be, or need not be, built. Rows rot
// silently in three ways: the profile gets a set (the row now excuses nothing), a derived rule
// grows to cover the species (an upstream sync flags the forme Tera, say), or a second row lands
// on the same profile. Dead rows are worse than no rows -- they hide the next real gap -- so each
// one has to justify itself every run.
// DEPTH, the next promise after coverage: one set per format guarantees a species can be
// drafted, but a species with a single set plays identically every time it is. Every required
// profile needs TWO singles-draftable sets (summed over the formes that share the profile, as
// for coverage). Doubles depth is a later pass.

// Profiles that structurally cannot field a second distinct singles set. The duplicate-set
// test rejects two sets with the same moves and ability, so a species with one usable move
// and one usable ability has exactly one set to give. A row is not for a gap nobody has got to.
static const struct { u16 species; const char *why; } sSinglesDepthExceptions[] =
{
    { SPECIES_DITTO, "Transform is its only move and Imposter its only useful ability, so a second set would be the same set" },
};

static EWRAM_DATA u8 sSinglesSetsBySpecies[NUM_SPECIES] = {0};

static u32 ProfileSinglesSetCount(u32 species)
{
    u32 count = 0;

    for (u32 other = 1; other < NUM_SPECIES; other++)
    {
        if (sSinglesSetsBySpecies[other] != 0 && SameBattleProfile(species, other))
            count += sSinglesSetsBySpecies[other];
    }
    return count;
}

static const char *SinglesDepthExceptionReason(u32 species)
{
    for (u32 i = 0; i < ARRAY_COUNT(sSinglesDepthExceptions); i++)
    {
        if (SameBattleProfile(species, sSinglesDepthExceptions[i].species))
            return sSinglesDepthExceptions[i].why;
    }
    return NULL;
}

static void BuildSinglesSetsBySpecies(void)
{
    memset(sSinglesSetsBySpecies, 0, sizeof(sSinglesSetsBySpecies));
    for (u32 i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        if (gFrontierExtendedMons[i].tags & FORMAT_SINGLES)
            sSinglesSetsBySpecies[gFrontierExtendedMons[i].species]++;
    }
}

TEST("Frontier extended roster: every profile has two singles sets")
{
    u32 checked = 0;
    u32 shallow = 0;

    BuildSinglesSetsBySpecies();
    for (u32 species = 1; species < NUM_SPECIES; species++)
    {
        u32 sets;

        if (!IsSpeciesEnabled(species))
            continue;
        if (ClassifySpeciesForRoster(species) != COVERAGE_REQUIRED || CoverageExceptionReason(species) != NULL)
            continue;
        if (SinglesDepthExceptionReason(species) != NULL)
            continue;

        checked++;
        sets = ProfileSinglesSetCount(species);
        if (sets >= 2 || !IsProfileSpokesman(species))
            continue;

        shallow++;
        Test_MgbaPrintf("shallow %S (dex %d): %d singles set(s) on this profile, needs 2 -- retag a format-neutral doubles set to FORMAT_BOTH or add a singles set",
                        gSpeciesInfo[species].speciesName, SpeciesToNationalPokedexNum(species), sets);
    }

    EXPECT_GT(checked, 50);
    EXPECT_EQ(shallow, 0);
}

TEST("Frontier extended roster: no stale singles depth exception")
{
    u32 stale = 0;

    BuildSinglesSetsBySpecies();
    for (u32 i = 0; i < ARRAY_COUNT(sSinglesDepthExceptions); i++)
    {
        u32 species = sSinglesDepthExceptions[i].species;

        if (ProfileSinglesSetCount(species) >= 2)
        {
            stale++;
            Test_MgbaPrintf("depth exception %S: this profile now has two singles sets -- delete the row",
                            gSpeciesInfo[species].speciesName);
        }
        else if (ClassifySpeciesForRoster(species) != COVERAGE_REQUIRED)
        {
            stale++;
            Test_MgbaPrintf("depth exception %S: the species is no longer required -- delete the row",
                            gSpeciesInfo[species].speciesName);
        }
    }

    EXPECT_EQ(stale, 0);
}

// The roster names the forme you RENT, never a shape the battle puts it in. A set on a battle-only
// forme (Crowned Zacian, Terapagos-Terastal) skips the form change that should produce it: the
// rental screen shows the wrong Pokemon, the move the change rewrites (Iron Head -> Behemoth
// Blade) has to be pre-written by hand, and the coverage and depth gates count the shape as a
// separate species and demand sets for it. Build the base forme with the item or ability that
// triggers the change instead.
TEST("Frontier extended roster: no set names a battle-only forme")
{
    u32 offenders = 0;

    for (u32 i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        u32 species = gFrontierExtendedMons[i].species;

        if (!IsTransformedBattleForm(species))
            continue;

        offenders++;
        Test_MgbaPrintf("roster[%d] %S (species %d) is a battle-only forme -- build its base forme holding the item / running the ability that triggers the change",
                        i, gSpeciesInfo[species].speciesName, species);
    }

    EXPECT_EQ(offenders, 0);
}

TEST("Frontier extended roster: no stale coverage exception")
{
    u32 stale = 0;

    for (u32 i = 0; i < ARRAY_COUNT(sCoverageExceptions); i++)
    {
        u32 species = sCoverageExceptions[i].species;
        enum RosterCoverage coverage = ClassifySpeciesForRoster(species);
        bool32 built = FALSE;

        for (u32 other = 1; other < NUM_SPECIES; other++)
        {
            if (SameBattleProfile(species, other) && RosterHasSpecies(other))
            {
                built = TRUE;
                break;
            }
        }

        for (u32 j = 0; j < i; j++)
        {
            if (!SameBattleProfile(species, sCoverageExceptions[j].species))
                continue;
            stale++;
            Test_MgbaPrintf("exception %S: same profile as the earlier row for %S -- one row covers the profile, so drop this one",
                            gSpeciesInfo[species].speciesName,
                            gSpeciesInfo[sCoverageExceptions[j].species].speciesName);
        }

        if (built)
        {
            stale++;
            Test_MgbaPrintf("exception %S: this profile now has a set -- delete the row (\"%s\")",
                            gSpeciesInfo[species].speciesName, sCoverageExceptions[i].why);
        }
        else if (coverage != COVERAGE_REQUIRED)
        {
            stale++;
            Test_MgbaPrintf("exception %S: already excused by derived rule %d -- delete the row (\"%s\")",
                            gSpeciesInfo[species].speciesName, coverage, sCoverageExceptions[i].why);
        }
    }

    EXPECT_EQ(stale, 0);
}

// "only fully-evolved Pokémon appear, except NFEs with a genuine niche" is a roster rule
// (fork-docs/FRONTIER_ROSTER.md), and it cuts both ways. sNicheNfes[] is the complete list of
// deliberate exceptions, so an NFE in the roster that is NOT listed is almost always a typo -- a
// pre-evolution written where its evolution was meant -- and a listed NFE with no set is a
// promise the roster quietly stopped keeping.
TEST("Frontier extended roster: the roster's NFEs are exactly the niche NFEs")
{
    u32 mismatches = 0;

    for (u32 i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        u32 species = gFrontierExtendedMons[i].species;

        if (!SpeciesStillEvolves(species) || IsNicheNfe(species))
            continue;

        mismatches++;
        Test_MgbaPrintf("roster[%d] %S: still evolves -- did you mean its evolution? If the NFE is deliberate (an Eviolite niche), add it to sNicheNfes[]",
                        i, gSpeciesInfo[species].speciesName);
    }

    for (u32 i = 0; i < ARRAY_COUNT(sNicheNfes); i++)
    {
        u32 species = sNicheNfes[i];

        if (!IsSpeciesEnabled(species))
            continue;

        if (!SpeciesStillEvolves(species))
        {
            mismatches++;
            Test_MgbaPrintf("niche NFE %S: is fully evolved, so the coverage sweep requires it anyway -- drop the row",
                            gSpeciesInfo[species].speciesName);
        }
        if (!RosterHasSpecies(species))
        {
            mismatches++;
            Test_MgbaPrintf("niche NFE %S: listed as a deliberate NFE but has no set -- build one or drop the row",
                            gSpeciesInfo[species].speciesName);
        }
    }

    EXPECT_EQ(mismatches, 0);
}

// ===== Line-review set-shape gates ========================================================
//
// Two set-shape gates the /line-review sweep turned into recurring findings. Both were
// RATCHETS while the sweep ran, matching the innate-row gates in test/fork/innate_abilities.c --
// bounded by a reviewed-through-dex constant each batch raised as it landed, so the unreviewed
// generations could not wedge CI. The sweep finished at Pecharunt and both bounds were retired;
// these gates now hold for the whole roster, unconditionally.

static bool32 SetIsDoublesCapable(const struct TrainerMon *set)
{
    return set->tags == FORMAT_DOUBLES || set->tags == FORMAT_BOTH;
}

// TARGET_FOES_AND_ALLY moves hit the holder's own partner. Nine sets were carrying one on a
// doubles-tagged build in Gen 3 alone -- Earthquake mostly, plus Surf and Sludge Wave -- every one
// of them damaging its own teammate for the whole format the tag exists to cover. The fix is
// usually a single-target twin (Earthquake -> a species-fitting Ground move, Surf -> Muddy Water) or, on a
// special set, the move on the right stat (-> Earth Power).
//
// The self-KO moves are exempt: hitting everything adjacent is what they are, and pressing one is a
// deliberate last act rather than an oversight.
static bool32 IsDeliberateSelfKoMove(enum Move move)
{
    return move == MOVE_EXPLOSION || move == MOVE_SELF_DESTRUCT || move == MOVE_MISTY_EXPLOSION;
}

TEST("Frontier extended roster: no doubles set carries a move that hits its own ally")
{
    u32 i;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        u32 slot;

        if (!SetIsDoublesCapable(set))
            continue;

        checked++;
        for (slot = 0; slot < MAX_MON_MOVES; slot++)
        {
            enum Move move = set->moves[slot];

            if (move == MOVE_NONE || IsDeliberateSelfKoMove(move))
                continue;
            if (GetMoveTarget(move) != TARGET_FOES_AND_ALLY)
                continue;

            offenders++;
            Test_MgbaPrintf("roster[%d] %S: %S hits the holder's own partner (TARGET_FOES_AND_ALLY) on a doubles-capable set -- use a single-target twin (Earthquake -> Stomping Tantrum/Drill Run/etc., Surf -> Muddy Water) or retag to FORMAT_SINGLES",
                            i, gSpeciesInfo[set->species].speciesName, GetMoveName(move));
        }
    }

    // Guard against a vacuous pass if the dex bound or the format tags ever change shape.
    EXPECT_GT(checked, 100);
    EXPECT_EQ(offenders, 0);
}

// A Choice item locks the holder into the first move it uses, so a status move on a Choice set
// is either never reachable or a trap that ends the set's usefulness. Sharpedo shipped a Choice
// Scarf build with Destiny Bond, which can never be both chosen and followed up.
//
// Three exemptions, all of them cases where the lock costs nothing:
//   Trick / Switcheroo -- handing the Choice item away IS the payload.
//   Transform -- Ditto's set is four copies of it, so there is nothing else to be locked out of.
static bool32 IsChoiceLockSafeStatusMove(enum Move move)
{
    return move == MOVE_TRICK || move == MOVE_SWITCHEROO || move == MOVE_TRANSFORM;
}

TEST("Frontier extended roster: no Choice set carries a status move the lock would strand")
{
    u32 i;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        u32 slot;

        if (set->heldItem != ITEM_CHOICE_BAND && set->heldItem != ITEM_CHOICE_SPECS
         && set->heldItem != ITEM_CHOICE_SCARF)
            continue;

        checked++;
        for (slot = 0; slot < MAX_MON_MOVES; slot++)
        {
            enum Move move = set->moves[slot];

            if (move == MOVE_NONE || IsChoiceLockSafeStatusMove(move))
                continue;
            if (!IsBattleMoveStatus(move))
                continue;

            offenders++;
            Test_MgbaPrintf("roster[%d] %S: %S is a status move on a Choice set -- the lock makes it unreachable or a dead end; drop the item or drop the move",
                            i, gSpeciesInfo[set->species].speciesName, GetMoveName(move));
        }
    }

    EXPECT_GT(checked, 10);
    EXPECT_EQ(offenders, 0);
}

// A damaging move only scales with the stat the set actually invests in, so a set that
// lowers a stat with its nature AND leaves it uninvested should not be carrying a real attacking
// move on that side. Five of these shipped before the gate existed -- Celesteela ran Heavy Slam,
// its main STAB, on two sets with an Attack-lowering nature and zero Attack EVs; Pheromosa ran
// Ice Beam AND Thunderbolt off 4 Sp. Attack; Melmetal's Assault Vest set had 4 Attack EVs under
// an Attack-boosting nature and four physical moves. Seven more were found when this test was
// written (Groudon, Unfezant, Greninja, Centiskorch, Hatterene, Arctozolt, Brambleghast).
//
// Two exclusions keep it honest, because the naive rule fires on ~78 sets that are all correct:
//
//  - UTILITY MOVES ARE PICKED FOR THEIR EFFECT, NOT THEIR DAMAGE. A special attacker running
//    U-turn to pivot, Icy Wind for speed control, Snarl to drop Sp. Attack or Fake Out to flinch
//    is doing the right thing; the damage is incidental. Hence the power floor plus the list
//    below, rather than "any move on the wrong side".
//  - MOVES THAT DO NOT SCALE WITH THE HOLDER'S ATTACKING STAT AT ALL: Body Press (Defence),
//    Foul Play (the target's Attack), the fixed-damage moves, and the ones that pick the higher
//    stat themselves. A Body Press wall with 4 Attack EVs is the intended build, not a defect.
#define WRONG_STAT_POWER_FLOOR 70

static bool32 MoveIsPickedForItsEffect(enum Move move)
{
    switch (move)
    {
    case MOVE_U_TURN:      case MOVE_VOLT_SWITCH:  case MOVE_FLIP_TURN:
    case MOVE_FAKE_OUT:    case MOVE_ICY_WIND:     case MOVE_SNARL:
    case MOVE_NUZZLE:      case MOVE_CLEAR_SMOG:   case MOVE_POLLEN_PUFF:
    case MOVE_ELECTROWEB:  case MOVE_BULLDOZE:     case MOVE_ROCK_TOMB:
    case MOVE_LOW_SWEEP:   case MOVE_MUD_SHOT:     case MOVE_INFESTATION:
    case MOVE_KNOCK_OFF:   case MOVE_SCALD:        case MOVE_CHILLING_WATER:
    case MOVE_MORTAL_SPIN: case MOVE_RAPID_SPIN:   case MOVE_SUCKER_PUNCH:
    // The self-KO moves are pressed to clear the slot, not for the damage roll -- the same
    // reasoning that exempts them from the ally-hitting gate above.
    case MOVE_EXPLOSION:   case MOVE_SELF_DESTRUCT: case MOVE_MISTY_EXPLOSION:
        return TRUE;
    default:
        return FALSE;
    }
}

static bool32 MoveIgnoresTheHoldersAttackingStat(enum Move move)
{
    switch (move)
    {
    case MOVE_BODY_PRESS:                                  // uses Defence
    case MOVE_FOUL_PLAY:                                   // uses the target's Attack
    case MOVE_PHOTON_GEYSER: case MOVE_SHELL_SIDE_ARM:     // pick the higher stat themselves
    case MOVE_TERA_BLAST:
    case MOVE_SEISMIC_TOSS:  case MOVE_NIGHT_SHADE:        // fixed damage
    case MOVE_DRAGON_RAGE:   case MOVE_ENDEAVOR:
    case MOVE_FINAL_GAMBIT:  case MOVE_SUPER_FANG:
    case MOVE_COUNTER:       case MOVE_MIRROR_COAT:        // return the damage taken
    case MOVE_METAL_BURST:   case MOVE_COMEUPPANCE:
        return TRUE;
    default:
        return FALSE;
    }
}

TEST("Frontier extended roster: no set carries an attacking move on the stat it dumped")
{
    u32 i;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum Stat lowered = gNaturesInfo[set->nature].statDown;
        u32 slot;
        u32 atkEvs, spaEvs;

        // TrainerMon.ev is a 6-byte array in [hp, atk, def, spatk, spdef, speed] order.
        atkEvs = (set->ev != NULL) ? set->ev[1] : 0;
        spaEvs = (set->ev != NULL) ? set->ev[3] : 0;

        // Contrary inverts a move's own stat drops, so a move that looks like a bad attack can be
        // a deliberate setup move -- Lurantis runs Superpower on a special set for the +1 Attack
        // and +1 Defence the inversion gives it.
        if (set->ability == ABILITY_CONTRARY)
            continue;

        checked++;
        for (slot = 0; slot < MAX_MON_MOVES; slot++)
        {
            enum Move move = set->moves[slot];
            enum DamageCategory category;

            if (move == MOVE_NONE || IsBattleMoveStatus(move))
                continue;
            if (GetMovePower(move) < WRONG_STAT_POWER_FLOOR)
                continue;
            if (MoveIsPickedForItsEffect(move) || MoveIgnoresTheHoldersAttackingStat(move))
                continue;

            category = GetMoveCategory(move);
            if (category == DAMAGE_CATEGORY_PHYSICAL && lowered == STAT_ATK && atkEvs <= 4)
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: %S is physical on a set with an Attack-lowering nature and %d Attack EVs -- use the move on the stat this set invests in, or fix the spread",
                                i, gSpeciesInfo[set->species].speciesName, GetMoveName(move), atkEvs);
            }
            else if (category == DAMAGE_CATEGORY_SPECIAL && lowered == STAT_SPATK && spaEvs <= 4)
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: %S is special on a set with a Sp. Attack-lowering nature and %d Sp. Attack EVs -- use the move on the stat this set invests in, or fix the spread",
                                i, gSpeciesInfo[set->species].speciesName, GetMoveName(move), spaEvs);
            }
        }
    }

    EXPECT_GT(checked, 1000);
    EXPECT_EQ(offenders, 0);
}

// The Factory drafts by picking among a species' sets, so two sets that play identically
// cost a draw for nothing -- the species is half as varied as its row count suggests. Five such
// pairs were live when this test was written (Kyogre, Galarian Darmanitan, Toucannon, Dhelmise,
// Iron Bundle), on top of the four the /line-review sweep found by eye.
//
// The comparison is on the MOVE SET and the ability, deliberately ignoring move order: Inteleon's
// two Choice sets were the same four moves listed in a different order. It ignores item, spread,
// tera and format just as deliberately -- those are what a legitimate near-pair varies. Dracovish
// keeps two Choice sets sharing three moves because the fourth differs and the items make them
// different plans (a guaranteed first Fishious Rend against raw power); this test does not fire
// on that, and should not be made to.
static bool32 SetsHaveTheSameMoves(const struct TrainerMon *a, const struct TrainerMon *b)
{
    u32 i, j;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        bool32 found = FALSE;

        if (a->moves[i] == MOVE_NONE)
            continue;
        for (j = 0; j < MAX_MON_MOVES; j++)
        {
            if (a->moves[i] == b->moves[j])
            {
                found = TRUE;
                break;
            }
        }
        if (!found)
            return FALSE;
    }
    return TRUE;
}

TEST("Frontier extended roster: no species carries two sets that are the same set")
{
    u32 i, j;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *a = &gFrontierExtendedMons[i];

        checked++;
        for (j = i + 1; j < gFrontierExtendedMonsCount; j++)
        {
            const struct TrainerMon *b = &gFrontierExtendedMons[j];

            if (a->species != b->species || a->ability != b->ability)
                continue;
            if (!SetsHaveTheSameMoves(a, b) || !SetsHaveTheSameMoves(b, a))
                continue;

            offenders++;
            Test_MgbaPrintf("roster[%d] and roster[%d] %S: same four moves and the same ability -- one of them is a wasted Factory draw, so give it a different plan or drop it",
                            i, j, gSpeciesInfo[a->species].speciesName);
        }
    }

    EXPECT_GT(checked, 1000);
    EXPECT_EQ(offenders, 0);
}

// Some items can only ever fire if the set carries a move that meets their precondition,
// so holding one without that move is a slot spent on nothing for the whole battle. Popplio
// shipped a Throat Spray set whose four moves were Hydro Pump, Moonblast, Energy Ball and
// Psychic -- not one of them a sound move -- and Centiskorch and Tatsugiri were still doing the
// same thing after the full /line-review sweep, which is what prompted this gate.
//
// Only statically decidable cases belong here. Weakness Policy needs to be hit super
// effectively and Sitrus needs to drop below half, neither of which a table can know; the
// entries below are true from the set alone.
//
// Do NOT add Blunder Policy. It looks dead here -- its stock trigger is the holder's move
// missing, and nothing misses under DETERMINISTIC_ACCURACY_EVASION -- but the fork rebuilt it
// rather than leaving it broken: it arms on the deterministic blunders instead (Protect, a
// semi-invulnerable target, Wide/Quick/Crafty Guard, Psychic Terrain, a type immunity, a
// blocking ability, an Air Balloon), and in doubles any one avoiding target arms it. See
// CancelerTargetFailure() in src/battle_move_resolution.c and the flag comment in
// include/config/deterministic.h. This is the general shape of that flag: it converts
// probabilistic mechanics into deterministic ones, and only rarely deletes them.
static bool32 SetHasSoundMove(const struct TrainerMon *set)
{
    u32 i;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (set->moves[i] != MOVE_NONE && IsSoundMove(set->moves[i]))
            return TRUE;
    }
    return FALSE;
}

// An -ate ability rewrites the holder's NORMAL moves to another type, which silently
// moves them out from under a type-keyed item. Checked on innates as well as the chosen
// ability, since an innate is always on. Normalize is the reverse and is handled by the
// caller. Returns TYPE_NONE when no -ate applies.
static enum Type SetAteType(const struct TrainerMon *set)
{
    static const struct { enum Ability ability; enum Type type; } sAteAbilities[] =
    {
        { ABILITY_AERILATE,    TYPE_FLYING   },
        { ABILITY_PIXILATE,    TYPE_FAIRY    },
        { ABILITY_REFRIGERATE, TYPE_ICE      },
        { ABILITY_GALVANIZE,   TYPE_ELECTRIC },
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sAteAbilities); i++)
    {
        if (set->ability == sAteAbilities[i].ability
         || SpeciesHasInnate(set->species, sAteAbilities[i].ability))
            return sAteAbilities[i].type;
    }
    return TYPE_NONE;
}

// A move whose type is only known at battle time cannot be judged from the roster, so a set
// carrying one is skipped rather than guessed at -- a gate that false-positives is worse than
// one with a hole. Judgment, Techno Blast and Multi-Attack are NOT here: EFFECT_CHANGE_TYPE_ON_ITEM
// takes the held item's own type, so they always match the type item that re-typed them.
static bool32 MoveTypeIsIndeterminate(enum Move move)
{
    switch (GetMoveEffect(move))
    {
    case EFFECT_WEATHER_BALL:
    case EFFECT_TERRAIN_PULSE:
    case EFFECT_HIDDEN_POWER:
    case EFFECT_NATURAL_GIFT:
    case EFFECT_REVELATION_DANCE:
    case EFFECT_TERA_BLAST:
    case EFFECT_RAGING_BULL:
    case EFFECT_IVY_CUDGEL:
        return TRUE;
    default:
        return FALSE;
    }
}

static bool32 SetHasIndeterminateMove(const struct TrainerMon *set)
{
    u32 i;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        if (set->moves[i] != MOVE_NONE && MoveTypeIsIndeterminate(set->moves[i]))
            return TRUE;
    }
    return FALSE;
}

// Does the set carry a DAMAGING move that will actually be `type` when it is used?
static bool32 SetHasDamagingMoveOfType(const struct TrainerMon *set, enum Type type)
{
    enum Type ateType = SetAteType(set);
    bool32 normalize = (set->ability == ABILITY_NORMALIZE
                     || SpeciesHasInnate(set->species, ABILITY_NORMALIZE));
    u32 i;

    for (i = 0; i < MAX_MON_MOVES; i++)
    {
        enum Move move = set->moves[i];
        enum Type moveType;

        if (move == MOVE_NONE || GetMoveCategory(move) == DAMAGE_CATEGORY_STATUS)
            continue;

        // Judgment / Techno Blast / Multi-Attack become the held item's own type.
        if (GetMoveEffect(move) == EFFECT_CHANGE_TYPE_ON_ITEM)
            return TRUE;

        moveType = GetMoveType(move);
        if (normalize)
            moveType = TYPE_NORMAL;
        else if (moveType == TYPE_NORMAL && ateType != TYPE_NONE)
            moveType = ateType;

        if (moveType == type)
            return TRUE;
    }
    return FALSE;
}

// An ability (or innate) that makes the holder IMMUNE to a type means a hit of that type
// never lands, so anything keyed on taking one is dead in the slot.
static bool32 SetIsImmuneToTypeByAbility(const struct TrainerMon *set, enum Type type)
{
    static const struct { enum Type type; enum Ability ability; } sTypeImmunities[] =
    {
        { TYPE_FIRE,     ABILITY_FLASH_FIRE      },
        { TYPE_FIRE,     ABILITY_WELL_BAKED_BODY },
        { TYPE_WATER,    ABILITY_WATER_ABSORB    },
        { TYPE_WATER,    ABILITY_STORM_DRAIN     },
        { TYPE_WATER,    ABILITY_DRY_SKIN        },
        { TYPE_ELECTRIC, ABILITY_VOLT_ABSORB     },
        { TYPE_ELECTRIC, ABILITY_LIGHTNING_ROD   },
        { TYPE_ELECTRIC, ABILITY_MOTOR_DRIVE     },
        { TYPE_GRASS,    ABILITY_SAP_SIPPER      },
        { TYPE_GROUND,   ABILITY_LEVITATE        },
        { TYPE_GROUND,   ABILITY_EARTH_EATER     },
    };
    u32 i;

    for (i = 0; i < ARRAY_COUNT(sTypeImmunities); i++)
    {
        if (sTypeImmunities[i].type != type)
            continue;
        if (set->ability == sTypeImmunities[i].ability
         || SpeciesHasInnate(set->species, sTypeImmunities[i].ability))
            return TRUE;
    }
    return FALSE;
}

// The holder's defensive multiplier against `type`, from its typing alone.
static uq4_12_t SetTypeEffectiveness(const struct TrainerMon *set, enum Type type)
{
    const struct SpeciesInfo *info = &gSpeciesInfo[set->species];
    uq4_12_t modifier = GetTypeModifier(type, info->types[0]);

    if (info->types[1] != info->types[0])
        modifier = uq4_12_multiply(modifier, GetTypeModifier(type, info->types[1]));
    return modifier;
}

TEST("Frontier extended roster: no set holds an item none of its moves can activate")
{
    u32 i;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];

        enum Type itemType;

        checked++;

        // Throat Spray raises Sp. Attack when the holder uses a SOUND move, and does nothing at
        // all otherwise.
        if (set->heldItem == ITEM_THROAT_SPRAY && !SetHasSoundMove(set))
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S: holds Throat Spray but carries no sound move, so the item can never fire -- give it a sound move or give it a different item",
                            i, gSpeciesInfo[set->species].speciesName);
        }

        itemType = GetItemSecondaryId(set->heldItem);

        switch (GetItemHoldEffect(set->heldItem))
        {
        // Type-boost items, the Arceus plates and the Silvally/Genesect signature items all
        // multiply moves of the item's own type (GetItemSecondaryId, CalcDamage). With no move
        // of that type the holder is playing an item down.
        case HOLD_EFFECT_TYPE_POWER:
        case HOLD_EFFECT_PLATE:
        case HOLD_EFFECT_DRIVE:
        case HOLD_EFFECT_MEMORY:
            if (!SetHasIndeterminateMove(set) && !SetHasDamagingMoveOfType(set, itemType))
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: holds %S, which only boosts %S moves, but carries no damaging %S move -- give it one or give it a different item",
                                i, gSpeciesInfo[set->species].speciesName, GetItemName(set->heldItem),
                                gTypesInfo[itemType].name, gTypesInfo[itemType].name);
            }
            break;
        // A Gem is one-shot and fires only on its own type. It is also the class an -ate
        // ability quietly breaks: Galvanize turns Explosion Electric, so a Normal Gem on a
        // Galvanize holder never fires at all. SetHasDamagingMoveOfType() applies the
        // conversion, so that case lands here rather than passing silently.
        case HOLD_EFFECT_GEMS:
            if (!SetHasIndeterminateMove(set) && !SetHasDamagingMoveOfType(set, itemType))
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: holds %S but carries no damaging %S move it would fire on -- check for an -ate ability re-typing the move, then give it a %S move or a different item",
                                i, gSpeciesInfo[set->species].speciesName, GetItemName(set->heldItem),
                                gTypesInfo[itemType].name, gTypesInfo[itemType].name);
            }
            break;
        // A resist berry halves a hit of its type, but ONLY a super-effective one
        // (GetDefenderItemsModifier requires >= 2x) -- except the Normal berry, which is
        // special-cased to fire on any Normal hit. So the holder must actually be weak to the
        // type, and must not be immune to it by typing or by an ability/innate.
        case HOLD_EFFECT_RESIST_BERRY:
        {
            enum Type berryType = GetItemHoldEffectParam(set->heldItem);
            uq4_12_t effectiveness = SetTypeEffectiveness(set, berryType);

            if (SetIsImmuneToTypeByAbility(set, berryType) || effectiveness == UQ_4_12(0.0))
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: holds %S but is IMMUNE to %S, so the hit it resists never lands -- the item is dead in the slot",
                                i, gSpeciesInfo[set->species].speciesName, GetItemName(set->heldItem),
                                gTypesInfo[berryType].name);
            }
            else if (berryType != TYPE_NORMAL && effectiveness < UQ_4_12(2.0))
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: holds %S but is not weak to %S, and a resist berry only fires on a super-effective hit -- put it on a holder that is weak to the type",
                                i, gSpeciesInfo[set->species].speciesName, GetItemName(set->heldItem),
                                gTypesInfo[berryType].name);
            }
            break;
        }
        default:
            break;
        }
    }

    EXPECT_GT(checked, 1000);
    EXPECT_EQ(offenders, 0);
}

// The frontier applies a set's .ev array straight through SetMonData (src/battle_frontier.c,
// CreateFacilityMon) with no cap check, so a set CAN exceed the game's 510 EV total and simply gets
// the better spread. That is a real lever, and it is deliberately used: Pikachu's two sets carry 252
// in all six stats.
//
// This test pins that BOTH WAYS, and the second direction is the point. A line review auditing
// spreads sees 1512 EVs on a 510 budget, reads it as a typo and "fixes" it -- which is exactly what
// happened in the Gen 2 pass. Prose could not have stopped that (the no-comments rule keeps the data
// files bare, so there is nothing to read at the row), so the intent lives here instead: normalising
// a documented exception fails the build and names the reason.
//
// Adding a new over-cap set is a deliberate act. If you want one, put the species in this list with
// a comment saying why -- do not widen the test.
static bool32 SpeciesIsADocumentedOverCapException(enum Species species)
{
    switch (species)
    {
    // Pikachu is frail enough that Light Ball alone does not make it draftable; the perfect spread
    // is the handicap offset that does. Maintainer-confirmed, Gen 2 review (PR #485).
    case SPECIES_PIKACHU:
        return TRUE;
    default:
        return FALSE;
    }
}

TEST("Frontier extended roster: only the documented exceptions exceed the EV cap")
{
    u32 i, stat;
    u32 checked = 0;
    u32 offenders = 0;
    u32 exceptionsSeen = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        u32 total = 0;

        if (set->ev == NULL)
            continue;

        checked++;
        for (stat = 0; stat < NUM_STATS; stat++)
            total += set->ev[stat];

        if (SpeciesIsADocumentedOverCapException(set->species))
        {
            // The exception must still BE an exception -- see the header comment.
            exceptionsSeen++;
            if (total <= MAX_TOTAL_EVS)
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: this set is a DELIBERATE over-cap spread and has been normalised to %d EVs. It is not a typo -- the frontier applies .ev uncapped and the perfect spread is the point. Restore it, or drop the species from SpeciesIsADocumentedOverCapException if the decision has changed",
                                i, gSpeciesInfo[set->species].speciesName, total);
            }
        }
        else if (total > MAX_TOTAL_EVS)
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S: spends %d EVs against a %d cap. CreateFacilityMon applies these uncapped, so this silently ships a better-than-legal spread -- fix the spread, or add the species to SpeciesIsADocumentedOverCapException and document why",
                            i, gSpeciesInfo[set->species].speciesName, total, MAX_TOTAL_EVS);
        }
    }

    EXPECT_GT(checked, 1000);
    EXPECT_GT(exceptionsSeen, 0);
    EXPECT_EQ(offenders, 0);
}

// BUFF_SIGNATURE_TYPE_ITEMS (config/buff.h) locks each signature type item to one species,
// so a Plate on anything but an Arceus -- or a Memory off Silvally, a Drive off Genesect, Soul Dew
// off a Lati@s, an orb off its own legendary -- grants NOTHING. The set silently plays an item
// down, with no other symptom in battle.
//
// This is a failure mode the flag CREATED. Before it, a Plate was a legal Charcoal-equivalent for
// any holder, so "Tyranitar with a Stone Plate" was a reasonable set and is now a dead one -- and
// a line reviewer working from pre-flag instincts, or from competitive analysis of a game where
// plates are not locked, will reach for exactly that. Nothing else catches it: the
// "item none of its moves can activate" test above only knows Throat Spray, and the held-item
// tracker's ignored-item gate does not cover items sitting on its DONE list, which all of these
// now are.
//
// Keyed on hold effect rather than on 40-odd item ids, so an item added by an upstream sync is
// covered the moment it carries one of these effects. See fork-docs/LINE_REVIEW.md, Step 3.
static enum Species SignatureTypeItemOwner(enum HoldEffect holdEffect)
{
    switch (holdEffect)
    {
    case HOLD_EFFECT_PLATE:        return SPECIES_ARCEUS;
    case HOLD_EFFECT_MEMORY:       return SPECIES_SILVALLY;
    case HOLD_EFFECT_DRIVE:        return SPECIES_GENESECT;
    case HOLD_EFFECT_ADAMANT_ORB:  return SPECIES_DIALGA;
    case HOLD_EFFECT_LUSTROUS_ORB: return SPECIES_PALKIA;
    case HOLD_EFFECT_GRISEOUS_ORB: return SPECIES_GIRATINA;
    // Soul Dew has two legal owners, so it is handled separately below.
    default:                       return SPECIES_NONE;
    }
}

// Terastallizing replaces the holder's types, and Black Sludge heals only a Poison type: under any
// other Tera it deals 1/8 max HP a turn instead. Maintainer preference is that a Black Sludge set
// keeps healing whether or not it Terastallizes, so it names Tera Poison.
TEST("Frontier extended roster: every Black Sludge set is Tera Poison")
{
    u32 i;
    u32 checked = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];

        if (GetItemHoldEffect(set->heldItem) != HOLD_EFFECT_BLACK_SLUDGE)
            continue;
        checked++;
        if (set->teraType == TYPE_POISON)
            continue;
        offenders++;
        Test_MgbaPrintf("roster[%d] %S: holds Black Sludge with Tera %S, so the item hurts it once it Terastallizes -- make it Tera Poison or give it a different item",
                        i, gSpeciesInfo[set->species].speciesName, gTypesInfo[set->teraType].name);
    }

    EXPECT_GT(checked, 0);
    EXPECT_EQ(offenders, 0);
}

TEST("Frontier extended roster: no set holds a signature type item its species cannot use")
{
    u32 i;
    u32 checked = 0;
    u32 signatureHolders = 0;
    u32 offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum HoldEffect holdEffect = GetItemHoldEffect(set->heldItem);
        enum Species base = GetBaseSpecies(set->species);
        enum Species owner;

        checked++;

        if (holdEffect == HOLD_EFFECT_SOUL_DEW)
        {
            signatureHolders++;
            if (base != SPECIES_LATIAS && base != SPECIES_LATIOS)
            {
                offenders++;
                Test_MgbaPrintf("roster[%d] %S: holds Soul Dew, which only Latias and Latios can use -- the item does nothing here, so the set is an item down. Give it a real item",
                                i, gSpeciesInfo[set->species].speciesName);
            }
            continue;
        }

        owner = SignatureTypeItemOwner(holdEffect);
        if (owner == SPECIES_NONE)
            continue;

        signatureHolders++;
        if (base != owner)
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S: holds %S, a signature item locked to %S -- it grants nothing to this species, so the set is silently an item down. Give it a real item, or move the set onto %S",
                            i, gSpeciesInfo[set->species].speciesName, GetItemName(set->heldItem),
                            gSpeciesInfo[owner].speciesName, gSpeciesInfo[owner].speciesName);
        }
    }

    EXPECT_GT(checked, 1000);
    // Guard against a vacuous pass if the roster ever stops carrying these items at all.
    EXPECT_GT(signatureHolders, 30);
    EXPECT_EQ(offenders, 0);
}

// The roster is sorted by National Dex number (see its ORDER note). Two things lean on that:
// GetRandomFrontierExtendedMonIdForSlot weighs every dex number equally by counting the sets in the
// *contiguous* run around a drawn set, so a dex number split across the list would be
// drafted more often; and authors find a species' sets, and insert new ones, by dex position.
// Non-decreasing order implies contiguity, so this one check guards both.
TEST("Frontier extended roster: sets are sorted by National Dex number")
{
    u32 i, offenders = 0;

    for (i = 1; i < gFrontierExtendedMonsCount; i++)
    {
        enum NationalDexOrder prev = SpeciesToNationalPokedexNum(gFrontierExtendedMons[i - 1].species);
        enum NationalDexOrder dexNum = SpeciesToNationalPokedexNum(gFrontierExtendedMons[i].species);
        if (dexNum < prev)
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S (dex #%d) sits after dex #%d -- move it to its dex position, next to any other sets it has",
                            i, gSpeciesInfo[gFrontierExtendedMons[i].species].speciesName, dexNum, prev);
        }
    }
    EXPECT_EQ(offenders, 0);
}

// The draft is uniform per dex number, not per set: Silvally's seventeen type forms must not
// make it seventeen times as likely as a Pokémon with one set. Drawn per set, Silvally would
// take ~17/1600 of all draws (~53 of 5000); drawn per dex number it takes ~1/600 (~8).
TEST("Frontier extended roster: the draft weighs each dex number equally, not each set")
{
    u32 i, silvally = 0;

    VarSet(VAR_FRONTIER_BATTLE_MODE, FRONTIER_MODE_SINGLES);
    for (i = 0; i < 5000; i++)
    {
        if (SpeciesToNationalPokedexNum(gFrontierExtendedMons[GetRandomFrontierExtendedMonIdForSlot(TIER_NORMAL, 0)].species) == NATIONAL_DEX_SILVALLY)
            silvally++;
    }
    EXPECT_LT(silvally, 25);
}

// Booster Energy is what lets a Paradox mon's Protosynthesis / Quark Drive fire outside sun or
// Electric Terrain, and the random draft rarely hands it either. So every Paradox species in the
// roster keeps at least one Booster Energy set. "Paradox" here means its vanilla ability data
// carries Protosynthesis or Quark Drive: upstream's isParadox flag also covers Ogerpon, which has
// no use for the item.
static bool32 SpeciesIsBoosterEnergyParadox(u16 species)
{
    u32 slot;

    for (slot = 0; slot < NUM_ABILITY_SLOTS; slot++)
    {
        enum Ability ability = gSpeciesInfo[species].abilities[slot];
        if (ability == ABILITY_PROTOSYNTHESIS || ability == ABILITY_QUARK_DRIVE)
            return TRUE;
    }
    return FALSE;
}

TEST("Frontier extended roster: every Paradox species has at least one Booster Energy set")
{
    u32 i, j, paradoxCount = 0, offenders = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        u16 species = gFrontierExtendedMons[i].species;
        bool32 seenBefore = FALSE, hasBooster = FALSE;

        if (!SpeciesIsBoosterEnergyParadox(species))
            continue;
        for (j = 0; j < i; j++)
        {
            if (gFrontierExtendedMons[j].species == species)
                seenBefore = TRUE;
        }
        if (seenBefore)
            continue;

        paradoxCount++;
        for (j = 0; j < gFrontierExtendedMonsCount; j++)
        {
            if (gFrontierExtendedMons[j].species == species && gFrontierExtendedMons[j].heldItem == ITEM_BOOSTER_ENERGY)
                hasBooster = TRUE;
        }
        if (!hasBooster)
        {
            offenders++;
            Test_MgbaPrintf("roster[%d] %S: no set holds Booster Energy -- give at least one of its sets the item",
                            i, gSpeciesInfo[species].speciesName);
        }
    }

    EXPECT_GT(paradoxCount, 0); // the sweep found the Paradox mons at all
    EXPECT_EQ(offenders, 0);
}

// A mon carries one non-volatile status at a time, so a set with two moves that only
// inflict one (Spore + Toxic, Thunder Wave + Toxic) has a dead slot: once the target is
// asleep or paralysed, the second status move just fails. Amoonguss and Furfrou both
// shipped like that; this keeps it from coming back.
// Yawn and Dark Void inflict sleep through their own effects rather than
// EFFECT_NON_VOLATILE_STATUS, so they are counted too (a Meowstic set slipped through
// with Yawn + Thunder Wave when only EFFECT_NON_VOLATILE_STATUS was checked).
static bool32 IsPureNonVolatileStatusMove(enum Move move)
{
    switch (GetMoveEffect(move))
    {
    case EFFECT_NON_VOLATILE_STATUS:
    case EFFECT_YAWN:
    case EFFECT_DARK_VOID:
        return TRUE;
    default:
        return FALSE;
    }
}

TEST("Frontier extended roster: no set carries two non-volatile status moves")
{
    u32 i, j;
    u32 bad = 0;

    for (i = 0; i < gFrontierExtendedMonsCount; i++)
    {
        const struct TrainerMon *set = &gFrontierExtendedMons[i];
        enum Move first = MOVE_NONE;

        for (j = 0; j < MAX_MON_MOVES; j++)
        {
            if (!IsPureNonVolatileStatusMove(set->moves[j]))
                continue;
            if (first == MOVE_NONE)
            {
                first = set->moves[j];
                continue;
            }
            bad++;
            Test_MgbaPrintf("roster[%d] %S: %S and %S both only inflict a non-volatile status -- one of them is a dead slot",
                            i,
                            gSpeciesInfo[set->species].speciesName,
                            GetMoveName(first),
                            GetMoveName(set->moves[j]));
        }
    }

    EXPECT_EQ(bad, 0);
}
