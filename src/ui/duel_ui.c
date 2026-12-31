/*
 * MTG_SNES — Interface de Duelo 3 Camadas (BG_MODE1 + BG3_MODE1_PRIORITY_HIGH)
 * Com Barra Visual de Fases, Cartas Jogaveis Destacadas, Prompts Contextuais e Auto-Pass!
 */
#include <string.h>
#include <snes.h>
#include "duel_ui.h"
#include "decks.h"
#include "ai_basic.h"
#include "ui_common.h"
#include "save_data.h"

enum DuelFocus {
    FOCUS_HAND = 0,
    FOCUS_YOUR_FIELD = 1,
    FOCUS_OPP_FIELD = 2,
    FOCUS_TARGET = 3,
    FOCUS_BLOCK_ASSIGN = 4,
    FOCUS_X_SELECT = 5,
    FOCUS_ZOOM = 6,
    FOCUS_PAUSE = 7,
    FOCUS_MULLIGAN = 8
};

#define MAX_UI_FIELD_SLOTS 16
#define MAX_UI_TARGETS     24
#define VISIBLE_CARDS_ROW  7
#define CPU_STEP_DELAY     20

typedef struct {
    u8   mode;
    u8   deck_p0;
    u8   deck_p1;
    u16  match_seed;

    u8   viewer;
    u8   privacy_wait;

    u8   focus;
    u8   focus_before_zoom;

    u8   hand_cursor;
    u8   your_field_cursor;
    u8   opp_field_cursor;

    u8   your_nonlands[MAX_UI_FIELD_SLOTS];
    u8   your_nonland_cnt;
    u8   opp_nonlands[MAX_UI_FIELD_SLOTS];
    u8   opp_nonland_cnt;

    u8   pending_card_idx;
    u8   pending_x;
    u8   pending_max_x;
    u8   target_count;
    u8   target_cursor;
    u8   target_kinds[MAX_UI_TARGETS];
    u16  target_ids[MAX_UI_TARGETS];

    u8   pause_cursor;
    u8   full_control;
    u8   mulligan_count;
    u8   mulligan_player;
    u8   cpu_timer;
    u8   dirty;
    u8   match_recorded;
    u16  last_scanlines;
    u16  peak_scanlines;
    char status_msg[32];
} DuelUiState;

static GameState   s_game;
static DuelUiState s_ui;

static u16 calcScanlineDelta(u16 start_line, u16 end_line)
{
    u16 total = snes_50hz ? 312u : 262u;
    if (end_line >= start_line)
        return (u16)(end_line - start_line);
    return (u16)(total - start_line + end_line);
}

static void recordProfileSample(u16 start_line)
{
    u16 delta = calcScanlineDelta(start_line, snesGetScanline());
    s_ui.last_scanlines = delta;
    if (delta > s_ui.peak_scanlines)
        s_ui.peak_scanlines = delta;
}

static void setStatus(const char *msg)
{
    uiToUpperCopy(s_ui.status_msg, msg, 30);
}

static const char *errMessage(u8 err)
{
    switch (err)
    {
        case ACT_ERR_NOT_PRIORITY:   return "WAIT FOR YOUR TURN";
        case ACT_ERR_WRONG_PHASE:    return "ONLY IN MAIN 1 OR MAIN 2";
        case ACT_ERR_LAND_LIMIT:     return "ALREADY PLAYED 1 LAND";
        case ACT_ERR_NO_MANA:        return "NOT ENOUGH MANA!";
        case ACT_ERR_INVALID_TARGET: return "NO VALID TARGET";
        case ACT_ERR_SUMMONING_SICK: return "SUMMONING SICKNESS!";
        case ACT_ERR_TAPPED:         return "ALREADY TAPPED";
        case ACT_ERR_CANT_ATTACK:    return "CANNOT ATTACK";
        case ACT_ERR_CANT_BLOCK:     return "CANNOT BLOCK";
        case ACT_ERR_NO_ABILITY:     return "NO ABILITY TO ACTIVATE";
        default:                     return "CANNOT DO THAT NOW";
    }
}

static u8 getInstPalette(const CardInst *ci)
{
    if (!ci)
        return PAL_W;
    if (ci->eff_type_mask & TYPE_LAND)
    {
        const CardDef *def = mtgGetCardDef(ci);
        if (def && card_bytecode[def->bc_offset] == OP_ADD_MANA)
        {
            u8 pm = card_bytecode[def->bc_offset + 1];
            if (pm & COL_W) return PAL_W;
            if (pm & COL_U) return PAL_U;
            if (pm & COL_B) return PAL_B;
            if (pm & COL_R) return PAL_R;
            if (pm & COL_G) return PAL_G;
        }
        return PAL_W;
    }
    return uiGetCardPalette(ci->eff_color_mask, ci->eff_type_mask);
}

static void rebuildFieldLists(void)
{
    u8 v = s_ui.viewer;
    u8 opp = (u8)(1 - v);
    const ZoneList *vbf = &s_game.players[v].zones[ZONE_BATTLEFIELD];
    const ZoneList *obf = &s_game.players[opp].zones[ZONE_BATTLEFIELD];
    u8 i, hcnt;

    s_ui.your_nonland_cnt = 0;
    for (i = 0; i < vbf->count && s_ui.your_nonland_cnt < MAX_UI_FIELD_SLOTS; i++)
    {
        u8 cidx = vbf->cards[i];
        if (!(s_game.cards[cidx].eff_type_mask & TYPE_LAND))
            s_ui.your_nonlands[s_ui.your_nonland_cnt++] = cidx;
    }

    s_ui.opp_nonland_cnt = 0;
    for (i = 0; i < obf->count && s_ui.opp_nonland_cnt < MAX_UI_FIELD_SLOTS; i++)
    {
        u8 cidx = obf->cards[i];
        if (!(s_game.cards[cidx].eff_type_mask & TYPE_LAND))
            s_ui.opp_nonlands[s_ui.opp_nonland_cnt++] = cidx;
    }

    if (s_ui.your_field_cursor >= s_ui.your_nonland_cnt)
        s_ui.your_field_cursor = (s_ui.your_nonland_cnt > 0) ? (u8)(s_ui.your_nonland_cnt - 1) : 0;
    if (s_ui.opp_field_cursor >= s_ui.opp_nonland_cnt)
        s_ui.opp_field_cursor = (s_ui.opp_nonland_cnt > 0) ? (u8)(s_ui.opp_nonland_cnt - 1) : 0;

    hcnt = s_game.players[v].zones[ZONE_HAND].count;
    if (s_ui.hand_cursor >= hcnt)
        s_ui.hand_cursor = (hcnt > 0) ? (u8)(hcnt - 1) : 0;
}

static u8 countPotentialMana(u8 player)
{
    u8 total = mtgManaTotal(&s_game.players[player].pool);
    const ZoneList *bf = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 i;
    for (i = 0; i < bf->count; i++)
    {
        if (mtgCanTapForMana(&s_game, player, bf->cards[i]))
            total++;
    }
    return total;
}

/* Verifica se `player` tem mana potencial para pagar `def` (sem virar nada) */
static u8 canPotentiallyAfford(u8 player, const CardDef *def)
{
    u8 tot = 0;
    u8 col_avail[5];
    const ZoneList *bf = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 i;

    if (!def)
        return 0;

    for (i = 0; i < 5; i++)
    {
        col_avail[i] = s_game.players[player].pool.mana[i];
        tot = (u8)(tot + col_avail[i]);
    }

    for (i = 0; i < bf->count; i++)
    {
        u8 cidx = bf->cards[i];
        const CardDef *ldef;
        if (!mtgCanTapForMana(&s_game, player, cidx))
            continue;
        ldef = mtgGetCardDef(&s_game.cards[cidx]);
        if (ldef && card_bytecode[ldef->bc_offset] == OP_ADD_MANA)
        {
            u8 pm = card_bytecode[ldef->bc_offset + 1];
            u8 amt = card_bytecode[ldef->bc_offset + 2];
            tot = (u8)(tot + amt);
            if (pm & COL_W) col_avail[0] = (u8)(col_avail[0] + amt);
            if (pm & COL_U) col_avail[1] = (u8)(col_avail[1] + amt);
            if (pm & COL_B) col_avail[2] = (u8)(col_avail[2] + amt);
            if (pm & COL_R) col_avail[3] = (u8)(col_avail[3] + amt);
            if (pm & COL_G) col_avail[4] = (u8)(col_avail[4] + amt);
        }
    }

    if (col_avail[0] < def->cost_w) return 0;
    if (col_avail[1] < def->cost_u) return 0;
    if (col_avail[2] < def->cost_b) return 0;
    if (col_avail[3] < def->cost_r) return 0;
    if (col_avail[4] < def->cost_g) return 0;
    if (def->has_x)
        return (tot > def->cmc) ? 1 : 0; /* Precisa de pelo menos X >= 1 */
    return (tot >= def->cmc) ? 1 : 0;
}

static u8 uiGetSpellFilter(const CardDef *def)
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

static u8 hasAnyValidTarget(u8 player, const CardDef *def)
{
    u8 flt = uiGetSpellFilter(def);
    u8 i;
    if (flt == TGT_NONE)
        return 1;
    if (flt == TGT_SPELL)
    {
        for (i = 0; i < s_game.stack_count; i++)
            if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_STACK, s_game.stack[i].uid))
                return 1;
        return 0;
    }
    if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_PLAYER, 0) ||
        mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_PLAYER, 1))
        return 1;
    for (i = 0; i < s_game.card_count; i++)
    {
        if (s_game.cards[i].zone == ZONE_BATTLEFIELD &&
            mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_CARD, i))
            return 1;
    }
    return 0;
}

