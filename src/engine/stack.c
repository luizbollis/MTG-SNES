/*
 * MTG_SNES — Fase 2: The Stack (LIFO), Validacao de Alvos e VM Forge-Lite
 */
#include "game_state.h"

static u8 isSorceryTiming(const GameState *g, u8 player)
{
    if (g->active_player != player)
        return 0;
    if (g->phase != PHASE_MAIN1 && g->phase != PHASE_MAIN2)
        return 0;
    if (g->stack_count != 0)
        return 0;
    return 1;
}

static u8 getSpellTargetFilter(const CardDef *def)
{
    u8 op;
    if (!def)
        return TGT_NONE;

    if (def->type_mask & TYPE_AURA)
        return TGT_CREATURE;

    if (!(def->type_mask & (TYPE_INSTANT | TYPE_SORCERY)))
        return TGT_NONE;

    op = card_bytecode[def->bc_offset];
    switch (op)
    {
        case OP_DEAL_DAMAGE:
        case OP_DRAIN:
        case OP_DESTROY:
        case OP_EXILE:
        case OP_PUMP:
        case OP_COUNTER:
        case OP_BOUNCE:
        case OP_DISCARD:
            return card_bytecode[def->bc_offset + 1];
        case OP_DRAW_LOSELIFE:
            return TGT_PLAYER;
        default:
            return TGT_NONE;
    }
}

static s8 findStackIndexByUid(const GameState *g, u16 uid)
{
    u8 i;
    for (i = 0; i < g->stack_count; i++)
    {
        if (g->stack[i].uid == uid)
            return (s8)i;
    }
    return -1;
}

u8 mtgIsValidTarget(const GameState *g, u8 controller, u8 src_color_mask,
                    u8 filter, u8 tgt_kind, u16 tgt_id)
{
    const CardInst *ci;
    s8 sidx;

    if (filter == TGT_NONE)
        return 1;

    if (filter == TGT_SPELL)
    {
        if (tgt_kind != TGT_KIND_STACK)
            return 0;
        sidx = findStackIndexByUid(g, tgt_id);
        if (sidx < 0)
            return 0;
        return (g->stack[sidx].kind == STACK_SPELL) ? 1 : 0;
    }

    if (filter == TGT_PLAYER)
        return (tgt_kind == TGT_KIND_PLAYER && tgt_id < MAX_PLAYERS) ? 1 : 0;

    if (filter == TGT_OPPONENT)
        return (tgt_kind == TGT_KIND_PLAYER && tgt_id < MAX_PLAYERS && tgt_id != controller) ? 1 : 0;

    if (filter == TGT_ANY && tgt_kind == TGT_KIND_PLAYER)
        return (tgt_id < MAX_PLAYERS) ? 1 : 0;

    if (tgt_kind != TGT_KIND_CARD || tgt_id >= g->card_count)
        return 0;

    ci = &g->cards[tgt_id];
    if (ci->zone != ZONE_BATTLEFIELD)
        return 0;

    /* Hexproof: oponente nao pode dar alvo */
    if ((ci->eff_keywords & KW_HEXPROOF) && ci->controller != controller)
        return 0;

    /* Protection (DEBT - Target): nao pode ser alvo de fonte daquela cor */
    if (mtgHasProtectionFromColor(ci, src_color_mask))
        return 0;

    switch (filter)
    {
        case TGT_ANY:
        case TGT_CREATURE:
            return (ci->eff_type_mask & TYPE_CREATURE) ? 1 : 0;
        case TGT_CREATURE_NONBLACK:
            return ((ci->eff_type_mask & TYPE_CREATURE) &&
                    !(ci->eff_color_mask & COL_B)) ? 1 : 0;
        case TGT_CREATURE_YOUCTRL:
            return ((ci->eff_type_mask & TYPE_CREATURE) &&
                    ci->controller == controller) ? 1 : 0;
        case TGT_PERMANENT:
            return 1;
        case TGT_ARTIFACT:
            return (ci->eff_type_mask & TYPE_ARTIFACT) ? 1 : 0;
        case TGT_ARTIFACT_ENCHANTMENT:
            return (ci->eff_type_mask & (TYPE_ARTIFACT | TYPE_ENCHANTMENT)) ? 1 : 0;
        default:
            return 0;
    }
}

