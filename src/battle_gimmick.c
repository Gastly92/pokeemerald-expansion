#include "global.h"
#include "battle.h"
#include "battle_anim.h"
#include "battle_controllers.h"
#include "battle_interface.h"
#include "battle_gimmick.h"
#include "battle_z_move.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "item.h"
#include "palette.h"
#include "pokemon.h"
#include "sprite.h"
#include "util.h"
#include "test_runner.h"
#include "fork/frontier_ai.h" // FORK: IsGimmickWithheldFromFrontierOpponent
#include "fork/healthbox_hp_percent.h" // FORK: ApplyHealthboxIndicatorPosition

#include "data/gimmicks.h"

// Populates gBattleStruct->gimmick.usableGimmick (the selected gimmick) and
// gimmickCandidates (the full set of usable gimmicks) for each battler. When more
// than one gimmick is usable, usableGimmick seeds to the highest-priority one
// (the first that passes) and the player/AI may pick another from the set; with
// only one usable gimmick this matches the historical "first usable" behavior.
void AssignUsableGimmicks(void)
{
    for (enum BattlerId battler = 0; battler < gBattlersCount; ++battler)
    {
        u32 candidates = 0;
        enum Gimmick selected = GIMMICK_NONE;

        // FORK: a mon gets one gimmick per battle; once spent it offers none. (For
        // Mega/Tera/Dynamax the active-gimmick form already blocks reuse, but a
        // Z-Move leaves no form, so this is enforced via the per-mon record.)
        if (!(GetConfig(FEATURE_FREE_GIMMICKS) && HasMonUsedGimmick(battler)))
        {
            for (enum Gimmick gimmick = 0; gimmick < GIMMICKS_COUNT; ++gimmick)
            {
                if (CanActivateGimmick(battler, gimmick))
                {
                    candidates |= 1u << gimmick;
                    if (selected == GIMMICK_NONE)
                        selected = gimmick;
                }
            }
        }

        gBattleStruct->gimmick.gimmickCandidates[battler] = candidates;
        gBattleStruct->gimmick.usableGimmick[battler] = selected;

        #if TESTING
        // In battle tests there is no picker, so when several gimmicks are usable
        // (item-free) honor the one the test fixed via the DSL rather than the
        // default highest-priority pick, so the intended gimmick activates.
        {
            enum Gimmick chosen = TestRunner_Battle_GetChosenGimmick(GetBattlerTrainer(battler), gBattlerPartyIndexes[battler]);
            // Ultra Burst and Z-Move are a coupled pair the DSL stores as one value
            // (the last set wins, i.e. Z-Move): a mon ultra bursts first, then uses
            // its Z-Move, so while Ultra Burst is still available it takes precedence.
            if (chosen == GIMMICK_Z_MOVE && (candidates & (1u << GIMMICK_ULTRA_BURST)))
                gBattleStruct->gimmick.usableGimmick[battler] = GIMMICK_ULTRA_BURST;
            else if (chosen != GIMMICK_NONE && (candidates & (1u << chosen)))
                gBattleStruct->gimmick.usableGimmick[battler] = chosen;
        }
        #endif
    }
}

// Returns the bitmask of gimmicks a battler may currently use.
u32 GetGimmickCandidates(enum BattlerId battler)
{
    return gBattleStruct->gimmick.gimmickCandidates[battler];
}

// Returns the number of gimmicks a battler may currently choose between.
u32 CountGimmickCandidates(enum BattlerId battler)
{
    u32 candidates = gBattleStruct->gimmick.gimmickCandidates[battler];
    u32 count = 0;

    while (candidates != 0)
    {
        candidates &= candidates - 1;
        count++;
    }
    return count;
}

// Whether a battler may currently select a given gimmick from its candidate set.
// Re-checks HasTrainerUsedGimmick so that, in doubles, a gimmick type a same-trainer
// partner has already armed/used this battle drops out of the picker (the candidate
// set itself is only recomputed at the start of each turn).
static bool32 IsGimmickCandidateAvailable(enum BattlerId battler, enum Gimmick gimmick)
{
    return (gBattleStruct->gimmick.gimmickCandidates[battler] & (1u << gimmick))
        && !HasTrainerUsedGimmick(battler, gimmick);
}

// Returns the lowest-index (highest-priority) gimmick a battler may use.
static enum Gimmick FirstGimmickCandidate(enum BattlerId battler)
{
    enum Gimmick gimmick;

