/*
 * MTG_SNES — Fase 2: Sistema de Layers (Simplificado) & State-Based Actions (Regra 704)
 */
#include "game_state.h"

static void rebuildBattlefieldZoneLists(GameState *g)
{
    u8 p, i;
    for (p = 0; p < MAX_PLAYERS; p++)
        g->players[p].zones[ZONE_BATTLEFIELD].count = 0;

    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        if (ci->zone == ZONE_BATTLEFIELD && ci->controller < MAX_PLAYERS)
        {
            ZoneList *bf = &g->players[ci->controller].zones[ZONE_BATTLEFIELD];
            if (bf->count < MAX_ZONE_CARDS)
                bf->cards[bf->count++] = i;
        }
    }
}

void mtgRecalcLayers(GameState *g)
{
    u8 i, j;
    u8 ctrl_changed = 0;

    /* Layer 0: valores base a partir do CardDef (ou base_* se token) */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        const CardDef *def = mtgGetCardDef(ci);
        u8 prev_ctrl = ci->controller;

        if (ci->is_token)
        {
            ci->eff_power      = (s8)ci->base_power;
            ci->eff_toughness  = (s8)ci->base_toughness;
            ci->eff_color_mask = ci->base_color_mask;
            ci->eff_type_mask  = TYPE_CREATURE;
            ci->eff_keywords   = 0;
        }
        else if (def)
        {
            ci->eff_power      = (s8)def->power;
            ci->eff_toughness  = (s8)def->toughness;
            ci->eff_color_mask = def->color_mask;
            ci->eff_type_mask  = def->type_mask;
            ci->eff_keywords   = def->keywords;
        }
        ci->cant_attack_block = 0;

        if (ci->zone == ZONE_BATTLEFIELD)
        {
            ci->controller = ci->owner;
            if (ci->controller != prev_ctrl)
                ctrl_changed = 1;
        }
    }

    /* Layer 2: Control-Changing Effects (ex.: Control Magic) */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *aura = &g->cards[i];
        const CardDef *def;
        if (aura->zone != ZONE_BATTLEFIELD)
            continue;
        def = mtgGetCardDef(aura);
        if (!def)
            continue;
        if (card_bytecode[def->bc_offset] == OP_AURA_CONTROL &&
            aura->attached_to < g->card_count)
        {
            CardInst *tgt = &g->cards[aura->attached_to];
            if (tgt->zone == ZONE_BATTLEFIELD)
            {
                if (tgt->controller != aura->controller)
                    ctrl_changed = 1;
                tgt->controller = aura->controller;
            }
        }
    }

    if (ctrl_changed)
        rebuildBattlefieldZoneLists(g);

    /* Layer 6: Ability-Adding / Removing (granted_keywords + Pacifism) */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        const CardDef *def;
        if (ci->zone != ZONE_BATTLEFIELD)
            continue;

        ci->eff_keywords = (u16)(ci->eff_keywords | ci->granted_keywords);

        def = mtgGetCardDef(ci);
        if (def && card_bytecode[def->bc_offset] == OP_AURA_PACIFY &&
            ci->attached_to < g->card_count)
        {
            CardInst *tgt = &g->cards[ci->attached_to];
            if (tgt->zone == ZONE_BATTLEFIELD)
                tgt->cant_attack_block = 1;
        }
    }

    /* Layer 7c/7d: Contadores +1/+1, Modificadores Temporarios e Efeitos Estaticos */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        if (ci->zone != ZONE_BATTLEFIELD || !(ci->eff_type_mask & TYPE_CREATURE))
            continue;

        ci->eff_power     = (s8)(ci->eff_power + (s8)ci->counters_p1p1 + ci->temp_pow_mod);
        ci->eff_toughness = (s8)(ci->eff_toughness + (s8)ci->counters_p1p1 + ci->temp_tgh_mod);
    }

    /* Efeitos estaticos globais (ex.: Crusade -> OP_STATIC_PUMP_W) */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *src = &g->cards[i];
        const CardDef *def;
        s8 add_p, add_t;
        if (src->zone != ZONE_BATTLEFIELD)
            continue;
        def = mtgGetCardDef(src);
        if (!def || card_bytecode[def->bc_offset] != OP_STATIC_PUMP_W)
            continue;

        add_p = (s8)card_bytecode[def->bc_offset + 1];
        add_t = (s8)card_bytecode[def->bc_offset + 2];

        for (j = 0; j < g->card_count; j++)
        {
            CardInst *cre = &g->cards[j];
            if (cre->zone == ZONE_BATTLEFIELD &&
                (cre->eff_type_mask & TYPE_CREATURE) &&
                (cre->eff_color_mask & COL_W))
            {
                cre->eff_power     = (s8)(cre->eff_power + add_p);
                cre->eff_toughness = (s8)(cre->eff_toughness + add_t);
            }
        }
    }
}

