#include "global.h"
#include "test/battle.h"

// FORK: upstream lowered its own ceilings in the 1.17.0 sync (2/7/14/28/21/24) after optimising
// the AI. These are EXPECT_LE ceilings, so the fork's higher numbers below still hold; they were
// measured against the pre-sync AI and are therefore loose, not wrong. Re-measure with
// AI_FRAME_CEILING_CHECK and re-tighten as its own change rather than inside a sync.
#define AI_FRAME_CEILING_SINGLES_NO_FLAGS                       3
#define AI_FRAME_CEILING_SINGLES_SMART_TRAINER                  10
#define AI_FRAME_CEILING_DOUBLES_NO_FLAGS                       25 // +1: Batch Y6 innate switch-in stat sims (Intrepid Sword/Dauntless Shield) in SetBattlerStatStagesForSwitchin; +2: Batch Y8 Teravolt/Turboblaze add two IsInnateActive checks to IsMoldBreakerTypeAbility, which the AI runs
#define AI_FRAME_CEILING_DOUBLES_SMART_TRAINER                  42 // +1: Tier 5.1 innate Mega Sol adds an IsInnateActive check to GetAttackerWeather, which the AI's shared damage calc runs; +1: Tier 5.5 innate Mold Breaker adds an IsInnateActive check to IsMoldBreakerTypeAbility, which the AI runs; +1: Batch Y8 Teravolt/Turboblaze add two more IsInnateActive checks there; +1: upstream sync through 1.16.3, chiefly #10542 replacing the BATTLE_PARTNER XOR macro with the GetPartnerBattler() call chain (see note below)
#define AI_FRAME_CEILING_STEVEN_MULTI                           31 // +1: Tier 5.5 innate Mold Breaker adds an IsInnateActive check to IsMoldBreakerTypeAbility, which the AI runs; +1: Batch Y8 Teravolt/Turboblaze add two more IsInnateActive checks there; +1: upstream sync through 1.16.3 (see note below); +1: REGISTERING the config tags of #474 (BUFF_ACCURACY_ITEMS, BUFF_ACCURACY_ITEMS_REVEAL) -- see the config-tag note below, and the catch-up note under it
#define AI_FRAME_CEILING_STEVEN_MULTI_SMART_TRAINER             35 // +1: Batch S innate AI reads (Infiltrator/Skill Link/etc.); +1: Batch U side-wide AI reads (Aroma Veil/Flower Veil/Telepathy); +1: Tier 5.5 innate Mold Breaker adds an IsInnateActive check to IsMoldBreakerTypeAbility, which the AI runs; +1: upstream sync through 1.16.3 (see note below); +1: REGISTERING a config tag (BUFF_ACCURACY_ITEMS_REVEAL) -- see the config-tag note below. (Batch W2 gave GetSpeciesAbility's species_ability_overrides lookup an O(1) bitmap fast-path, so the growing override table no longer taxes this scenario -- it stays flat despite W2's added rows, and future Batch W growth is free.)
// FORK note on the 1.16.3 sync +1s: upstream #10542 removed the BATTLE_PARTNER/BATTLE_OPPOSITE XOR macros in
// favour of GetPartnerBattler()/GetOppositeBattler(), which resolve through
// GetBattlerAtPosition(GetPartnerPosition(GetBattlerPosition(b))) -- three calls where there used to be one XOR.
// The AI walks these constantly, and the fork's innate checks add more call sites on top, so the three doubles/
// multi scenarios each crossed one frame. Redundant lookups in the fork's own AI-hot helpers (AI_IsInnateOnSide,
// IsInnateOnSide, the innate partner-ability scoring block in battle_ai_main.c) were hoisted to locals first;
// that trims real work but does not recover a whole frame, hence the +1. Singles and doubles-no-flags are
// unaffected, so this is the refactor's fixed cost, not an AI-logic explosion.
// FORK: the config-tag note. The last +1 above is NOT the AI doing more work -- it is the cost of
// the runtime config table growing by one entry. Verified by bisection: with the whole
// BUFF_ACCURACY_ITEMS_REVEAL feature compiled in but its F(...) line removed from
// BUFF_CONFIG_DEFINITIONS (and the flag read hardcoded), this scenario drops back under the old
// ceiling; putting the registration back pushes it over. The mechanism is GetConfigInternal
// (src/config_changes.c): every registered tag adds a case to its switch, and the AI calls
// GetConfig() constantly while scoring moves. A TESTING build pays this twice over -- it carries
// BOTH the gConfigChangesTestOverride switch and the production one, plus the null-check that
// picks between them -- so the measured cost here overstates what the shipped ROM pays.
// Consequence worth knowing before the next flag: this ceiling will drift upward roughly per
// registered config tag, independent of any AI change. A fork flag that never needs per-test
// WITH_CONFIG toggling can avoid the cost entirely by living in config/fork.h as a plain
// compile-time #if instead of being registered (see fork-docs/agents/FORK_CODE.md, "Define our *own* config flags").
// FORK: catch-up note on this scenario's config-tag +1. #474 registered two config tags, bumped
// the SMART_TRAINER line above for their cost, and missed that the plain Steven multi scenario
// crossed the same frame at the same commit -- so master ran one frame over this ceiling from
// #474 until the bump above. Bisected (git bisect over the 49 commits since this file was
// written): 1ac5b30a measures 30, its child 2caf047e measures 31, and nothing between there and
// HEAD moves it again. Notably it is NOT the fork's data tables growing: the line-review sweep
// roughly doubled both the innate table and the override table over the same window, but
// IsInnateActive() and GetSpeciesAbilityOverride() both early-out on
// GetConfig(FEATURE_INNATE_ABILITIES), which TestInitConfigData force-disables, so neither table
// is walked in this scenario at all. When a bump is needed here, bisect before attributing it --
// the obvious suspect (more fork data) is the wrong one.
#define AI_FRAME_CEILING_CHECK                                  FALSE // If TRUE, forces all thinking time tests to fail. Useful for printing all actual frame times to console by running the tests