u8 mtgPlayLand(GameState *g, u8 player, u8 card_idx)
{
    CardInst *ci;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (g->priority_player != player)
        return ACT_ERR_NOT_PRIORITY;
    if (!isSorceryTiming(g, player))
        return ACT_ERR_WRONG_PHASE;
    if (g->players[player].lands_played_turn >= 1)
        return ACT_ERR_LAND_LIMIT;
    if (card_idx >= g->card_count)
        return ACT_ERR_INVALID_CARD;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_HAND || ci->owner != player || !(ci->eff_type_mask & TYPE_LAND))
        return ACT_ERR_INVALID_CARD;

    g->players[player].lands_played_turn++;
    mtgMoveZone(g, card_idx, ZONE_BATTLEFIELD);
    g->passed_count = 0;
    mtgLogEvent(g, EV_PLAY_LAND, player, card_idx, 0);
    mtgCheckSBAs(g);
    return ACT_OK;
}

u8 mtgCanCastSpell(const GameState *g, u8 player, u8 card_idx,
                   u8 tgt_kind, u16 tgt_id, u8 x_value)
{
    const CardInst *ci;
    const CardDef  *def;
    u8 filter;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (g->priority_player != player)
        return ACT_ERR_NOT_PRIORITY;
    if (g->stack_count >= MAX_STACK)
        return ACT_ERR_STACK_FULL;
    if (card_idx >= g->card_count)
        return ACT_ERR_INVALID_CARD;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_HAND || ci->owner != player)
        return ACT_ERR_INVALID_CARD;
    if (ci->eff_type_mask & TYPE_LAND)
        return ACT_ERR_INVALID_CARD;

    def = mtgGetCardDef(ci);
    if (!def)
        return ACT_ERR_INVALID_CARD;

    if (!(def->type_mask & TYPE_INSTANT) && !isSorceryTiming(g, player))
        return ACT_ERR_WRONG_PHASE;

    filter = getSpellTargetFilter(def);
    if (filter != TGT_NONE &&
        !mtgIsValidTarget(g, player, def->color_mask, filter, tgt_kind, tgt_id))
        return ACT_ERR_INVALID_TARGET;

    (void)x_value;
    return ACT_OK;
}

u8 mtgCastSpell(GameState *g, u8 player, u8 card_idx,
                u8 tgt_kind, u16 tgt_id, u8 x_value)
{
    const CardDef *def;
    ManaCost cost;
    StackItem *si;
    u8 err;

    err = mtgCanCastSpell(g, player, card_idx, tgt_kind, tgt_id, x_value);
    if (err != ACT_OK)
        return err;

    def = mtgGetCardDef(&g->cards[card_idx]);
    mtgManaCostFromDef(def, x_value, &cost);

    if (!mtgAutoTapForCost(g, player, &cost))
        return ACT_ERR_NO_MANA;
    if (!mtgManaPay(&g->players[player].pool, &cost))
        return ACT_ERR_NO_MANA;

    mtgMoveZone(g, card_idx, ZONE_STACK);

    si = &g->stack[g->stack_count++];
    si->uid          = g->next_stack_uid++;
    si->kind         = STACK_SPELL;
    si->controller   = player;
    si->card_idx     = card_idx;
    si->tgt_kind     = tgt_kind;
    si->tgt_id       = tgt_id;
    si->x_value      = x_value;
    si->bc_offset    = def->bc_offset;
    si->trigger_kind = 0;

    /* Regra 117.3c: jogador que conjurou retem prioridade; contagem de passes zera */
    g->priority_player = player;
    g->passed_count    = 0;

    mtgLogEvent(g, EV_CAST_SPELL, player, card_idx, (u8)si->uid);
    return ACT_OK;
}

