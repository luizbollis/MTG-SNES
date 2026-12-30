/*
 * MTG_SNES — Fase 2: API Publica do Motor de Regras (Forge-Lite)
 */
#ifndef MTG_GAME_STATE_H
#define MTG_GAME_STATE_H

#include "mtg_types.h"

/* =========================================================================
 * Utilitarios, PRNG e Zonas (zones.c)
 * ========================================================================= */
u16  mtgRngNext(GameState *g);
void mtgLogEvent(GameState *g, u8 kind, u8 player, u8 arg1, u8 arg2);

void mtgInitGame(GameState *g, u16 seed);
u8   mtgAddCardToZone(GameState *g, u16 def_id, u8 owner, u8 zone);
u8   mtgCreateToken(GameState *g, u8 controller, u8 color_mask, u8 power, u8 toughness);
void mtgShuffleLibrary(GameState *g, u8 player);
void mtgMoveZone(GameState *g, u8 card_idx, u8 dst_zone);
void mtgMoveToTopOfLibrary(GameState *g, u8 card_idx);
void mtgMoveToBottomOfLibrary(GameState *g, u8 card_idx);
u8   mtgDrawCard(GameState *g, u8 player);
void mtgDrawCards(GameState *g, u8 player, u8 count);
u8   mtgDiscardCard(GameState *g, u8 player, u8 card_idx);
u8   mtgDiscardRandom(GameState *g, u8 player);
void mtgScryTop(GameState *g, u8 player, u8 put_on_bottom);
u8   mtgStartMatch(GameState *g, u8 starting_player);

const CardDef *mtgGetCardDef(const CardInst *ci);
u8   mtgHasProtectionFromColor(const CardInst *ci, u8 src_color_mask);

/* =========================================================================
 * Mana & Auto-Tapper (mana.c)
 * ========================================================================= */
void mtgManaEmptyPool(GameState *g, u8 player);
void mtgManaAdd(GameState *g, u8 player, u8 color_idx, u8 amount);
u8   mtgManaTotal(const ManaPool *pool);
void mtgManaCostFromDef(const CardDef *def, u8 x_value, ManaCost *out);
u8   mtgManaCanPay(const ManaPool *pool, const ManaCost *cost);
u8   mtgManaPay(ManaPool *pool, const ManaCost *cost);

u8   mtgCanTapForMana(const GameState *g, u8 player, u8 card_idx);
u8   mtgTapForMana(GameState *g, u8 player, u8 card_idx, u8 chosen_color_mask);
u8   mtgAutoTapForCost(GameState *g, u8 player, const ManaCost *cost);

/* =========================================================================
 * Layers & State-Based Actions (layers.c)
 * ========================================================================= */
void mtgRecalcLayers(GameState *g);
u8   mtgCheckSBAs(GameState *g);

/* =========================================================================
 * The Stack, Casting, Abilities & Forge-Lite VM (stack.c)
 * ========================================================================= */
u8   mtgIsValidTarget(const GameState *g, u8 controller, u8 src_color_mask,
                      u8 filter, u8 tgt_kind, u16 tgt_id);
u8   mtgPlayLand(GameState *g, u8 player, u8 card_idx);
u8   mtgCanCastSpell(const GameState *g, u8 player, u8 card_idx,
                     u8 tgt_kind, u16 tgt_id, u8 x_value);
u8   mtgCastSpell(GameState *g, u8 player, u8 card_idx,
                  u8 tgt_kind, u16 tgt_id, u8 x_value);
u8   mtgActivateAbility(GameState *g, u8 player, u8 card_idx,
                        u8 tgt_kind, u16 tgt_id);
u8   mtgPassPriority(GameState *g);
void mtgResolveAllStack(GameState *g);

/* =========================================================================
 * Combate Completo (combat.c)
 * ========================================================================= */
void mtgCombatClear(GameState *g);
u8   mtgCanAttack(const GameState *g, u8 player, u8 card_idx);
u8   mtgDeclareAttacker(GameState *g, u8 player, u8 card_idx);
u8   mtgCanBlock(const GameState *g, u8 blocker_idx, u8 attacker_idx);
u8   mtgDeclareBlocker(GameState *g, u8 player, u8 blocker_idx, u8 attacker_idx);
void mtgResolveCombatDamage(GameState *g, u8 first_strike_step);
void mtgDealDamageToCard(GameState *g, u8 src_card_idx, u8 src_color_mask,
                         u8 src_controller, u16 src_keywords,
                         u8 dst_card_idx, u8 amount);
void mtgDealDamageToPlayer(GameState *g, u8 src_card_idx, u8 src_controller,
                           u16 src_keywords, u8 dst_player, u8 amount,
                           u8 is_combat);

/* =========================================================================
 * Maquina de Turnos (turn.c)
 * ========================================================================= */
void mtgEnterPhase(GameState *g, u8 new_phase);
void mtgAdvancePhase(GameState *g);
void mtgAdvanceToPhase(GameState *g, u8 target_phase);
void mtgEndTurn(GameState *g);

#endif /* MTG_GAME_STATE_H */
