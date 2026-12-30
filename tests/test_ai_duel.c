/*
 * MTG_SNES — Fase 3: Teste de Estresse IA vs IA (Todos os 5 Decks Pre-Construidos)
 */
#include <stdio.h>
#include "game_state.h"
#include "decks.h"
#include "ai_basic.h"

static GameState gs;

int main(void)
{
    u8 d0, d1;
    int matches = 0;
    int finished = 0;

    printf("=== MTG_SNES AI vs AI Stress Test (5 Decks x 5 Decks) ===\n");

    for (d0 = 0; d0 < DECK_PRESET_COUNT; d0++)
    {
        for (d1 = (u8)(d0 + 1); d1 < DECK_PRESET_COUNT; d1++)
        {
            u16 steps = 0;
            char msg[32];

            mtgInitGame(&gs, (u16)(100 + d0 * 17 + d1 * 31));
            mtgLoadDeckPreset(&gs, 0, d0);
            mtgLoadDeckPreset(&gs, 1, d1);

            if (gs.players[0].zones[ZONE_LIBRARY].count != DECK_SIZE ||
                gs.players[1].zones[ZONE_LIBRARY].count != DECK_SIZE)
            {
                printf("FAIL: Deck size mismatch for %s vs %s\n",
                       deck_presets[d0].name, deck_presets[d1].name);
                return 1;
            }

            mtgStartMatch(&gs, (u8)((d0 + d1) & 1));

            while (gs.result == RESULT_ONGOING && steps < 4000)
            {
                mtgAiTakeStep(&gs, gs.priority_player, msg, sizeof(msg));
                steps++;
            }

            matches++;
            if (gs.result != RESULT_ONGOING)
            {
                finished++;
                printf("  [OK] %-12s vs %-12s -> %s in %u turns (%u steps, HP %d/%d)\n",
                       deck_presets[d0].name, deck_presets[d1].name,
                       (gs.result == RESULT_P0_WIN) ? "P0 WIN" :
                       (gs.result == RESULT_P1_WIN) ? "P1 WIN" : "DRAW",
                       (unsigned)gs.turn_number, (unsigned)steps,
                       (int)gs.players[0].life, (int)gs.players[1].life);
            }
            else
            {
                printf("  [XX] %-12s vs %-12s -> TIMEOUT after %u steps (turn %u)\n",
                       deck_presets[d0].name, deck_presets[d1].name,
                       (unsigned)steps, (unsigned)gs.turn_number);
                return 1;
            }
        }
    }

    printf("--------------------------------------------------------\n");
    printf("ALL %d/%d AI DUELS COMPLETED CLEANLY!\n", finished, matches);
    return 0;
}
