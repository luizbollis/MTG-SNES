/*
 * MTG_SNES — Fase 3: IA Basica Portatil (C99/65816, zero malloc/float)
 */
#include <string.h>
#include "ai_basic.h"

static void setMsg(char *dst, u8 cap, const char *prefix, const char *name)
{
    u8 p = 0;
    u8 i = 0;
    if (!dst || cap < 2)
        return;

    while (prefix[i] && p + 1 < cap)
        dst[p++] = prefix[i++];

    if (name)
    {
        i = 0;
        while (name[i] && p + 1 < cap)
        {
            char ch = name[i++];
            if (ch >= 'a' && ch <= 'z')
                ch = (char)(ch - 'a' + 'A');
            dst[p++] = ch;
        }
    }
    dst[p] = '\0';
}

/* Conta mana potencial disponivel (pool + permanentes desviradas) */
static u8 countAvailableMana(const GameState *g, u8 player)
{
    u8 total = mtgManaTotal(&g->players[player].pool);
    const ZoneList *bf = &g->players[player].zones[ZONE_BATTLEFIELD];
    u8 i;
    for (i = 0; i < bf->count; i++)
    {
        if (mtgCanTapForMana(g, player, bf->cards[i]))
            total++;
    }
    return total;
}

/* Encontra melhor criatura alvo do oponente (maior poder + resistencia) */
static u8 findBestOppCreature(const GameState *g, u8 ai_player, u8 src_col, u8 filter)
{
    u8 opp = (u8)(1 - ai_player);
    const ZoneList *bf = &g->players[opp].zones[ZONE_BATTLEFIELD];
    u8 best = CARD_NONE;
    s16 best_score = -100;
    u8 i;

    for (i = 0; i < bf->count; i++)
    {
        u8 cidx = bf->cards[i];
        const CardInst *ci = &g->cards[cidx];
        s16 sc;
        if (!mtgIsValidTarget(g, ai_player, src_col, filter, TGT_KIND_CARD, cidx))
            continue;
        sc = (s16)(ci->eff_power * 3 + ci->eff_toughness * 2);
        if (ci->eff_keywords & KW_FLYING)    sc += 3;
        if (ci->eff_keywords & KW_DEATHTOUCH) sc += 3;
        if (ci->eff_keywords & KW_LIFELINK)   sc += 2;
        if (ci->cant_attack_block)           sc -= 8;
        if (sc > best_score)
        {
            best_score = sc;
            best = cidx;
        }
    }
    return best;
}

/* Encontra melhor criatura propria (para Giant Growth / buffs) */
static u8 findBestOwnCreature(const GameState *g, u8 ai_player, u8 src_col)
{
    const ZoneList *bf = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
    u8 best = CARD_NONE;
    s16 best_score = -100;
    u8 i;

    for (i = 0; i < bf->count; i++)
    {
        u8 cidx = bf->cards[i];
        const CardInst *ci = &g->cards[cidx];
        s16 sc;
        if (!mtgIsValidTarget(g, ai_player, src_col, TGT_CREATURE, TGT_KIND_CARD, cidx))
            continue;
        sc = (s16)(ci->eff_power * 2 + ci->eff_toughness);
        if (ci->attacking) sc += 10;
        if (ci->blocking)  sc += 8;
        if (sc > best_score)
        {
            best_score = sc;
            best = cidx;
        }
    }
    return best;
}

