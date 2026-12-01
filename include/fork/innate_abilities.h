#ifndef GUARD_INNATE_ABILITIES_H
#define GUARD_INNATE_ABILITIES_H

#include "battle_util.h" // Enum AbilityEffect (TryActivateInnateSwitchInEffects' phase selector)

// Innate abilities (FEATURE_INNATE_ABILITIES, config/feature.h).
//
// Some species carry one or more *innate* abilities that are always active in
// addition to their single chosen ability. The species->innate mapping lives in
// a fork-owned table (src/innate_abilities.c) rather than in gSpeciesInfo, so it
// never conflicts on upstream sync and leaves the upstream species data
// untouched.
//
// SCOPE — innates are supported one ability at a time, via an explicit allowlist.
// Making an *arbitrary* ability work as an innate would require routing every
// "does this battler have ability X?" check through BattlerHasAbility() across
// hundreds of upstream-owned sites — a large, perpetually merge-conflict-prone
// sweep. Instead this fork wires up the innate behavior of one ability at a time
// and only allows species to declare innates from that supported set. Today the
// supported set is:
//   LEVITATE, REGENERATOR, UNAWARE, STURDY, NATURAL_CURE, PRANKSTER,
//   OVERGROW / BLAZE / TORRENT / SWARM (pinch), SWIFT_SWIM / CHLOROPHYLL /
//   SAND_RUSH / SLUSH_RUSH (weather speed), FILTER, PRESSURE, STENCH,
//   BATTLE_ARMOR / SHELL_ARMOR, SPEED_BOOST, LIMBER, CUTE_CHARM, OBLIVIOUS,
//   SAND_VEIL / SNOW_CLOAK, COMPOUND_EYES / KEEN_EYE / ILLUMINATE,
//   INSOMNIA / VITAL_SPIRIT / SWEET_VEIL, EARLY_BIRD, IMMUNITY / PASTEL_VEIL,
//   THICK_FAT, TECHNICIAN,
//   IRON_FIST / RECKLESS / STRONG_JAW / TOUGH_CLAWS / SHARPNESS / MEGA_LAUNCHER /
//   STEELWORKER / STEELY_SPIRIT / ROCKY_PAYLOAD / SAND_FORCE / ANALYTIC /
//   ADAPTABILITY / PUNK_ROCK / STAKEOUT (offensive move-power boosters, Batch A),
//   SERENE_GRACE (doubles the holder's moves' additional-effect chances),
//   MULTISCALE / SOLID_ROCK / FUR_COAT / ICE_SCALES / HEATPROOF / FRIEND_GUARD /
//   WATER_BUBBLE (defensive damage reducers, Batch B),
//   GUTS / MARVEL_SCALE / QUICK_FEET / TOXIC_BOOST / FLARE_BOOST (status-conditional
//   stat boosts, Batch N),
//   SUPER_LUCK / SNIPER / MERCILESS (crit-rate / crit-damage modifiers, Batch O),
//   SHIELD_DUST / TINTED_LENS / SCRAPPY / WONDER_SKIN / TANGLED_FEET (accuracy /
//   type-effectiveness / effect-chance modifiers, Batch P),
//   GALE_WINGS / TRIAGE (priority granters, Batch Q),
//   SURGE_SURFER / GRASS_PELT (terrain modifiers, Batch R),
//   HUGE_POWER / PURE_POWER (double physical Attack, Batch C),
//   CLEAR_BODY / WHITE_SMOKE / HYPER_CUTTER / BIG_PECKS (stat-drop protection, Batch D+E),
//   DAZZLING / QUEENLY_MAJESTY / ARMOR_TAIL (priority-move block, Batch F),
//   PROPELLER_TAIL / STALWART (redirection-ignore, Batch G),
//   SHADOW_TAG / ARENA_TRAP / MAGNET_PULL (trapping, Batch H),
//   MAGMA_ARMOR / WATER_VEIL / OWN_TEMPO / INNER_FOCUS / LEAF_GUARD / OVERCOAT
//   (status-condition immunities, Batch I),
//   SUCTION_CUPS / GUARD_DOG / ROCK_HEAD / LONG_REACH / SKILL_LINK / INFILTRATOR /
//   CORROSION / STICKY_HOLD / UNSEEN_FIST / PIERCING_DRILL / HEAVY_METAL / LIGHT_METAL
//   (miscellaneous single-site traits, Batch S),
//   RAIN_DISH / ICE_BODY / SHED_SKIN / HYDRATION / HEALER / HARVEST / CUD_CHEW / PICKUP /
//   BAD_DREAMS / POISON_HEAL (end-of-turn effects, Batch J — first nine reuse the Speed
//   Boost end-turn driver; Poison Heal replaces the poison-damage step),
//   GLUTTONY / RIPEN / CHEEK_POUCH / UNBURDEN (berry/item synergy, Batch T — Gluttony's
//   1/2-HP pinch-Berry threshold, Ripen's doubled Berry effects, Cheek Pouch's heal on
//   Berry eat, Unburden's doubled Speed after item loss),
//   ROUGH_SKIN / IRON_BARBS / GOOEY / TANGLING_HAIR (on-hit contact reactions) + AFTERMATH /
//   INNARDS_OUT (on-faint retaliation) (Batch K — active ON-HIT innates fired through a new
//   re-entrant on-hit driver modeled on the Speed Boost end-turn driver: Rough Skin / Iron Barbs
//   chip a contact attacker 1/8 max HP, Gooey / Tangling Hair lower a contact attacker's Speed,
//   Aftermath chips a contact attacker 1/4 max HP when it KOs the holder, Innards Out deals the
//   attacker the holder's lost HP when any move KOs it; STEAM_ENGINE / THERMAL_EXCHANGE / WIND_POWER
//   raise Speed / Attack / charge the next Electric move when the holder is hit by a Fire-or-Water /
//   Fire / wind move, Thermal Exchange also granting burn immunity; CURSED_BODY disables the move
//   that hit the holder, 30% / always under DETERMINISTIC_ABILITIES;
//   PICKPOCKET / MAGICIAN / LIQUID_OOZE (Batch K fifth/final sub-group — Pickpocket steals a contact
//   attacker's held item, wired at the dedicated MoveEndPickpocket step; Magician steals a held item off
//   a target the holder damages, via a new ATTACKER-side on-hit driver hooked at
//   MOVEEND_ABILITY_EFFECT_FOES_FAINTED_INNATE; Liquid Ooze is a passive calc modifier that makes
//   HP-draining moves damage the attacker instead of healing it),
//   INTIMIDATE (switch-in Attack drop, Batch L first sub-group — the FIRST active SWITCH-IN innate,
//   fired through a new re-entrant switch-in driver (TryActivateInnateSwitchInEffects) hooked at the new
//   FIRST_EVENT_BLOCK_GENERAL_ABILITIES_INNATE switch-in step, delegating to the upstream
//   ABILITYEFFECT_ON_SWITCHIN case so the Attack drop / script / pop-up match the real ability),
//   ANTICIPATION / FOREWARN / FRISK (switch-in information reveals, Batch L second sub-group — 1:1
//   clean-upside copies that reuse the same switch-in driver; each shows a switch-in message and, for
//   Frisk/Forewarn, reveals a foe's item/move — no AI wiring needed, no pure-boon divergence),
//   DOWNLOAD / SUPERSWEET_SYRUP (switch-in stat changes, Batch L third sub-group — 1:1 clean-upside
//   copies that reuse the same switch-in driver; Download raises the holder's Attack or Sp. Atk toward
//   the foe's weaker defense, Supersweet Syrup lowers every foe's evasiveness once per battle, with the
//   AI's switch-in stat simulation made innate-aware),
//   UNNERVE / HOSPITALITY (switch-in effects, Batch L fourth/final sub-group — 1:1 clean-upside copies
//   that reuse the same switch-in driver at their own switch-in phases; Unnerve denies every opposing
//   battler its Berries (fired through the ABILITYEFFECT_UNNERVE phase, with the AI's Berry-heal read
//   made innate-aware), Hospitality heals the ally 1/4 max HP in doubles (fired through the
//   ABILITYEFFECT_DEPENDS_ON_ALLY phase — no AI wiring needed, no pure-boon divergence)),
//   DEFIANT / COMPETITIVE (stat-drop reactions, Batch M first sub-group — 1:1 clean-upside copies wired
//   at the single scripted reaction site BS_TryDefiantRattled: when a foe lowers one of the holder's stats
//   (a move, Intimidate, or Sticky Web), Defiant raises its Attack and Competitive its Sp. Atk by 2 stages,
//   with the pop-up overwritten to the innate and the AI's don't-lower-a-reactive-foe heuristics made
//   innate-aware; innate Rattled, which also reacts through that site but only to Intimidate, is a later
//   sub-group),
//   JUSTIFIED / STAMINA / WATER_COMPACTION / ANGER_POINT (on-hit stat boosts, Batch M second sub-group —
//   1:1 clean-upside copies that reuse the existing on-hit driver: when the holder is hit, Justified raises
//   Attack +1 on a Dark move, Stamina raises Defense +1 on any move, Water Compaction raises Defense +2 on a
//   Water move, Anger Point maxes Attack on a critical hit — each delegating to the upstream
//   ABILITYEFFECT_MOVE_END case, with the pop-up overwritten to the innate and the AI's partner-fire /
//   avoid-boosting heuristics made innate-aware),
//   RATTLED / STEADFAST (fear-response Speed boosts, Batch M third sub-group — both 1:1 clean-upside copies:
//   the holder's Speed rises +1 when frightened. Rattled reacts to a Dark/Ghost/Bug hit (reusing the on-hit
//   driver) and to Intimidate (credited at BS_TryDefiantRattled beside Defiant/Competitive, Gen8+ only);
//   Steadfast reacts to flinching (made innate-aware at the CancelerFlinch site). Pop-up overwritten to the
//   innate; the Rattled AI reads (avoid-a-Dark/Ghost/Bug-hit, doubles partner-fire, Intimidate-cycling switch)
//   are innate-aware, Steadfast needs none. Dropped on the Riolu/Lucario line as a contradiction — their innate
//   Inner Focus prevents flinching, so an innate Steadfast could never fire),
//   MOXIE / BERSERK / SOUL_HEART (KO / on-damage / on-faint stat boosts, Batch M fourth/final sub-group — all
//   1:1 clean-upside copies: Moxie raises Attack +1 per foe it knocks out (a one-line addition to the
//   attacker-side on-hit driver, ABILITYEFFECT_MOVE_END_FOES_FAINTED); Berserk raises Sp. Atk +1 when an attack
//   drops the holder's HP to 1/2 or less (a small NEW on-damage driver hooked at MOVEEND_COLOR_CHANGE_INNATE,
//   delegating to ABILITYEFFECT_COLOR_CHANGE); Soul-Heart raises Sp. Atk +1 whenever any Pokémon faints (made
//   innate-aware at the ABILITYEFFECT_ON_FAINT native command). Pop-up overwritten to the innate; Moxie's two
//   AI reads are innate-aware, Berserk/Soul-Heart need none. Completes Batch M),
//   BATTERY / POWER_SPOT / TELEPATHY / AROMA_VEIL / FLOWER_VEIL (ally-support, Batch U — all 1:1 clean-upside
//   copies; canon users plus Aroma Veil's one Venusaur-line flavor pick: Battery / Power Spot boost an ally's
//   (special / all) moves +30% (calc modifiers beside
//   partner Steely Spirit, AI-free); Telepathy nullifies an ally's damaging move (type-eff calc); Aroma Veil
//   shields the side from mental status — infatuation / Taunt / Disable / Encore / Torment / Heal Block — wired via
//   the new IsInnateOnSide() companion at the C guards + centrally in Cmd_jumpifability's side cases (the only
//   script jumpifability form, Aroma-Veil-only); Flower Veil shields Grass allies from non-volatile status AND stat
//   drops (IsFlowerVeilProtected / StatChange_IsFlowerVeilProtected made innate-aware). Pop-up overwritten to the
//   innate; the dedicated AI side reads are innate-aware via AI_IsInnateOnSide. Completes Batch U),
//   CHILLING_NEIGH / GRIM_NEIGH / ELECTROMORPHOSIS (promoted-from-rejected clones, Batch Y sub-group Y1 — all
//   1:1 clean-upside copies, canon only so far: Chilling Neigh / Grim Neigh raise the holder's Attack / Sp. Atk +1 per
//   foe it KOs — Moxie clones, one-line additions to the attacker-side on-hit driver reusing the shared
//   ABILITYEFFECT_MOVE_END_FOES_FAINTED case; Electromorphosis charges the next Electric move when hit by any
//   damaging move — a Wind Power clone minus the wind gate, a one-line addition to the target-side on-hit driver
//   reusing the shared ABILITYEFFECT_MOVE_END case. Moxie-type AI reads credit an innate Chilling/Grim Neigh via
//   IsMoxieTypeInnateActive(); Electromorphosis needs no AI wiring. Sole-ability legends Glastrier / Spectrier
//   take the innate + a fork override; Bellibolt (Static/Damp) leaves it observable),
//   TRANSISTOR / DRAGONS_MAW (promoted-from-rejected clones, Batch Y sub-group Y2 — both 1:1 clean-upside
//   copies, canon only so far: flat type-power-booster clones of Steelworker / Rocky Payload (Batch A) wired as two
//   lines in CalcAttackStat — Transistor boosts the holder's Electric moves (x1.3 GEN_9+, else x1.5), Dragon's
//   Maw its Dragon moves x1.5. AI-free (shared damage calc). Sole-ability Regi legends: Transistor -> Regieleki,
//   Dragon's Maw -> Regidrago, each taking the innate + a fork chosen override (Lightning Rod / Adaptability) so
//   the innate is observable and the frontier set is freed),
//   PRISM_ARMOR / SHADOW_SHIELD / NEUROFORCE / SUPREME_OVERLORD (Batch Y3 — damage/power calc clones, all 1:1
//   clean-upside copies, canon only so far): Prism Armor (Necrozma / Dusk-Mane / Dawn-Wings) rides Filter / Solid
//   Rock's -25%-vs-supereffective clause, Shadow Shield (Lunala) rides Multiscale's halve-at-full-HP clause
//   (both in GetDefenderAbilitiesModifier), Neuroforce (Necrozma-Ultra) is the offensive mirror of Tinted Lens
//   (+25% to supereffective hits in GetAttackerAbilitiesModifier), and Supreme Overlord (Kingambit) boosts move
//   power +10% per fallen teammate (max +50%) in CalcAttackStat, riding the Batch L switch-in driver to latch
//   its counter + pop-up. AI-free save the Shadow Shield full-HP-survival read (battle_ai_util.c). Prism Armor /
//   Shadow Shield are breakable (Mold Breaker pierces, like Solid Rock / Multiscale). Sole-ability legends
//   Necrozma forms / Lunala take the innate + a fork chosen Adaptability override (observable + frontier set
//   freed); Kingambit's Supreme Overlord joins its Defiant / Pressure innates and its sets choose Defiant),
//   FULL_METAL_BODY / MINDS_EYE (Batch Y4 — stat-drop / accuracy / hit-trait clones, both 1:1 clean-upside
//   copies, canon only so far): Full Metal Body (Solgaleo) is the UNBREAKABLE clone of Clear Body — same full
//   stat-drop protection (GetInnateStatDropProtector / IsAbilityBlocked + the AI reads), but its
//   .breakable = FALSE means Mold Breaker can't pierce it (for free via IsInnateActive). Mind's Eye
//   (Ursaluna-Bloodmoon) combines Keen Eye (ignore the target's evasion + own accuracy can't be lowered)
//   and Scrappy (Normal/Fighting hit Ghosts), with no Intimidate immunity. Both are sole-ability frontier
//   sets, so they take the innate + a fork chosen override (Solgaleo -> Tough Claws, Ursaluna-Bloodmoon ->
//   Unaware) so the innate is observable + the frontier set freed,
//   PURIFYING_SALT / GOOD_AS_GOLD (Batch Y5 — status immunities, both 1:1 clean-upside copies, canon only so far):
//   Purifying Salt (the Nacli / Naclstack / Garganacl line) makes the holder immune to every non-volatile status
//   (its own Rest still works) and halves incoming Ghost damage; Good as Gold (Gholdengo) blocks incoming status
//   moves. Both breakable (Mold Breaker pierces, for free via IsInnateActive). Good as Gold is VERY strong (blanket
//   status-move immunity) — a deliberate power divergence kept canon only so far. Gholdengo takes the innate + a fork
//   chosen Sticky Hold override so the innate is observable + the frontier set freed,
//   INTREPID_SWORD / DAUNTLESS_SHIELD (Batch Y6 — switch-in stat boosts, both 1:1 clean-upside copies, canon only so far):
//   the first time the holder enters battle, Intrepid Sword (Zacian / Zacian-Crowned) raises its Attack and
//   Dauntless Shield (Zamazenta / Zamazenta-Crowned) raises its Defense by 1 stage (the real once-per-battle latch
//   matched via the party-state boost flag). Both ride the Batch L switch-in driver and neither is breakable. All
//   four are sole-ability frontier sets, so each takes the innate + a fork chosen override (Zacian -> Tough Claws,
//   Zamazenta -> Filter) so the innate is observable + the frontier set freed,
//   BEAST_BOOST (Batch Y7 — on-KO best-stat boost, a 1:1 clean-upside copy of Moxie's best-stat edition,
//   canon only so far): when the holder KOs a foe, its HIGHEST stat rises +1 stage. It rides the same attacker-side on-hit
//   driver as Moxie / Chilling Neigh / Grim Neigh (the upstream ABILITYEFFECT_MOVE_END_FOES_FAINTED case already
//   reads GetHighestStatId for it) and is one of the Moxie-type abilities the AI reasons about (innate credited via
//   IsMoxieTypeInnateActive). Not breakable. Every canon user is a sole-Beast-Boost Ultra Beast, so the ten
//   evolved/frontier UBs take the innate + a fork chosen override in their empty slot 1 (Nihilego -> Merciless,
//   Buzzwole -> Iron Fist, Pheromosa -> Tough Claws, Xurkitree -> Lightning Rod, Celesteela / Guzzlord -> Filter,
//   Kartana -> Sharpness, Naganadel -> Sheer Force, Stakataka -> Solid Rock, Blacephalon -> Infiltrator) so the
//   innate is observable + each frontier set freed; the non-frontier pre-evo Poipole is omitted as redundant,
//   MEGA_SOL (Tier 5.1 — fork-custom ability, a 1:1 clean-upside copy): the holder's own moves treat the weather
//   as harsh sun (Weather Ball -> Fire, sun-boosted Fire damage, Solar Beam skip-charge, Growth +2, ...). Wired at
//   the single chokepoint GetAttackerWeather(battler, ...) via IsInnateActive, so every attacker-weather read is
//   innate-aware with one clause; AI-free (the AI runs the same shared move calc). Canon carrier: Mega Meganium
//   (its sole ability); base Meganium takes it as a tight, observable flavor pick,
//   QUICK_DRAW (Tier 5.2 — a 1:1 clean-upside copy): the holder's moves have a 30% chance of going first within their
//   priority bracket (under DETERMINISTIC_ABILITIES, the shipping default, it instead always fires on the holder's
//   entry turn like Quick Claw). Wired at the two effect sites in TryChangingTurnOrderEffects (src/battle_main.c) via
//   BattlerHasAbility, with the activation pop-up / message overwritten to Quick Draw when the chosen ability differs,
//   and the deterministic turn-order prediction in AI_WhoStrikesFirst made innate-aware (the random 30% roll is
//   unpredictable, so the AI models it only under the deterministic config, as in stock). Sole carrier: Galarian
//   Slowbro (its primary ability),
//   COMATOSE (Tier 5.3 — a PURE-BOON divergence, canon only so far): the holder is immune to every non-volatile status and
//   counts as asleep for its own Snore / Sleep Talk, but — unlike the real ability — is NOT treated as asleep at the
//   COST sites (enemy Hex / Dream Eater / Nightmare / Bad Dreams, and its own Rest block are all left chosen-only), so
//   the always-asleep trait only ever helps it. Status immunity rides the catch-all status block in
//   CanSetNonVolatileStatus (so the AI's CanBe* status reads are innate-aware for free); cantBeSuppressed, so Gastro
//   Acid / Neutralizing Gas / Mold Breaker never touch it. Canon only so far: Komala takes it beside its innate Unaware, plus a
//   fork chosen Sticky Hold override so both innates are observable and the frontier set is freed,
//   MAGIC_GUARD (Tier 5.4 — a 1:1 clean-upside copy, canon only so far): the holder takes damage only from direct attacks,
//   sparing it every indirect/chip source (sandstorm & hail, poison/burn, Leech Seed, Curse, Nightmare, binding moves,
//   entry hazards, recoil/crash, Life Orb, the Sticky-Barb/Black-Sludge item chip, Rough Skin/Iron Barbs/Rocky-Helmet
//   contact recoil). A cross-cutting sweep with no new machinery: every chip site was made innate-aware, most via the new
//   IsAbilityOrInnateAndRecord drop-in for IsAbilityAndRecord, the rest via BattlerHasAbility; the AI's indirect-damage
//   predictors and status/hazard/recoil/weather heuristics are innate-aware too. Breakable (Mold Breaker pierces). Canon
//   carriers only (a strong defensive boon, like Y5 / Comatose): the Clefairy, Abra and Solosis lines (+ Mega Clefable /
//   Mega Alakazam) and Sigilyph, each merged into its existing innate row,
//   Mold Breaker (Tier 5.5, 1:1) — the holder's moves ignore the target's breakable ability. The whole effect flows
//   through the single gBattleStruct->moldBreakerActive flag set from IsMoldBreakerTypeAbility (src/battle_util.c), so
//   one IsInnateActive clause there makes every effect site and every AI read innate-aware for free. Canon carriers
//   only (ability-ignoring is strong offensive utility): the Pinsir, Cranidos, Drilbur, Basculin/Basculegion, Axew,
//   Pancham, Tinkatink lines, Throh, Sawk, Druddigon, Hawlucha, Veluza and Ogerpon-Hearthflame (Megas whose own
//   ability is already Mold Breaker are omitted as redundant); Teravolt / Turboblaze clones follow in Batch Y8.
//   TERAVOLT / TURBOBLAZE (Batch Y8 — Mold Breaker clones, both 1:1 clean-upside copies, canon only so far): the holder's
//   moves ignore the target's breakable ability, exactly like Mold Breaker. They share Mold Breaker's single
//   machinery — two more IsInnateActive clauses in IsMoldBreakerTypeAbility (src/battle_util.c) made every effect
//   site and AI read innate-aware for free. Not breakable; suppressible by Gastro Acid / Neutralizing Gas. Every
//   canon carrier is a sole-ability frontier legend, so each takes the innate + a fork chosen override so the innate
//   is observable + the frontier set freed: Turboblaze -> Reshiram + Kyurem-White (chosen Flash Fire), Teravolt ->
//   Zekrom + Kyurem-Black (chosen Motor Drive).
//   OPPORTUNIST (Tier 5.6 — a 1:1 clean-upside copy, canon only so far): whenever an opposing battler's stat is boosted, the
//   holder copies that exact boost onto itself (the ability twin of the Mirror Herb item). Wired at the two sites the
//   real ability uses — the watch hook in ChangeStatBuffs (src/battle_stat_change.c) and the ABILITYEFFECT_OPPORTUNIST
//   effect site (src/battle_util.c), the latter made innate-aware because its three callers pass the chosen slot — with
//   the pop-up overwritten to Opportunist when the chosen ability differs. Only copies a foe's gains (never drops), so a
//   plain 1:1 copy; the AI's don't-boost-into-Opportunist reads are innate-aware via AI_IsInnateOnSide. Sole carrier:
//   Espathra (its primary ability), joining its innate Frisk / Speed Boost; Opportunist stays observable as its natural
//   chosen slot (no override needed). Step 3.5: all three of its abilities are now innate with no free slot, so both
//   frontier sets keep the now-redundant chosen Opportunist and freeing is deferred to Batch W (Mold Breaker precedent).
//   MIRROR_ARMOR (Tier 5.7 — a 1:1 clean-upside copy, canon only so far): instead of being affected by a stat-lowering
//   effect, the holder bounces it back at the battler that caused it (the reactive twin of Opportunist). Shares the
//   stat-change plumbing, so it needed no new hook — only crediting the innate at IsMirrorArmorReflected
//   (src/battle_stat_change.c), the pending-flag setter StatChangeMirrorArmor (src/battle_move_resolution.c) and the
//   Gooey/Tangling-Hair contact-reflect corner case (src/battle_util.c), with the pop-up overwritten to Mirror Armor
//   when the chosen ability differs. Only ever spares the holder its own drop, so a plain 1:1 copy; breakable (Mold
//   Breaker pierces). The AI's don't-Intimidate-switch-into-Mirror-Armor read is innate-aware. Sole carrier:
//   Corviknight (+ Gmax, its hidden ability), joining its innate Pressure / Unnerve; Step 3.5 (all three abilities
//   now innate, no free slot) keeps its now-redundant chosen Mirror Armor and defers freeing to Batch W.
//   MAGIC_BOUNCE (Tier 5.8 — a 1:1 clean-upside copy, canon only so far): the holder reflects a bounceable status move
//   (Toxic, Thunder Wave, Taunt, entry hazards, ...) back at the user — the whole-move analogue of Mirror Armor.
//   Reuses the upstream bounce machinery, so it needed no new hook — only crediting the innate at TryMagicBounce
//   (src/battle_move_resolution.c) with the pop-up/record overwritten to Magic Bounce when the chosen ability
//   differs, plus the Dark-type Prankster-block precedence read (src/battle_util.c). Never hurts the holder, so a
//   plain 1:1 copy; breakable (Mold Breaker pierces). AI don't-throw-a-bounceable-move reads (hazard setter +
//   move scoring) are innate-aware. Carriers: Espeon / the Natu line / the Hatenna line, plus the pure-boon Mega
//   rows whose real ability is Magic Bounce (Sableye / Absol / Diancie / Clefable Megas). Step 3.5: Xatu + Espeon
//   frontier sets free to their real :x:-stable Synchronize; the all-innate Hatterene sets defer to Batch W.
//   DANCER (Tier 5.9 — a 1:1 clean-upside copy, no new machinery): the instant any battler uses a dance move, the
//   holder immediately copies it and still gets to use its own move. The copy already fires off the per-battler
//   activateDancer volatile in TryDancer(), so the queue site MoveEndQueueDancer (src/battle_move_resolution.c) —
//   which sets that volatile from the chosen slot — was made innate-aware via IsInnateActive, and TryDancer forces
//   the pop-up to Dancer when the chosen slot differs (CreateAbilityPopUp reads the chosen slot). Copying a move is
//   never a downside, so a plain 1:1 copy; not breakable (Mold
//   Breaker can't stop it, like the real ability), suppressible by Gastro Acid / Neutralizing Gas. No AI wiring
//   (nothing reads Dancer). Canon: the four Oricorio forms (its sole ability, redundant-but-correct); flavor: a
//   tight dance-themed set that lacks the real ability — Ludicolo, Bellossom, the Lilligant lines, Meloetta (both
//   formes) and Maractus. Step 3.5: the two Oricorio frontier sets keep their now-redundant chosen Dancer
//   (Oricorio has no other real ability), deferred to Batch W.
//   EFFECT_SPORE (Tier 5.10 — promoted out of the :x: set, a 1:1 clean-upside copy):
//   when a contact attacker hits the holder, its accuracy drops 1 stage. It was permanently excluded as
//   "non-volatile status-on-contact" until the fork re-specced it: under DETERMINISTIC_ABILITIES (the
//   shipping default) it no longer rolls poison/paralysis/sleep at all, so the mutual-exclusion problem
//   that disqualified it is gone and what remains only ever hurts the attacker. Reuses the Batch K on-hit
//   driver — a one-line addition to IsActiveOnHitInnate delegating to the upstream ABILITYEFFECT_MOVE_END
//   case, with the pop-up overwritten to the innate when the chosen ability differs. Powder-gated exactly
//   like the real ability (a Grass type / Overcoat / Safety Goggles attacker is immune); not breakable,
//   suppressible by Gastro Acid / Neutralizing Gas. The AI's contact-downside read
//   (AI_DeterministicContactAbilityPunishes) is innate-aware. Carriers: every canon user (the Paras,
//   Shroomish/Breloom, Foongus/Amoonguss, Morelull/Shiinotic and Gossifleur/Eldegoss lines, plus
//   Vileplume), whose four chosen-ability users were converted to innate — Vileplume, Jumpluff, Vivillon,
//   Ribombee — each freeing its frontier set and override slot for a never-an-innate pick (Vileplume ->
//   its existing Poison Point, Jumpluff -> Cotton Down, Vivillon -> Wind Rider, Ribombee -> Fluffy); plus
//   a tight spore/powder flavor set — the canon carriers' line-mates (Oddish/Gloom, Hoppip/Skiploom,
//   Scatterbug/Spewpa, Cutiefly) and the powder/fungus identities Butterfree (+ Gmax, whose G-Max Befuddle
//   applies MOVE_EFFECT_EFFECT_SPORE_SIDE), Venonat/Venomoth and Toedscool/Toedscruel.
//   PROTOSYNTHESIS / QUARK_DRIVE (1:1 clean-upside copies, RESERVED to their canon Paradox carriers — a
//   test fails on any other species declaring either): the highest stat rises in harsh sunlight / Electric
//   Terrain or with Booster Energy. Innate clauses sit beside every upstream chosen-ability site
//   (activation, Booster Energy, the attack/defense/Speed modifiers, the field-end reset, the AI's
//   field-benefit and switch-in reads), all through GetInnateParadoxAbility(). Each Paradox mon's freed
//   slot carries a species ability override.
//   REKINDLE (the fork's own ability, the first one designed as an innate): heals 1/4 max HP for each
//   battler the holder knocks out with a move. Rides the attacker-side on-hit driver exactly like Moxie —
//   a one-line addition to IsActiveOnHitAttackerInnate delegating to the ABILITYEFFECT_MOVE_END_FOES_FAINTED
//   case, whose logic lives in src/fork/rekindle.c. Not breakable; no AI wiring. Carriers: a "burning
//   fire" flavor set of Fire lines (the list and rationale are in fork-docs/INNATE_ABILITIES.md).
//   WILLPOWER (the fork's own ability, designed as an innate): Stamina's Sp. Def twin, +1 Sp. Def each
//   time the holder is hit by a move. Rides the on-hit driver exactly like Stamina — a one-line addition
//   to IsActiveOnHitInnate delegating to the ABILITYEFFECT_MOVE_END case, whose logic lives in
//   src/fork/willpower.c. Not breakable; no AI wiring. Carriers: a "strong will" flavor set
//   (the list and rationale are in fork-docs/INNATE_ABILITIES.md).
//   PACIFY (the fork's own ability, designed as an innate): Intimidate's Sp. Atk twin, -1 Sp. Atk on every
//   foe at switch-in. Rides the switch-in driver exactly like Intimidate — a one-line addition to
//   SwitchInInnateAbilityEffect mapping it to the ABILITYEFFECT_ON_SWITCHIN case, whose logic lives in
//   src/fork/pacify.c. An ordinary stat drop, so the reactions keyed on Intimidate by name skip it. No AI
//   wiring. Carriers: a "calming" flavor set (the list and rationale are in fork-docs/INNATE_ABILITIES.md).
//   MYTHICAL (the fork's own ability, innate-only): doubles the holder's max HP while it is on the field, like
//   Dynamax, and stacks with it. Rides the switch-in driver — a one-line addition to SwitchInInnateAbilityEffect
//   mapping it to the ABILITYEFFECT_ON_SWITCHIN case, whose logic lives in src/fork/mythical.c. cantBeSuppressed
//   and not breakable, so Gastro Acid, Neutralizing Gas and Mold Breaker never reach it. Carriers: every
//   TIER_MYTHICAL species plus the forms they take in battle, gated by test/fork/mythical.c.
//   LEGENDARY (the fork's own ability, innate-only): Mythical's twin at x1.5 max HP instead of x2, on the same
//   SwitchInInnateAbilityEffect line and src/fork/mythical.c logic. Carriers: every TIER_LEGENDARY species plus
//   the forms they take in battle, gated by test/fork/legendary.c.
//   PSYBUBBLE (the fork's own ability, designed as an innate): survives one lethal hit at 1 HP on the
//   holder's entry turn (IsBattlersEntryTurn), from any HP. Hooked straight into GetAdjustedDamage beside
//   Sturdy, so no driver line is needed; logic and AI helpers live in src/fork/psybubble.c.
//   Breakable, like Sturdy. Carriers: a "psychic bubble" flavor set (the list and rationale are in
//   fork-docs/INNATE_ABILITIES.md).
//   VICTORY_STAR: x1.1 accuracy for the holder and a living partner in GetTotalAccuracy
//   (src/battle_util.c), and the repurposed evasion-ignore for both in GetAccEvasionStageDelta
//   (src/fork/deterministic_moves.c). A 1:1 copy, guarded against a chosen Victory Star so it never
//   applies twice. No AI wiring needed. Carrier: Victini only (its sole canon user).
//   TOXIC_CHAIN: NOT a pure boon, wired as-is for its canon carriers (the Loyal Three) by maintainer
//   decision. MoveEndQueueDancerToxicChain (src/battle_move_resolution.c) is innate-aware; the bad poison is
//   applied by TryInnateToxicChain from the ABILITYEFFECT_MOVE_END_ATTACKER case in src/battle_util.c.
//   AI credits it in AI_DeterministicAbilityGuaranteesStatus.
//
// NOTE: innates are intentionally a *pure boon* — never a 1:1 copy of the real
// ability when the real one carries a downside. E.g. an innate Levitate grants Ground /
// entry-hazard immunity but the fork keeps the mon grounded for the beneficial ground
// interactions (field terrain, Toxic Spikes absorption); an innate Unaware ignores the
// foe's stat *boosts* but keeps the foe's *drops* (the favorable half); an innate
// Prankster keeps +1 status-move priority but drops the real ability's Dark-type immunity
// cost. Where the real ability is already a clean upside (Sturdy, Natural Cure, ...), the
// innate is a plain 1:1 copy. Suppression parity (Gastro Acid / Neutralizing Gas / Mold
// Breaker / Ability Shield / not-on-field) ALWAYS matches the real ability via
// IsInnateActive(), regardless of any effect divergence.
//
// The exact per-ability semantics — effect sites, the pure-boon divergences, the AI
// wiring, and the species-selection rationale — plus the step-by-step extension playbook
// live in fork-docs/INNATE_ABILITIES.md (the "Per-ability wiring reference" appendix; grep
// it for `### ABILITY_NAME`). To add another ability: wire its specific effect (boon-only
// where the real ability has a downside), add its species rows + reference block, extend
// the compact allowlist in src/fork/innate_abilities.c and this list, and add a test.
//
// This header exposes only the raw data lookups (no battle/suppression logic).
// The battle-facing predicate that decides whether an innate is *currently
// active* on a battler — honoring Gastro Acid, Neutralizing Gas, Mold Breaker,
// Ability Shield, etc., exactly like a real ability — is BattlerHasAbility() /
// IsInnateActive() in battle_util.h / src/battle_util.c.