/* Verifica se uma carta especifica da mao pode ser jogada AGORA (destaque visual + auto-pass!) */
static u8 isHandCardPlayableNow(u8 player, u8 cidx)
{
    const CardInst *ci;
    const CardDef  *def;
    u8 sorcery_ok;

    if (s_game.result != RESULT_ONGOING || s_game.priority_player != player)
        return 0;
    if (cidx >= s_game.card_count)
        return 0;

    ci  = &s_game.cards[cidx];
    def = mtgGetCardDef(ci);
    if (!def || ci->zone != ZONE_HAND || ci->owner != player)
        return 0;

    sorcery_ok = (s_game.active_player == player &&
                  (s_game.phase == PHASE_MAIN1 || s_game.phase == PHASE_MAIN2) &&
                  s_game.stack_count == 0) ? 1 : 0;

    if (def->type_mask & TYPE_LAND)
        return (sorcery_ok && s_game.players[player].lands_played_turn == 0) ? 1 : 0;

    if (!(def->type_mask & TYPE_INSTANT) && !sorcery_ok)
        return 0;

    if (!canPotentiallyAfford(player, def))
        return 0;

    if (!hasAnyValidTarget(player, def))
        return 0;

    return 1;
}

/* Verifica se o jogador humano tem alguma resposta legal (Instant ou habilidade) agora */
static u8 playerHasAnyLegalResponse(u8 player)
{
    const ZoneList *hand = &s_game.players[player].zones[ZONE_HAND];
    const ZoneList *bf   = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 i;

    for (i = 0; i < hand->count; i++)
    {
        if (isHandCardPlayableNow(player, hand->cards[i]))
            return 1;
    }
    /* Verifica habilidade ativada {R} como Shivan Dragon */
    if (countPotentialMana(player) >= 1)
    {
        for (i = 0; i < bf->count; i++)
        {
            const CardDef *def = mtgGetCardDef(&s_game.cards[bf->cards[i]]);
            if (def && (def->act_cost & ACT_COST_R))
                return 1;
        }
    }
    return 0;
}

static u8 playerHasAnyAttacker(u8 player)
{
    const ZoneList *bf = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 i;
    for (i = 0; i < bf->count; i++)
        if (mtgCanAttack(&s_game, player, bf->cards[i]))
            return 1;
    return 0;
}

static u8 playerHasAnyBlocker(u8 player)
{
    const ZoneList *bf = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 i, a;
    for (i = 0; i < bf->count; i++)
    {
        for (a = 0; a < s_game.combat.attacker_count; a++)
        {
            if (mtgCanBlock(&s_game, bf->cards[i], s_game.combat.attackers[a]))
                return 1;
        }
    }
    return 0;
}

static u8 buildTargetListForCard(u8 player, u8 card_idx)
{
    const CardDef *def = mtgGetCardDef(&s_game.cards[card_idx]);
    u8 flt = uiGetSpellFilter(def);
    u8 opp = (u8)(1 - player);
    u8 i;

    s_ui.target_count  = 0;
    s_ui.target_cursor = 0;
    if (!def || flt == TGT_NONE)
        return 0;

    if (flt == TGT_SPELL)
    {
        for (i = s_game.stack_count; i > 0 && s_ui.target_count < MAX_UI_TARGETS; i--)
        {
            u16 uid = s_game.stack[i - 1].uid;
            if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_STACK, uid))
            {
                s_ui.target_kinds[s_ui.target_count] = TGT_KIND_STACK;
                s_ui.target_ids[s_ui.target_count]   = uid;
                s_ui.target_count++;
            }
        }
        return s_ui.target_count;
    }

    if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_PLAYER, opp))
    {
        s_ui.target_kinds[s_ui.target_count] = TGT_KIND_PLAYER;
        s_ui.target_ids[s_ui.target_count]   = opp;
        s_ui.target_count++;
    }
    if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_PLAYER, player))
    {
        s_ui.target_kinds[s_ui.target_count] = TGT_KIND_PLAYER;
        s_ui.target_ids[s_ui.target_count]   = player;
        s_ui.target_count++;
    }

    for (i = 0; i < s_game.players[opp].zones[ZONE_BATTLEFIELD].count && s_ui.target_count < MAX_UI_TARGETS; i++)
    {
        u8 cidx = s_game.players[opp].zones[ZONE_BATTLEFIELD].cards[i];
        if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_CARD, cidx))
        {
            s_ui.target_kinds[s_ui.target_count] = TGT_KIND_CARD;
            s_ui.target_ids[s_ui.target_count]   = cidx;
            s_ui.target_count++;
        }
    }
    for (i = 0; i < s_game.players[player].zones[ZONE_BATTLEFIELD].count && s_ui.target_count < MAX_UI_TARGETS; i++)
    {
        u8 cidx = s_game.players[player].zones[ZONE_BATTLEFIELD].cards[i];
        if (mtgIsValidTarget(&s_game, player, def->color_mask, flt, TGT_KIND_CARD, cidx))
        {
            s_ui.target_kinds[s_ui.target_count] = TGT_KIND_CARD;
            s_ui.target_ids[s_ui.target_count]   = cidx;
            s_ui.target_count++;
        }
    }

    return s_ui.target_count;
}

static u8 buildBlockerTargets(u8 blocker_idx)
{
    u8 a;
    s_ui.target_count  = 0;
    s_ui.target_cursor = 0;

    for (a = 0; a < s_game.combat.attacker_count && s_ui.target_count < MAX_UI_TARGETS; a++)
    {
        u8 att_idx = s_game.combat.attackers[a];
        if (mtgCanBlock(&s_game, blocker_idx, att_idx))
        {
            s_ui.target_kinds[s_ui.target_count] = TGT_KIND_CARD;
            s_ui.target_ids[s_ui.target_count]   = att_idx;
            s_ui.target_count++;
        }
    }
    return s_ui.target_count;
}

static u8 getFocusedCardIdx(void)
{
    const ZoneList *hand = &s_game.players[s_ui.viewer].zones[ZONE_HAND];
    u8 f = (s_ui.focus == FOCUS_ZOOM) ? s_ui.focus_before_zoom : s_ui.focus;

    if (f == FOCUS_MULLIGAN && hand->count > 0)
        return hand->cards[s_ui.hand_cursor];
    if ((f == FOCUS_TARGET || f == FOCUS_BLOCK_ASSIGN) && s_ui.target_count > 0)
    {
        u8 tk = s_ui.target_kinds[s_ui.target_cursor];
        u16 tid = s_ui.target_ids[s_ui.target_cursor];
        if (tk == TGT_KIND_CARD && tid < s_game.card_count)
            return (u8)tid;
        if (tk == TGT_KIND_STACK)
        {
            u8 i;
            for (i = 0; i < s_game.stack_count; i++)
                if (s_game.stack[i].uid == tid)
                    return s_game.stack[i].card_idx;
        }
        return s_ui.pending_card_idx;
    }
    if (f == FOCUS_X_SELECT)
        return s_ui.pending_card_idx;
    if (f == FOCUS_HAND && hand->count > 0)
        return hand->cards[s_ui.hand_cursor];
    if (f == FOCUS_YOUR_FIELD && s_ui.your_nonland_cnt > 0)
        return s_ui.your_nonlands[s_ui.your_field_cursor];
    if (f == FOCUS_OPP_FIELD && s_ui.opp_nonland_cnt > 0)
        return s_ui.opp_nonlands[s_ui.opp_field_cursor];

    if (s_game.stack_count > 0)
        return s_game.stack[s_game.stack_count - 1].card_idx;
    if (hand->count > 0)
        return hand->cards[0];
    if (s_ui.your_nonland_cnt > 0)
        return s_ui.your_nonlands[0];
    if (s_ui.opp_nonland_cnt > 0)
        return s_ui.opp_nonlands[0];
    return CARD_NONE;
}

static u8 playerTextColor(u8 p)
{
    return (p == 0) ? TXT_P1 : TXT_P2;
}

static void drawManaRow(u8 player, u8 y, u8 show_hp)
{
    const ZoneList *bf = &s_game.players[player].zones[ZONE_BATTLEFIELD];
    u8 pcol = playerTextColor(player);
    u8 free_c[5];
    u8 tot_lands = 0, free_lands = 0;
    u8 i, c;

    for (c = 0; c < 5; c++)
        free_c[c] = s_game.players[player].pool.mana[c];

    for (i = 0; i < bf->count; i++)
    {
        const CardInst *ci = &s_game.cards[bf->cards[i]];
        if (ci->eff_type_mask & TYPE_LAND)
        {
            tot_lands++;
            if (!ci->tapped)
            {
                const CardDef *def = mtgGetCardDef(ci);
                free_lands++;
                if (def && card_bytecode[def->bc_offset] == OP_ADD_MANA)
                {
                    u8 pm = card_bytecode[def->bc_offset + 1];
                    if (pm & COL_W) free_c[0]++;
                    if (pm & COL_U) free_c[1]++;
                    if (pm & COL_B) free_c[2]++;
                    if (pm & COL_R) free_c[3]++;
                    if (pm & COL_G) free_c[4]++;
                }
            }
        }
    }

    for (i = 0; i < 32; i++)
        uiSetTile(ui_bg1_map, i, y, TILE_HUD_BAR);

    for (c = 0; c < 5; c++)
    {
        u8 mx = (u8)(1 + c * 4);
        uiSetTile(ui_bg1_map, mx, y, (u16)(TILE_MANA_W + c));
        uiDrawFmtCol((u8)(mx + 1), y, TXT_WHITE, "%d", (int)free_c[c]);
    }

    if (show_hp)
    {
        uiDrawFmtCol(20, y, TXT_WHITE, "L:%d/%d", (int)free_lands, (int)tot_lands);
        uiDrawFmtCol(26, y, pcol, "HP:%2d", (int)s_game.players[player].life);
    }
    else
    {
        uiDrawFmtCol(24, y, pcol, "L:%d/%d", (int)free_lands, (int)tot_lands);
    }
}

