#ifndef GUARD_FORK_FRONTIER_FACILITY_DRAFT_H
#define GUARD_FORK_FRONTIER_FACILITY_DRAFT_H

// The fork's competitive draft (B_FRONTIER_EXTENDED_MONS), hooked into upstream's
// FacilityMonGenerator architecture (upstream #10913, 1.18.0). Upstream generates every
// facility party through GetFacilityMonGenerator + PickRandomFacilityMons; these hooks
// route the extended-roster facilities (Battle Factory, Battle Tower opponents) to the
// fork's draft rules (src/fork/frontier_draft.c) and leave every other path upstream's.

struct FacilityMonGenerator;
struct TrainerMon;
struct Pokemon;

// Called last in upstream's GetFacilityMonGenerator (src/battle_tower.c).
void ForkAdjustFacilityMonGenerator(struct FacilityMonGenerator *generator, u16 trainerId);

// Called first in upstream's PickRandomFacilityMons (src/battle_frontier.c). Returns TRUE
// when the fork drafted dest[0..generator->partySize), so upstream's picker is skipped.
// May re-point the generator's roster and IVs (the Battle Tower's extended draft), which
// the caller's CreateFacilityMon then reads.
bool32 TryForkPickFacilityMons(struct FacilityMonGenerator *generator, u16 trainerId, u16 *dest);

// Called from upstream's FillTrainerParty (src/battle_frontier.c) for the Battle Factory's
// Frontier Brain, before its party is built from gFrontierTempParty: the Brain fields one
// guaranteed mythical and one guaranteed legendary instead of the regular drafted team.
void TryForkDraftFactoryBrainParty(struct FacilityMonGenerator *generator);

// The pre-1.18.0 CreateFacilityMon shape: build `dst` from one set at `level` and `fixedIV`.
// flags takes FLAG_FRONTIER_MON_FACTORY. For the Tower's boss teams and tests.
void CreateFacilityMonFromSet(const struct TrainerMon *fmon, u16 level, u8 fixedIV, u32 otId, u32 flags, struct Pokemon *dst);

#endif // GUARD_FORK_FRONTIER_FACILITY_DRAFT_H