    for (gimmick = 0; gimmick < GIMMICKS_COUNT; ++gimmick)
    {
        if (IsGimmickCandidateAvailable(battler, gimmick))
            return gimmick;
    }
    return GIMMICK_NONE;
}

// Advances the player's gimmick picker on a Start press. The rotation is:
//   unarmed -> first candidate (armed) -> next candidate (armed) -> ... ->
//   last candidate (armed) -> unarmed (showing the first candidate) -> ...
// usableGimmick always holds a real candidate so the trigger sprite has an icon to
// show; playerSelect tracks whether that gimmick is armed. Returns TRUE if anything
// changed (i.e. the battler has at least one candidate).
bool32 CycleGimmickSelection(enum BattlerId battler)
{
    enum Gimmick first = FirstGimmickCandidate(battler);
    enum Gimmick gimmick;

    if (first == GIMMICK_NONE)
        return FALSE;

    if (!gBattleStruct->gimmick.playerSelect)
    {
        // Unarmed -> arm the highest-priority candidate.
        gBattleStruct->gimmick.usableGimmick[battler] = first;
        gBattleStruct->gimmick.playerSelect = TRUE;
        return TRUE;
    }

    // Armed -> advance to the next available candidate after the current selection.
    for (gimmick = gBattleStruct->gimmick.usableGimmick[battler] + 1; gimmick < GIMMICKS_COUNT; ++gimmick)
    {
        if (IsGimmickCandidateAvailable(battler, gimmick))
        {
            gBattleStruct->gimmick.usableGimmick[battler] = gimmick;
            return TRUE;
        }
    }

    // Past the last candidate -> unarm, resetting the display to the first one.
    gBattleStruct->gimmick.playerSelect = FALSE;
    gBattleStruct->gimmick.usableGimmick[battler] = first;
    return TRUE;
}

// Rebuilds the trigger sprite so its icon matches the battler's currently selected
// gimmick (each gimmick has its own sheet/palette sharing one tile tag, so the only
// way to swap icons is to free and reload), then sets its armed/unarmed frame.
void RefreshGimmickTriggerSprite(enum BattlerId battler)
{
    DestroyGimmickTriggerSprite();
    CreateGimmickTriggerSprite(battler);
    if (gBattleStruct->gimmick.triggerSpriteId != 0xFF)
        ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, gBattleStruct->gimmick.playerSelect);
}

// Returns whether a battler is able to use a gimmick. Checks consumption and gimmick specific functions.
bool32 CanActivateGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    // FORK (FEATURE_FREE_GIMMICKS): regular Battle Factory opponents don't get the boss-only
    // gimmicks (B_FRONTIER_BOSS_ONLY_GIMMICKS). Gated here, the one place candidates are
    // built, so the AI's picker never sees them. See src/fork/frontier_ai.c.
    if (IsGimmickWithheldFromFrontierOpponent(battler, gimmick))
        return FALSE;
    return gGimmicksInfo[gimmick].CanActivate != NULL && gGimmicksInfo[gimmick].CanActivate(battler);
}

// Returns whether the player has a gimmick selected while in the move selection menu.
bool32 IsGimmickSelected(enum BattlerId battler, enum Gimmick gimmick)
{
    // There's no player select in tests, but some gimmicks need to test choice before they are fully activated.
    #if TESTING
    return (gBattleStruct->gimmick.toActivate & (1u << battler)) && gBattleStruct->gimmick.usableGimmick[battler] == gimmick;
    #else
    return gBattleStruct->gimmick.usableGimmick[battler] == gimmick && gBattleStruct->gimmick.playerSelect;
    #endif
}

// Sets a battler as having a gimmick active using their party index.
void SetActiveGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]] = gimmick;
}

// Returns a battler's active gimmick, if any.
enum Gimmick GetActiveGimmick(enum BattlerId battler)
{
    return gBattleStruct->gimmick.activeGimmick[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
}

bool32 ShouldTrainerBattlerUseGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    // There are no trainer party settings in battles, but the AI needs to know which gimmick to use.
    #if TESTING
    return gimmick == TestRunner_Battle_GetChosenGimmick(GetBattlerTrainer(battler), gBattlerPartyIndexes[battler]);
    #else

    // The player can bypass these checks because they can choose through the controller.
    if (IsOnPlayerSide(battler) && !(HasAnyBattleFlags(BATTLE_TYPE_MULTI) && GetBattlerPosition(battler) == B_POSITION_PLAYER_RIGHT))
        return TRUE;

