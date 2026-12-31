/*
 * MTG_SNES — Fase 2: Zonas, Instancias de Cartas, PRNG e Utilitarios
 */
#include <string.h>
#ifdef __SNES__
#include <snes/hwmath.h>
#endif
#include "game_state.h"

u16 mtgRngNext(GameState *g)
{
    u16 x = g->rng_state;
    if (x == 0)
        x = 0xACE1u;
    x ^= (u16)(x << 7);
    x ^= (u16)(x >> 9);
    x ^= (u16)(x << 8);
    g->rng_state = x;
    return x;
}

void mtgLogEvent(GameState *g, u8 kind, u8 player, u8 arg1, u8 arg2)
{
    u8 idx = g->log_head;
    g->log[idx].kind   = kind;
    g->log[idx].player = player;
    g->log[idx].arg1   = arg1;
    g->log[idx].arg2   = arg2;
    g->log_head = (u8)((g->log_head + 1) % MAX_EVENT_LOG);
    if (g->log_count < MAX_EVENT_LOG)
        g->log_count++;
}

const CardDef *mtgGetCardDef(const CardInst *ci)
{
    if (!ci || ci->is_token || ci->def_id >= CARD_COUNT)
        return (const CardDef *)0;
    return &card_defs[ci->def_id];
}

u8 mtgHasProtectionFromColor(const CardInst *ci, u8 src_color_mask)
{
    if (!ci)
        return 0;
    if ((ci->eff_keywords & KW_PROTECTION_BLACK) && (src_color_mask & COL_B))
        return 1;
    if ((ci->eff_keywords & KW_PROTECTION_WHITE) && (src_color_mask & COL_W))
        return 1;
    return 0;
}

static void zoneListAdd(ZoneList *z, u8 card_idx)
{
    if (z->count < MAX_ZONE_CARDS)
        z->cards[z->count++] = card_idx;
}

static void zoneListAddBottom(ZoneList *z, u8 card_idx)
{
    u8 i;
    if (z->count >= MAX_ZONE_CARDS)
        return;
    for (i = z->count; i > 0; i--)
        z->cards[i] = z->cards[i - 1];
    z->cards[0] = card_idx;
    z->count++;
}

static void zoneListRemove(ZoneList *z, u8 card_idx)
{
    u8 i, j;
    for (i = 0; i < z->count; i++)
    {
        if (z->cards[i] == card_idx)
        {
            for (j = i; j + 1 < z->count; j++)
                z->cards[j] = z->cards[j + 1];
            z->count--;
            return;
        }
    }
}

void mtgInitGame(GameState *g, u16 seed)
{
    u8 p;
    memset(g, 0, sizeof(GameState));
    g->rng_state      = (seed == 0) ? 0xACE1u : seed;
    g->turn_number    = 0;
    g->active_player  = 0;
    g->priority_player = 0;
    g->phase          = PHASE_UNTAP;
    g->result         = RESULT_ONGOING;
    g->next_stack_uid = 1;

    for (p = 0; p < MAX_PLAYERS; p++)
    {
        g->players[p].life = STARTING_LIFE;
        g->players[p].lands_played_turn = 0;
        g->players[p].decked_out = 0;
    }
}

static void initCardInstDefaults(CardInst *ci)
{
    memset(ci, 0, sizeof(CardInst));
    ci->attached_to       = CARD_NONE;
    ci->damaged_by_sengir = CARD_NONE;
}

u8 mtgAddCardToZone(GameState *g, u16 def_id, u8 owner, u8 zone)
{
    u8 idx;
    CardInst *ci;
    const CardDef *def;

    if (g->card_count >= MAX_GAME_CARDS || def_id >= CARD_COUNT || owner >= MAX_PLAYERS)
        return CARD_NONE;

    idx = g->card_count++;
    ci  = &g->cards[idx];
    def = &card_defs[def_id];

    initCardInstDefaults(ci);
    ci->def_id          = def_id;
    ci->owner           = owner;
    ci->controller      = owner;
    ci->zone            = zone;
    ci->is_token        = 0;
    ci->base_power      = def->power;
    ci->base_toughness  = def->toughness;
    ci->base_color_mask = def->color_mask;
    ci->eff_power       = (s8)def->power;
    ci->eff_toughness   = (s8)def->toughness;
    ci->eff_color_mask  = def->color_mask;
    ci->eff_type_mask   = def->type_mask;
    ci->eff_keywords    = def->keywords;

    if (zone == ZONE_BATTLEFIELD)
    {
        ci->summoning_sick = 1;
        zoneListAdd(&g->players[owner].zones[ZONE_BATTLEFIELD], idx);
        mtgRecalcLayers(g);
    }
    else if (zone >= ZONE_LIBRARY && zone <= ZONE_EXILE)
    {
        zoneListAdd(&g->players[owner].zones[zone], idx);
    }

    return idx;
}

