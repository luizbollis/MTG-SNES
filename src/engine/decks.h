/*
 * MTG_SNES — Fase 3: Decks Pre-Construidos (5 Arquetipos Classicos W/U/B/R/G)
 * C99/C89 portatil (PC + SNES).
 */
#ifndef MTG_DECKS_H
#define MTG_DECKS_H

#include "game_state.h"

#define DECK_PRESET_COUNT 5
#define DECK_SIZE         40

typedef struct {
    u16 card_id;
    u8  count;
} DeckEntry;

typedef struct {
    const char *name;
    const char *subtitle;
    u8          color_mask;
    u8          entry_count;
    DeckEntry   entries[16];
} DeckPreset;

extern const DeckPreset deck_presets[DECK_PRESET_COUNT];

/* Carrega um deck pre-construido (40 cartas) no grimorio de `player` */
void mtgLoadDeckPreset(GameState *g, u8 player, u8 preset_idx);

#endif /* MTG_DECKS_H */