// TRUE if `species` declares `ability` as an innate. Pure data lookup: does not
// consider battle state or ability suppression. ABILITY_NONE never matches.
bool32 SpeciesHasInnate(u16 species, enum Ability ability);

// Returns the innate ability at 0-based `index` for `species`, or ABILITY_NONE if
// the slot is past the end / the species has no innates. Lets callers iterate a
// species' innates without needing to know how many it has.
enum Ability GetSpeciesInnate(u16 species, u32 index);

// Raw-table accessors for table-integrity tests ONLY (test/fork/innate_abilities.c):
// they walk the underlying rows by position, so a duplicate species row (which the
// species-keyed lookups above hide) stays observable. GetSpeciesInnatesEntryCount() is
// the number of rows; GetSpeciesInnatesEntry() returns row `row`'s ABILITY_NONE-
// terminated innate list and writes its species to *outSpecies (NULL if out of range).
// Battle/AI code must use SpeciesHasInnate / GetSpeciesInnate, never these.
u32 GetSpeciesInnatesEntryCount(void);
const enum Ability *GetSpeciesInnatesEntry(u32 row, u16 *outSpecies);

// end-turn innate driver. Fires `battler`'s active, scripted end-turn innates
// (today only Speed Boost: +1 Speed). Hooked from THIRD_EVENT_BLOCK_ABILITIES_INNATE
// in the end-turn loop (src/battle_end_turn.c), right after the chosen-ability block.
// Re-entrant: *index is the per-battler resume cursor into the innate list — fires one
// effect per call (leaving *index past it) and returns TRUE, or returns FALSE once the
// list is exhausted, so a battler with several end-turn innates fires them across passes.
// See the definition in src/fork/innate_abilities.c for the suppression/double-fire guards.
bool32 TryActivateInnateEndTurnEffects(enum BattlerId battler, u32 *index);