u8 mtgActivateAbility(GameState *g, u8 player, u8 card_idx,
                      u8 tgt_kind, u16 tgt_id)
{
    const CardInst *ci;
    const CardDef  *def;
    ManaCost cost;
    StackItem *si;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (g->priority_player != player)
        return ACT_ERR_NOT_PRIORITY;
    if (g->stack_count >= MAX_STACK)
        return ACT_ERR_STACK_FULL;
    if (card_idx >= g->card_count)
        return ACT_ERR_INVALID_CARD;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_BATTLEFIELD || ci->controller != player)
        return ACT_ERR_INVALID_CARD;

    def = mtgGetCardDef(ci);
    if (!def || !(def->act_cost & ACT_COST_R))
        return ACT_ERR_NO_ABILITY;

    /* Exemplo: Shivan Dragon {R}: +1/+0 until end of turn */
    cost.generic = 0;
    cost.w = 0; cost.u = 0; cost.b = 0; cost.r = 1; cost.g = 0;

    if (!mtgAutoTapForCost(g, player, &cost))
        return ACT_ERR_NO_MANA;
    if (!mtgManaPay(&g->players[player].pool, &cost))
        return ACT_ERR_NO_MANA;

    si = &g->stack[g->stack_count++];
    si->uid          = g->next_stack_uid++;
    si->kind         = STACK_ABILITY;
    si->controller   = player;
    si->card_idx     = card_idx;
    si->tgt_kind     = tgt_kind;
    si->tgt_id       = tgt_id;
    si->x_value      = 0;
    si->bc_offset    = def->bc_offset;
    si->trigger_kind = 0;

    g->priority_player = player;
    g->passed_count    = 0;
    return ACT_OK;
}