/* Barra Visual de Fases (y=7): cor do jogador ativo + fase atual em OURO! */
static void drawPhaseStepperBar(u8 y)
{
    u8 x;
    const char *who;
    u8 ph = s_game.phase;
    u8 ap_col = playerTextColor(s_game.active_player);

    for (x = 0; x < 32; x++)
        uiSetTile(ui_bg1_map, x, y, TILE_DIVIDER);

    if (s_game.stack_count > 0)
    {
        const StackItem *top = &s_game.stack[s_game.stack_count - 1];
        const CardDef *sd = (top->card_idx < s_game.card_count) ? mtgGetCardDef(&s_game.cards[top->card_idx]) : (const CardDef *)0;
        char sn[15];
        uiToUpperCopy(sn, sd ? sd->name : "ABILITY", 14);
        uiDrawFmtCol(1, y, TXT_GOLD, "STACK(%d):", (int)s_game.stack_count);
        uiDrawFmtCol(11, y, playerTextColor(top->controller), "%-14s", sn);
        uiDrawStrCol(26, y, TXT_GOLD, "X:OK");
        return;
    }

    if (s_ui.mode == DUEL_MODE_1P_CPU)
        who = (s_game.active_player == 0) ? "P1 " : "CPU";
    else if (s_ui.mode == DUEL_MODE_CPU_VS_CPU)
        who = (s_game.active_player == 0) ? "C1 " : "C2 ";
    else
        who = (s_game.active_player == 0) ? "P1 " : "P2 ";

    uiDrawFmtCol(1, y, ap_col, "%s T%02d", who, (int)s_game.turn_number);
    uiDrawStrCol(10, y, (ph == PHASE_MAIN1)            ? TXT_GOLD : TXT_WHITE, (ph == PHASE_MAIN1)            ? "[M1]"  : " M1 ");
    uiDrawStrCol(15, y, (ph == PHASE_COMBAT_ATTACKERS) ? TXT_GOLD : TXT_WHITE, (ph == PHASE_COMBAT_ATTACKERS) ? "[ATK]" : " ATK ");
    uiDrawStrCol(21, y, (ph == PHASE_COMBAT_BLOCKERS)  ? TXT_GOLD : TXT_WHITE, (ph == PHASE_COMBAT_BLOCKERS)  ? "[BLK]" : " BLK ");
    uiDrawStrCol(27, y, (ph == PHASE_MAIN2)            ? TXT_GOLD : TXT_WHITE, (ph == PHASE_MAIN2)            ? "[M2]"  : " M2 ");
}

/* Retorna o indice da 1a Aura no campo anexada a `target_idx`, ou CARD_NONE */
static u8 findAuraAttachedTo(u8 target_idx)
{
    u8 i;
    for (i = 0; i < s_game.card_count; i++)
    {
        const CardInst *a = &s_game.cards[i];
        if (a->zone == ZONE_BATTLEFIELD && (a->eff_type_mask & TYPE_AURA) &&
            a->attached_to == target_idx)
            return i;
    }
    return CARD_NONE;
}

static void drawBattlefieldRow(const u8 *list, u8 count, u8 y_top, u8 is_focused, u8 cursor, u8 target_hl_card)
{
    u8 page = (cursor >= VISIBLE_CARDS_ROW)
              ? (u8)snesMul8x8((u8)snesDiv16x8(cursor, VISIBLE_CARDS_ROW), VISIBLE_CARDS_ROW) : 0;
    u8 s;

    if (count == 0)
        return; /* Playmat limpo sem poluir com texto repetido! */

    for (s = 0; s < VISIBLE_CARDS_ROW; s++)
    {
        u8 idx = (u8)(page + s);
        u8 x0, cidx, ico, pal, is_sel, is_ench, pcol;
        const CardInst *ci;

        if (idx >= count)
            break;

        x0   = (u8)(2 + s * 4);
        cidx = list[idx];
        ci   = &s_game.cards[cidx];
        pcol = playerTextColor(ci->controller);

        ico = uiGetCardIconBase(ci->eff_type_mask, ci->eff_keywords, ci->is_token);
        pal = getInstPalette(ci);
        is_sel  = ((is_focused && idx == cursor) || (target_hl_card == cidx)) ? 1 : 0;
        is_ench = (ci->cant_attack_block || findAuraAttachedTo(cidx) != CARD_NONE) ? 1 : 0;

        uiDrawCard24(ui_bg1_map, x0, y_top, ico, pal,
                     ci->tapped, ci->attacking, ci->blocking, is_sel, is_ench);

        if (ci->eff_type_mask & TYPE_CREATURE)
        {
            s8 rem_tgh = (s8)(ci->eff_toughness - (s8)ci->damage_marked);
            uiDrawFmtCol(x0, (u8)(y_top + 2), pcol, "%d/%d", (int)ci->eff_power, (int)rem_tgh);
        }
        else if (ci->eff_type_mask & TYPE_AURA)
            uiDrawStrCol(x0, (u8)(y_top + 2), pcol, "AUR");
        else
            uiDrawStrCol(x0, (u8)(y_top + 2), pcol, "ENC");
    }
}

static void drawFocusedCardBar(u8 cidx, u8 y)
{
    u8 x;
    char nm[16];
    char extra[14];

    for (x = 0; x < 32; x++)
        uiSetTile(ui_bg1_map, x, y, TILE_HL_ROW);

    if (cidx >= s_game.card_count)
    {
        uiDrawStrCol(1, y, TXT_WHITE, "EMPTY ZONE - PRESS U/D");
        return;
    }

    {
        const CardInst *ci = &s_game.cards[cidx];
        const CardDef *def = mtgGetCardDef(ci);

        if (ci->is_token)
            uiToUpperCopy(nm, "SOLDIER TOKEN", 14);
        else if (def)
            uiToUpperCopy(nm, def->name, 14);
        else
            uiToUpperCopy(nm, "CARD", 14);

        extra[0] = '\0';
        if (ci->eff_type_mask & TYPE_CREATURE)
        {
            s8 rem = (s8)(ci->eff_toughness - (s8)ci->damage_marked);
            u8 pval = (ci->eff_power > 0) ? (u8)ci->eff_power : 0;
            u8 tval = (rem > 0) ? (u8)rem : 0;
            u8 ep = 0;
            if (pval >= 10) extra[ep++] = (char)('0' + snesDiv16x8(pval, 10));
            extra[ep++] = (char)('0' + snesMod16x8(pval, 10));
            extra[ep++] = '/';
            if (tval >= 10) extra[ep++] = (char)('0' + snesDiv16x8(tval, 10));
            extra[ep++] = (char)('0' + snesMod16x8(tval, 10));
            extra[ep++] = ' ';
            if (ci->attacking)             { extra[ep++]='A'; extra[ep++]='T'; extra[ep++]='K'; }
            else if (ci->blocking)         { extra[ep++]='B'; extra[ep++]='L'; extra[ep++]='K'; }
            else if (ci->cant_attack_block){ extra[ep++]='P'; extra[ep++]='A'; extra[ep++]='C'; }
            else if (ci->tapped)           { extra[ep++]='T'; extra[ep++]='A'; extra[ep++]='P'; }
            else if (ci->eff_keywords & KW_FLYING)      { extra[ep++]='F'; extra[ep++]='L'; extra[ep++]='Y'; }
            else if (ci->eff_keywords & KW_FIRST_STRIKE){ extra[ep++]='F'; extra[ep++]='S'; }
            else if (ci->eff_keywords & KW_TRAMPLE)     { extra[ep++]='T'; extra[ep++]='R'; extra[ep++]='M'; }
            else if (ci->eff_keywords & KW_DEATHTOUCH)  { extra[ep++]='D'; extra[ep++]='T'; }
            else if (ci->eff_keywords & KW_HASTE)       { extra[ep++]='H'; extra[ep++]='S'; extra[ep++]='T'; }
            else if (ci->eff_keywords & KW_REACH)       { extra[ep++]='R'; extra[ep++]='C'; extra[ep++]='H'; }
            else if (ci->zone == ZONE_BATTLEFIELD && ci->summoning_sick)
                                           { extra[ep++]='Z'; extra[ep++]='Z'; extra[ep++]='Z'; }
            extra[ep] = '\0';
        }
        else if (ci->eff_type_mask & TYPE_AURA)
        {
            if (ci->zone == ZONE_BATTLEFIELD && ci->attached_to < s_game.card_count)
            {
                const CardInst *at = &s_game.cards[ci->attached_to];
                const CardDef  *ad = mtgGetCardDef(at);
                char tn[8];
                uiToUpperCopy(tn, at->is_token ? "TOKEN" : (ad ? ad->name : "CARD"), 7);
                extra[0] = '>';
                strcpy(extra + 1, tn);
            }
            else
                uiToUpperCopy(extra, "AURA", 8);
        }
        else if (ci->eff_type_mask & TYPE_LAND)    uiToUpperCopy(extra, "LAND", 8);
        else if (ci->eff_type_mask & TYPE_INSTANT) uiToUpperCopy(extra, "INSTANT", 8);
        else if (ci->eff_type_mask & TYPE_SORCERY) uiToUpperCopy(extra, "SORCERY", 8);
        else                                       uiToUpperCopy(extra, "ENCHANT", 8);

        /* Nome a esquerda, simbolos oficiais de mana no centro (BG1), stats em OURO! */
        uiDrawFmtCol(1, y, TXT_WHITE, "%-14s", nm);
        if (def)
            uiDrawManaCostSymbols(ui_bg1_map, 16, y, def);
        uiDrawFmtCol(22, y, TXT_GOLD, "%-9s", extra);
    }
}