/* Tenta escolher alvo e conjurar uma carta da mao da IA */
static u8 tryCastCardFromHand(GameState *g, u8 ai_player, u8 cidx, char *msg, u8 cap)
{
    const CardInst *ci = &g->cards[cidx];
    const CardDef  *def = mtgGetCardDef(ci);
    u8 opp = (u8)(1 - ai_player);
    u8 op;
    u8 tgt_kind = TGT_KIND_NONE;
    u16 tgt_id  = 0;
    u8 x_val    = 0;

    if (!def)
        return 0;

    /* Auras: OP_AURA_PUMP em criatura propria; Pacifism/Control Magic em criatura inimiga */
    if (def->type_mask & TYPE_AURA)
    {
        u8 aura_op = card_bytecode[def->bc_offset];
        u8 t = (aura_op == OP_AURA_PUMP)
               ? findBestOwnCreature(g, ai_player, def->color_mask)
               : findBestOppCreature(g, ai_player, def->color_mask, TGT_CREATURE);
        if (t == CARD_NONE)
            return 0;
        tgt_kind = TGT_KIND_CARD;
        tgt_id   = t;
    }
    else if (def->type_mask & (TYPE_INSTANT | TYPE_SORCERY))
    {
        op = card_bytecode[def->bc_offset];
        switch (op)
        {
            case OP_COUNTER:
            {
                /* So usa Counterspell se houver spell do oponente no topo da pilha */
                if (g->stack_count == 0)
                    return 0;
                if (g->stack[g->stack_count - 1].controller == ai_player ||
                    g->stack[g->stack_count - 1].kind != STACK_SPELL)
                    return 0;
                tgt_kind = TGT_KIND_STACK;
                tgt_id   = g->stack[g->stack_count - 1].uid;
                break;
            }
            case OP_DEAL_DAMAGE:
            {
                u8 flt = card_bytecode[def->bc_offset + 1];
                u8 dmg = card_bytecode[def->bc_offset + 2];
                if (dmg == 0xFF)
                {
                    u8 avail = countAvailableMana(g, ai_player);
                    if (avail <= 2)
                        return 0; /* Guarda Fireball para pelo menos X=2 */
                    x_val = (u8)(avail - 1);
                    dmg   = x_val;
                }
                if (flt == TGT_PLAYER)
                {
                    tgt_kind = TGT_KIND_PLAYER;
                    tgt_id   = opp;
                }
                else
                {
                    /* Se mata o oponente, vai na cara! Senao busca criatura matavel */
                    if ((s16)dmg >= g->players[opp].life)
                    {
                        tgt_kind = TGT_KIND_PLAYER;
                        tgt_id   = opp;
                    }
                    else
                    {
                        const ZoneList *obf = &g->players[opp].zones[ZONE_BATTLEFIELD];
                        u8 i, kill_t = CARD_NONE;
                        s8 best_p = -1;
                        for (i = 0; i < obf->count; i++)
                        {
                            u8 oc = obf->cards[i];
                            const CardInst *oci = &g->cards[oc];
                            if (!mtgIsValidTarget(g, ai_player, def->color_mask, TGT_ANY, TGT_KIND_CARD, oc))
                                continue;
                            if ((s16)(oci->damage_marked + dmg) >= (s16)oci->eff_toughness &&
                                oci->eff_power > best_p)
                            {
                                best_p = oci->eff_power;
                                kill_t = oc;
                            }
                        }
                        if (kill_t != CARD_NONE)
                        {
                            tgt_kind = TGT_KIND_CARD;
                            tgt_id   = kill_t;
                        }
                        else if (g->phase == PHASE_MAIN1 || g->phase == PHASE_MAIN2)
                        {
                            tgt_kind = TGT_KIND_PLAYER;
                            tgt_id   = opp;
                        }
                        else
                        {
                            return 0;
                        }
                    }
                }
                break;
            }
            case OP_DRAIN:
            {
                u8 flt = card_bytecode[def->bc_offset + 1];
                u8 dmg = card_bytecode[def->bc_offset + 2];
                if (flt == TGT_CREATURE)
                {
                    u8 t = findBestOppCreature(g, ai_player, def->color_mask, TGT_CREATURE);
                    if (t == CARD_NONE)
                        return 0;
                    tgt_kind = TGT_KIND_CARD;
                    tgt_id   = t;
                }
                else
                {
                    const ZoneList *obf = &g->players[opp].zones[ZONE_BATTLEFIELD];
                    u8 i, kill_t = CARD_NONE;
                    s8 best_p = -1;
                    if ((s16)dmg >= g->players[opp].life)
                    {
                        tgt_kind = TGT_KIND_PLAYER;
                        tgt_id   = opp;
                        break;
                    }
                    for (i = 0; i < obf->count; i++)
                    {
                        u8 oc = obf->cards[i];
                        const CardInst *oci = &g->cards[oc];
                        if (!mtgIsValidTarget(g, ai_player, def->color_mask, TGT_ANY, TGT_KIND_CARD, oc))
                            continue;
                        if ((s16)(oci->damage_marked + dmg) >= (s16)oci->eff_toughness &&
                            oci->eff_power > best_p)
                        {
                            best_p = oci->eff_power;
                            kill_t = oc;
                        }
                    }
                    if (kill_t != CARD_NONE)
                    {
                        tgt_kind = TGT_KIND_CARD;
                        tgt_id   = kill_t;
                    }
                    else
                    {
                        tgt_kind = TGT_KIND_PLAYER;
                        tgt_id   = opp;
                    }
                }
                break;
            }
            case OP_DESTROY:
            case OP_EXILE:
            case OP_BOUNCE:
            {
                u8 flt = card_bytecode[def->bc_offset + 1];
                u8 t = findBestOppCreature(g, ai_player, def->color_mask, flt);
                if (t == CARD_NONE)
                    return 0;
                tgt_kind = TGT_KIND_CARD;
                tgt_id   = t;
                break;
            }
            case OP_PUMP:
            {
                /* So usa Giant Growth em combate (em criatura atacando ou bloqueando) */
                u8 t;
                if (g->phase != PHASE_COMBAT_BLOCKERS && g->phase != PHASE_COMBAT_ATTACKERS)
                    return 0;
                t = findBestOwnCreature(g, ai_player, def->color_mask);
                if (t == CARD_NONE || (!g->cards[t].attacking && !g->cards[t].blocking))
                    return 0;
                tgt_kind = TGT_KIND_CARD;
                tgt_id   = t;
                break;
            }
            case OP_PUMP_ALL:
            {
                /* Overrun: so usa em MAIN1 se tiver >= 2 criaturas prontas para atacar */
                const ZoneList *bf = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
                u8 i, ready = 0;
                if (g->phase != PHASE_MAIN1)
                    return 0;
                for (i = 0; i < bf->count; i++)
                {
                    const CardInst *bci = &g->cards[bf->cards[i]];
                    if ((bci->eff_type_mask & TYPE_CREATURE) && !bci->tapped &&
                        (!bci->summoning_sick || (bci->eff_keywords & KW_HASTE)))
                        ready++;
                }
                if (ready < 2)
                    return 0;
                break;
            }
            case OP_DESTROY_ALL:
            case OP_DAMAGE_ALL:
            {
                /* Board wipe: so usa se oponente tiver mais criaturas que a IA */
                const ZoneList *obf = &g->players[opp].zones[ZONE_BATTLEFIELD];
                const ZoneList *mbf = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
                u8 i, oc = 0, mc = 0;
                for (i = 0; i < obf->count; i++)
                    if (g->cards[obf->cards[i]].eff_type_mask & TYPE_CREATURE) oc++;
                for (i = 0; i < mbf->count; i++)
                    if (g->cards[mbf->cards[i]].eff_type_mask & TYPE_CREATURE) mc++;
                if (oc <= mc || oc < 2)
                    return 0;
                break;
            }
            case OP_DRAW_LOSELIFE:
            {
                if (g->players[opp].life <= 2)
                {
                    tgt_kind = TGT_KIND_PLAYER;
                    tgt_id   = opp;
                }
                else if (g->players[ai_player].life > 5)
                {
                    tgt_kind = TGT_KIND_PLAYER;
                    tgt_id   = ai_player;
                }
                else
                    return 0;
                break;
            }
            case OP_DISCARD:
            {
                if (g->players[opp].zones[ZONE_HAND].count == 0)
                    return 0;
                tgt_kind = TGT_KIND_PLAYER;
                tgt_id   = opp;
                break;
            }
            case OP_GAIN_LIFE:
            {
                if (g->players[ai_player].life >= 18)
                    return 0;
                break;
            }
            default:
                break;
        }
    }

    if (mtgCastSpell(g, ai_player, cidx, tgt_kind, tgt_id, x_val) == ACT_OK)
    {
        setMsg(msg, cap, "CPU CAST ", def->name);
        return 1;
    }
    return 0;
}