    // FORK: with item-free gimmicks, AI trainers may use any gimmick their mons
    // are eligible for (Tera/Dynamax are no longer opt-in via party data), so
    // every eligible mon can pick its best available gimmick.
    if (GetConfig(FEATURE_FREE_GIMMICKS))
        return TRUE;

    // When reading trainer party data, we load invalid values in struct Pokemon to indicate the gimmick should not be used
    struct Pokemon *mon = GetBattlerMon(battler);
    if (gimmick == GIMMICK_TERA && GetMonData(mon, MON_DATA_TERA_TYPE) != TYPE_MYSTERY)
        return TRUE;
    if (gimmick == GIMMICK_DYNAMAX && GetMonData(mon, MON_DATA_DYNAMAX_LEVEL) != BLOCK_AI_DYNAMAX)
        return TRUE;
    #endif

    return FALSE;
}

// Returns whether a trainer has used a gimmick during a battle.
bool32 HasTrainerUsedGimmick(enum BattlerId battler, enum Gimmick gimmick)
{
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX)))
    {
        enum BattlerId partner = GetPartnerBattler(battler);
        if (gBattleStruct->gimmick.activated[partner][gimmick]
         || ((gBattleStruct->gimmick.toActivate & (1u << partner)) && gBattleStruct->gimmick.usableGimmick[partner] == gimmick))
            return TRUE;
    }

    return gBattleStruct->gimmick.activated[battler][gimmick];
}

// Sets a gimmick as used by a trainer with checks for Multi Battles.
void SetGimmickAsActivated(enum BattlerId battler, enum Gimmick gimmick)
{
    gBattleStruct->gimmick.activatedThisTurn |= 1u << battler;
    gBattleStruct->gimmick.activated[battler][gimmick] = TRUE;
    if (IsDoubleBattle() && (IsPartnerMonFromSameTrainer(battler) || (gimmick == GIMMICK_DYNAMAX)))
        gBattleStruct->gimmick.activated[GetPartnerBattler(battler)][gimmick] = TRUE;

    // FORK: record that this specific mon has spent its one gimmick for the battle.
    // Ultra Burst is excluded because it only enables Necrozma's Z-Move, which is the
    // actual gimmick use that follows.
    if (gimmick != GIMMICK_ULTRA_BURST)
        gBattleStruct->gimmick.monGimmickUsed[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]] = TRUE;
}

// FORK: whether a specific mon has already used a gimmick this battle (item-free
// gimmicks enforce one gimmick per mon; unlike Mega/Tera/Dynamax, a Z-Move leaves no
// active gimmick to detect, so this persistent per-mon record is needed).
bool32 HasMonUsedGimmick(enum BattlerId battler)
{
    return gBattleStruct->gimmick.monGimmickUsed[GetBattlerTrainer(battler)][gBattlerPartyIndexes[battler]];
}

#define SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF (-5)

#define DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL (30)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY (31)
#define DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE (15)
#define DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF (-2)

#define tBattler    data[0]
#define tHide       data[1]

// FORK: whether triggerSpriteId still names a live gimmick trigger sprite.
//
// Upstream only ever compared the id against 0xFF, which is safe while the sprite is
// created once per move menu and torn down by its own slide-out. FEATURE_FREE_GIMMICKS
// breaks that assumption: RefreshGimmickTriggerSprite destroys and recreates the sprite
// on every Start press (each gimmick has its own sheet under one shared tile tag), so the
// id changes mid-menu and can outlive the sprite it names. A stale id is not merely
// wrong - sprite slots are recycled, so 0xFF indexes ~190 entries past gSprites[] and any
// other value can name a live healthbox or Pokemon sprite, which DestroySprite would then
// delete out from under the battle controller waiting on its callback.
//
// Checking the callback identifies the sprite as ours: only sSpriteTemplate_GimmickTrigger
// installs SpriteCb_GimmickTrigger, so a recycled slot never passes.
static bool32 IsTriggerSpriteIdValid(u32 spriteId)
{
    return spriteId < MAX_SPRITES
        && gSprites[spriteId].inUse
        && gSprites[spriteId].callback == SpriteCb_GimmickTrigger;
}

void ChangeGimmickTriggerSprite(u32 spriteId, u32 animId)
{
    // FORK: no-op on an id that no longer names a trigger sprite. Two upstream callers in
    // HandleMoveInputChooseMove pass triggerSpriteId unchecked (the B-button exit out of the
    // Z-Move preview, and the legacy single-gimmick Start toggle); guarding here rather than
    // at those call sites keeps their lines byte-identical to upstream.
    if (!IsTriggerSpriteIdValid(spriteId))
        return;

    StartSpriteAnim(&gSprites[spriteId], animId);
}

