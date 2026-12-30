/*
 * MTG_SNES — Fase 2: Combate Completo (Flying/Reach, First Strike, Deathtouch,
 * Trample, Vigilance, Lifelink, Haste, Protection, Multiplos Bloqueadores e Triggers)
 */
#include "game_state.h"

void mtgCombatClear(GameState *g)
{
    u8 i;
    for (i = 0; i < g->card_count; i++)
    {
        g->cards[i].attacking = 0;
        g->cards[i].blocking  = 0;
    }
    g->combat.attacker_count   = 0;
    g->combat.blocker_count    = 0;
    g->combat.any_first_strike = 0;
}

void mtgDealDamageToCard(GameState *g, u8 src_card_idx, u8 src_color_mask,
                         u8 src_controller, u16 src_keywords,
                         u8 dst_card_idx, u8 amount)
{
    CardInst *dst;

    if (amount == 0 || dst_card_idx >= g->card_count)
        return;

    dst = &g->cards[dst_card_idx];
    if (dst->zone != ZONE_BATTLEFIELD || !(dst->eff_type_mask & TYPE_CREATURE))
        return;

    /* Protection (DEBT - Damage): dano daquela cor eh prevenido a 0 */
    if (mtgHasProtectionFromColor(dst, src_color_mask))
        return;

    dst->damage_marked = (u8)(dst->damage_marked + amount);

    if (src_keywords & KW_DEATHTOUCH)
        dst->deathtouch_damaged = 1;

    if ((src_keywords & KW_LIFELINK) && src_controller < MAX_PLAYERS)
    {
        g->players[src_controller].life = (s16)(g->players[src_controller].life + amount);
        mtgLogEvent(g, EV_LIFE_CHANGE, src_controller, amount, 1);
    }

    if (src_card_idx < g->card_count)
    {
        const CardDef *sdef = mtgGetCardDef(&g->cards[src_card_idx]);
        if (sdef && (sdef->triggers & TRIG_DAMAGED_DIES_P1P1))
            dst->damaged_by_sengir = src_card_idx;
    }

    mtgLogEvent(g, EV_DAMAGE, dst->controller, dst_card_idx, amount);
}

void mtgDealDamageToPlayer(GameState *g, u8 src_card_idx, u8 src_controller,
                           u16 src_keywords, u8 dst_player, u8 amount,
                           u8 is_combat)
{
    if (amount == 0 || dst_player >= MAX_PLAYERS)
        return;

    g->players[dst_player].life = (s16)(g->players[dst_player].life - amount);
    mtgLogEvent(g, EV_DAMAGE, dst_player, 0xFF, amount);

    if ((src_keywords & KW_LIFELINK) && src_controller < MAX_PLAYERS)
    {
        g->players[src_controller].life = (s16)(g->players[src_controller].life + amount);
        mtgLogEvent(g, EV_LIFE_CHANGE, src_controller, amount, 1);
    }

    /* Trigger Hypnotic Specter: dano de combate ao oponente -> descarta carta aleatoria */
    if (is_combat && src_card_idx < g->card_count && dst_player != src_controller)
    {
        const CardDef *sdef = mtgGetCardDef(&g->cards[src_card_idx]);
        if (sdef && (sdef->triggers & TRIG_DMG_PLAYER_DISCARD))
            mtgDiscardRandom(g, dst_player);
    }
}

u8 mtgCanAttack(const GameState *g, u8 player, u8 card_idx)
{
    const CardInst *ci;

    if (g->result != RESULT_ONGOING)
        return 0;
    if (g->phase != PHASE_COMBAT_ATTACKERS || g->active_player != player)
        return 0;
    if (card_idx >= g->card_count)
        return 0;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_BATTLEFIELD || ci->controller != player)
        return 0;
    if (!(ci->eff_type_mask & TYPE_CREATURE))
        return 0;
    if (ci->tapped || ci->attacking || ci->cant_attack_block)
        return 0;
    if (ci->eff_keywords & KW_DEFENDER)
        return 0;
    if (ci->summoning_sick && !(ci->eff_keywords & KW_HASTE))
        return 0;

    return 1;
}

u8 mtgDeclareAttacker(GameState *g, u8 player, u8 card_idx)
{
    CardInst *ci;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (g->phase != PHASE_COMBAT_ATTACKERS || g->active_player != player)
        return ACT_ERR_WRONG_PHASE;
    if (g->combat.attacker_count >= MAX_ATTACKERS)
        return ACT_ERR_CANT_ATTACK;
    if (!mtgCanAttack(g, player, card_idx))
        return ACT_ERR_CANT_ATTACK;

    ci = &g->cards[card_idx];
    ci->attacking = 1;
    if (!(ci->eff_keywords & KW_VIGILANCE))
        ci->tapped = 1;

    g->combat.attackers[g->combat.attacker_count++] = card_idx;
    if (ci->eff_keywords & (KW_FIRST_STRIKE | KW_DOUBLE_STRIKE))
        g->combat.any_first_strike = 1;

    return ACT_OK;
}