AI_SINGLE_BATTLE_TEST("AI thinking time doesn't explode (singles, no flags)")
{
    GIVEN {
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
    } WHEN {
        TURN { }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_SINGLES_NO_FLAGS);
    }
}

AI_SINGLE_BATTLE_TEST("AI thinking time doesn't explode (singles, smart)")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_SMART_TRAINER);
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
    } WHEN {
        TURN { }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_SINGLES_SMART_TRAINER);
    }
}

AI_DOUBLE_BATTLE_TEST("AI thinking time doesn't explode (doubles, no flags)")
{
    GIVEN {
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
    } WHEN {
        TURN { }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_DOUBLES_NO_FLAGS);
    }
}

AI_DOUBLE_BATTLE_TEST("AI thinking time doesn't explode (doubles, smart)")
{
    GIVEN {
        AI_FLAGS(AI_FLAG_SMART_TRAINER);
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        PLAYER(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_CELEBRATE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
        OPPONENT(SPECIES_ZIGZAGOON) { Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_FLING); }
    } WHEN {
        TURN { }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_DOUBLES_SMART_TRAINER);
    }
}

AI_MULTI_BATTLE_TEST("AI thinking time doesn't explode (Steven multi)")
{
    GIVEN {
        BATTLER_AI_FLAGS(playerRight, AI_FLAG_BASIC_TRAINER);
        BATTLER_AI_FLAGS(opponentLeft, AI_FLAG_BASIC_TRAINER);
        BATTLER_AI_FLAGS(opponentRight, AI_FLAG_CHECK_BAD_MOVE);
        PLAYER(SPECIES_ZIGZAGOON) { Level(100); Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_CELEBRATE); }
        PARTNER(SPECIES_METANG) { Level(42); Moves(MOVE_CELEBRATE, MOVE_PSYCHIC, MOVE_REFLECT, MOVE_METAL_CLAW); }
        PARTNER(SPECIES_SKARMORY) { Level(43); Moves(MOVE_TOXIC, MOVE_AERIAL_ACE, MOVE_PROTECT, MOVE_STEEL_WING); }
        PARTNER(SPECIES_AGGRON) { Level(44); Moves(MOVE_THUNDER, MOVE_PROTECT, MOVE_SOLARBEAM, MOVE_DRAGON_CLAW); }
        OPPONENT_A(SPECIES_MIGHTYENA) { Level(42); Moves(MOVE_CELEBRATE, MOVE_SCARY_FACE, MOVE_ASSURANCE, MOVE_SWAGGER); }
        OPPONENT_A(SPECIES_CROBAT) { Level(43); Moves(MOVE_HAZE, MOVE_BITE, MOVE_AIR_CUTTER, MOVE_QUICK_GUARD); }
        OPPONENT_A(SPECIES_CAMERUPT) { Level(44); Moves(MOVE_YAWN, MOVE_TAKE_DOWN, MOVE_CURSE, MOVE_EARTH_POWER); }
        OPPONENT_B(SPECIES_CAMERUPT) { Level(36); Moves(MOVE_TAKE_DOWN, MOVE_CELEBRATE, MOVE_EARTH_POWER, MOVE_LAVA_PLUME); }
        OPPONENT_B(SPECIES_MIGHTYENA) { Level(38); Moves(MOVE_TAUNT, MOVE_SCARY_FACE, MOVE_ASSURANCE, MOVE_SWAGGER); }
        OPPONENT_B(SPECIES_GOLBAT) { Level(40); Moves(MOVE_BITE, MOVE_AIR_CUTTER, MOVE_QUICK_GUARD, MOVE_POISON_FANG); }
        TIE_BREAK_SCORE(RNG_AI_SCORE_TIE_DOUBLES_MOVE, SCORE_TIE_HI, 0);
    } WHEN {
        TURN { EXPECT_MOVE(playerRight, MOVE_REFLECT); }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_STEVEN_MULTI);
    }
}