void CreateGimmickTriggerSprite(enum BattlerId battler)
{
    const struct GimmickInfo * gimmick = &gGimmicksInfo[gBattleStruct->gimmick.usableGimmick[battler]];

    // Exit if there shouldn't be a sprite produced.
    if (!IsOnPlayerSide(battler)
     || gBattleStruct->gimmick.usableGimmick[battler] == GIMMICK_NONE
     || gimmick->triggerSheet == NULL
     || HasTrainerUsedGimmick(battler, gBattleStruct->gimmick.usableGimmick[battler]))
    {
        return;
    }

    LoadSpritePalette(gimmick->triggerPal);
    if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        LoadSpriteSheet(gimmick->triggerSheet);

    // FORK: a stale id (the sprite was destroyed, or its slot recycled) counts as "none",
    // so a fresh sprite is made instead of reconfiguring whatever now sits in that slot.
    if (!IsTriggerSpriteIdValid(gBattleStruct->gimmick.triggerSpriteId))
    {
        gBattleStruct->gimmick.triggerSpriteId = 0xFF;

        if (GetBattlerCoordsIndex(battler) == BATTLE_COORDS_DOUBLES)
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);
        else
            gBattleStruct->gimmick.triggerSpriteId = CreateSprite(gimmick->triggerTemplate,
                                                                  gSprites[gHealthboxSpriteIds[battler]].x - SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE,
                                                                  gSprites[gHealthboxSpriteIds[battler]].y - SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF, 0);

        // FORK: CreateSprite returns MAX_SPRITES when the table is full. That is the dummy
        // slot, not a usable sprite, so record "no trigger" rather than configuring it.
        if (gBattleStruct->gimmick.triggerSpriteId >= MAX_SPRITES)
        {
            gBattleStruct->gimmick.triggerSpriteId = 0xFF;
            return;
        }
    }

    gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler = battler;
    gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = FALSE;

    ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
}

bool32 IsGimmickTriggerSpriteActive(void)
{
    // FORK: also require a live sprite. PlayerHandleChooseMove treats a FALSE here as
    // "forget the id", which is the one place a stale triggerSpriteId gets reset - so the
    // loaded graphics tags must not be enough on their own to claim the sprite is there.
    if (!IsTriggerSpriteIdValid(gBattleStruct->gimmick.triggerSpriteId))
        return FALSE;
    else if (GetSpriteTileStartByTag(TAG_GIMMICK_TRIGGER_TILE) == 0xFFFF)
        return FALSE;

    if (IndexOfSpritePaletteTag(TAG_GIMMICK_TRIGGER_PAL) != 0xFF)
        return TRUE;

    return FALSE;
}

bool32 IsGimmickTriggerSpriteMatchingBattler(enum BattlerId battler)
{
    // FORK: without this, a triggerSpriteId of 0xFF reads gSprites[255], ~190 entries past
    // the end of the array.
    if (!IsTriggerSpriteIdValid(gBattleStruct->gimmick.triggerSpriteId))
        return FALSE;
    if (battler == gSprites[gBattleStruct->gimmick.triggerSpriteId].tBattler)
        return TRUE;

    return FALSE;
}

void HideGimmickTriggerSprite(void)
{
    // FORK: validity, not just != 0xFF - see IsTriggerSpriteIdValid.
    if (IsTriggerSpriteIdValid(gBattleStruct->gimmick.triggerSpriteId))
    {
        ChangeGimmickTriggerSprite(gBattleStruct->gimmick.triggerSpriteId, 0);
        gSprites[gBattleStruct->gimmick.triggerSpriteId].tHide = TRUE;
    }
}

void DestroyGimmickTriggerSprite(void)
{
    FreeSpritePaletteByTag(TAG_GIMMICK_TRIGGER_PAL);
    FreeSpriteTilesByTag(TAG_GIMMICK_TRIGGER_TILE);
    // FORK: validity, not just != 0xFF. This is the dangerous one: RefreshGimmickTriggerSprite
    // calls it on every Start press, so a stale id here deletes whatever sprite now occupies
    // that slot - a healthbox or a Pokemon sprite the battle controller is waiting on.
    if (IsTriggerSpriteIdValid(gBattleStruct->gimmick.triggerSpriteId))
        DestroySprite(&gSprites[gBattleStruct->gimmick.triggerSpriteId]);
    gBattleStruct->gimmick.triggerSpriteId = 0xFF;
}