/* Mao do Jogador em BG2: cartas JOGAVEIS em cor viva + simbolos oficiais de mana na base! */
static void drawHandOverlayBG2(void)
{
    const ZoneList *hand = &s_game.players[s_ui.viewer].zones[ZONE_HAND];
    u8 page = (s_ui.hand_cursor >= VISIBLE_CARDS_ROW)
              ? (u8)snesMul8x8((u8)snesDiv16x8(s_ui.hand_cursor, VISIBLE_CARDS_ROW), VISIBLE_CARDS_ROW) : 0;
    u8 s;

    uiClearLayer(ui_bg2_map, TILE_TRANSP);

    if (hand->count == 0)
    {
        uiDrawStrCol(9, 17, TXT_WHITE, "(EMPTY HAND)");
        return;
    }

    for (s = 0; s < VISIBLE_CARDS_ROW; s++)
    {
        u8 hi = (u8)(page + s);
        u8 x0, y0, cidx, ico, pal, is_sel, playable;
        const CardInst *ci;
        const CardDef  *def;

        if (hi >= hand->count)
            break;

        cidx     = hand->cards[hi];
        ci       = &s_game.cards[cidx];
        def      = mtgGetCardDef(ci);
        is_sel   = ((s_ui.focus == FOCUS_HAND || s_ui.focus == FOCUS_MULLIGAN) && hi == s_ui.hand_cursor) ? 1 : 0;
        playable = (s_ui.focus == FOCUS_MULLIGAN) ? 1 : isHandCardPlayableNow(s_ui.viewer, cidx);

        /* Carta selecionada SOBE 1 tile (y=16..18 vs y=17..19)! */
        x0 = (u8)(2 + s * 4);
        y0 = is_sel ? 16 : 17;

        ico = uiGetCardIconBase(ci->eff_type_mask, ci->eff_keywords, ci->is_token);
        pal = playable ? getInstPalette(ci) : PAL_TAPPED;

        uiDrawCard24(ui_bg2_map, x0, y0, ico, pal, 0, 0, 0, is_sel, 0);

        /* Desenha simbolos oficiais de mana MTG (ate 3 esferas) na faixa inferior da carta 24x24! */
        if (def)
        {
            u8 syms[4];
            u8 sc = 0, k;
            if (def->type_mask & TYPE_LAND)
            {
                if (card_bytecode[def->bc_offset] == OP_ADD_MANA)
                {
                    u8 pm = card_bytecode[def->bc_offset + 1];
                    if (pm & COL_W) syms[sc++] = TILE_MANA_W;
                    if (pm & COL_U) syms[sc++] = TILE_MANA_U;
                    if (pm & COL_B) syms[sc++] = TILE_MANA_B;
                    if (pm & COL_R) syms[sc++] = TILE_MANA_R;
                    if (pm & COL_G) syms[sc++] = TILE_MANA_G;
                }
            }
            else
            {
                if (def->has_x && sc < 3) syms[sc++] = TILE_MANA_X;
                if (def->cost_generic > 0 && sc < 3)
                    syms[sc++] = (u8)(TILE_MANA_0 + ((def->cost_generic <= 6) ? def->cost_generic : 6));
                for (k = 0; k < def->cost_w && sc < 3; k++) syms[sc++] = TILE_MANA_W;
                for (k = 0; k < def->cost_u && sc < 3; k++) syms[sc++] = TILE_MANA_U;
                for (k = 0; k < def->cost_b && sc < 3; k++) syms[sc++] = TILE_MANA_B;
                for (k = 0; k < def->cost_r && sc < 3; k++) syms[sc++] = TILE_MANA_R;
                for (k = 0; k < def->cost_g && sc < 3; k++) syms[sc++] = TILE_MANA_G;
            }
            for (k = 0; k < sc; k++)
                uiSetTile(ui_bg2_map, (u8)(x0 + k), (u8)(y0 + 2), syms[k]);
        }
    }
}

/* Caixa inferior enxuta e sem poluicao visual (cores P1/P2 + destaques em Ouro) */
static void drawContextualActionBox(u8 focused)
{
    const char *a_act = "           ";
    const char *x_act = "X:NEXT     ";
    const char *zone_lbl = "HAND ";
    u8 a_col = TXT_WHITE;
    u8 z_col = playerTextColor(s_ui.viewer);

    if (s_ui.focus == FOCUS_YOUR_FIELD) zone_lbl = "FIELD";
    else if (s_ui.focus == FOCUS_OPP_FIELD)
    {
        zone_lbl = "OPP  ";
        z_col = playerTextColor((u8)(1 - s_ui.viewer));
    }

    /* Badge discreto da zona ativa (y=20) sem repetir controles */
    uiDrawStrCol(2, 20, z_col, zone_lbl);

    /* Caixa de status e acoes (y=21..25) — apenas 2 linhas espacadas! */
    uiDrawBox(ui_bg1_map, 0, 21, 32, 5);

    if (s_ui.focus == FOCUS_MULLIGAN)
    {
        uiDrawFmtCol(2, 22, playerTextColor(s_ui.viewer), "P%d OPENING HAND", (int)(s_ui.viewer + 1));
        uiDrawStrCol(2, 24, TXT_GOLD,  "A:KEEP");
        uiDrawStrCol(11, 24, TXT_WHITE, "B:MULLIGAN   Y:ART");
        return;
    }

    if (s_ui.mode == DUEL_MODE_CPU_VS_CPU)
    {
        uiDrawFmtCol(2, 22, playerTextColor(s_game.active_player), "%-28s", s_ui.status_msg);
        uiDrawStrCol(2, 24, TXT_WHITE, "CPU VS CPU       ST:MENU");
        return;
    }

    if (s_ui.focus == FOCUS_TARGET || s_ui.focus == FOCUS_BLOCK_ASSIGN)
    {
        uiDrawFmtCol(2, 22, TXT_GOLD,  "%-28s", s_ui.status_msg);
        uiDrawStrCol(2, 24, TXT_WHITE, "A:CONFIRM        B:CANCEL");
        return;
    }
    if (s_ui.focus == FOCUS_X_SELECT)
    {
        uiDrawFmtCol(2, 22, TXT_GOLD,  "%-28s", s_ui.status_msg);
        uiDrawStrCol(2, 24, TXT_WHITE, "L/R:X   A:OK     B:CANCEL");
        return;
    }

    /* Acao do botao X */
    if (s_game.stack_count > 0)
        x_act = "X:RESOLVE";
    else if (s_game.active_player != s_ui.viewer)
    {
        if (s_game.phase == PHASE_COMBAT_BLOCKERS)
            x_act = (s_game.combat.blocker_count > 0) ? "X:FIGHT! " : "X:PASS   ";
        else
            x_act = "X:PASS   ";
    }
    else
    {
        if (s_game.phase == PHASE_MAIN1)
            x_act = playerHasAnyAttacker(s_ui.viewer) ? "X:COMBAT " : "X:END    ";
        else if (s_game.phase == PHASE_COMBAT_ATTACKERS)
            x_act = (s_game.combat.attacker_count > 0) ? "X:ATTACK!" : "X:SKIP   ";
        else
            x_act = "X:END    ";
    }

    /* Acao do botao A */
    if (s_ui.mode == DUEL_MODE_1P_CPU && s_game.priority_player == 1)
    {
        a_act = "CPU TURN   ";
        a_col = TXT_P2;
        x_act = "         ";
    }
    else if (s_ui.focus == FOCUS_HAND && focused < s_game.card_count)
    {
        if (isHandCardPlayableNow(s_ui.viewer, focused))
        {
            a_col = TXT_GOLD;
            if (s_game.cards[focused].eff_type_mask & TYPE_LAND)
                a_act = "A:PLAY LAND";
            else if (s_game.stack_count > 0)
                a_act = "A:RESPOND  ";
            else
                a_act = "A:CAST     ";
        }
        else
            a_act = "           ";
    }
    else if (s_ui.focus == FOCUS_YOUR_FIELD && focused < s_game.card_count)
    {
        const CardInst *fci = &s_game.cards[focused];
        const CardDef  *fd  = mtgGetCardDef(fci);
        if (s_game.phase == PHASE_COMBAT_ATTACKERS && s_game.active_player == s_ui.viewer &&
            mtgCanAttack(&s_game, s_ui.viewer, focused))
        {
            a_act = "A:ATTACK!  "; a_col = TXT_GOLD;
        }
        else if (s_game.phase == PHASE_COMBAT_BLOCKERS && s_game.active_player != s_ui.viewer &&
                 !fci->blocking && !fci->cant_attack_block && !fci->tapped)
        {
            a_act = "A:BLOCK!   "; a_col = TXT_GOLD;
        }
        else if (mtgCanTapForMana(&s_game, s_ui.viewer, focused))
        {
            a_act = "A:MANA     "; a_col = TXT_GOLD;
        }
        else if (fd && (fd->act_cost & ACT_COST_R))
        {
            a_act = "A:+1/+0    "; a_col = TXT_GOLD;
        }
        else if (fci->cant_attack_block)
        {
            a_act = "PACIFIED   "; a_col = TXT_P2;
        }
    }

    uiDrawFmtCol(2, 22, TXT_WHITE, "%-28s", s_ui.status_msg);
    uiDrawStrCol(2, 24, a_col, a_act);
    uiDrawStrCol(14, 24, TXT_WHITE, x_act);
    uiDrawStrCol(25, 24, TXT_WHITE, "Y:ART");
}