static void executeBytecode(GameState *g, const StackItem *item, const CardDef *def)
{
    u16 pc = item->bc_offset;
    u8  src_col = def ? def->color_mask : 0;
    u8  i;

    while (pc < CARD_BYTECODE_SIZE)
    {
        u8 op = card_bytecode[pc++];
        if (op == OP_END)
            break;

        switch (op)
        {
            case OP_ADD_MANA:
            {
                u8 mask = card_bytecode[pc++];
                u8 amt  = card_bytecode[pc++];
                if (mask & COL_W) mtgManaAdd(g, item->controller, MANA_W, amt);
                else if (mask & COL_U) mtgManaAdd(g, item->controller, MANA_U, amt);
                else if (mask & COL_B) mtgManaAdd(g, item->controller, MANA_B, amt);
                else if (mask & COL_R) mtgManaAdd(g, item->controller, MANA_R, amt);
                else if (mask & COL_G) mtgManaAdd(g, item->controller, MANA_G, amt);
                break;
            }
            case OP_DEAL_DAMAGE:
            {
                u8 flt = card_bytecode[pc++];
                u8 dmg = card_bytecode[pc++];
                (void)flt;
                if (dmg == 0xFF)
                    dmg = item->x_value;

                if (item->tgt_kind == TGT_KIND_PLAYER && item->tgt_id < MAX_PLAYERS)
                {
                    mtgDealDamageToPlayer(g, item->card_idx, item->controller, 0,
                                          (u8)item->tgt_id, dmg, 0);
                }
                else if (item->tgt_kind == TGT_KIND_CARD && item->tgt_id < g->card_count)
                {
                    mtgDealDamageToCard(g, item->card_idx, src_col, item->controller, 0,
                                        (u8)item->tgt_id, dmg);
                }
                break;
            }
            case OP_DAMAGE_ALL:
            {
                u8 flt = card_bytecode[pc++];
                u8 dmg = card_bytecode[pc++];
                (void)flt;
                for (i = 0; i < g->card_count; i++)
                {
                    if (g->cards[i].zone == ZONE_BATTLEFIELD &&
                        (g->cards[i].eff_type_mask & TYPE_CREATURE))
                    {
                        mtgDealDamageToCard(g, item->card_idx, src_col, item->controller, 0,
                                            i, dmg);
                    }
                }
                break;
            }
            case OP_DESTROY:
            {
                u8 flt = card_bytecode[pc++];
                (void)flt;
                if (item->tgt_kind == TGT_KIND_CARD && item->tgt_id < g->card_count)
                {
                    CardInst *t = &g->cards[item->tgt_id];
                    if (t->zone == ZONE_BATTLEFIELD)
                    {
                        mtgLogEvent(g, EV_DESTROY, t->owner, (u8)item->tgt_id, 0);
                        mtgMoveZone(g, (u8)item->tgt_id, ZONE_GRAVEYARD);
                    }
                }
                break;
            }
            case OP_DESTROY_ALL:
            {
                u8 flt = card_bytecode[pc++];
                (void)flt;
                for (i = 0; i < g->card_count; i++)
                {
                    if (g->cards[i].zone == ZONE_BATTLEFIELD &&
                        (g->cards[i].eff_type_mask & TYPE_CREATURE))
                    {
                        mtgLogEvent(g, EV_DESTROY, g->cards[i].owner, i, 0);
                        mtgMoveZone(g, i, ZONE_GRAVEYARD);
                    }
                }
                break;
            }
            case OP_EXILE:
            {
                u8 flt   = card_bytecode[pc++];
                u8 extra = card_bytecode[pc++];
                (void)flt;
                if (item->tgt_kind == TGT_KIND_CARD && item->tgt_id < g->card_count)
                {
                    CardInst *t = &g->cards[item->tgt_id];
                    if (t->zone == ZONE_BATTLEFIELD)
                    {
                        s8 pwr = t->eff_power;
                        u8 ctrl = t->controller;
                        mtgLogEvent(g, EV_EXILE, t->owner, (u8)item->tgt_id, 0);
                        mtgMoveZone(g, (u8)item->tgt_id, ZONE_EXILE);
                        if (extra == 1 && pwr > 0)
                        {
                            g->players[ctrl].life = (s16)(g->players[ctrl].life + pwr);
                            mtgLogEvent(g, EV_LIFE_CHANGE, ctrl, (u8)pwr, 1);
                        }
                    }
                }
                break;
            }
            case OP_DRAW:
            {
                u8 num = card_bytecode[pc++];
                mtgDrawCards(g, item->controller, num);
                break;
            }
            case OP_DRAW_LOSELIFE:
            {
                u8 num  = card_bytecode[pc++];
                u8 lose = card_bytecode[pc++];
                u8 tgt_p = (item->tgt_kind == TGT_KIND_PLAYER && item->tgt_id < MAX_PLAYERS)
                           ? (u8)item->tgt_id : item->controller;
                mtgDrawCards(g, tgt_p, num);
                g->players[tgt_p].life = (s16)(g->players[tgt_p].life - lose);
                mtgLogEvent(g, EV_LIFE_CHANGE, tgt_p, lose, 0);
                break;
            }
            case OP_GAIN_LIFE:
            {
                u8 amt = card_bytecode[pc++];
                u8 tgt_p = (item->tgt_kind == TGT_KIND_PLAYER && item->tgt_id < MAX_PLAYERS)
                           ? (u8)item->tgt_id : item->controller;
                g->players[tgt_p].life = (s16)(g->players[tgt_p].life + amt);
                mtgLogEvent(g, EV_LIFE_CHANGE, tgt_p, amt, 1);
                break;
            }
            case OP_PUMP:
            {
                u8 flt   = card_bytecode[pc++];
                s8 att   = (s8)card_bytecode[pc++];
                s8 tgh   = (s8)card_bytecode[pc++];
                u8 kw_lo = card_bytecode[pc++];
                u8 target_idx = (flt == TGT_NONE) ? item->card_idx : (u8)item->tgt_id;

                if (target_idx < g->card_count &&
                    g->cards[target_idx].zone == ZONE_BATTLEFIELD)
                {
                    CardInst *t = &g->cards[target_idx];
                    t->temp_pow_mod = (s8)(t->temp_pow_mod + att);
                    t->temp_tgh_mod = (s8)(t->temp_tgh_mod + tgh);
                    t->granted_keywords = (u16)(t->granted_keywords | (u16)kw_lo);
                    mtgRecalcLayers(g);
                }
                break;
            }
            case OP_PUMP_ALL:
            {
                u8 flt   = card_bytecode[pc++];
                s8 att   = (s8)card_bytecode[pc++];
                s8 tgh   = (s8)card_bytecode[pc++];
                u8 kw_lo = card_bytecode[pc++];
                for (i = 0; i < g->card_count; i++)
                {
                    CardInst *c = &g->cards[i];
                    if (c->zone != ZONE_BATTLEFIELD || !(c->eff_type_mask & TYPE_CREATURE))
                        continue;
                    if (flt == TGT_CREATURE_YOUCTRL && c->controller != item->controller)
                        continue;
                    c->temp_pow_mod = (s8)(c->temp_pow_mod + att);
                    c->temp_tgh_mod = (s8)(c->temp_tgh_mod + tgh);
                    c->granted_keywords = (u16)(c->granted_keywords | (u16)kw_lo);
                }
                mtgRecalcLayers(g);
                break;
            }
            case OP_COUNTER:
            {
                u8 flt = card_bytecode[pc++];
                s8 sidx;
                (void)flt;
                sidx = findStackIndexByUid(g, item->tgt_id);
                if (sidx >= 0)
                {
                    u8 c_idx = g->stack[sidx].card_idx;
                    u8 c_kind = g->stack[sidx].kind;
                    u8 j;
                    for (j = (u8)sidx; j + 1 < g->stack_count; j++)
                        g->stack[j] = g->stack[j + 1];
                    g->stack_count--;
                    if (c_kind == STACK_SPELL && c_idx < g->card_count)
                        mtgMoveZone(g, c_idx, ZONE_GRAVEYARD);
                    mtgLogEvent(g, EV_COUNTERED, item->controller, c_idx, 0);
                }
                break;
            }
            case OP_BOUNCE:
            {
                u8 flt = card_bytecode[pc++];
                (void)flt;
                if (item->tgt_kind == TGT_KIND_CARD && item->tgt_id < g->card_count &&
                    g->cards[item->tgt_id].zone == ZONE_BATTLEFIELD)
                {
                    mtgMoveZone(g, (u8)item->tgt_id, ZONE_HAND);
                }
                break;
            }
            case OP_DISCARD:
            {
                u8 flt = card_bytecode[pc++];
                u8 num = card_bytecode[pc++];
                u8 tgt_p = (item->tgt_kind == TGT_KIND_PLAYER && item->tgt_id < MAX_PLAYERS)
                           ? (u8)item->tgt_id : (u8)(1 - item->controller);
                ZoneList *hand = &g->players[tgt_p].zones[ZONE_HAND];
                u8 d;
                (void)flt;
                /* num == 1 (Duress): descarta nao-criatura/nao-terreno; num >= 2 (Mind Rot): descarta qualquer carta */
                for (d = 0; d < num && hand->count > 0; d++)
                {
                    u8 found = CARD_NONE;
                    if (num == 1)
                    {
                        for (i = 0; i < hand->count; i++)
                        {
                            u8 hidx = hand->cards[i];
                            u8 tm = g->cards[hidx].eff_type_mask;
                            if (!(tm & (TYPE_CREATURE | TYPE_LAND)))
                            {
                                found = hidx;
                                break;
                            }
                        }
                    }
                    else
                    {
                        found = hand->cards[hand->count - 1];
                    }
                    if (found != CARD_NONE)
                        mtgDiscardCard(g, tgt_p, found);
                }
                break;
            }
            case OP_TOKEN:
            {
                u8 cnt = card_bytecode[pc++];
                u8 pwr = card_bytecode[pc++];
                u8 tgh = card_bytecode[pc++];
                u8 tok_col = src_col ? src_col : COL_W;
                for (i = 0; i < cnt; i++)
                    mtgCreateToken(g, item->controller, tok_col, pwr, tgh);
                break;
            }
            case OP_DRAIN:
            {
                u8 flt  = card_bytecode[pc++];
                u8 dmg  = card_bytecode[pc++];
                u8 gain = card_bytecode[pc++];
                (void)flt;
                if (item->tgt_kind == TGT_KIND_PLAYER && item->tgt_id < MAX_PLAYERS)
                {
                    mtgDealDamageToPlayer(g, item->card_idx, item->controller, 0,
                                          (u8)item->tgt_id, dmg, 0);
                }
                else if (item->tgt_kind == TGT_KIND_CARD && item->tgt_id < g->card_count)
                {
                    mtgDealDamageToCard(g, item->card_idx, src_col, item->controller, 0,
                                        (u8)item->tgt_id, dmg);
                }
                g->players[item->controller].life = (s16)(g->players[item->controller].life + gain);
                mtgLogEvent(g, EV_LIFE_CHANGE, item->controller, gain, 1);
                break;
            }
            case OP_RAMP_LAND:
            {
                u8 cnt = card_bytecode[pc++];
                ZoneList *lib = &g->players[item->controller].zones[ZONE_LIBRARY];
                u8 r;
                for (r = 0; r < cnt; r++)
                {
                    u8 found = CARD_NONE;
                    for (i = 0; i < lib->count; i++)
                    {
                        u8 lidx = lib->cards[i];
                        if ((g->cards[lidx].eff_type_mask & (TYPE_LAND | TYPE_BASIC)) ==
                            (TYPE_LAND | TYPE_BASIC))
                        {
                            found = lidx;
                            break;
                        }
                    }
                    if (found != CARD_NONE)
                    {
                        mtgMoveZone(g, found, ZONE_BATTLEFIELD);
                        g->cards[found].tapped = 1;
                    }
                }
                mtgShuffleLibrary(g, item->controller);
                break;
            }
            case OP_SCRY_DRAW:
            {
                u8 scry_n = card_bytecode[pc++];
                u8 draw_n = card_bytecode[pc++];
                (void)scry_n;
                mtgDrawCards(g, item->controller, draw_n);
                break;
            }
            default:
                return;
        }
    }
}