AI_MULTI_BATTLE_TEST("AI thinking time doesn't explode (Steven multi, smart)")
{
    GIVEN {
        BATTLER_AI_FLAGS(playerRight, AI_FLAG_SMART_TRAINER);
        BATTLER_AI_FLAGS(opponentLeft, AI_FLAG_SMART_TRAINER);
        BATTLER_AI_FLAGS(opponentRight, AI_FLAG_SMART_TRAINER);
        PLAYER(SPECIES_ZIGZAGOON) { Level(100); Moves(MOVE_DOUBLE_EDGE, MOVE_BELLY_DRUM, MOVE_FLAIL, MOVE_CELEBRATE); }
        PARTNER(SPECIES_METANG) { Level(42); Moves(MOVE_CELEBRATE, MOVE_PSYCHIC, MOVE_REFLECT, MOVE_METAL_CLAW); }
        PARTNER(SPECIES_SKARMORY) { Level(43); Moves(MOVE_TOXIC, MOVE_AERIAL_ACE, MOVE_PROTECT, MOVE_STEEL_WING); }
        PARTNER(SPECIES_AGGRON) { Level(44); Moves(MOVE_THUNDER, MOVE_PROTECT, MOVE_SOLARBEAM, MOVE_DRAGON_CLAW); }
        OPPONENT_A(SPECIES_MIGHTYENA) { Level(42); Moves(MOVE_CELEBRATE, MOVE_SCARY_FACE, MOVE_ASSURANCE, MOVE_SWAGGER); }
        OPPONENT_A(SPECIES_CROBAT) { Level(43); Moves(MOVE_HAZE, MOVE_BITE, MOVE_AIR_CUTTER, MOVE_QUICK_GUARD); }
        OPPONENT_A(SPECIES_CAMERUPT) { Level(44); Moves(MOVE_YAWN, MOVE_TAKE_DOWN, MOVE_CURSE, MOVE_EARTH_POWER); }
        OPPONENT_B(SPECIES_CAMERUPT) { Level(36); Moves(MOVE_TAKE_DOWN, MOVE_CELEBRATE, MOVE_EARTH_POWER, MOVE_LAVA_PLUME); }
        OPPONENT_B(SPECIES_MIGHTYENA) { Level(38); Moves(MOVE_TAUNT, MOVE_SCARY_FACE, MOVE_ASSURANCE, MOVE_SWAGGER); }
        OPPONENT_B(SPECIES_GOLBAT) { Level(40); Moves(MOVE_BITE, MOVE_AIR_CUTTER, MOVE_QUICK_GUARD, MOVE_POISON_FANG); }
        TIE_BREAK_SCORE(RNG_AI_SCORE_TIE_DOUBLES_MOVE, SCORE_TIE_HI, 0);
    } WHEN {
        TURN { EXPECT_MOVE(playerRight, MOVE_REFLECT); }
    } THEN {
        EXPECT_LE(gBattleStruct->aiDelayFrames, AI_FRAME_CEILING_CHECK ? 0 : AI_FRAME_CEILING_STEVEN_MULTI_SMART_TRAINER);
    }
}
