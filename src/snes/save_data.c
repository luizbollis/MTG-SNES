/*
 * MTG_SNES — Implementacao de Save SRAM com CRC-16 (PVSnesLib sramSaveChecked/sramLoadChecked)
 */
#include "save_data.h"
#include "decks.h"
#include "duel_ui.h"

MtgSaveData g_save;
u8          g_save_loaded_ok = 0;

static void saveDataSetDefaults(void)
{
    g_save.cpu_wins       = 0;
    g_save.cpu_losses     = 0;
    g_save.p1_wins_2p     = 0;
    g_save.p2_wins_2p     = 0;
    g_save.last_deck_p0   = 3; /* Red Burn */
    g_save.last_deck_p1   = 0; /* White Angels */
    g_save.full_control   = 0; /* Auto-Pass */
    g_save.matches_played = 0;
}

void saveDataInit(void)
{
    if (sramLoadChecked(MTG_SRAM_OFFSET, MTG_SRAM_MAGIC,
                        (u8 *)&g_save, (u16)sizeof(MtgSaveData)))
    {
        /* Valida limites de seguranca nos indices de deck */
        if (g_save.last_deck_p0 >= DECK_PRESET_COUNT) g_save.last_deck_p0 = 3;
        if (g_save.last_deck_p1 >= DECK_PRESET_COUNT) g_save.last_deck_p1 = 0;
        g_save.full_control = g_save.full_control ? 1 : 0;
        g_save_loaded_ok = 1;
    }
    else
    {
        saveDataSetDefaults();
        sramSaveChecked(MTG_SRAM_OFFSET, MTG_SRAM_MAGIC,
                        (u8 *)&g_save, (u16)sizeof(MtgSaveData));
        g_save_loaded_ok = 0;
    }
}

void saveDataCommit(void)
{
    sramSaveChecked(MTG_SRAM_OFFSET, MTG_SRAM_MAGIC,
                    (u8 *)&g_save, (u16)sizeof(MtgSaveData));
    g_save_loaded_ok = 1;
}

void saveDataRecordMatch(u8 duel_mode, u8 result)
{
    if (duel_mode == DUEL_MODE_CPU_VS_CPU)
        return;

    if (g_save.matches_played < 255)
        g_save.matches_played++;

    if (duel_mode == DUEL_MODE_1P_CPU)
    {
        if (result == RESULT_P0_WIN && g_save.cpu_wins < 999)
            g_save.cpu_wins++;
        else if (result == RESULT_P1_WIN && g_save.cpu_losses < 999)
            g_save.cpu_losses++;
    }
    else if (duel_mode == DUEL_MODE_2P_HOTSEAT)
    {
        if (result == RESULT_P0_WIN && g_save.p1_wins_2p < 999)
            g_save.p1_wins_2p++;
        else if (result == RESULT_P1_WIN && g_save.p2_wins_2p < 999)
            g_save.p2_wins_2p++;
    }

    saveDataCommit();
}
