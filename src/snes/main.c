/*
 * MTG_SNES — Menu Principal, Selecao de Decks, Duelo 1P/2P (BG_MODE1 3 Camadas)
 * e Galeria das 60 Cartas.
 * Integrado as novas APIs da PVSnesLib:
 *   VBlank Far DMA Queue (zero flicker), Multicolor Batch Text,
 *   5A22 Hardware Math (snesDiv16x8/snesMod16x8/snesMul8x8) e SRAM CRC-16.
 */
#include <snes.h>
#include "cards_db.h"
#include "decks.h"
#include "ui_common.h"
#include "duel_ui.h"
#include "save_data.h"

enum AppScreen {
    SCREEN_MENU = 0,
    SCREEN_DECK_SELECT = 1,
    SCREEN_DUEL = 2,
    SCREEN_GALLERY = 3
};

static const u16 deck_emblem_cards[DECK_PRESET_COUNT] = {
    CARD_SERRA_ANGEL,
    CARD_MAHAMOTI_DJINN,
    CARD_VAMPIRE_NIGHTHAWK,
    CARD_SHIVAN_DRAGON,
    CARD_COLOSSAL_DREADMAW
};

static u8  s_screen = SCREEN_MENU;
static u8  s_menu_cursor = 0;
static u8  s_duel_mode = DUEL_MODE_1P_CPU;
static u8  s_deck_step = 0;
static u8  s_deck_p0 = 3;
static u8  s_deck_p1 = 0;
static u16 s_gallery_idx = CARD_LIGHTNING_BOLT;
static u16 s_frame_counter = 1;

static void drawMainMenu(void)
{
    u8 x;
    u16 emblem = CARD_SHIVAN_DRAGON;
    if (s_menu_cursor == 1) emblem = CARD_SERRA_ANGEL;
    else if (s_menu_cursor == 2) emblem = CARD_VAMPIRE_NIGHTHAWK;
    else if (s_menu_cursor == 3) emblem = CARD_LIGHTNING_BOLT;

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);

    /* Banner titulo */
    uiDrawBox(ui_bg1_map, 2, 2, 28, 5);
    for (x = 3; x <= 28; x++)
        uiSetTile(ui_bg1_map, x, 5, TILE_DIVIDER);

    /* Arte + Menu principal */
    uiDrawBox(ui_bg1_map, 2, 8, 12, 10);
    for (x = 3; x <= 12; x++)
        uiSetTile(ui_bg1_map, x, 9, uiGetColorBarTile(&card_defs[emblem]));
    uiPlaceArtGrid(ui_bg2_map, 4, 11);

    uiDrawBox(ui_bg1_map, 14, 8, 16, 10);

    /* 5 simbolos oficiais WUBRG centralizados no playmat abaixo */
    uiSetTile(ui_bg1_map, 11, 20, TILE_MANA_W);
    uiSetTile(ui_bg1_map, 13, 20, TILE_MANA_U);
    uiSetTile(ui_bg1_map, 15, 20, TILE_MANA_B);
    uiSetTile(ui_bg1_map, 17, 20, TILE_MANA_R);
    uiSetTile(ui_bg1_map, 19, 20, TILE_MANA_G);

    uiClearText();

    uiDrawStrCol(6, 3, TXT_GOLD,  "MAGIC: THE GATHERING");
    uiDrawStrCol(10, 4, TXT_WHITE, "SNES EDITION");

    uiDrawStrCol(16, 10, (s_menu_cursor == 0) ? TXT_GOLD : TXT_WHITE, (s_menu_cursor == 0) ? "> 1P VS CPU"  : "  1P VS CPU");
    uiDrawStrCol(16, 12, (s_menu_cursor == 1) ? TXT_GOLD : TXT_WHITE, (s_menu_cursor == 1) ? "> 1P VS 2P"   : "  1P VS 2P");
    uiDrawStrCol(16, 14, (s_menu_cursor == 2) ? TXT_GOLD : TXT_WHITE, (s_menu_cursor == 2) ? "> CPU VS CPU" : "  CPU VS CPU");
    uiDrawStrCol(16, 16, (s_menu_cursor == 3) ? TXT_GOLD : TXT_WHITE, (s_menu_cursor == 3) ? "> GALLERY"    : "  GALLERY");

    uiDrawStrCol(10, 23, TXT_WHITE, "PRESS START");

    /* Exibe placar persistido em SRAM (CRC-16) se ja houver partidas registradas */
    if (g_save.matches_played > 0)
    {
        uiDrawFmtCol(7, 25, TXT_P1, "CPU %02uW-%02uL",
                     (unsigned)g_save.cpu_wins, (unsigned)g_save.cpu_losses);
        uiDrawFmtCol(19, 25, TXT_P2, "2P %02u-%02u",
                     (unsigned)g_save.p1_wins_2p, (unsigned)g_save.p2_wins_2p);
    }

    uiFlushLayers(1, 1, emblem, 0);
}