/* Declaracao de atacantes da IA */
static u8 aiDeclareAttackers(GameState *g, u8 ai_player, char *msg, u8 cap)
{
    const ZoneList *bf  = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
    const ZoneList *obf = &g->players[1 - ai_player].zones[ZONE_BATTLEFIELD];
    u8 i, j;

    for (i = 0; i < bf->count; i++)
    {
        u8 cidx = bf->cards[i];
        const CardInst *ci = &g->cards[cidx];
        u8 safe = 1;

        if (!mtgCanAttack(g, ai_player, cidx))
            continue;
        if (ci->eff_power <= 0)
            continue;

        /* Evita suicidar mana dork 1/1 se oponente tiver bloqueador desvirado */
        if (ci->eff_power == 1 && ci->eff_toughness == 1 &&
            !(ci->eff_keywords & (KW_DEATHTOUCH | KW_FLYING)))
        {
            for (j = 0; j < obf->count; j++)
            {
                const CardInst *oc = &g->cards[obf->cards[j]];
                if ((oc->eff_type_mask & TYPE_CREATURE) && !oc->tapped && !oc->cant_attack_block &&
                    oc->eff_power >= 1 && oc->eff_toughness >= 2)
                {
                    safe = 0;
                    break;
                }
            }
        }

        if (safe && mtgDeclareAttacker(g, ai_player, cidx) == ACT_OK)
        {
            const CardDef *def = mtgGetCardDef(ci);
            setMsg(msg, cap, "CPU ATK ", def ? def->name : "TOKEN");
            return 1;
        }
    }
    return 0;
}

