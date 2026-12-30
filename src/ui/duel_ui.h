/*
 * MTG_SNES — Fase 3: Interface de Duelo SNES (1P vs CPU & 2P Hotseat)
 */
#ifndef MTG_DUEL_UI_H
#define MTG_DUEL_UI_H

#include "game_state.h"

#define DUEL_MODE_1P_CPU     0
#define DUEL_MODE_2P_HOTSEAT 1
#define DUEL_MODE_CPU_VS_CPU 2

/* Retorno de duelUpdateFrame() */
#define DUEL_RET_CONTINUE 0
#define DUEL_RET_TO_MENU  1

/* Inicia nova partida com modo (1P/2P) e decks escolhidos */
void duelStart(u8 mode, u8 deck_p0, u8 deck_p1, u16 seed);

/* Executa 1 frame do duelo (input, IA passo-a-passo, render condicional) */
u8 duelUpdateFrame(void);

#endif /* MTG_DUEL_UI_H */
