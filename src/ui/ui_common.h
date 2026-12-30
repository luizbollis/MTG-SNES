/*
 * MTG_SNES — Arquitetura BG_MODE1 de 3 Camadas (Hardware BG1 + BG2 + BG3 High Priority)
 *   - BG1 (PVSnesLib bg 0, 4bpp): Tabuleiro principal, zonas de mana e cartas 24x24 no campo
 *   - BG2 (PVSnesLib bg 1, 4bpp): Sobreposicao da mao do jogador OU Popup de Inspecao (Far DMA)
 *   - BG3 (PVSnesLib bg 2, 2bpp, High Priority): HUD, HP, mana, P/T e textos multicoloridos
 *
 * Usa as novas APIs da PVSnesLib:
 *   consoleInitText2bpp, consoleBeginText/EndText, consoleClearText, consoleDrawTextAttr,
 *   dmaQueueVram, dmaQueueVramFar, dmaQueueCGramFar, dmaCopyVramRows, snesMul8x8.
 */
#ifndef MTG_UI_COMMON_H
#define MTG_UI_COMMON_H

#include <snes.h>
#include "cards_db.h"

/* Getters de endereco 24-bit definidos em src/snes/cards_art.asm (para dmaQueueVramFar/CGramFar) */
extern u16 cardArtGetPicAddr(u16 card_id);
extern u8  cardArtGetPicBank(u16 card_id);
extern u16 cardArtGetPalAddr(u16 card_id);
extern u8  cardArtGetPalBank(u16 card_id);

/* Definido em src/snes/ui_data.asm */
extern u8 gfx_board_ui, gfx_board_ui_end;
extern u8 pal_all_ui, pal_all_ui_end;
extern u8 gfx_font_2bpp, gfx_font_2bpp_end;

/* Mapa de VRAM (BG_MODE1) */
#define VRAM_BG1_MAP      0x0000  /* Hardware BG1 (bg 0) tilemap 32x32 */
#define VRAM_BG2_MAP      0x0400  /* Hardware BG2 (bg 1) tilemap 32x32 */
#define VRAM_BG3_MAP      0x0800  /* Hardware BG3 (bg 2) tilemap 32x32 (texto) */
#define VRAM_TILES_4BPP   0x1000  /* Tiles 0..127 compartilhados entre BG1 e BG2 */
#define VRAM_ART_TILE_ID  128     /* Tiles 128..175 = Arte Scryfall 64x48 (48 tiles) */
#define VRAM_ART_ADDR     (VRAM_TILES_4BPP + (VRAM_ART_TILE_ID * 16)) /* $1800 */
#define VRAM_BG3_FONT     0x3000  /* Hardware BG3 (bg 2) fonte 2bpp (384 tiles / 4 cores) */

/* Paletas CGRAM (BG1/BG2 4bpp = 0..7; BG3 2bpp Pal 0 compartilha CGRAM 0..3) */
#define PAL_UI            0
#define PAL_W             1
#define PAL_U             2
#define PAL_B             3
#define PAL_R             4
#define PAL_G             5
#define PAL_TAPPED        6
#define PAL_ART           7       /* CGRAM 112..127: exclusivo arte Far DMA sob demanda! */
#define CGRAM_ART_IDX     112

/* Tiles de UI (Paleta 0) */
#define TILE_TRANSP       0
#define TILE_PLAYMAT      1
#define TILE_WIN_TL       2
#define TILE_WIN_T        3
#define TILE_WIN_TR       4
#define TILE_WIN_L        5
#define TILE_WIN_FILL     6
#define TILE_WIN_R        7
#define TILE_WIN_BL       8
#define TILE_WIN_B        9
#define TILE_WIN_BR       10
#define TILE_DIVIDER      11
#define TILE_HL_ROW       12
#define TILE_HUD_BAR      13
#define TILE_CURSOR_DN    14
#define TILE_POPUP_FILL   15

/* Simbolos Oficiais de Mana MTG 8x8 (Esferas Coloridas + Genericas {0}..{6},{X}, Pal 0) */
#define TILE_MANA_W       16
#define TILE_MANA_U       17
#define TILE_MANA_B       18
#define TILE_MANA_R       19
#define TILE_MANA_G       20
#define TILE_MANA_0       86
#define TILE_MANA_X       93