u8 mtgCheckSBAs(GameState *g)
{
    u8 any_action = 0;
    u8 changed;
    u8 iter = 0;
    u8 i;

    if (g->result != RESULT_ONGOING)
        return 0;

    do
    {
        u8 p0_lost, p1_lost;
        changed = 0;
        iter++;

        mtgRecalcLayers(g);

        /* 1. Condicoes de derrota dos jogadores (vida <= 0 ou decked_out) */
        p0_lost = (g->players[0].life <= 0 || g->players[0].decked_out) ? 1 : 0;
        p1_lost = (g->players[1].life <= 0 || g->players[1].decked_out) ? 1 : 0;

        if (p0_lost || p1_lost)
        {
            if (p0_lost && p1_lost)
                g->result = RESULT_DRAW;
            else if (p0_lost)
                g->result = RESULT_P1_WIN;
            else
                g->result = RESULT_P0_WIN;

            mtgLogEvent(g, EV_GAME_OVER, g->result, 0, 0);
            return 1;
        }

        /* 2. Tokens fora do battlefield deixam de existir (Regra 704.5d) */
        for (i = 0; i < g->card_count; i++)
        {
            CardInst *ci = &g->cards[i];
            if (ci->is_token && ci->zone != ZONE_BATTLEFIELD && ci->zone != ZONE_NONE)
            {
                mtgMoveZone(g, i, ZONE_NONE);
                changed = 1;
                any_action = 1;
            }
        }

        /* 3. Criaturas com resistencia <= 0, dano letal ou deathtouch morrem (704.5f/g/h) */
        for (i = 0; i < g->card_count; i++)
        {
            CardInst *ci = &g->cards[i];
            if (ci->zone != ZONE_BATTLEFIELD || !(ci->eff_type_mask & TYPE_CREATURE))
                continue;

            if (ci->eff_toughness <= 0 ||
                (s16)ci->damage_marked >= (s16)ci->eff_toughness ||
                ci->deathtouch_damaged)
            {
                u8 sengir_idx = ci->damaged_by_sengir;
                if (sengir_idx < g->card_count &&
                    g->cards[sengir_idx].zone == ZONE_BATTLEFIELD)
                {
                    /* Trigger Sengir Vampire: ganha +1/+1 counter */
                    g->cards[sengir_idx].counters_p1p1++;
                }

                mtgLogEvent(g, EV_DESTROY, ci->owner, i, 0);
                mtgMoveZone(g, i, ZONE_GRAVEYARD);
                changed = 1;
                any_action = 1;
            }
        }

        /* 4. Auras sem alvo valido ou em alvo com Protecao vao ao cemiterio (704.5m) */
        for (i = 0; i < g->card_count; i++)
        {
            CardInst *aura = &g->cards[i];
            if (aura->zone != ZONE_BATTLEFIELD || !(aura->eff_type_mask & TYPE_AURA))
                continue;

            if (aura->attached_to >= g->card_count ||
                g->cards[aura->attached_to].zone != ZONE_BATTLEFIELD ||
                !(g->cards[aura->attached_to].eff_type_mask & TYPE_CREATURE) ||
                mtgHasProtectionFromColor(&g->cards[aura->attached_to], aura->eff_color_mask))
            {
                mtgLogEvent(g, EV_DESTROY, aura->owner, i, 0);
                mtgMoveZone(g, i, ZONE_GRAVEYARD);
                changed = 1;
                any_action = 1;
            }
        }
    } while (changed && iter < 16);

    mtgRecalcLayers(g);
    return any_action;
}