static void drawTargetOverlayBG2(void)
{
    u8 i, start;
    char buf[20];

    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 2, 14, 28, 7);

    uiDrawStrCol(4, 15, TXT_GOLD, (s_ui.focus == FOCUS_TARGET) ? "SELECT TARGET:" : "BLOCK WHICH ATTACKER?");

    start = (s_ui.target_cursor >= 4) ? (u8)(s_ui.target_cursor - 3) : 0;
    for (i = 0; i < 4 && (u8)(start + i) < s_ui.target_count; i++)
    {
        u8 ti = (u8)(start + i);
        u8 tk = s_ui.target_kinds[ti];
        u16 tid = s_ui.target_ids[ti];
        char mark = (ti == s_ui.target_cursor) ? '>' : ' ';
        u8 row_col = (ti == s_ui.target_cursor) ? TXT_GOLD : TXT_WHITE;

        if (tk == TGT_KIND_PLAYER)
        {
            uiDrawFmtCol(4, (u8)(16 + i), (ti == s_ui.target_cursor) ? TXT_GOLD : playerTextColor((u8)tid),
                         "%c PLAYER %d (HP:%d)",
                         mark, (int)(tid + 1), (int)s_game.players[tid].life);
        }
        else if (tk == TGT_KIND_CARD && tid < s_game.card_count)
        {
            const CardInst *tc = &s_game.cards[tid];
            const CardDef  *td = mtgGetCardDef(tc);
            uiToUpperCopy(buf, tc->is_token ? "SOLDIER TOKEN" : (td ? td->name : "CARD"), 14);
            uiDrawFmtCol(4, (u8)(16 + i), (ti == s_ui.target_cursor) ? TXT_GOLD : playerTextColor(tc->controller),
                         "%c P%d %-14s %d/%d",
                         mark, (int)(tc->controller + 1), buf,
                         (int)tc->eff_power, (int)tc->eff_toughness);
        }
        else if (tk == TGT_KIND_STACK)
        {
            uiDrawFmtCol(4, (u8)(16 + i), row_col, "%c SPELL ON STACK #%u", mark, (unsigned)tid);
        }
    }
}

static void drawXSelectOverlayBG2(void)
{
    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 4, 15, 24, 5);
    uiDrawStrCol(6, 16, TXT_GOLD, "CHOOSE X FOR SPELL");
    uiDrawFmtCol(7, 18, TXT_P1, "< X = %2d > (MAX %d)", (int)s_ui.pending_x, (int)s_ui.pending_max_x);
}

static void renderPrivacyScreen(void)
{
    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 4, 9, 24, 9);
    uiClearText();
    uiDrawFmtCol(8, 11, playerTextColor(s_ui.viewer), "PLAYER %d READY", (int)(s_ui.viewer + 1));
    uiDrawStrCol(8, 14, TXT_GOLD, "PRESS START");
    uiFlushLayers(1, 1, 0xFFFF, 0);
}

static void renderGameOverScreen(void)
{
    if (!s_ui.match_recorded)
    {
        s_ui.match_recorded = 1;
        saveDataRecordMatch(s_ui.mode, s_game.result);
    }

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 4, 6, 24, 15);
    uiClearText();

    if (s_game.result == RESULT_DRAW)
        uiDrawStrCol(10, 8, TXT_GOLD, "MATCH DRAW!");
    else if (s_ui.mode == DUEL_MODE_1P_CPU)
        uiDrawStrCol(9, 8, (s_game.result == RESULT_P0_WIN) ? TXT_P1 : TXT_P2,
                     (s_game.result == RESULT_P0_WIN) ? "YOU VICTORY!" : "CPU VICTORY!");
    else
        uiDrawStrCol(8, 8, (s_game.result == RESULT_P0_WIN) ? TXT_P1 : TXT_P2,
                     (s_game.result == RESULT_P0_WIN) ? "PLAYER 1 WINS!" : "PLAYER 2 WINS!");

    uiDrawFmtCol(7, 11, TXT_P1, "P1 HP : %d", (int)s_game.players[0].life);
    uiDrawFmtCol(7, 12, TXT_P2, "P2 HP : %d", (int)s_game.players[1].life);

    if (s_ui.mode == DUEL_MODE_1P_CPU)
        uiDrawFmtCol(7, 14, TXT_GOLD, "CPU REC %02uW-%02uL",
                     (unsigned)g_save.cpu_wins, (unsigned)g_save.cpu_losses);
    else if (s_ui.mode == DUEL_MODE_2P_HOTSEAT)
        uiDrawFmtCol(7, 14, TXT_GOLD, "2P  REC %02u-%02u",
                     (unsigned)g_save.p1_wins_2p, (unsigned)g_save.p2_wins_2p);

    uiDrawStrCol(7, 17, TXT_GOLD,  "A:REMATCH");
    uiDrawStrCol(7, 18, TXT_WHITE, "B:MENU");
    uiFlushLayers(1, 1, 0xFFFF, 0);
}

static void renderPauseOverlay(void)
{
    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 6, 7, 20, 12);
    uiClearText();
    uiDrawStrCol(13, 8, TXT_GOLD, "PAUSE");
    uiDrawStrCol(9, 10, (s_ui.pause_cursor == 0) ? TXT_GOLD : TXT_WHITE, (s_ui.pause_cursor == 0) ? "> RESUME"    : "  RESUME");
    uiDrawStrCol(9, 12, (s_ui.pause_cursor == 1) ? TXT_GOLD : TXT_WHITE, (s_ui.pause_cursor == 1) ? "> PASS TURN" : "  PASS TURN");
    uiDrawStrCol(9, 14, (s_ui.pause_cursor == 2) ? TXT_GOLD : TXT_WHITE, (s_ui.pause_cursor == 2) ? "> QUIT"      : "  QUIT");

    /* Telemetria hardware 5A22/PPU (snesGetScanline) + status do save CRC-16 */
    uiDrawFmtCol(8, 16, TXT_P1, "SCAN:%03uL PK:%03uL",
                 (unsigned)s_ui.last_scanlines, (unsigned)s_ui.peak_scanlines);
    uiDrawStrCol(8, 17, TXT_WHITE, g_save_loaded_ok ? "SRAM CRC16: OK" : "SRAM CRC16: NEW");

    /* Apenas faixa BG2 linhas 7..19 (13 linhas = 832B) via VBlank DMA Queue! */
    uiFlushRows(0, 7, 13, 0xFFFF, 0);
}

static void renderDuelScreen(void)
{
    u8 v = s_ui.viewer;
    u8 opp = (u8)(1 - v);
    u8 focused;
    u8 target_hl = CARD_NONE;
    u8 x;
    u16 prof_start = snesGetScanline();

    if (s_game.result != RESULT_ONGOING)
    {
        renderGameOverScreen();
        return;
    }
    if (s_ui.privacy_wait)
    {
        renderPrivacyScreen();
        return;
    }

    rebuildFieldLists();
    focused = getFocusedCardIdx();

    if (s_ui.focus == FOCUS_ZOOM)
    {
        const CardInst *ci = (focused < s_game.card_count) ? &s_game.cards[focused] : (const CardInst *)0;
        u16 art_id = (ci && !ci->is_token) ? ci->def_id : CARD_RAISE_THE_ALARM;
        char aura_str[18];
        aura_str[0] = '\0';

        if (ci && ci->zone == ZONE_BATTLEFIELD)
        {
            if ((ci->eff_type_mask & TYPE_AURA) && ci->attached_to < s_game.card_count)
            {
                const CardInst *at = &s_game.cards[ci->attached_to];
                const CardDef  *ad = mtgGetCardDef(at);
                char tn[12];
                uiToUpperCopy(tn, at->is_token ? "TOKEN" : (ad ? ad->name : "CARD"), 11);
                aura_str[0]='O'; aura_str[1]='N'; aura_str[2]=':'; aura_str[3]=' ';
                strcpy(aura_str + 4, tn);
            }
            else
            {
                u8 aidx = findAuraAttachedTo(focused);
                if (aidx != CARD_NONE)
                {
                    const CardDef *ad = mtgGetCardDef(&s_game.cards[aidx]);
                    char an[12];
                    uiToUpperCopy(an, ad ? ad->name : "AURA", 11);
                    aura_str[0]='B'; aura_str[1]='Y'; aura_str[2]=':'; aura_str[3]=' ';
                    strcpy(aura_str + 4, an);
                }
            }
        }

        uiDrawInspectPopup(art_id, ci ? ci->is_token : 0,
                           ci ? ci->eff_power : 0,
                           ci ? ci->eff_toughness : 0,
                           ci ? ci->tapped : 0,
                           aura_str);
        return;
    }

    if (s_ui.focus == FOCUS_PAUSE)
    {
        renderPauseOverlay();
        return;
    }

    if ((s_ui.focus == FOCUS_TARGET || s_ui.focus == FOCUS_BLOCK_ASSIGN) &&
        s_ui.target_count > 0 && s_ui.target_kinds[s_ui.target_cursor] == TGT_KIND_CARD)
    {
        target_hl = (u8)s_ui.target_ids[s_ui.target_cursor];
    }
    else if (focused < s_game.card_count && s_game.cards[focused].zone == ZONE_BATTLEFIELD &&
             (s_game.cards[focused].eff_type_mask & TYPE_AURA) &&
             s_game.cards[focused].attached_to < s_game.card_count)
    {
        /* Ao focar uma Aura no campo, a seta dourada destaca automaticamente a criatura encantada! */
        target_hl = s_game.cards[focused].attached_to;
    }

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearText();

    /* y=1: HUD Oponente colorido (Coral P2/CPU ou Ciano P1) */
    for (x = 0; x < 32; x++)
        uiSetTile(ui_bg1_map, x, 1, TILE_HUD_BAR);
    {
        const char *opp_lbl = (s_ui.mode == DUEL_MODE_CPU_VS_CPU) ? "C2 " :
                              (s_ui.mode == DUEL_MODE_1P_CPU && opp == 1) ? "CPU" :
                              (opp == 0 ? "P1 " : "P2 ");
        uiDrawFmtCol(1, 1, playerTextColor(opp), "%s HP:%2d",
                     opp_lbl, (int)s_game.players[opp].life);
        uiDrawFmtCol(12, 1, TXT_WHITE, "H:%d D:%02d",
                     (int)s_game.players[opp].zones[ZONE_HAND].count,
                     (int)s_game.players[opp].zones[ZONE_LIBRARY].count);
        uiDrawStrCol(24, 1, s_ui.full_control ? TXT_GOLD : TXT_WHITE,
                     s_ui.full_control ? "[FULL]" : "[AUTO]");
    }

    /* y=2: Zona de Mana do Oponente */
    drawManaRow(opp, 2, 0);

    /* y=4..6: Campo do Oponente (y=3 para cursor) */
    drawBattlefieldRow(s_ui.opp_nonlands, s_ui.opp_nonland_cnt, 4,
                       (s_ui.focus == FOCUS_OPP_FIELD), s_ui.opp_field_cursor, target_hl);

    /* y=7: BARRA VISUAL DE FASES (YOUR/CPU + [M1] [ATK] [BLK] [M2] ou STACK) */
    drawPhaseStepperBar(7);

    /* y=9..11: Seu Campo (y=8 para cursor) */
    drawBattlefieldRow(s_ui.your_nonlands, s_ui.your_nonland_cnt, 9,
                       (s_ui.focus == FOCUS_YOUR_FIELD), s_ui.your_field_cursor, target_hl);

    /* y=12: Sua Zona de Mana + Sua Vida */
    drawManaRow(v, 12, 1);

    /* y=13: Barra da Carta Focada (fundo limpo, texto super legivel!) */
    drawFocusedCardBar(focused, 13);

    /* y=14..20: BG2 Overlay (Mao ou Popup Target/X) */
    if (s_ui.focus == FOCUS_TARGET || s_ui.focus == FOCUS_BLOCK_ASSIGN)
        drawTargetOverlayBG2();
    else if (s_ui.focus == FOCUS_X_SELECT)
        drawXSelectOverlayBG2();
    else
        drawHandOverlayBG2();

    /* y=20..25: Indicador de Zona + Caixa de Status & Acoes Contextuais */
    drawContextualActionBox(focused);

    recordProfileSample(prof_start);
    uiFlushLayers(1, 1, 0xFFFF, 0);
}

