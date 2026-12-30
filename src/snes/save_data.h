/*
 * MTG_SNES — Persistencia em SRAM com integridade CRC-16/CCITT (PVSnesLib sramSaveChecked/Load)
 * Armazena placar 1P vs CPU, placar 1P vs 2P, ultimos decks e modo Auto-Pass/Full Control.
 */
#ifndef MTG_SAVE_DATA_H
#define MTG_SAVE_DATA_H

#include <snes.h>

#define MTG_SRAM_OFFSET  0x0000u
#define MTG_SRAM_MAGIC   0x4D54u  /* 'MT' */

typedef struct {
    u16 cpu_wins;
    u16 cpu_losses;
    u16 p1_wins_2p;
    u16 p2_wins_2p;
    u8  last_deck_p0;
    u8  last_deck_p1;
    u8  full_control;
    u8  matches_played;
} MtgSaveData;

extern MtgSaveData g_save;
extern u8          g_save_loaded_ok;

/* Carrega save da SRAM via sramLoadChecked; se virgem/corrompido inicializa defaults e grava */
void saveDataInit(void);

/* Grava g_save na SRAM protegido por magic + CRC-16 */
void saveDataCommit(void);

/* Registra resultado de uma partida e persiste em SRAM */
void saveDataRecordMatch(u8 duel_mode, u8 result);

#endif /* MTG_SAVE_DATA_H */