static void SpriteCb_GimmickTrigger(struct Sprite *sprite)
{
    s32 xSlide, xPriority, xOptimal;
    s32 yDiff;
    s32 xHealthbox = gSprites[gHealthboxSpriteIds[sprite->tBattler]].x;

    if (GetBattlerCoordsIndex(sprite->tBattler) == BATTLE_COORDS_DOUBLES)
    {
        xSlide = DOUBLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = DOUBLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = DOUBLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = DOUBLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }
    else
    {
        xSlide = SINGLES_GIMMICK_TRIGGER_POS_X_SLIDE;
        xPriority = SINGLES_GIMMICK_TRIGGER_POS_X_PRIORITY;
        xOptimal = SINGLES_GIMMICK_TRIGGER_POS_X_OPTIMAL;
        yDiff = SINGLES_GIMMICK_TRIGGER_POS_Y_DIFF;
    }

    if (sprite->tHide)
    {
        if (sprite->x < xHealthbox - xSlide)
            sprite->x++;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
        // FORK: >= rather than ==. The target tracks the healthbox, which slides around
        // during a switch-in or a Dynamax animation; if it moves past the sprite while the
        // sprite is stepping toward it, an equality test never fires and the trigger is
        // never destroyed, leaking the sprite and its graphics tags into the next menu.
        if (sprite->x >= xHealthbox - xSlide)
            DestroyGimmickTriggerSprite();
    }
    else
    {
        // Edge case: in doubles, if selecting move and next mon's action too fast, the second battler's gimmick icon uses the x from the first battler's gimmick icon
        if (sprite->y != gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff)
            sprite->x = xHealthbox - xSlide;

        if (sprite->x > xHealthbox - xOptimal)
            sprite->x--;

        if (sprite->x >= xHealthbox - xPriority)
            sprite->oam.priority = 2;
        else
            sprite->oam.priority = 1;

        sprite->y = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y - yDiff;
        sprite->y2 = gSprites[gHealthboxSpriteIds[sprite->tBattler]].y2 - yDiff;
    }
}

#undef tBattler
#undef tHide

// for sprite data fields
#define tBattler        data[0]
#define tPosX           data[2]
#define tLevelXDelta    data[3] // X position depends whether level has 3, 2 or 1 digit

// data fields for healthboxMain
// oam.affineParam holds healthboxRight spriteId
#define hMain_Battler               data[6]

void LoadIndicatorSpritesGfx(void)
{
    LoadSpritePalette(&sSpritePalette_MiscIndicator);
    LoadSpritePalette(&sSpritePalette_MegaIndicator);
    LoadSpritePalette(&sSpritePalette_TeraIndicator);
}

static void SpriteCb_GimmickIndicator(struct Sprite *sprite)
{
    enum BattlerId battler = sprite->tBattler;

    sprite->x = gSprites[gHealthboxSpriteIds[battler]].x + sprite->tPosX + sprite->tLevelXDelta;
    sprite->x2 = gSprites[gHealthboxSpriteIds[battler]].x2;
    sprite->y2 = gSprites[gHealthboxSpriteIds[battler]].y2;
    // FORK: B_HEALTHBOX_HP_PERCENT moves the icon to the healthbox's right edge (the HP % sits
    // between it and the name). It overrides the x set just above, so on conflict keep this after
    // upstream's position lines.
    if (B_HEALTHBOX_HP_PERCENT)
        ApplyHealthboxIndicatorPosition(sprite, battler);
}

static inline u32 GetIndicatorSpriteId(u32 healthboxId)
{
    return gBattleStruct->gimmick.indicatorSpriteId[gSprites[healthboxId].hMain_Battler];
}

const u32 *GetIndicatorSpriteSrc(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);

    if (IsBattlerPrimalReverted(battler))
    {
        if (gBattleMons[battler].species == SPECIES_GROUDON_PRIMAL)
            return (u32 *)&sOmegaIndicatorGfx;
        else
            return (u32 *)&sAlphaIndicatorGfx;
    }

    if (gimmick == GIMMICK_TERA) // special case
        return (u32 *)sTeraIndicatorDataPtrs[GetBattlerTeraType(battler)];

    if (gGimmicksInfo[gimmick].indicatorData != NULL)
        return (u32 *)gGimmicksInfo[gimmick].indicatorData;

    return NULL;
}