static void resolveTopOfStack(GameState *g)
{
    StackItem item;
    CardInst *ci;
    const CardDef *def;
    u8 filter;

    if (g->stack_count == 0)
        return;

    item = g->stack[--g->stack_count];

    if (item.kind == STACK_SPELL)
    {
        ci  = &g->cards[item.card_idx];
        def = mtgGetCardDef(ci);
        filter = getSpellTargetFilter(def);

        /* Regra 608.2b: se todos os alvos tornaram-se ilegais, a magica fizzle! */
        if (filter != TGT_NONE &&
            !mtgIsValidTarget(g, item.controller, def ? def->color_mask : 0,
                              filter, item.tgt_kind, item.tgt_id))
        {
            mtgLogEvent(g, EV_FIZZLE, item.controller, item.card_idx, 0);
            mtgMoveZone(g, item.card_idx, ZONE_GRAVEYARD);
            mtgCheckSBAs(g);
            return;
        }

        if (def && (def->type_mask & (TYPE_CREATURE | TYPE_ENCHANTMENT | TYPE_ARTIFACT)))
        {
            ci->controller = item.controller;
            if (def->type_mask & TYPE_AURA)
            {
                u8 tgt_idx = (u8)item.tgt_id;
                u8 prev_ctrl = g->cards[tgt_idx].controller;
                ci->attached_to = tgt_idx;
                mtgMoveZone(g, item.card_idx, ZONE_BATTLEFIELD);
                if (card_bytecode[def->bc_offset] == OP_AURA_CONTROL &&
                    prev_ctrl != item.controller)
                {
                    g->cards[tgt_idx].summoning_sick = 1;
                }
            }
            else
            {
                mtgMoveZone(g, item.card_idx, ZONE_BATTLEFIELD);
            }
            mtgLogEvent(g, EV_RESOLVE, item.controller, item.card_idx, 0);
            mtgCheckSBAs(g);
            return;
        }

        /* Instant ou Sorcery */
        executeBytecode(g, &item, def);
        if (ci->zone == ZONE_STACK)
            mtgMoveZone(g, item.card_idx, ZONE_GRAVEYARD);
        mtgLogEvent(g, EV_RESOLVE, item.controller, item.card_idx, 0);
        mtgCheckSBAs(g);
    }
    else if (item.kind == STACK_ABILITY)
    {
        def = (item.card_idx < g->card_count) ? mtgGetCardDef(&g->cards[item.card_idx]) : (const CardDef *)0;
        executeBytecode(g, &item, def);
        mtgLogEvent(g, EV_RESOLVE, item.controller, item.card_idx, 1);
        mtgCheckSBAs(g);
    }
}

u8 mtgPassPriority(GameState *g)
{
    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;

    g->passed_count++;
    if (g->passed_count >= 2)
    {
        g->passed_count = 0;
        if (g->stack_count > 0)
        {
            resolveTopOfStack(g);
            g->priority_player = g->active_player;
        }
        else
        {
            mtgAdvancePhase(g);
        }
    }
    else
    {
        g->priority_player = (u8)(1 - g->priority_player);
    }
    return ACT_OK;
}

void mtgResolveAllStack(GameState *g)
{
    while (g->stack_count > 0 && g->result == RESULT_ONGOING)
    {
        resolveTopOfStack(g);
        g->priority_player = g->active_player;
        g->passed_count    = 0;
    }
}