u8 mtgCreateToken(GameState *g, u8 controller, u8 color_mask, u8 power, u8 toughness)
{
    u8 idx;
    CardInst *ci;

    if (g->card_count >= MAX_GAME_CARDS || controller >= MAX_PLAYERS)
        return CARD_NONE;

    idx = g->card_count++;
    ci  = &g->cards[idx];

    initCardInstDefaults(ci);
    ci->def_id          = CARD_DEF_TOKEN;
    ci->owner           = controller;
    ci->controller      = controller;
    ci->zone            = ZONE_BATTLEFIELD;
    ci->is_token        = 1;
    ci->summoning_sick  = 1;
    ci->base_power      = power;
    ci->base_toughness  = toughness;
    ci->base_color_mask = color_mask;
    ci->eff_power       = (s8)power;
    ci->eff_toughness   = (s8)toughness;
    ci->eff_color_mask  = color_mask;
    ci->eff_type_mask   = TYPE_CREATURE;
    ci->eff_keywords    = 0;

    zoneListAdd(&g->players[controller].zones[ZONE_BATTLEFIELD], idx);
    mtgLogEvent(g, EV_TOKEN_CREATED, controller, idx, power);
    mtgRecalcLayers(g);
    return idx;
}

void mtgShuffleLibrary(GameState *g, u8 player)
{
    ZoneList *lib;
    u8 i, j, tmp;

    if (player >= MAX_PLAYERS)
        return;
    lib = &g->players[player].zones[ZONE_LIBRARY];
    if (lib->count <= 1)
        return;

    for (i = (u8)(lib->count - 1); i > 0; i--)
    {
#ifdef __SNES__
        j = (u8)snesMod16x8(mtgRngNext(g), (u8)(i + 1));
#else
        j = (u8)(mtgRngNext(g) % (u16)(i + 1));
#endif
        tmp = lib->cards[i];
        lib->cards[i] = lib->cards[j];
        lib->cards[j] = tmp;
    }
}

static void removeFromCurrentZone(GameState *g, u8 card_idx)
{
    CardInst *ci = &g->cards[card_idx];
    u8 z = ci->zone;

    if (z == ZONE_BATTLEFIELD)
    {
        zoneListRemove(&g->players[0].zones[ZONE_BATTLEFIELD], card_idx);
        zoneListRemove(&g->players[1].zones[ZONE_BATTLEFIELD], card_idx);
    }
    else if (z >= ZONE_LIBRARY && z <= ZONE_EXILE)
    {
        zoneListRemove(&g->players[ci->owner].zones[z], card_idx);
    }
}

static void resetLeavingBattlefield(CardInst *ci)
{
    ci->tapped             = 0;
    ci->summoning_sick     = 0;
    ci->cant_attack_block  = 0;
    ci->deathtouch_damaged = 0;
    ci->attacking          = 0;
    ci->blocking           = 0;
    ci->attached_to        = CARD_NONE;
    ci->damaged_by_sengir  = CARD_NONE;
    ci->counters_p1p1      = 0;
    ci->temp_pow_mod       = 0;
    ci->temp_tgh_mod       = 0;
    ci->damage_marked      = 0;
    ci->granted_keywords   = 0;
    ci->controller         = ci->owner;
}

void mtgMoveZone(GameState *g, u8 card_idx, u8 dst_zone)
{
    CardInst *ci;
    u8 old_zone;

    if (card_idx >= g->card_count)
        return;

    ci = &g->cards[card_idx];
    old_zone = ci->zone;
    if (old_zone == dst_zone)
        return;

    removeFromCurrentZone(g, card_idx);

    if (old_zone == ZONE_BATTLEFIELD)
        resetLeavingBattlefield(ci);

    ci->zone = dst_zone;

    if (dst_zone == ZONE_BATTLEFIELD)
    {
        ci->summoning_sick     = 1;
        ci->damage_marked      = 0;
        ci->deathtouch_damaged = 0;
        ci->attacking          = 0;
        ci->blocking           = 0;
        zoneListAdd(&g->players[ci->controller].zones[ZONE_BATTLEFIELD], card_idx);
    }
    else if (dst_zone >= ZONE_LIBRARY && dst_zone <= ZONE_EXILE)
    {
        /* Regras MTG: fora do battlefield, cartas sempre vao para a zona do OWNER */
        ci->controller = ci->owner;
        zoneListAdd(&g->players[ci->owner].zones[dst_zone], card_idx);
    }

    if (old_zone == ZONE_BATTLEFIELD || dst_zone == ZONE_BATTLEFIELD)
        mtgRecalcLayers(g);
}