// on-hit innate driver. Fires `battler`'s active, scripted on-hit innates — the
// contact-reaction class: Rough Skin / Iron Barbs (chip a contact attacker) and Gooey /
// Tangling Hair (drop a contact attacker's Speed). Hooked from DAMAGED_EFFECTS_BLOCK_TARGET_ABILITY_INNATE in
// the move-end loop (src/battle_move_resolution.c), right after the chosen-ability contact
// block. `battler` is the holder that was hit (gBattlerTarget); `move` is the move that hit it.
// Re-entrant: *index is the per-battler resume cursor into the innate list — fires one effect
// per call (leaving *index past it) and returns TRUE, or returns FALSE once the list is
// exhausted, so a battler with several on-hit innates fires them across passes. See the
// definition in src/fork/innate_abilities.c for the suppression/double-fire guards.
bool32 TryActivateInnateOnHitEffects(enum BattlerId battler, u32 *index, enum Move move);

// attacker-side on-hit innate driver. Fires `battler`'s active, scripted attacker-side
// on-hit innates — today only Magician (steal a held item off a target the holder damaged).
// Hooked from MOVEEND_ABILITY_EFFECT_FOES_FAINTED_INNATE in the move-end loop
// (src/battle_move_resolution.c), right after the chosen-ability foes-fainted block. `battler` is
// the attacker (gBattlerAttacker); `move` is the move it used. Re-entrant exactly like
// TryActivateInnateOnHitEffects: *index is the per-battler resume cursor, firing one effect per
// call and returning TRUE, or FALSE once the list is exhausted. Delegates to the upstream
// ABILITYEFFECT_MOVE_END_FOES_FAINTED case so the steal / script / pop-up match the real ability.
bool32 TryActivateInnateOnHitAttackerEffects(enum BattlerId battler, u32 *index, enum Move move);
bool32 TryInnateToxicChain(enum BattlerId battlerDef);