static void drawDeckSelect(void)
{
    u8 cur = (s_deck_step == 0) ? s_deck_p0 : s_deck_p1;
    u16 emblem = deck_emblem_cards[cur];
    u8 title_col = (s_deck_step == 0) ? TXT_P1 : TXT_P2;
    u8 i, x;

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);

    uiDrawBox(ui_bg1_map, 1, 2, 30, 3);
    uiDrawBox(ui_bg1_map, 1, 6, 17, 13);
    uiDrawBox(ui_bg1_map, 18, 6, 13, 13);
    uiDrawBox(ui_bg1_map, 1, 20, 30, 4);

    for (x = 19; x <= 29; x++)
        uiSetTile(ui_bg1_map, x, 7, uiGetColorBarTile(&card_defs[emblem]));
    uiPlaceArtGrid(ui_bg2_map, 20, 9);

    /* Simbolo oficial da cor do deck */
    uiSetTile(ui_bg1_map, 24, 16, (u16)(TILE_MANA_W + cur));

    uiClearText();

    if (s_deck_step == 0)
        uiDrawStrCol(3, 3, title_col, (s_duel_mode == DUEL_MODE_CPU_VS_CPU) ? "CPU 1 DECK" : "PLAYER 1 DECK");
    else if (s_duel_mode == DUEL_MODE_1P_CPU)
        uiDrawStrCol(3, 3, title_col, "CPU DECK");
    else if (s_duel_mode == DUEL_MODE_CPU_VS_CPU)
        uiDrawStrCol(3, 3, title_col, "CPU 2 DECK");
    else
        uiDrawStrCol(3, 3, title_col, "PLAYER 2 DECK");

    for (i = 0; i < DECK_PRESET_COUNT; i++)
    {
        u8 y = (u8)(8 + (u8)(i << 1));
        if (i == cur)
        {
            for (x = 2; x <= 16; x++)
                uiSetTile(ui_bg1_map, x, y, TILE_HL_ROW);
        }
        uiDrawFmtCol(2, y, (i == cur) ? TXT_GOLD : TXT_WHITE, "%c%-13s",
                     (i == cur) ? '>' : ' ', deck_presets[i].name);
    }

    uiDrawStrCol(3, 21, TXT_GOLD,  deck_presets[cur].subtitle);
    uiDrawStrCol(3, 22, TXT_WHITE, "A:OK    B:BACK");

    uiFlushLayers(1, 1, emblem, 0);
}

static const u16 gallery_sec_starts[6] = { 0, 15, 36, 57, 78, 99 };

static u8 galleryFindSection(u16 idx)
{
    u8 s;
    for (s = 5; s > 0; s--)
        if (idx >= gallery_sec_starts[s])
            return s;
    return 0;
}

static void drawGallery(void)
{
    char hdr[32];
    u16 num = (u16)(s_gallery_idx + 1);
    u8 hund = (u8)snesDiv16x8(num, 100);
    u16 rem = snesMod16x8(num, 100);
    u8 tens = (u8)snesDiv16x8(rem, 10);
    u8 ones = (u8)snesMod16x8(rem, 10);

    hdr[0]='C'; hdr[1]='O'; hdr[2]='R'; hdr[3]='E'; hdr[4]=' ';
    hdr[5]='1'; hdr[6]='2'; hdr[7]='0'; hdr[8]=' ';
    hdr[9]='[';
    hdr[10]=(char)('0' + hund);
    hdr[11]=(char)('0' + tens);
    hdr[12]=(char)('0' + ones);
    hdr[13]='/'; hdr[14]='1'; hdr[15]='2'; hdr[16]='0'; hdr[17]=']'; hdr[18]='\0';

    uiDrawFullCardScreen(s_gallery_idx, hdr, "L/R:10 </>:1 U/D:COL B:MNU");
}