void mtgMoveToTopOfLibrary(GameState *g, u8 card_idx)
{
    mtgMoveZone(g, card_idx, ZONE_LIBRARY);
}

void mtgMoveToBottomOfLibrary(GameState *g, u8 card_idx)
{
    CardInst *ci;
    u8 was_bf;
    if (card_idx >= g->card_count)
        return;
    ci = &g->cards[card_idx];
    was_bf = (ci->zone == ZONE_BATTLEFIELD) ? 1 : 0;
    removeFromCurrentZone(g, card_idx);
    if (was_bf)
        resetLeavingBattlefield(ci);
    ci->zone = ZONE_LIBRARY;
    ci->controller = ci->owner;
    zoneListAddBottom(&g->players[ci->owner].zones[ZONE_LIBRARY], card_idx);
    if (was_bf)
        mtgRecalcLayers(g);
}

u8 mtgDrawCard(GameState *g, u8 player)
{
    ZoneList *lib;
    u8 card_idx;

    if (player >= MAX_PLAYERS)
        return CARD_NONE;

    lib = &g->players[player].zones[ZONE_LIBRARY];
    if (lib->count == 0)
    {
        /* Regra 121.4 / SBA 704.5b: tentar comprar de grimorio vazio marca derrota */
        g->players[player].decked_out = 1;
        return CARD_NONE;
    }

    card_idx = lib->cards[lib->count - 1];
    mtgMoveZone(g, card_idx, ZONE_HAND);
    mtgLogEvent(g, EV_DRAW, player, card_idx, 1);
    return card_idx;
}

void mtgDrawCards(GameState *g, u8 player, u8 count)
{
    u8 i;
    for (i = 0; i < count; i++)
        mtgDrawCard(g, player);
}

u8 mtgDiscardCard(GameState *g, u8 player, u8 card_idx)
{
    if (player >= MAX_PLAYERS || card_idx >= g->card_count)
        return ACT_ERR_INVALID_CARD;
    if (g->cards[card_idx].zone != ZONE_HAND || g->cards[card_idx].owner != player)
        return ACT_ERR_INVALID_CARD;

    mtgMoveZone(g, card_idx, ZONE_GRAVEYARD);
    mtgLogEvent(g, EV_DISCARD, player, card_idx, 0);
    return ACT_OK;
}

u8 mtgDiscardRandom(GameState *g, u8 player)
{
    ZoneList *hand;
    u8 pick, card_idx;

    if (player >= MAX_PLAYERS)
        return CARD_NONE;
    hand = &g->players[player].zones[ZONE_HAND];
    if (hand->count == 0)
        return CARD_NONE;

#ifdef __SNES__
    pick = (u8)snesMod16x8(mtgRngNext(g), hand->count);
#else
    pick = (u8)(mtgRngNext(g) % (u16)hand->count);
#endif
    card_idx = hand->cards[pick];
    mtgDiscardCard(g, player, card_idx);
    return card_idx;
}

void mtgScryTop(GameState *g, u8 player, u8 put_on_bottom)
{
    ZoneList *lib;
    u8 top_idx;

    if (player >= MAX_PLAYERS || !put_on_bottom)
        return;
    lib = &g->players[player].zones[ZONE_LIBRARY];
    if (lib->count <= 1)
        return;

    top_idx = lib->cards[lib->count - 1];
    mtgMoveToBottomOfLibrary(g, top_idx);
}

u8 mtgStartMatch(GameState *g, u8 starting_player)
{
    u8 p;
    if (starting_player >= MAX_PLAYERS)
        starting_player = 0;

    for (p = 0; p < MAX_PLAYERS; p++)
    {
        mtgShuffleLibrary(g, p);
        mtgDrawCards(g, p, MAX_HAND_SIZE);
    }

    g->active_player   = starting_player;
    g->priority_player = starting_player;
    g->turn_number     = 1;
    g->passed_count    = 0;
    g->result          = RESULT_ONGOING;

    mtgLogEvent(g, EV_TURN_START, starting_player, 1, 0);
    mtgEnterPhase(g, PHASE_MAIN1);
    return ACT_OK;
}