// on-damage innate driver. Fires `battler`'s active, scripted on-damage innates — today only
// Berserk (raises Sp. Atk +1 when an attack drops the holder's HP to 1/2 or less). Hooked from
// MOVEEND_COLOR_CHANGE_INNATE in the move-end loop (src/battle_move_resolution.c), right after the
// chosen-ability color-change block, which the caller iterates over every damaged battler. Re-entrant
// exactly like TryActivateInnateOnHitEffects: *index is the per-battler resume cursor, firing one
// effect per call and returning TRUE, or FALSE once the list is exhausted. Delegates to the upstream
// ABILITYEFFECT_COLOR_CHANGE case so the stat change / script / pop-up match the real ability.
bool32 TryActivateInnateOnDamageEffects(enum BattlerId battler, u32 *index);

// switch-in innate driver. Fires `battler`'s active, scripted switch-in innates — Intimidate
// (lowers every opposing battler's Attack by 1 stage), the Anticipation / Forewarn / Frisk information
// reveals, Download / Supersweet Syrup (switch-in stat changes), Unnerve (denies foes their Berries) and
// Hospitality (heals the ally in doubles). Hooked from three switch-in phases (src/battle_switch_in.c),
// each right after its chosen-ability counterpart; `abilityEffect` selects which phase this call handles,
// so each innate fires at the same point the real ability would. `shouldTrigger` mirrors the
// chosen-ability call's switch-in gate. Re-entrant: *index is the per-battler resume cursor into the
// innate list — fires one effect per call (leaving *index past it) and returns TRUE, or returns FALSE once
// the list is exhausted, so a battler with several switch-in innates for one phase fires them across
// passes. Delegates to the upstream switch-in case for `abilityEffect` so the stat change / heal / script
// / pop-up match the real ability.
bool32 TryActivateInnateSwitchInEffects(enum BattlerId battler, u32 *index, bool32 shouldTrigger, enum AbilityEffect abilityEffect);