const u32 *GetTeraIndicatorSpriteSrc(enum Type type)
{
    if (type >= ARRAY_COUNT(sTeraIndicatorDataPtrs))
        type = TYPE_NORMAL;
    return (const u32 *)sTeraIndicatorDataPtrs[type];
}

u32 GetIndicatorPalTag(enum BattlerId battler)
{
    enum Gimmick gimmick = GetActiveGimmick(battler);
    if (IsBattlerPrimalReverted(battler))
        return TAG_MISC_INDICATOR_PAL;
    else if (gGimmicksInfo[gimmick].indicatorPalTag != 0)
        return gGimmicksInfo[gimmick].indicatorPalTag;
    else
        return TAG_NONE;
}

#define INDICATOR_SIZE (8 * 16 / 2)

void UpdateIndicatorVisibilityAndType(u32 healthboxId, bool32 invisible)
{
    enum BattlerId battler = gSprites[healthboxId].hMain_Battler;
    u32 palTag = GetIndicatorPalTag(battler);
    struct Sprite *sprite = &gSprites[GetIndicatorSpriteId(healthboxId)];

    if (GetIndicatorSpriteId(healthboxId) == 0) // safari zone means the player doesn't have an indicator sprite id
        return;

    if (palTag != TAG_NONE)
    {
        sprite->oam.paletteNum = IndexOfSpritePaletteTag(palTag);
        sprite->invisible = invisible;

        u32 *dst = (u32 *)(OBJ_VRAM0 + TILE_SIZE_4BPP * GetSpriteTileStartByTag(BATTLER_INDICATOR_TAG + battler));

        const u32 *src = GetIndicatorSpriteSrc(battler);

        for (u32 i = 0; i < INDICATOR_SIZE / 4; i++)
            dst[i] = src[i];
    }
    else // in case of error
    {
        sprite->invisible = TRUE;
    }
}

#undef INDICATOR_SIZE

void UpdateIndicatorOamPriority(u32 healthboxId, u32 oamPriority)
{
    gSprites[GetIndicatorSpriteId(healthboxId)].oam.priority = oamPriority;
}

void UpdateIndicatorLevelData(u32 healthboxId, u32 level)
{
    s32 xDelta = 0;

    if (level >= 100)
        xDelta -= 4;
    else if (level < 10)
        xDelta += 5;

    gSprites[GetIndicatorSpriteId(healthboxId)].tLevelXDelta = xDelta;
}

static const s8 sIndicatorPositions[][2] =
{
    [B_POSITION_PLAYER_LEFT] = {49, -9},
    [B_POSITION_OPPONENT_LEFT] = {40, -9},
    [B_POSITION_PLAYER_RIGHT] = {48, -9},
    [B_POSITION_OPPONENT_RIGHT] = {40, -9},
};

void CreateIndicatorSprite(enum BattlerId battler)
{
    enum BattlerPosition position;
    u32 spriteId;
    s16 xHealthbox = 0, x = 0, y = 0;

    position = GetBattlerPosition(battler);
    GetBattlerHealthboxCoords(battler, &xHealthbox, &y);

    x = sIndicatorPositions[position][0];
    y += sIndicatorPositions[position][1];

    LoadSpriteSheet(&sBattler_GimmickSpritesheets[battler]);
    spriteId = CreateSprite(&(sSpriteTemplate_BattlerIndicators[battler]), 0, y, 0);
    gBattleStruct->gimmick.indicatorSpriteId[battler] = spriteId;
    gSprites[spriteId].tBattler = battler;
    gSprites[spriteId].tPosX = x;
    gSprites[spriteId].invisible = FALSE;
}

bool32 HasPlayerUnlockedGimmick(enum Gimmick gimmick)
{
    switch (gimmick)
    {
    default:
        return FALSE;
    case GIMMICK_MEGA:
        return CheckBagHasItem(ITEM_MEGA_RING, 1);
    case GIMMICK_ULTRA_BURST:
    case GIMMICK_Z_MOVE:
        return CheckBagHasItem(ITEM_Z_POWER_RING, 1);
    case GIMMICK_DYNAMAX:
        return CheckBagHasItem(ITEM_DYNAMAX_BAND, 1);
    case GIMMICK_TERA:
        return CheckBagHasItem(ITEM_TERA_ORB, 1);
    }
}

#undef tBattler
#undef tPosX
#undef tLevelXDelta

#undef hMain_Battler