/* Avanca fases vazias + Auto-Pass inteligente no turno da CPU quando humano nao tem jogadas! */
static void autoAdvanceAndSmartPass(void)
{
    u8 guard = 0;
    while (s_game.result == RESULT_ONGOING && guard < 12)
    {
        u8 ph = s_game.phase;

        /* 1. Fases estruturais sem decisao quando Stack vazia */
        if (s_game.stack_count == 0 &&
            (ph == PHASE_UPKEEP || ph == PHASE_DRAW ||
             ph == PHASE_COMBAT_BEGIN || ph == PHASE_COMBAT_FIRST_STRIKE ||
             ph == PHASE_COMBAT_DAMAGE || ph == PHASE_COMBAT_END ||
             ph == PHASE_END_STEP))
        {
            mtgAdvancePhase(&s_game);
            s_ui.dirty = 1;
            guard++;
            continue;
        }

        /* 2. Em 1P vs CPU (quando NAO esta em Full Control!): auto-pass inteligente */
        if (s_ui.mode == DUEL_MODE_1P_CPU && !s_ui.full_control && s_game.priority_player == 0)
        {
            if (s_game.active_player == 1)
            {
                if (ph == PHASE_COMBAT_BLOCKERS && s_game.stack_count == 0)
                {
                    if (!playerHasAnyBlocker(0) && !playerHasAnyLegalResponse(0))
                    {
                        mtgPassPriority(&s_game);
                        setStatus("CPU ATTACKS (NO BLOCKERS)");
                        s_ui.dirty = 1;
                        guard++;
                        continue;
                    }
                    break; /* Tem bloqueador ou resposta: para no humano! */
                }
                if (!playerHasAnyLegalResponse(0))
                {
                    mtgPassPriority(&s_game);
                    s_ui.dirty = 1;
                    guard++;
                    continue;
                }
            }
            else if (ph == PHASE_COMBAT_ATTACKERS && s_game.stack_count == 0 &&
                     s_game.combat.attacker_count == 0 && !playerHasAnyAttacker(0))
            {
                /* Se voce tem criatura pacificada no campo, avisa claramente por que pulou combate! */
                u8 i, has_pac = 0;
                const ZoneList *bf = &s_game.players[0].zones[ZONE_BATTLEFIELD];
                for (i = 0; i < bf->count; i++)
                    if (s_game.cards[bf->cards[i]].cant_attack_block)
                        has_pac = 1;
                if (has_pac)
                    setStatus("PACIFIED! CANNOT ATTACK");
                mtgAdvancePhase(&s_game);
                s_ui.dirty = 1;
                guard++;
                continue;
            }
        }
        break;
    }
}

static void syncViewerFor2P(void)
{
    if (s_ui.mode != DUEL_MODE_2P_HOTSEAT || s_game.result != RESULT_ONGOING)
        return;

    if (s_game.priority_player != s_ui.viewer)
    {
        s_ui.viewer       = s_game.priority_player;
        s_ui.privacy_wait = 1;
        s_ui.focus        = FOCUS_HAND;
        s_ui.hand_cursor  = 0;
        s_ui.dirty        = 1;
    }
}

static u16 readCurrentPadDown(void)
{
    if (s_ui.mode == DUEL_MODE_2P_HOTSEAT && s_ui.viewer == 1)
        return (u16)(padsDown(1) | padsDown(0));
    return padsDown(0);
}

static void handleConfirmHandCard(void)
{
    u8 p = s_ui.viewer;
    const ZoneList *hand = &s_game.players[p].zones[ZONE_HAND];
    u8 cidx, flt, err;
    const CardDef *def;

    if (hand->count == 0)
        return;

    cidx = hand->cards[s_ui.hand_cursor];
    def  = mtgGetCardDef(&s_game.cards[cidx]);
    if (!def)
        return;

    if (def->type_mask & TYPE_LAND)
    {
        err = mtgPlayLand(&s_game, p, cidx);
        setStatus((err == ACT_OK) ? "PLAYED LAND!" : errMessage(err));
        s_ui.dirty = 1;
        return;
    }

    if (def->has_x)
    {
        u8 max_x = countPotentialMana(p);
        if (max_x <= def->cmc)
        {
            setStatus("NOT ENOUGH MANA FOR X!");
            s_ui.dirty = 1;
            return;
        }
        s_ui.pending_card_idx = cidx;
        s_ui.pending_max_x    = (u8)(max_x - def->cmc);
        s_ui.pending_x        = (s_ui.pending_max_x >= 1) ? 1 : 0;
        s_ui.focus            = FOCUS_X_SELECT;
        setStatus("SET X VALUE FOR SPELL");
        s_ui.dirty = 1;
        return;
    }

    flt = uiGetSpellFilter(def);
    if (flt != TGT_NONE)
    {
        if (buildTargetListForCard(p, cidx) == 0)
        {
            setStatus("NO VALID TARGETS!");
            s_ui.dirty = 1;
            return;
        }
        s_ui.pending_card_idx = cidx;
        s_ui.pending_x        = 0;
        s_ui.focus            = FOCUS_TARGET;
        setStatus("CHOOSE TARGET (A:OK B:NO)");
        s_ui.dirty = 1;
        return;
    }

    err = mtgCastSpell(&s_game, p, cidx, TGT_KIND_NONE, 0, 0);
    setStatus((err == ACT_OK) ? "ON STACK! PRESS X:RESOLVE" : errMessage(err));
    s_ui.dirty = 1;
}

static void handleConfirmYourField(void)
{
    u8 p = s_ui.viewer;
    u8 cidx, err;
    const CardInst *ci;

    if (s_ui.your_nonland_cnt == 0)
        return;
    cidx = s_ui.your_nonlands[s_ui.your_field_cursor];
    ci   = &s_game.cards[cidx];

    /* Em COMBAT_ATTACKERS: se pode atacar, declara atacante; se JA esta atacando, pode ativar pump! */
    if (s_game.phase == PHASE_COMBAT_ATTACKERS && s_game.active_player == p)
    {
        if (!ci->attacking)
        {
            if (ci->cant_attack_block)
            {
                setStatus("PACIFIED! CANNOT ATTACK");
                s_ui.dirty = 1;
                return;
            }
            err = mtgDeclareAttacker(&s_game, p, cidx);
            setStatus((err == ACT_OK) ? "ATTACKER READY! X:ATTACK!" : errMessage(err));
            s_ui.dirty = 1;
            return;
        }
        /* Ja esta atacando -> cai abaixo para permitir ativar {R}: +1/+0 (Shivan Dragon)! */
    }

    /* Em COMBAT_BLOCKERS: se defensor e ainda nao bloqueou, escolhe atacante; senao permite pump! */
    if (s_game.phase == PHASE_COMBAT_BLOCKERS && s_game.active_player != p && !ci->blocking)
    {
        if (ci->cant_attack_block)
        {
            setStatus("PACIFIED! CANNOT BLOCK");
            s_ui.dirty = 1;
            return;
        }
        if (buildBlockerTargets(cidx) == 0)
        {
            setStatus("CANNOT BLOCK ANY ATTACKER");
            s_ui.dirty = 1;
            return;
        }
        s_ui.pending_card_idx = cidx;
        s_ui.focus            = FOCUS_BLOCK_ASSIGN;
        setStatus("PICK ATTACKER TO BLOCK");
        s_ui.dirty = 1;
        return;
    }

    if (mtgCanTapForMana(&s_game, p, cidx))
    {
        err = mtgTapForMana(&s_game, p, cidx, 0);
        setStatus((err == ACT_OK) ? "ADDED MANA TO POOL!" : errMessage(err));
        s_ui.dirty = 1;
        return;
    }

    err = mtgActivateAbility(&s_game, p, cidx, TGT_KIND_NONE, 0);
    setStatus((err == ACT_OK) ? "ABILITY ON STACK! X:RESOLVE" : errMessage(err));
    s_ui.dirty = 1;
}

