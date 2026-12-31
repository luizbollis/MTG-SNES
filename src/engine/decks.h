/*
 * MTG_SNES — Decks Oficiais de 60 Cartas (5 Arquetipos Classicos W/U/B/R/G)
 * Respeita integralmente as regras oficiais de Constructed: 60 cartas, max 4 copias nao-basicas.
 */
#ifndef MTG_DECKS_H
#define MTG_DECKS_H

#include "game_state.h"

#define DECK_PRESET_COUNT 5
#define DECK_SIZE         60
#define DECK_MAX_ENTRIES  24

typedef struct {
    u16 card_id;
    u8  count;
} DeckEntry;

typedef struct {
    const char *name;
    const char *subtitle;
    u8          color_mask;
    u8          entry_count;
    DeckEntry   entries[DECK_MAX_ENTRIES];
} DeckPreset;

extern const DeckPreset deck_presets[DECK_PRESET_COUNT];

/* Carrega um deck oficial de 60 cartas no grimorio de `player` */
void mtgLoadDeckPreset(GameState *g, u8 player, u8 preset_idx);

#endif /* MTG_DECKS_H */