// innate-aware ability names in battle text. Rewrites the per-battler ability snapshot the
// {B_ATK_ABILITY} / {B_DEF_ABILITY} / {B_SCR_ACTIVE_ABILITY} / {B_EFF_ABILITY} placeholders read
// (stringInfo->abilities[], filled from gBattleMons[].ability) so that a battler whose *innate* is
// the ability currently being processed (gLastUsedAbility) is named by that innate instead of by
// its chosen ability. Hooked from BtlController_EmitPrintString / EmitPrintSelectionString
// (src/battle_controllers.c) right after the snapshot is taken. `abilities` is an array of
// MAX_BATTLERS_COUNT entries. No-op when the feature is off. See the definition in
// src/fork/innate_abilities.c for why gLastUsedAbility (and not abilityPopupOverwrite) is the signal.
void ApplyInnateMessageAbilities(enum Ability *abilities);

// The innate companion to upstream's IsAbilityOnSide() — returns holder id + 1, or 0.
// Callers pair the two: `IsAbilityOnSide(b, A) || IsInnateOnSide(b, A)`.
u32 IsInnateOnSide(enum BattlerId battler, enum Ability ability);

// The specific trapping ability (chosen or innate) `trapper` is holding `battler` with, or
// ABILITY_NONE. Returning the ability rather than a bool lets the "prevents escape" message and the
// can't-switch party menu name the real trapper even when an innate holder's chosen ability differs.
enum Ability GetBattlerEscapePreventionAbility(enum BattlerId battler, enum BattlerId trapper);