/* Executa Mulligan (estilo MTG Pocket): devolve mao ao grimorio, embaralha e compra 7-N */
static void performMulligan(u8 player)
{
    ZoneList *hand = &s_game.players[player].zones[ZONE_HAND];
    u8 draw_cnt;

    while (hand->count > 0)
        mtgMoveZone(&s_game, hand->cards[hand->count - 1], ZONE_LIBRARY);

    mtgShuffleLibrary(&s_game, player);
    s_ui.mulligan_count++;
    draw_cnt = (s_ui.mulligan_count < 4) ? (u8)(MAX_HAND_SIZE - s_ui.mulligan_count) : 4;
    mtgDrawCards(&s_game, player, draw_cnt);
    s_ui.hand_cursor = 0;
}

void duelStart(u8 mode, u8 deck_p0, u8 deck_p1, u16 seed)
{
    memset(&s_ui, 0, sizeof(s_ui));
    s_ui.mode         = mode;
    s_ui.deck_p0      = deck_p0;
    s_ui.deck_p1      = deck_p1;
    s_ui.match_seed   = (seed == 0) ? 1337 : seed;
    s_ui.viewer       = 0;
    s_ui.full_control = g_save.full_control;
    s_ui.dirty        = 1;

    mtgInitGame(&s_game, s_ui.match_seed);
    mtgLoadDeckPreset(&s_game, 0, deck_p0);
    mtgLoadDeckPreset(&s_game, 1, deck_p1);
    mtgStartMatch(&s_game, 0);

    if (mode == DUEL_MODE_CPU_VS_CPU)
    {
        s_ui.focus = FOCUS_HAND;
        setStatus("CPU VS CPU DUEL START!");
    }
    else
    {
        /* Fase de Mulligan inicial (inspirado em MTG Pocket!) */
        s_ui.focus           = FOCUS_MULLIGAN;
        s_ui.mulligan_player = 0;
        s_ui.mulligan_count  = 0;
        setStatus("KEEP HAND OR MULLIGAN?");
    }
    renderDuelScreen();
    s_ui.dirty = 0;
}