/* Declaracao de bloqueadores da IA */
static u8 aiDeclareBlockers(GameState *g, u8 ai_player, char *msg, u8 cap)
{
    const ZoneList *bf = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
    u8 a, b;

    for (a = 0; a < g->combat.attacker_count; a++)
    {
        u8 att_idx = g->combat.attackers[a];
        const CardInst *att = &g->cards[att_idx];
        u8 already_blocked = 0;

        if (att->zone != ZONE_BATTLEFIELD)
            continue;
        for (b = 0; b < g->combat.blocker_count; b++)
        {
            if (g->combat.blockers[b].attacker_idx == att_idx)
                already_blocked = 1;
        }
        if (already_blocked)
            continue;

        /* Procura melhor bloqueador disponivel (que sobreviva, troque ou evite letal) */
        for (b = 0; b < bf->count; b++)
        {
            u8 blk_idx = bf->cards[b];
            const CardInst *blk = &g->cards[blk_idx];
            u8 worthwhile = 0;

            if (!mtgCanBlock(g, blk_idx, att_idx))
                continue;

            /* Bloqueia se: sobrevive, ou mata o atacante, ou vida esta baixa */
            if (blk->eff_toughness > att->eff_power && !(att->eff_keywords & KW_DEATHTOUCH))
                worthwhile = 1;
            else if (blk->eff_power >= att->eff_toughness || (blk->eff_keywords & KW_DEATHTOUCH))
                worthwhile = 1;
            else if (g->players[ai_player].life <= (s16)(att->eff_power * 2))
                worthwhile = 1;

            if (worthwhile && mtgDeclareBlocker(g, ai_player, blk_idx, att_idx) == ACT_OK)
            {
                const CardDef *def = mtgGetCardDef(blk);
                setMsg(msg, cap, "CPU BLK ", def ? def->name : "TOKEN");
                return 1;
            }
        }
    }
    return 0;
}