// The innate predicates, moved here from include/battle_util.h with their
// definitions (src/fork/innate_abilities.c).
// FEATURE_INNATE_ABILITIES. TRUE if `battler`'s species declares `ability` as an
// innate AND it is currently active (same suppression gates as the chosen slot). Unlike
// BattlerHasAbility(), this does NOT also match the chosen ability — use it at innate-only
// effect sites that must not credit (or leak) the chosen slot, e.g. GetBattleMovePriority's
// innate Prankster check. No-op (FALSE) when the feature flag is off. See src/battle_util.c.
bool32 IsInnateActive(enum BattlerId battler, enum Ability ability);
bool32 IsInnateActiveIgnoreMoldBreaker(enum BattlerId battler, enum Ability ability);
// FEATURE_INNATE_ABILITIES. "Does this battler have ability X?" trait
// predicate: TRUE for the primary (chosen) ability or an active innate. Use this
// for trait checks; keep GetBattlerAbility() for identity/copy/swap/display.
bool32 BattlerHasAbility(enum BattlerId battler, enum Ability ability);
// FEATURE_INNATE_ABILITIES. Innate-aware drop-in for IsAbilityAndRecord: TRUE if the chosen
// ability matches (recorded, exactly as upstream) OR an active innate matches (NOT recorded — the
// chosen slot stays the mon's identity). Used at chip-damage / indirect-damage gates so an innate
// holder is spared like the real ability (e.g. Magic Guard's many end-turn/hazard/recoil sites).
bool32 IsAbilityOrInnateAndRecord(enum BattlerId battler, enum Ability battlerAbility, enum Ability abilityToCheck);
bool32 IsBattlerGroundedForBenefit(enum BattlerId battler, enum Ability ability, enum HoldEffect holdEffect); // Grounded, or floating only by an innate Levitate (terrain / Toxic Spikes boon)

