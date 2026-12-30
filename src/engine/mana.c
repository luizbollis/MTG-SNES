/*
 * MTG_SNES — Fase 2: Mana Pool, Custos, Habilidades de Mana e Auto-Tapper
 */
#include <string.h>
#include "game_state.h"

void mtgManaEmptyPool(GameState *g, u8 player)
{
    if (player >= MAX_PLAYERS)
        return;
    memset(&g->players[player].pool, 0, sizeof(ManaPool));
}

void mtgManaAdd(GameState *g, u8 player, u8 color_idx, u8 amount)
{
    if (player >= MAX_PLAYERS || color_idx >= MANA_COLOR_COUNT)
        return;
    g->players[player].pool.mana[color_idx] =
        (u8)(g->players[player].pool.mana[color_idx] + amount);
}

u8 mtgManaTotal(const ManaPool *pool)
{
    return (u8)(pool->mana[0] + pool->mana[1] + pool->mana[2] +
                pool->mana[3] + pool->mana[4]);
}

void mtgManaCostFromDef(const CardDef *def, u8 x_value, ManaCost *out)
{
    out->generic = (u8)(def->cost_generic + (def->has_x ? x_value : 0));
    out->w       = def->cost_w;
    out->u       = def->cost_u;
    out->b       = def->cost_b;
    out->r       = def->cost_r;
    out->g       = def->cost_g;
}

u8 mtgManaCanPay(const ManaPool *pool, const ManaCost *cost)
{
    u8 rem;
    if (pool->mana[MANA_W] < cost->w) return 0;
    if (pool->mana[MANA_U] < cost->u) return 0;
    if (pool->mana[MANA_B] < cost->b) return 0;
    if (pool->mana[MANA_R] < cost->r) return 0;
    if (pool->mana[MANA_G] < cost->g) return 0;

    rem = (u8)((pool->mana[MANA_W] - cost->w) +
               (pool->mana[MANA_U] - cost->u) +
               (pool->mana[MANA_B] - cost->b) +
               (pool->mana[MANA_R] - cost->r) +
               (pool->mana[MANA_G] - cost->g));

    return (rem >= cost->generic) ? 1 : 0;
}

u8 mtgManaPay(ManaPool *pool, const ManaCost *cost)
{
    u8 need;
    u8 c;

    if (!mtgManaCanPay(pool, cost))
        return 0;

    pool->mana[MANA_W] = (u8)(pool->mana[MANA_W] - cost->w);
    pool->mana[MANA_U] = (u8)(pool->mana[MANA_U] - cost->u);
    pool->mana[MANA_B] = (u8)(pool->mana[MANA_B] - cost->b);
    pool->mana[MANA_R] = (u8)(pool->mana[MANA_R] - cost->r);
    pool->mana[MANA_G] = (u8)(pool->mana[MANA_G] - cost->g);

    need = cost->generic;
    for (c = 0; c < MANA_COLOR_COUNT && need > 0; c++)
    {
        u8 take = (pool->mana[c] < need) ? pool->mana[c] : need;
        pool->mana[c] = (u8)(pool->mana[c] - take);
        need = (u8)(need - take);
    }
    return 1;
}

static u8 colorMaskToIdx(u8 mask)
{
    if (mask & COL_W) return MANA_W;
    if (mask & COL_U) return MANA_U;
    if (mask & COL_B) return MANA_B;
    if (mask & COL_R) return MANA_R;
    if (mask & COL_G) return MANA_G;
    return MANA_W;
}

static u8 countBits5(u8 m)
{
    u8 cnt = 0;
    u8 i;
    for (i = 0; i < 5; i++)
    {
        if (m & (1u << i))
            cnt++;
    }
    return cnt;
}

u8 mtgCanTapForMana(const GameState *g, u8 player, u8 card_idx)
{
    const CardInst *ci;
    const CardDef  *def;

    if (player >= MAX_PLAYERS || card_idx >= g->card_count)
        return 0;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_BATTLEFIELD || ci->controller != player)
        return 0;
    if (ci->tapped)
        return 0;

    def = mtgGetCardDef(ci);
    if (!def)
        return 0;
    if (!(def->act_cost & ACT_COST_TAP))
        return 0;
    if (card_bytecode[def->bc_offset] != OP_ADD_MANA)
        return 0;

    /* Criaturas mana dorks (Llanowar Elves / Elvish Mystic) respeitam summoning sickness! */
    if ((ci->eff_type_mask & TYPE_CREATURE) &&
        ci->summoning_sick &&
        !(ci->eff_keywords & KW_HASTE))
        return 0;

    return 1;
}

u8 mtgTapForMana(GameState *g, u8 player, u8 card_idx, u8 chosen_color_mask)
{
    CardInst *ci;
    const CardDef *def;
    u8 prod_mask, prod_amt, eff_mask;

    if (g->result != RESULT_ONGOING)
        return ACT_ERR_GAME_OVER;
    if (card_idx >= g->card_count)
        return ACT_ERR_INVALID_CARD;

    ci = &g->cards[card_idx];
    if (ci->zone != ZONE_BATTLEFIELD || ci->controller != player)
        return ACT_ERR_INVALID_CARD;
    if (ci->tapped)
        return ACT_ERR_TAPPED;

    def = mtgGetCardDef(ci);
    if (!def || !(def->act_cost & ACT_COST_TAP) ||
        card_bytecode[def->bc_offset] != OP_ADD_MANA)
        return ACT_ERR_NO_ABILITY;

    if ((ci->eff_type_mask & TYPE_CREATURE) &&
        ci->summoning_sick &&
        !(ci->eff_keywords & KW_HASTE))
        return ACT_ERR_SUMMONING_SICK;

    prod_mask = card_bytecode[def->bc_offset + 1];
    prod_amt  = card_bytecode[def->bc_offset + 2];

    eff_mask = (u8)(prod_mask & chosen_color_mask);
    if (eff_mask == 0)
        eff_mask = prod_mask;

    ci->tapped = 1;
    mtgManaAdd(g, player, colorMaskToIdx(eff_mask), prod_amt);
    return ACT_OK;
}