u8 mtgAiTakeStep(GameState *g, u8 ai_player, char *action_msg, u8 msg_cap)
{
    const ZoneList *hand;
    u8 i;

    if (g->result != RESULT_ONGOING || g->priority_player != ai_player)
        return 0;

    hand = &g->players[ai_player].zones[ZONE_HAND];

    /* 1. Resposta na Stack (Counterspell ou Instant util) */
    if (g->stack_count > 0)
    {
        for (i = 0; i < hand->count; i++)
        {
            u8 cidx = hand->cards[i];
            if ((g->cards[cidx].eff_type_mask & TYPE_INSTANT) &&
                tryCastCardFromHand(g, ai_player, cidx, action_msg, msg_cap))
                return 1;
        }
        mtgPassPriority(g);
        setMsg(action_msg, msg_cap, "CPU PASS", (const char *)0);
        return 1;
    }

    /* 2. Declarar Atacantes */
    if (g->phase == PHASE_COMBAT_ATTACKERS && g->active_player == ai_player)
    {
        if (aiDeclareAttackers(g, ai_player, action_msg, msg_cap))
            return 1;
        mtgPassPriority(g);
        setMsg(action_msg, msg_cap, "CPU END ATK", (const char *)0);
        return 1;
    }

    /* 3. Declarar Bloqueadores */
    if (g->phase == PHASE_COMBAT_BLOCKERS && g->active_player != ai_player)
    {
        if (aiDeclareBlockers(g, ai_player, action_msg, msg_cap))
            return 1;
        /* Tambem verifica Giant Growth/Instants em combate */
        for (i = 0; i < hand->count; i++)
        {
            u8 cidx = hand->cards[i];
            if ((g->cards[cidx].eff_type_mask & TYPE_INSTANT) &&
                tryCastCardFromHand(g, ai_player, cidx, action_msg, msg_cap))
                return 1;
        }
        mtgPassPriority(g);
        setMsg(action_msg, msg_cap, "CPU END BLK", (const char *)0);
        return 1;
    }

    /* 4. Fases Principais (MAIN1 / MAIN2) */
    if (g->active_player == ai_player &&
        (g->phase == PHASE_MAIN1 || g->phase == PHASE_MAIN2))
    {
        /* 4a. Baixar terreno se ainda nao baixou no turno */
        if (g->players[ai_player].lands_played_turn == 0)
        {
            for (i = 0; i < hand->count; i++)
            {
                u8 cidx = hand->cards[i];
                if (g->cards[cidx].eff_type_mask & TYPE_LAND)
                {
                    if (mtgPlayLand(g, ai_player, cidx) == ACT_OK)
                    {
                        const CardDef *def = mtgGetCardDef(&g->cards[cidx]);
                        setMsg(action_msg, msg_cap, "CPU LAND ", def ? def->name : "LAND");
                        return 1;
                    }
                }
            }
        }

        /* 4b. Em MAIN1: prioriza criaturas/encantamentos/ramp/remocao */
        if (g->phase == PHASE_MAIN1)
        {
            /* Primeiro procura a carta mais cara pagavel (boa curva de mana) */
            u8 best_idx = CARD_NONE;
            u8 best_cmc = 0;
            for (i = 0; i < hand->count; i++)
            {
                u8 cidx = hand->cards[i];
                const CardDef *def = mtgGetCardDef(&g->cards[cidx]);
                if (!def || (def->type_mask & TYPE_LAND))
                    continue;
                if (def->cmc >= best_cmc)
                {
                    /* Tenta cartas de maior CMC primeiro abaixo */
                    best_cmc = def->cmc;
                    best_idx = cidx;
                }
            }
            if (best_idx != CARD_NONE &&
                tryCastCardFromHand(g, ai_player, best_idx, action_msg, msg_cap))
                return 1;

            for (i = 0; i < hand->count; i++)
            {
                u8 cidx = hand->cards[i];
                if (g->cards[cidx].eff_type_mask & TYPE_LAND)
                    continue;
                if (tryCastCardFromHand(g, ai_player, cidx, action_msg, msg_cap))
                    return 1;
            }
        }
    }

    /* 5. Ativar Shivan Dragon se estiver atacando sem bloqueio ou com mana livre */
    if (g->phase == PHASE_COMBAT_BLOCKERS && g->active_player == ai_player)
    {
        const ZoneList *bf = &g->players[ai_player].zones[ZONE_BATTLEFIELD];
        for (i = 0; i < bf->count; i++)
        {
            u8 cidx = bf->cards[i];
            if (g->cards[cidx].attacking &&
                mtgActivateAbility(g, ai_player, cidx, TGT_KIND_NONE, 0) == ACT_OK)
            {
                setMsg(action_msg, msg_cap, "CPU PUMP SHIVAN!", (const char *)0);
                return 1;
            }
        }
    }

    /* 6. Padrao: passa prioridade */
    mtgPassPriority(g);
    setMsg(action_msg, msg_cap, "CPU PASS", (const char *)0);
    return 1;
}
