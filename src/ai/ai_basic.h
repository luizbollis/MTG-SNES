/*
 * MTG_SNES — Fase 3: IA Basica Portatil (1P vs CPU + Testes IA vs IA no PC)
 * Executa exatamente 1 acao atomica por chamada (ideal para 60 FPS no SNES
 * com feedback visual passo-a-passo!).
 */
#ifndef MTG_AI_BASIC_H
#define MTG_AI_BASIC_H

#include "game_state.h"

/*
 * Executa 1 acao da IA para o jogador `ai_player` (jogar terreno, conjurar carta,
 * ativar habilidade, declarar atacante/bloqueador ou passar prioridade).
 * Escreve uma mensagem curta em `action_msg` (opcional, pode ser NULL) com ate 27 chars.
 * Retorna 1 se executou alguma acao/passou, 0 se nao era a vez da IA.
 */
u8 mtgAiTakeStep(GameState *g, u8 ai_player, char *action_msg, u8 msg_cap);

#endif /* MTG_AI_BASIC_H */