int main(void)
{
    u16 pad_down;

    uiInitHardware();
    saveDataInit();
    s_deck_p0 = g_save.last_deck_p0;
    s_deck_p1 = g_save.last_deck_p1;

    drawMainMenu();

    while (1)
    {
        s_frame_counter++;
        pad_down = padsDown(0);

        if (s_screen == SCREEN_MENU)
        {
            if (pad_down & KEY_UP)
            {
                s_menu_cursor = (s_menu_cursor == 0) ? 3 : (u8)(s_menu_cursor - 1);
                drawMainMenu();
            }
            else if (pad_down & KEY_DOWN)
            {
                s_menu_cursor = (u8)snesMod16x8((u16)(s_menu_cursor + 1), 4);
                drawMainMenu();
            }
            else if (pad_down & (KEY_A | KEY_START))
            {
                if (s_menu_cursor == 0)
                {
                    s_duel_mode = DUEL_MODE_1P_CPU;
                    s_deck_step = 0;
                    s_screen    = SCREEN_DECK_SELECT;
                    drawDeckSelect();
                }
                else if (s_menu_cursor == 1)
                {
                    s_duel_mode = DUEL_MODE_2P_HOTSEAT;
                    s_deck_step = 0;
                    s_screen    = SCREEN_DECK_SELECT;
                    drawDeckSelect();
                }
                else if (s_menu_cursor == 2)
                {
                    s_duel_mode = DUEL_MODE_CPU_VS_CPU;
                    s_deck_step = 0;
                    s_screen    = SCREEN_DECK_SELECT;
                    drawDeckSelect();
                }
                else
                {
                    s_screen = SCREEN_GALLERY;
                    drawGallery();
                }
            }
        }
        else if (s_screen == SCREEN_DECK_SELECT)
        {
            u8 *cur = (s_deck_step == 0) ? &s_deck_p0 : &s_deck_p1;
            if (pad_down & KEY_UP)
            {
                *cur = (*cur == 0) ? (DECK_PRESET_COUNT - 1) : (u8)(*cur - 1);
                drawDeckSelect();
            }
            else if (pad_down & KEY_DOWN)
            {
                *cur = (u8)snesMod16x8((u16)(*cur + 1), DECK_PRESET_COUNT);
                drawDeckSelect();
            }
            else if (pad_down & KEY_B)
            {
                if (s_deck_step == 1)
                {
                    s_deck_step = 0;
                    drawDeckSelect();
                }
                else
                {
                    s_screen = SCREEN_MENU;
                    drawMainMenu();
                }
            }
            else if (pad_down & (KEY_A | KEY_START))
            {
                if (s_deck_step == 0)
                {
                    s_deck_step = 1;
                    drawDeckSelect();
                }
                else
                {
                    /* Persiste escolha dos decks em SRAM (CRC-16) */
                    if (g_save.last_deck_p0 != s_deck_p0 || g_save.last_deck_p1 != s_deck_p1)
                    {
                        g_save.last_deck_p0 = s_deck_p0;
                        g_save.last_deck_p1 = s_deck_p1;
                        saveDataCommit();
                    }
                    s_screen = SCREEN_DUEL;
                    duelStart(s_duel_mode, s_deck_p0, s_deck_p1, s_frame_counter);
                }
            }
        }
        else if (s_screen == SCREEN_DUEL)
        {
            if (duelUpdateFrame() == DUEL_RET_TO_MENU)
            {
                s_screen = SCREEN_MENU;
                drawMainMenu();
            }
        }
        else if (s_screen == SCREEN_GALLERY)
        {
            if (pad_down & KEY_B)
            {
                s_screen = SCREEN_MENU;
                drawMainMenu();
            }
            else if (pad_down & KEY_RIGHT)
            {
                s_gallery_idx = (s_gallery_idx + 1 >= CARD_COUNT) ? 0 : (u16)(s_gallery_idx + 1);
                drawGallery();
            }
            else if (pad_down & KEY_LEFT)
            {
                s_gallery_idx = (s_gallery_idx == 0) ? (CARD_COUNT - 1) : (u16)(s_gallery_idx - 1);
                drawGallery();
            }
            else if (pad_down & KEY_R)
            {
                s_gallery_idx = snesMod16x8((u16)(s_gallery_idx + 10), CARD_COUNT);
                drawGallery();
            }
            else if (pad_down & KEY_L)
            {
                s_gallery_idx = snesMod16x8((u16)(s_gallery_idx + CARD_COUNT - 10), CARD_COUNT);
                drawGallery();
            }
            else if (pad_down & KEY_DOWN)
            {
                u8 sec = (u8)snesMod16x8((u16)(galleryFindSection(s_gallery_idx) + 1), 6);
                s_gallery_idx = gallery_sec_starts[sec];
                drawGallery();
            }
            else if (pad_down & KEY_UP)
            {
                u8 sec = (u8)snesMod16x8((u16)(galleryFindSection(s_gallery_idx) + 5), 6);
                s_gallery_idx = gallery_sec_starts[sec];
                drawGallery();
            }
        }

        WaitForVBlank();
    }

    return 0;
}