/* Faixas de cor para Popup/Menu (Paleta 0) */
#define TILE_BAR_W        21
#define TILE_BAR_U        22
#define TILE_BAR_B        23
#define TILE_BAR_R        24
#define TILE_BAR_G        25
#define TILE_BAR_LAND     26

/* Overlays de canto para cartas 24x24 (Paletas 1..6) */
#define TILE_OVL_TAP      27
#define TILE_OVL_ATK      28
#define TILE_OVL_BLK      29
#define TILE_OVL_SEL_L    30
#define TILE_OVL_SEL_R    31
#define TILE_OVL_AURA     94

/* Cartas quadradas 24x24 (3x3 tiles cada, usadas com Paletas 1..6) */
#define CARD_ICO_CREATURE 32
#define CARD_ICO_FLYER    41
#define CARD_ICO_ENCHANT  50
#define CARD_ICO_SPELL    59
#define CARD_ICO_LAND     68
#define CARD_ICO_TOKEN    77

/* Mapas de BG1 (tabuleiro) e BG2 (mao/popup) em WRAM */
extern u16 ui_bg1_map[32 * 28];
extern u16 ui_bg2_map[32 * 28];

/* Cores de texto em BG3 (2bpp High Priority com drop-shadow preto) */
#define TXT_WHITE         0  /* Marfim neutro (BG3 Pal 0, tiles 0..95) */
#define TXT_GOLD          1  /* Ouro destaque (BG3 Pal 0, tiles 96..191) */
#define TXT_P1            2  /* Ciano Player 1 (BG3 Pal 7, tiles 192..287) */
#define TXT_P2            3  /* Coral Player 2 / CPU (BG3 Pal 7, tiles 288..383) */

void uiInitHardware(void);
void uiDrawStrCol(u8 x, u8 y, u8 color, const char *str);
void uiDrawFmtCol(u8 x, u8 y, u8 color, const char *fmt, ...);
void uiClearLayer(u16 *map, u16 fill_tile);
void uiSetTile(u16 *map, u8 x, u8 y, u16 entry);
void uiDrawBox(u16 *map, u8 wx, u8 wy, u8 ww, u8 wh);
void uiPlaceArtGrid(u16 *map, u8 x0, u8 y0);
void uiClearText(void);

/* Atualiza BG1/BG2 via VBlank DMA Queue (com slice parcial de linhas em BG2 e Far DMA de arte) */
void uiFlushRows(u8 bg1_dirty, u8 bg2_y_start, u8 bg2_row_count,
                 u16 art_card_id, u8 force_art_reload);
void uiFlushLayers(u8 bg1_dirty, u8 bg2_dirty, u16 art_card_id, u8 force_art_reload);

/* Desenha carta quadrada 24x24 (3x3 tiles) com paleta por cor ou Tapped + seta curvada */
void uiDrawCard24(u16 *map, u8 x0, u8 y0, u8 ico_base, u8 pal,
                  u8 is_tapped, u8 is_atk, u8 is_blk, u8 is_sel, u8 is_enchanted);

/* Desenha custo de mana com simbolos oficiais MTG ({X},{1..6},{W},{U},{B},{R},{G}); retorna largura */
u8   uiDrawManaCostSymbols(u16 *map, u8 x0, u8 y0, const CardDef *c);

void uiToUpperCopy(char *dst, const char *src, u8 max_len);
void uiDrawWrappedUpper(const char *txt, u8 x0, u8 y0, u8 width, u8 max_lines);
u8   uiGetCardPalette(u8 color_mask, u8 type_mask);
u8   uiGetCardIconBase(u8 type_mask, u16 keywords, u8 is_token);
u8   uiGetColorBarTile(const CardDef *c);

/* Tela cheia de carta (usada na Galeria) */
void uiDrawFullCardScreen(u16 def_id, const char *header_text, const char *footer_text);

/* Popup de Inspecao em BG2 por cima do tabuleiro BG1 (arte Far DMA zero-flicker!) */
void uiDrawInspectPopup(u16 def_id, u8 is_token, s8 eff_pow, s8 eff_tgh,
                        u8 is_tapped, const char *extra_status);

#endif /* MTG_UI_COMMON_H */