u8 duelUpdateFrame(void)
{
    u16 pad;

    if (s_game.result != RESULT_ONGOING)
    {
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        pad = (u16)(padsDown(0) | padsDown(1));
        if (pad & (KEY_A | KEY_START))
        {
            duelStart(s_ui.mode, s_ui.deck_p0, s_ui.deck_p1, (u16)(s_ui.match_seed + 37));
            return DUEL_RET_CONTINUE;
        }
        if (pad & KEY_B)
            return DUEL_RET_TO_MENU;
        return DUEL_RET_CONTINUE;
    }

    if (s_ui.privacy_wait)
    {
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        pad = (u16)(padsDown(0) | padsDown(1));
        if (pad & (KEY_START | KEY_A))
        {
            s_ui.privacy_wait = 0;
            s_ui.dirty        = 1;
        }
        return DUEL_RET_CONTINUE;
    }

    /* Fase de Mulligan inicial (antes do turno 1 comecar!) */
    if (s_ui.focus == FOCUS_MULLIGAN)
    {
        u8 hcnt = s_game.players[s_ui.viewer].zones[ZONE_HAND].count;
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        pad = readCurrentPadDown();
        if ((pad & KEY_LEFT) && hcnt > 0)
        {
            s_ui.hand_cursor = (s_ui.hand_cursor == 0) ? (u8)(hcnt - 1) : (u8)(s_ui.hand_cursor - 1);
            s_ui.dirty = 1;
        }
        else if ((pad & KEY_RIGHT) && hcnt > 0)
        {
            s_ui.hand_cursor = (u8)snesMod16x8((u16)(s_ui.hand_cursor + 1), hcnt);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_Y)
        {
            s_ui.focus_before_zoom = FOCUS_MULLIGAN;
            s_ui.focus             = FOCUS_ZOOM;
            s_ui.dirty             = 1;
        }
        else if (pad & KEY_B)
        {
            if (s_ui.mulligan_count < 3)
                performMulligan(s_ui.viewer);
            s_ui.dirty = 1;
        }
        else if (pad & (KEY_A | KEY_START))
        {
            if (s_ui.mode == DUEL_MODE_2P_HOTSEAT && s_ui.mulligan_player == 0)
            {
                s_ui.mulligan_player = 1;
                s_ui.mulligan_count  = 0;
                s_ui.viewer          = 1;
                s_ui.hand_cursor     = 0;
                s_ui.privacy_wait    = 1;
                s_ui.dirty           = 1;
            }
            else
            {
                if (s_ui.mode == DUEL_MODE_2P_HOTSEAT)
                {
                    s_ui.viewer       = 0;
                    s_ui.privacy_wait = 1;
                }
                s_ui.focus       = FOCUS_HAND;
                s_ui.hand_cursor = 0;
                setStatus((s_ui.mode == DUEL_MODE_1P_CPU) ? "YOUR TURN! PLAY LAND/CAST" : "P1 TURN! PLAY LAND/CAST");
                s_ui.dirty = 1;
            }
        }
        return DUEL_RET_CONTINUE;
    }

    autoAdvanceAndSmartPass();
    syncViewerFor2P();
    if (s_ui.privacy_wait || s_game.result != RESULT_ONGOING)
    {
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        return DUEL_RET_CONTINUE;
    }

    /* Modo CPU VS CPU (Assistir 2 IAs duelando, inspirado em MTG Pocket!) */
    if (s_ui.mode == DUEL_MODE_CPU_VS_CPU && s_ui.focus != FOCUS_PAUSE)
    {
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        pad = padsDown(0);
        if (pad & (KEY_START | KEY_B))
            return DUEL_RET_TO_MENU;
        if (s_ui.cpu_timer < 12)
        {
            s_ui.cpu_timer++;
            return DUEL_RET_CONTINUE;
        }
        s_ui.cpu_timer = 0;
        {
            u16 ai_start = snesGetScanline();
            mtgAiTakeStep(&s_game, s_game.priority_player, s_ui.status_msg, sizeof(s_ui.status_msg));
            recordProfileSample(ai_start);
        }
        autoAdvanceAndSmartPass();
        s_ui.dirty = 1;
        return DUEL_RET_CONTINUE;
    }

    if (s_ui.mode == DUEL_MODE_1P_CPU && s_game.priority_player == 1 &&
        s_ui.focus != FOCUS_ZOOM && s_ui.focus != FOCUS_PAUSE)
    {
        u8 prev_ap = s_game.active_player;
        if (s_ui.dirty) { renderDuelScreen(); s_ui.dirty = 0; }
        if (s_ui.cpu_timer < CPU_STEP_DELAY)
        {
            s_ui.cpu_timer++;
            return DUEL_RET_CONTINUE;
        }
        s_ui.cpu_timer = 0;
        {
            u16 ai_start = snesGetScanline();
            mtgAiTakeStep(&s_game, 1, s_ui.status_msg, sizeof(s_ui.status_msg));
            recordProfileSample(ai_start);
        }
        autoAdvanceAndSmartPass();

        if (s_game.priority_player == 0 && s_game.phase == PHASE_COMBAT_BLOCKERS)
        {
            s_ui.focus = FOCUS_YOUR_FIELD;
            setStatus("CPU ATTACKS! PICK BLOCKERS");
        }
        else if (s_game.priority_player == 0 && s_game.phase == PHASE_COMBAT_ATTACKERS &&
                 s_game.active_player == 0)
        {
            s_ui.focus = FOCUS_YOUR_FIELD;
            setStatus("COMBAT! PICK ATTACKERS");
        }
        else if (s_game.priority_player == 0 && s_game.active_player == 0 && prev_ap == 1)
        {
            s_ui.focus = FOCUS_HAND;
            setStatus("YOUR TURN! PLAY LAND/CAST");
        }
        else if (s_game.priority_player == 0 && s_game.stack_count > 0)
        {
            s_ui.focus = FOCUS_HAND;
            setStatus("RESPOND OR PRESS X:RESOLVE");
        }
        s_ui.dirty = 1;
        return DUEL_RET_CONTINUE;
    }

    pad = readCurrentPadDown();

    if (s_ui.focus == FOCUS_ZOOM)
    {
        if (pad & (KEY_B | KEY_Y))
        {
            s_ui.focus = s_ui.focus_before_zoom;
            s_ui.dirty = 1;
        }
    }
    else if (s_ui.focus == FOCUS_PAUSE)
    {
        if (pad & KEY_UP)
        {
            s_ui.pause_cursor = (s_ui.pause_cursor == 0) ? 2 : (u8)(s_ui.pause_cursor - 1);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_DOWN)
        {
            s_ui.pause_cursor = (u8)snesMod16x8((u16)(s_ui.pause_cursor + 1), 3);
            s_ui.dirty = 1;
        }
        else if (pad & (KEY_B | KEY_START))
        {
            s_ui.focus = FOCUS_HAND;
            s_ui.dirty = 1;
        }
        else if (pad & KEY_A)
        {
            if (s_ui.pause_cursor == 0)
            {
                s_ui.focus = FOCUS_HAND;
                s_ui.dirty = 1;
            }
            else if (s_ui.pause_cursor == 1)
            {
                mtgEndTurn(&s_game);
                autoAdvanceAndSmartPass();
                syncViewerFor2P();
                s_ui.focus = FOCUS_HAND;
                setStatus("TURN PASSED");
                s_ui.dirty = 1;
            }
            else
            {
                return DUEL_RET_TO_MENU;
            }
        }
    }
    else if (s_ui.focus == FOCUS_X_SELECT)
    {
        if ((pad & KEY_LEFT) && s_ui.pending_x > 1)
        {
            s_ui.pending_x--;
            s_ui.dirty = 1;
        }
        else if ((pad & KEY_RIGHT) && s_ui.pending_x < s_ui.pending_max_x)
        {
            s_ui.pending_x++;
            s_ui.dirty = 1;
        }
        else if (pad & KEY_B)
        {
            s_ui.focus = FOCUS_HAND;
            setStatus("CANCELLED");
            s_ui.dirty = 1;
        }
        else if (pad & KEY_A)
        {
            if (buildTargetListForCard(s_ui.viewer, s_ui.pending_card_idx) == 0)
            {
                s_ui.focus = FOCUS_HAND;
                setStatus("NO VALID TARGETS!");
            }
            else
            {
                s_ui.focus = FOCUS_TARGET;
                setStatus("PICK TARGET FOR X SPELL");
            }
            s_ui.dirty = 1;
        }
    }
    else if (s_ui.focus == FOCUS_TARGET)
    {
        if (pad & KEY_UP)
        {
            s_ui.target_cursor = (s_ui.target_cursor == 0) ? (u8)(s_ui.target_count - 1) : (u8)(s_ui.target_cursor - 1);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_DOWN)
        {
            s_ui.target_cursor = (u8)snesMod16x8((u16)(s_ui.target_cursor + 1), s_ui.target_count);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_B)
        {
            s_ui.focus = FOCUS_HAND;
            setStatus("CANCELLED");
            s_ui.dirty = 1;
        }
        else if (pad & KEY_A)
        {
            u8 err = mtgCastSpell(&s_game, s_ui.viewer, s_ui.pending_card_idx,
                                  s_ui.target_kinds[s_ui.target_cursor],
                                  s_ui.target_ids[s_ui.target_cursor],
                                  s_ui.pending_x);
            s_ui.focus = FOCUS_HAND;
            setStatus((err == ACT_OK) ? "ON STACK! PRESS X:RESOLVE" : errMessage(err));
            s_ui.dirty = 1;
        }
    }
    else if (s_ui.focus == FOCUS_BLOCK_ASSIGN)
    {
        if (pad & KEY_UP)
        {
            s_ui.target_cursor = (s_ui.target_cursor == 0) ? (u8)(s_ui.target_count - 1) : (u8)(s_ui.target_cursor - 1);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_DOWN)
        {
            s_ui.target_cursor = (u8)snesMod16x8((u16)(s_ui.target_cursor + 1), s_ui.target_count);
            s_ui.dirty = 1;
        }
        else if (pad & KEY_B)
        {
            s_ui.focus = FOCUS_YOUR_FIELD;
            setStatus("CANCELLED BLOCK");
            s_ui.dirty = 1;
        }
        else if (pad & KEY_A)
        {
            u8 err = mtgDeclareBlocker(&s_game, s_ui.viewer, s_ui.pending_card_idx,
                                       (u8)s_ui.target_ids[s_ui.target_cursor]);
            s_ui.focus = FOCUS_YOUR_FIELD;
            setStatus((err == ACT_OK) ? "BLOCKER SET! X:FIGHT!" : errMessage(err));
            s_ui.dirty = 1;
        }
    }
    else
    {
        if (pad & KEY_START)
        {
            s_ui.pause_cursor = 0;
            s_ui.focus        = FOCUS_PAUSE;
            s_ui.dirty        = 1;
        }
        else if (pad & KEY_SELECT)
        {
            s_ui.full_control   = (u8)(1 - s_ui.full_control);
            g_save.full_control = s_ui.full_control;
            saveDataCommit();
            setStatus(s_ui.full_control ? "FULL CONTROL: ON" : "AUTO-PASS: ON");
            s_ui.dirty = 1;
        }
        else if (pad & KEY_Y)
        {
            s_ui.focus_before_zoom = s_ui.focus;
            s_ui.focus             = FOCUS_ZOOM;
            s_ui.dirty             = 1;
        }
        else if (pad & (KEY_R | KEY_UP))
        {
            if (s_ui.focus == FOCUS_HAND)            s_ui.focus = FOCUS_YOUR_FIELD;
            else if (s_ui.focus == FOCUS_YOUR_FIELD) s_ui.focus = FOCUS_OPP_FIELD;
            else if (pad & KEY_R)                    s_ui.focus = FOCUS_HAND;
            s_ui.dirty = 1;
        }
        else if (pad & (KEY_L | KEY_DOWN))
        {
            if (s_ui.focus == FOCUS_OPP_FIELD)       s_ui.focus = FOCUS_YOUR_FIELD;
            else if (s_ui.focus == FOCUS_YOUR_FIELD) s_ui.focus = FOCUS_HAND;
            else if (pad & KEY_L)                    s_ui.focus = FOCUS_OPP_FIELD;
            s_ui.dirty = 1;
        }
        else if (pad & KEY_X)
        {
            u8 prev_phase = s_game.phase;
            u8 had_stack  = s_game.stack_count;

            /* Se estamos no nosso MAIN1 sem atacantes e apertamos X, ou em MAIN2,
               em 1P vs CPU passa direto ate o fim do turno se nada for interromper */
            mtgPassPriority(&s_game);
            autoAdvanceAndSmartPass();
            syncViewerFor2P();

            if (s_game.phase == PHASE_COMBAT_ATTACKERS && s_game.active_player == s_ui.viewer)
            {
                s_ui.focus = FOCUS_YOUR_FIELD;
                setStatus("COMBAT! PICK ATTACKERS");
            }
            else if (s_game.phase == PHASE_COMBAT_BLOCKERS && s_game.active_player != s_ui.viewer)
            {
                s_ui.focus = FOCUS_YOUR_FIELD;
                setStatus("PICK BLOCKERS OR X:NO BLK");
            }
            else if (had_stack > s_game.stack_count)
                setStatus("SPELL RESOLVED!");
            else if (s_game.phase == PHASE_MAIN2 && s_game.active_player == s_ui.viewer)
            {
                s_ui.focus = FOCUS_HAND;
                setStatus("MAIN 2 - CAST OR X:END");
            }
            else if (s_game.phase != prev_phase)
                setStatus("NEXT PHASE");
            else
                setStatus("PASSED PRIORITY");
            s_ui.dirty = 1;
        }
        else if (s_ui.focus == FOCUS_HAND)
        {
            u8 hcnt = s_game.players[s_ui.viewer].zones[ZONE_HAND].count;
            if ((pad & KEY_LEFT) && hcnt > 0)
            {
                s_ui.hand_cursor = (s_ui.hand_cursor == 0) ? (u8)(hcnt - 1) : (u8)(s_ui.hand_cursor - 1);
                s_ui.dirty = 1;
            }
            else if ((pad & KEY_RIGHT) && hcnt > 0)
            {
                s_ui.hand_cursor = (u8)((s_ui.hand_cursor + 1) % hcnt);
                s_ui.dirty = 1;
            }
            else if (pad & KEY_A)
            {
                handleConfirmHandCard();
            }
        }
        else if (s_ui.focus == FOCUS_YOUR_FIELD)
        {
            if ((pad & KEY_LEFT) && s_ui.your_nonland_cnt > 0)
            {
                s_ui.your_field_cursor = (s_ui.your_field_cursor == 0)
                    ? (u8)(s_ui.your_nonland_cnt - 1) : (u8)(s_ui.your_field_cursor - 1);
                s_ui.dirty = 1;
            }
            else if ((pad & KEY_RIGHT) && s_ui.your_nonland_cnt > 0)
            {
                s_ui.your_field_cursor = (u8)snesMod16x8((u16)(s_ui.your_field_cursor + 1), s_ui.your_nonland_cnt);
                s_ui.dirty = 1;
            }
            else if (pad & KEY_A)
            {
                handleConfirmYourField();
            }
            else if (pad & KEY_B)
            {
                s_ui.focus = FOCUS_HAND;
                s_ui.dirty = 1;
            }
        }
        else if (s_ui.focus == FOCUS_OPP_FIELD)
        {
            if ((pad & KEY_LEFT) && s_ui.opp_nonland_cnt > 0)
            {
                s_ui.opp_field_cursor = (s_ui.opp_field_cursor == 0)
                    ? (u8)(s_ui.opp_nonland_cnt - 1) : (u8)(s_ui.opp_field_cursor - 1);
                s_ui.dirty = 1;
            }
            else if ((pad & KEY_RIGHT) && s_ui.opp_nonland_cnt > 0)
            {
                s_ui.opp_field_cursor = (u8)snesMod16x8((u16)(s_ui.opp_field_cursor + 1), s_ui.opp_nonland_cnt);
                s_ui.dirty = 1;
            }
            else if (pad & KEY_B)
            {
                s_ui.focus = FOCUS_HAND;
                s_ui.dirty = 1;
            }
        }
    }

    if (s_ui.dirty)
    {
        renderDuelScreen();
        s_ui.dirty = 0;
    }

    return DUEL_RET_CONTINUE;
}
