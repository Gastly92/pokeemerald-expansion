#ifndef GUARD_BATTLE_FACTORY_H
#define GUARD_BATTLE_FACTORY_H

void CallBattleFactoryFunction(void);
bool8 InBattleFactory(void);
u8 GetFactoryMonFixedIV(struct FacilityMonGenerator *generator, u32 trainerId);
u16 GetFactoryMonId(struct FacilityMonGenerator *generator, u32 rentalIndex);
void FillFactoryBrainParty(void);
u8 GetNumPastRentalsRank(u8 battleMode, enum FrontierLevelMode lvlMode);
u64 GetAiScriptsInBattleFactory(void);
void FillFactoryTrainerParty(void);

void FactoryGenerateOpponentMons(void);
void FactoryGenerateInitialRentalMons(void);
// FORK: the roster the Battle Factory draws from. With B_FRONTIER_EXTENDED_MONS
// this is the fork's competitive list (gFrontierExtendedMons); otherwise it is
// the vanilla gBattleFrontierMons. Used in place of a bare gBattleFrontierMons on
// every Factory code path (battle_factory.c / battle_factory_screen.c).
const struct TrainerMon *GetFactoryMonsTable(void);
u16 GetFactoryMonsCount(void);

#endif // GUARD_BATTLE_FACTORY_H