// Kept `static inline` in the header rather than in a .c, because both the damage
// calc (src/battle_util.c) and the deterministic accuracy/PP code (src/fork/
// deterministic_moves.c) call it on hot paths and must both inline it.
// Innate Unaware is a *pure boon* (FEATURE_INNATE_ABILITIES), NOT a 1:1 real
// Unaware. A real Unaware blanks the foe's stat stage in *both* directions, which can
// hurt: ignoring a foe's Attack/Defense/evasion/accuracy *drop* makes the holder take
// more damage / deal less / be easier to hit than it otherwise would. At every Unaware
// site the holder benefits from the *lower* stage, so an innate Unaware mimics the
// ignore only for the favorable half — it caps a stage at default when it's a *boost*,
// but leaves a *drop* in place. So an innate-Unaware mon ignores the foe's boosts yet
// still reaps the foe's self-inflicted drops; a real Unaware forgoes the latter. Returns
// the boon-adjusted stage. (See fork-docs/INNATE_ABILITIES.md "innates are pure boons".)
static inline s32 InnateUnawareBoonStage(enum BattlerId battler, s32 stage)
{
    if (stage > DEFAULT_STAT_STAGE && IsInnateActive(battler, ABILITY_UNAWARE))
        return DEFAULT_STAT_STAGE;
    return stage;
}

// MOVEEND innate handlers and AI innate reads (see the matching .c).
bool32 MoveEndDamagedEffectsInnate(enum BattlerId battlerDef, enum Move move);
enum MoveEndResult MoveEndAbilityEffectFoesFaintedInnate(struct BattleCalcValues *cv);
enum MoveEndResult MoveEndColorChangeInnate(struct BattleCalcValues *cv);
void RedirectSheerForceSkipToInnates(void);
bool32 AI_IsInnateOnSide(enum BattlerId battlerId, enum Ability ability);
bool32 IsMoxieTypeInnateActive(u32 battler); // innate-aware Moxie / Chilling Neigh / Grim Neigh

// Innate Protosynthesis / Quark Drive (reserved to the Paradox mons -- see the matching .c).
enum Ability GetInnateParadoxAbility(enum BattlerId battler, enum Ability chosenAbility);
enum Ability GetBattlerParadoxAbility(enum BattlerId battler, enum Ability chosenAbility);
bool32 TryActivateInnateParadoxOnField(enum BattlerId battler, enum Ability paradoxAbility);

#endif // GUARD_INNATE_ABILITIES_H