/* Buffers estaticos em WRAM (mantem stack frame < 255B no 65c816!) */
static u8 s_tap_cards[MAX_ZONE_CARDS];
static u8 s_tap_colors[MAX_ZONE_CARDS];
static u8 s_tap_used[MAX_ZONE_CARDS];

/*
 * Auto-Tapper inteligente:
 * Simula primeiro para nao virar nenhuma permanente se o custo nao puder ser pago.
 * Prioridade: terrenos monocoloridos -> terrenos duais -> mana dorks (criaturas).
 */
u8 mtgAutoTapForCost(GameState *g, u8 player, const ManaCost *cost)
{
    ManaPool sim_pool;
    u8 tap_count = 0;
    const ZoneList *bf;
    u8 need_c[MANA_COLOR_COUNT];
    u8 col, pass, i, gen_need, rem_total;

    if (player >= MAX_PLAYERS)
        return 0;

    sim_pool = g->players[player].pool;
    if (mtgManaCanPay(&sim_pool, cost))
        return 1;

    bf = &g->players[player].zones[ZONE_BATTLEFIELD];
    memset(s_tap_used, 0, sizeof(s_tap_used));

    need_c[MANA_W] = cost->w;
    need_c[MANA_U] = cost->u;
    need_c[MANA_B] = cost->b;
    need_c[MANA_R] = cost->r;
    need_c[MANA_G] = cost->g;

    /* Etapa 1: satisfaz custos coloridos (pass 0=mono land, 1=dual land, 2=mana dork) */
    for (col = 0; col < MANA_COLOR_COUNT; col++)
    {
        u8 col_bit = (u8)(1u << col);
        for (pass = 0; pass < 3 && sim_pool.mana[col] < need_c[col]; pass++)
        {
            for (i = 0; i < bf->count && sim_pool.mana[col] < need_c[col]; i++)
            {
                u8 cidx = bf->cards[i];
                const CardInst *ci;
                const CardDef *def;
                u8 prod_mask, prod_amt, is_creat, ncolors;

                if (s_tap_used[i] || !mtgCanTapForMana(g, player, cidx))
                    continue;

                ci = &g->cards[cidx];
                def = mtgGetCardDef(ci);
                prod_mask = card_bytecode[def->bc_offset + 1];
                prod_amt  = card_bytecode[def->bc_offset + 2];
                if (!(prod_mask & col_bit))
                    continue;

                is_creat = (ci->eff_type_mask & TYPE_CREATURE) ? 1 : 0;
                ncolors  = countBits5(prod_mask);

                if (pass == 0 && (is_creat || ncolors != 1)) continue;
                if (pass == 1 && (is_creat || ncolors <= 1)) continue;
                if (pass == 2 && !is_creat)                  continue;

                s_tap_used[i] = 1;
                s_tap_cards[tap_count]  = cidx;
                s_tap_colors[tap_count] = col_bit;
                tap_count++;
                sim_pool.mana[col] = (u8)(sim_pool.mana[col] + prod_amt);
            }
        }
        if (sim_pool.mana[col] < need_c[col])
            return 0; /* Impossivel pagar cor especifica */
    }

    /* Etapa 2: satisfaz custo generico restante */
    rem_total = (u8)((sim_pool.mana[MANA_W] - need_c[MANA_W]) +
                     (sim_pool.mana[MANA_U] - need_c[MANA_U]) +
                     (sim_pool.mana[MANA_B] - need_c[MANA_B]) +
                     (sim_pool.mana[MANA_R] - need_c[MANA_R]) +
                     (sim_pool.mana[MANA_G] - need_c[MANA_G]));
    gen_need = (rem_total >= cost->generic) ? 0 : (u8)(cost->generic - rem_total);

    for (pass = 0; pass < 3 && gen_need > 0; pass++)
    {
        for (i = 0; i < bf->count && gen_need > 0; i++)
        {
            u8 cidx = bf->cards[i];
            const CardInst *ci;
            const CardDef *def;
            u8 prod_mask, prod_amt, is_creat, ncolors;

            if (s_tap_used[i] || !mtgCanTapForMana(g, player, cidx))
                continue;

            ci = &g->cards[cidx];
            def = mtgGetCardDef(ci);
            prod_mask = card_bytecode[def->bc_offset + 1];
            prod_amt  = card_bytecode[def->bc_offset + 2];
            is_creat  = (ci->eff_type_mask & TYPE_CREATURE) ? 1 : 0;
            ncolors   = countBits5(prod_mask);

            if (pass == 0 && (is_creat || ncolors != 1)) continue;
            if (pass == 1 && (is_creat || ncolors <= 1)) continue;
            if (pass == 2 && !is_creat)                  continue;

            s_tap_used[i] = 1;
            s_tap_cards[tap_count]  = cidx;
            s_tap_colors[tap_count] = prod_mask;
            tap_count++;
            gen_need = (prod_amt >= gen_need) ? 0 : (u8)(gen_need - prod_amt);
        }
    }

    if (gen_need > 0)
        return 0;

    /* Confirmado: executa os taps reais */
    for (i = 0; i < tap_count; i++)
        mtgTapForMana(g, player, s_tap_cards[i], s_tap_colors[i]);

    return mtgManaCanPay(&g->players[player].pool, cost);
}