u8 mtgCanBlock(const GameState *g, u8 blocker_idx, u8 attacker_idx)
{
    const CardInst *blk;
    const CardInst *att;
    u8 defender;

    if (g->result != RESULT_ONGOING || g->phase != PHASE_COMBAT_BLOCKERS)
        return 0;
    if (blocker_idx >= g->card_count || attacker_idx >= g->card_count)
        return 0;

    defender = (u8)(1 - g->active_player);
    blk = &g->cards[blocker_idx];
    att = &g->cards[attacker_idx];

    if (blk->zone != ZONE_BATTLEFIELD || blk->controller != defender)
        return 0;
    if (!(blk->eff_type_mask & TYPE_CREATURE))
        return 0;
    if (blk->tapped || blk->blocking || blk->cant_attack_block)
        return 0;

    if (att->zone != ZONE_BATTLEFIELD || !att->attacking)
        return 0;

    /* Flying: so pode ser bloqueada por Flying ou Reach */
    if ((att->eff_keywords & KW_FLYING) &&
        !(blk->eff_keywords & (KW_FLYING | KW_REACH)))
        return 0;

    /* Protection (DEBT - Block): nao pode ser bloqueada por criatura daquela cor */
    if (mtgHasProtectionFromColor(att, blk->eff_color_mask))
        return 0;

    return 1;
}

u8 mtgDeclareBlocker(GameState *g, u8 player, u8 blocker_idx, u8 attacker_idx)
{
    CardInst *blk;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (g->phase != PHASE_COMBAT_BLOCKERS || player != (u8)(1 - g->active_player))
        return ACT_ERR_WRONG_PHASE;
    if (g->combat.blocker_count >= MAX_BLOCKERS)
        return ACT_ERR_CANT_BLOCK;
    if (!mtgCanBlock(g, blocker_idx, attacker_idx))
        return ACT_ERR_CANT_BLOCK;

    blk = &g->cards[blocker_idx];
    blk->blocking = 1;

    g->combat.blockers[g->combat.blocker_count].attacker_idx = attacker_idx;
    g->combat.blockers[g->combat.blocker_count].blocker_idx  = blocker_idx;
    g->combat.blocker_count++;

    if (blk->eff_keywords & (KW_FIRST_STRIKE | KW_DOUBLE_STRIKE))
        g->combat.any_first_strike = 1;

    return ACT_OK;
}

static u8 participatesInDamageStep(const CardInst *ci, u8 first_strike_step)
{
    u8 has_fs = (ci->eff_keywords & (KW_FIRST_STRIKE | KW_DOUBLE_STRIKE)) ? 1 : 0;
    u8 has_ds = (ci->eff_keywords & KW_DOUBLE_STRIKE) ? 1 : 0;

    if (first_strike_step)
        return has_fs;
    return (!has_fs || has_ds) ? 1 : 0;
}

void mtgResolveCombatDamage(GameState *g, u8 first_strike_step)
{
    u8 a, b;
    u8 defender = (u8)(1 - g->active_player);

    for (a = 0; a < g->combat.attacker_count; a++)
    {
        u8 att_idx = g->combat.attackers[a];
        CardInst *att = &g->cards[att_idx];
        u8 was_blocked = 0;
        u8 live_blks[MAX_BLOCKERS];
        u8 live_cnt = 0;

        if (att->zone != ZONE_BATTLEFIELD || !att->attacking)
            continue;

        for (b = 0; b < g->combat.blocker_count; b++)
        {
            if (g->combat.blockers[b].attacker_idx == att_idx)
            {
                u8 bidx = g->combat.blockers[b].blocker_idx;
                was_blocked = 1;
                if (g->cards[bidx].zone == ZONE_BATTLEFIELD)
                    live_blks[live_cnt++] = bidx;
            }
        }

        /* 1. Dano causado pelo atacante */
        if (participatesInDamageStep(att, first_strike_step) && att->eff_power > 0)
        {
            u8 rem = (u8)att->eff_power;
            u8 has_trample = (att->eff_keywords & KW_TRAMPLE) ? 1 : 0;
            u8 has_dt      = (att->eff_keywords & KW_DEATHTOUCH) ? 1 : 0;

            if (!was_blocked)
            {
                mtgDealDamageToPlayer(g, att_idx, att->controller, att->eff_keywords,
                                      defender, rem, 1);
            }
            else
            {
                for (b = 0; b < live_cnt && rem > 0; b++)
                {
                    u8 bidx = live_blks[b];
                    CardInst *blk = &g->cards[bidx];
                    u8 lethal;
                    u8 assign;

                    if (has_dt)
                    {
                        lethal = 1;
                    }
                    else
                    {
                        s16 need = (s16)blk->eff_toughness - (s16)blk->damage_marked;
                        lethal = (need > 0) ? (u8)need : 0;
                    }

                    if (b + 1 == live_cnt && !has_trample)
                        assign = rem;
                    else
                        assign = (rem < lethal) ? rem : lethal;

                    if (assign > 0)
                    {
                        mtgDealDamageToCard(g, att_idx, att->eff_color_mask,
                                            att->controller, att->eff_keywords,
                                            bidx, assign);
                        rem = (u8)(rem - assign);
                    }
                }

                if (rem > 0 && has_trample)
                {
                    mtgDealDamageToPlayer(g, att_idx, att->controller, att->eff_keywords,
                                          defender, rem, 1);
                }
            }
        }

        /* 2. Dano causado pelos bloqueadores vivos ao atacante */
        for (b = 0; b < live_cnt; b++)
        {
            u8 bidx = live_blks[b];
            CardInst *blk = &g->cards[bidx];
            if (participatesInDamageStep(blk, first_strike_step) && blk->eff_power > 0)
            {
                mtgDealDamageToCard(g, bidx, blk->eff_color_mask,
                                    blk->controller, blk->eff_keywords,
                                    att_idx, (u8)blk->eff_power);
            }
        }
    }

    /* Aplica State-Based Actions ao fim do step de dano (mata bloqueadores/atacantes) */
    mtgCheckSBAs(g);
}
