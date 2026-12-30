/*
 * MTG_SNES — Fase 2: Maquina de Turnos (Estrutura Oficial MTG / Forge)
 */
#include "game_state.h"

static void doUntapStep(GameState *g)
{
    u8 i;
    u8 ap = g->active_player;

    g->players[ap].lands_played_turn = 0;

    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        if (ci->zone == ZONE_BATTLEFIELD && ci->controller == ap)
        {
            ci->tapped         = 0;
            ci->summoning_sick = 0;
        }
    }
}

static void doCleanupStep(GameState *g)
{
    u8 i;
    u8 ap = g->active_player;
    ZoneList *hand = &g->players[ap].zones[ZONE_HAND];

    /* Descarta excesso ate o limite maximo de mao (7 cartas) */
    while (hand->count > MAX_HAND_SIZE)
        mtgDiscardCard(g, ap, hand->cards[hand->count - 1]);

    /* Limpa dano marcado, deathtouch, modificadores temporarios e Sengir tracking */
    for (i = 0; i < g->card_count; i++)
    {
        CardInst *ci = &g->cards[i];
        ci->damage_marked      = 0;
        ci->deathtouch_damaged = 0;
        ci->temp_pow_mod       = 0;
        ci->temp_tgh_mod       = 0;
        ci->granted_keywords   = 0;
        ci->damaged_by_sengir  = CARD_NONE;
    }

    mtgCombatClear(g);
    mtgManaEmptyPool(g, 0);
    mtgManaEmptyPool(g, 1);
    mtgCheckSBAs(g);
}

void mtgEnterPhase(GameState *g, u8 new_phase)
{
    if (g->result != RESULT_ONGOING)
        return;

    /* Mana pool esvazia ao trocar de fase/step (regra 500.4) */
    mtgManaEmptyPool(g, 0);
    mtgManaEmptyPool(g, 1);

    g->phase           = new_phase;
    g->priority_player = g->active_player;
    g->passed_count    = 0;

    mtgLogEvent(g, EV_PHASE_CHANGE, g->active_player, new_phase, 0);

    switch (new_phase)
    {
        case PHASE_UNTAP:
            doUntapStep(g);
            mtgCheckSBAs(g);
            /* Regra 502.4: nenhum jogador recebe prioridade no Untap -> vai para Upkeep */
            mtgEnterPhase(g, PHASE_UPKEEP);
            break;

        case PHASE_UPKEEP:
            mtgCheckSBAs(g);
            break;

        case PHASE_DRAW:
            /* Regra 103.8a: jogador inicial pula o Draw Step no Turno 1 */
            if (g->turn_number > 1)
                mtgDrawCard(g, g->active_player);
            mtgCheckSBAs(g);
            break;

        case PHASE_MAIN1:
            mtgCheckSBAs(g);
            break;

        case PHASE_COMBAT_BEGIN:
            mtgCombatClear(g);
            mtgCheckSBAs(g);
            break;

        case PHASE_COMBAT_ATTACKERS:
            mtgCheckSBAs(g);
            break;

        case PHASE_COMBAT_BLOCKERS:
            /* Se nao ha atacantes, pula direto para Combat End */
            if (g->combat.attacker_count == 0)
            {
                mtgEnterPhase(g, PHASE_COMBAT_END);
                return;
            }
            /* Jogador defensor recebe prioridade inicial para declarar bloqueadores */
            g->priority_player = (u8)(1 - g->active_player);
            mtgCheckSBAs(g);
            break;

        case PHASE_COMBAT_FIRST_STRIKE:
            if (!g->combat.any_first_strike)
            {
                mtgEnterPhase(g, PHASE_COMBAT_DAMAGE);
                return;
            }
            mtgResolveCombatDamage(g, 1);
            break;

        case PHASE_COMBAT_DAMAGE:
            mtgResolveCombatDamage(g, 0);
            break;

        case PHASE_COMBAT_END:
            mtgCombatClear(g);
            mtgCheckSBAs(g);
            break;

        case PHASE_MAIN2:
            mtgCheckSBAs(g);
            break;

        case PHASE_END_STEP:
            mtgCheckSBAs(g);
            break;

        case PHASE_CLEANUP:
            doCleanupStep(g);
            if (g->result == RESULT_ONGOING)
            {
                g->active_player = (u8)(1 - g->active_player);
                g->turn_number++;
                mtgLogEvent(g, EV_TURN_START, g->active_player, (u8)g->turn_number, 0);
                mtgEnterPhase(g, PHASE_UNTAP);
            }
            break;

        default:
            break;
    }
}

void mtgAdvancePhase(GameState *g)
{
    if (g->result != RESULT_ONGOING)
        return;

    if (g->phase < PHASE_CLEANUP)
        mtgEnterPhase(g, (u8)(g->phase + 1));
    else
        mtgEnterPhase(g, PHASE_CLEANUP);
}

void mtgAdvanceToPhase(GameState *g, u8 target_phase)
{
    u16 start_turn = g->turn_number;
    u8 guard = 0;

    if (target_phase == PHASE_CLEANUP)
    {
        mtgEndTurn(g);
        return;
    }

    while (g->result == RESULT_ONGOING && g->phase != target_phase && guard < 32)
    {
        mtgAdvancePhase(g);
        guard++;
        if (target_phase == PHASE_UNTAP && g->turn_number != start_turn)
            break;
    }
}

void mtgEndTurn(GameState *g)
{
    u16 start_turn = g->turn_number;
    u8 guard = 0;
    while (g->result == RESULT_ONGOING && g->turn_number == start_turn && guard < 32)
    {
        mtgAdvancePhase(g);
        guard++;
    }
}
