/*
 * MTG_SNES — Implementacao de 3 Camadas BG_MODE1 + BG3_MODE1_PRIORITY_HIGH
 * Totalmente integrada as novas APIs da PVSnesLib:
 *   - consoleInitText2bpp / consoleBeginText / consoleEndText / consoleClearText / consoleDrawTextAttr
 *   - dmaQueueVram / dmaQueueVramFar / dmaQueueCGramFar / dmaCopyVramRows (zero setScreenOff!)
 *   - snesMul8x8 (multiplicador de hardware 5A22)
 */
#include <string.h>
#include <stdarg.h>
#include "ui_common.h"

u16 ui_bg1_map[32 * 28];
u16 ui_bg2_map[32 * 28];
static u16 s_last_art_id  = 0xFFFF;
static u8  s_screen_is_on = 0;
static char s_fmt_buf[64];

static void uiUpperInPlace(char *s)
{
    while (*s)
    {
        if (*s >= 'a' && *s <= 'z')
            *s = (char)(*s - 'a' + 'A');
        s++;
    }
}

void uiInitHardware(void)
{
    setScreenOff();
    s_screen_is_on = 0;

    /* 1. Configura BG3 (bg 2, 2bpp High Priority) via helper nativo da PVSnesLib */
    consoleInitText2bpp(2, 0, VRAM_BG3_FONT, VRAM_BG3_MAP,
                        &gfx_font_2bpp, (u16)(&gfx_font_2bpp_end - &gfx_font_2bpp),
                        (u8 *)0);

    /* 2. Carrega tileset 4bpp (128 tiles) compartilhado por BG1 (bg 0) e BG2 (bg 1) */
    dmaCopyVram(&gfx_board_ui, VRAM_TILES_4BPP, (u16)(&gfx_board_ui_end - &gfx_board_ui));

    /* 3. Carrega 7 paletas BGR555 (CGRAM 0..111); Pal 7 (112..127) fica para Arte Far DMA! */
    dmaCopyCGram(&pal_all_ui, 0, (u16)(&pal_all_ui_end - &pal_all_ui));

    /* 4. Ponteiros de mapas e graficos para BG1 e BG2 */
    bgSetGfxPtr(0, VRAM_TILES_4BPP);
    bgSetMapPtr(0, VRAM_BG1_MAP, SC_32x32);

    bgSetGfxPtr(1, VRAM_TILES_4BPP);
    bgSetMapPtr(1, VRAM_BG2_MAP, SC_32x32);

    /* 5. BG_MODE1 com BG3 em ALTA PRIORIDADE sobre BG1 e BG2! */
    setMode(BG_MODE1, BG3_MODE1_PRIORITY_HIGH);

    bgSetScroll(0, 0, 0xFFFF);
    bgSetScroll(1, 0, 0xFFFF);
    bgSetScroll(2, 0, 0xFFFF);

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);

    /* Copia inicial limpa usando dmaCopyVramRows() durante o forced blank do boot */
    dmaCopyVramRows(ui_bg1_map, VRAM_BG1_MAP, 0, 28);
    dmaCopyVramRows(ui_bg2_map, VRAM_BG2_MAP, 0, 28);

    s_last_art_id = 0xFFFF;
}

void uiClearLayer(u16 *map, u16 fill_tile)
{
    u16 i;
    for (i = 0; i < 32 * 28; i++)
        map[i] = fill_tile;
}

void uiSetTile(u16 *map, u8 x, u8 y, u16 entry)
{
    if (x < 32 && y < 28)
    {
        /* Em BG_MODE1, BG2 precisa de BG_TIL_PRIO para ficar na frente de BG1 (prio=0),
           enquanto BG3 com BG3_MODE1_PRIORITY_HIGH + BG_TIL_PRIO permanece na frente de tudo! */
        if (map == ui_bg2_map && BG_TIL_NUM(entry) != TILE_TRANSP)
            entry |= BG_TIL_PRIO;
        map[((u16)y << 5) + x] = entry;
    }
}

void uiDrawBox(u16 *map, u8 wx, u8 wy, u8 ww, u8 wh)
{
    u8 x, y;
    if (ww < 2 || wh < 2)
        return;

    uiSetTile(map, wx, wy, TILE_WIN_TL);
    uiSetTile(map, (u8)(wx + ww - 1), wy, TILE_WIN_TR);
    uiSetTile(map, wx, (u8)(wy + wh - 1), TILE_WIN_BL);
    uiSetTile(map, (u8)(wx + ww - 1), (u8)(wy + wh - 1), TILE_WIN_BR);

    for (x = (u8)(wx + 1); x < (u8)(wx + ww - 1); x++)
    {
        uiSetTile(map, x, wy, TILE_WIN_T);
        uiSetTile(map, x, (u8)(wy + wh - 1), TILE_WIN_B);
    }
    for (y = (u8)(wy + 1); y < (u8)(wy + wh - 1); y++)
    {
        uiSetTile(map, wx, y, TILE_WIN_L);
        uiSetTile(map, (u8)(wx + ww - 1), y, TILE_WIN_R);
        for (x = (u8)(wx + 1); x < (u8)(wx + ww - 1); x++)
            uiSetTile(map, x, y, TILE_WIN_FILL);
    }
}

void uiPlaceArtGrid(u16 *map, u8 x0, u8 y0)
{
    u8 x, y;
    for (y = 0; y < 6; y++)
    {
        for (x = 0; x < 8; x++)
        {
            u16 tid = (u16)(VRAM_ART_TILE_ID + ((u16)y << 3) + x);
            uiSetTile(map, (u8)(x0 + x), (u8)(y0 + y), tid | BG_TIL_PAL(PAL_ART));
        }
    }
}

void uiClearText(void)
{
    consoleBeginText();
    consoleClearText();
}

static void uiGetTextStyle(u8 color, u8 *out_attr, u16 *out_tile_off)
{
    if (color == TXT_GOLD)
    {
        *out_attr     = (u8)((BG_TIL_PRIO | BG_TIL_PAL(0)) >> 8);
        *out_tile_off = 96;
    }
    else if (color == TXT_P1)
    {
        *out_attr     = (u8)((BG_TIL_PRIO | BG_TIL_PAL(7)) >> 8);
        *out_tile_off = 192;
    }
    else if (color == TXT_P2)
    {
        *out_attr     = (u8)((BG_TIL_PRIO | BG_TIL_PAL(7)) >> 8);
        *out_tile_off = 288;
    }
    else
    {
        *out_attr     = (u8)((BG_TIL_PRIO | BG_TIL_PAL(0)) >> 8);
        *out_tile_off = 0;
    }
}

void uiDrawStrCol(u8 x, u8 y, u8 color, const char *str)
{
    u8 attr;
    u16 off;
    if (y >= 28 || !str)
        return;

    uiToUpperCopy(s_fmt_buf, str, (u8)(sizeof(s_fmt_buf) - 1));
    uiGetTextStyle(color, &attr, &off);
    consoleDrawTextAttr((u16)x, (u16)y, attr, off, "%s", s_fmt_buf);
}

void uiDrawFmtCol(u8 x, u8 y, u8 color, const char *fmt, ...)
{
    va_list ap;
    u8 attr;
    u16 off;
    if (y >= 28 || !fmt)
        return;

    va_start(ap, fmt);
    vsprintf(s_fmt_buf, fmt, ap);
    va_end(ap);
    uiUpperInPlace(s_fmt_buf);

    uiGetTextStyle(color, &attr, &off);
    consoleDrawTextAttr((u16)x, (u16)y, attr, off, "%s", s_fmt_buf);
}

void uiFlushRows(u8 bg1_dirty, u8 bg2_y_start, u8 bg2_row_count,
                 u16 art_card_id, u8 force_art_reload)
{
    u8 need_art = (art_card_id < CARD_COUNT &&
                   (force_art_reload || art_card_id != s_last_art_id)) ? 1 : 0;

    /* 1. Enfileira arte 64x48 (1536B) + paleta (32B) via Far DMA Queue (ZERO setScreenOff!) */
    if (need_art)
    {
        dmaQueueVramFar(cardArtGetPicBank(art_card_id), cardArtGetPicAddr(art_card_id),
                        VRAM_ART_ADDR, 1536);
        dmaQueueCGramFar(cardArtGetPalBank(art_card_id), cardArtGetPalAddr(art_card_id),
                         CGRAM_ART_IDX, 32);
        s_last_art_id = art_card_id;
    }

    /* 2. Enfileira BG1 (completo se sujo) e BG2 (apenas a faixa de linhas alterada!) */
    if (bg1_dirty)
        dmaQueueVram((u8 *)ui_bg1_map, VRAM_BG1_MAP, (u16)sizeof(ui_bg1_map));

    if (bg2_row_count > 0 && bg2_y_start < 28)
    {
        u16 woff, bsz;
        if ((u16)bg2_y_start + (u16)bg2_row_count > 28)
            bg2_row_count = (u8)(28 - bg2_y_start);
        woff = (u16)((u16)bg2_y_start << 5);
        bsz  = (u16)((u16)bg2_row_count << 6);
        dmaQueueVram((u8 *)(ui_bg2_map + woff), (u16)(VRAM_BG2_MAP + woff), bsz);
    }

    /* 3. Aguarda a fila de VRAM/CGRAM drenar 100% dentro do VBlank (zero setScreenOff!) */
    while (dmaQueuePending() > 0)
        WaitForVBlank();

    /* 4. Libera o batch de texto (BG3) para transferencia atomica sem tearing no VBlank */
    consoleEndText();
    WaitForVBlank();

    if (!s_screen_is_on)
    {
        setScreenOn();
        s_screen_is_on = 1;
    }
}

void uiFlushLayers(u8 bg1_dirty, u8 bg2_dirty, u16 art_card_id, u8 force_art_reload)
{
    uiFlushRows(bg1_dirty, 0, bg2_dirty ? 28 : 0, art_card_id, force_art_reload);
}

void uiDrawCard24(u16 *map, u8 x0, u8 y0, u8 ico_base, u8 pal,
                  u8 is_tapped, u8 is_atk, u8 is_blk, u8 is_sel, u8 is_enchanted)
{
    u8 tx, ty;
    u8 use_pal = is_tapped ? PAL_TAPPED : pal;
    u16 pal_attr = BG_TIL_PAL(use_pal);

    for (ty = 0; ty < 3; ty++)
    {
        u16 row_base = (u16)(ico_base + snesMul8x8(ty, 3));
        for (tx = 0; tx < 3; tx++)
        {
            u16 tid = (u16)(row_base + tx);
            uiSetTile(map, (u8)(x0 + tx), (u8)(y0 + ty), tid | pal_attr);
        }
    }

    /* Indicador visual de Tapped: seta curvada no canto superior direito + paleta escurecida */
    if (is_tapped)
        uiSetTile(map, (u8)(x0 + 2), y0, TILE_OVL_TAP | BG_TIL_PAL(PAL_TAPPED));
    else if (is_sel)
        uiSetTile(map, (u8)(x0 + 2), y0, TILE_OVL_SEL_R | pal_attr);

    /* Indicador de Ataque (espada), Bloqueio (escudo), Aura/Pacifism (gema) ou Selecao */
    if (is_atk)
        uiSetTile(map, x0, y0, TILE_OVL_ATK | pal_attr);
    else if (is_blk)
        uiSetTile(map, x0, y0, TILE_OVL_BLK | pal_attr);
    else if (is_enchanted)
        uiSetTile(map, x0, y0, TILE_OVL_AURA | pal_attr);
    else if (is_sel)
        uiSetTile(map, x0, y0, TILE_OVL_SEL_L | pal_attr);

    /* Cursor dourado acima da carta selecionada */
    if (is_sel && y0 > 0)
        uiSetTile(map, (u8)(x0 + 1), (u8)(y0 - 1), TILE_CURSOR_DN | BG_TIL_PAL(PAL_UI));
}

u8 uiDrawManaCostSymbols(u16 *map, u8 x0, u8 y0, const CardDef *c)
{
    u8 x = x0;
    u8 i;
    if (!c)
        return 0;

    if (c->has_x)
        uiSetTile(map, x++, y0, TILE_MANA_X);

    if (c->cost_generic > 0)
    {
        u8 g = (c->cost_generic <= 6) ? c->cost_generic : 6;
        uiSetTile(map, x++, y0, (u16)(TILE_MANA_0 + g));
    }

    for (i = 0; i < c->cost_w && (u8)(x - x0) < 6; i++)
        uiSetTile(map, x++, y0, TILE_MANA_W);
    for (i = 0; i < c->cost_u && (u8)(x - x0) < 6; i++)
        uiSetTile(map, x++, y0, TILE_MANA_U);
    for (i = 0; i < c->cost_b && (u8)(x - x0) < 6; i++)
        uiSetTile(map, x++, y0, TILE_MANA_B);
    for (i = 0; i < c->cost_r && (u8)(x - x0) < 6; i++)
        uiSetTile(map, x++, y0, TILE_MANA_R);
    for (i = 0; i < c->cost_g && (u8)(x - x0) < 6; i++)
        uiSetTile(map, x++, y0, TILE_MANA_G);

    /* Se for terreno, mostra a esfera da(s) cor(es) que ele produz! */
    if ((c->type_mask & TYPE_LAND) && card_bytecode[c->bc_offset] == OP_ADD_MANA)
    {
        u8 pm = card_bytecode[c->bc_offset + 1];
        if (pm & COL_W) uiSetTile(map, x++, y0, TILE_MANA_W);
        if (pm & COL_U) uiSetTile(map, x++, y0, TILE_MANA_U);
        if (pm & COL_B) uiSetTile(map, x++, y0, TILE_MANA_B);
        if (pm & COL_R) uiSetTile(map, x++, y0, TILE_MANA_R);
        if (pm & COL_G) uiSetTile(map, x++, y0, TILE_MANA_G);
    }

    return (u8)(x - x0);
}

void uiToUpperCopy(char *dst, const char *src, u8 max_len)
{
    u8 i = 0;
    while (src[i] && i < max_len)
    {
        char ch = src[i];
        if (ch >= 'a' && ch <= 'z')
            ch = (char)(ch - 'a' + 'A');
        dst[i] = ch;
        i++;
    }
    dst[i] = '\0';
}

void uiDrawWrappedUpper(const char *txt, u8 x0, u8 y0, u8 width, u8 max_lines)
{
    char line[30];
    u8   row = 0;
    u16  pos = 0;

    while (txt[pos] && row < max_lines)
    {
        u8 len = 0;
        u8 last_space = 0;
        u8 i;
        while (txt[pos + len] && len < width)
        {
            if (txt[pos + len] == ' ')
                last_space = len;
            len++;
        }
        if (txt[pos + len] && last_space > 0)
            len = last_space;

        for (i = 0; i < len; i++)
        {
            char ch = txt[pos + i];
            if (ch >= 'a' && ch <= 'z')
                ch = (char)(ch - 'a' + 'A');
            line[i] = ch;
        }
        line[len] = '\0';
        uiDrawStrCol(x0, (u8)(y0 + row), TXT_WHITE, line);

        pos = (u16)(pos + len);
        while (txt[pos] == ' ') pos++;
        row++;
    }
}

u8 uiGetCardPalette(u8 color_mask, u8 type_mask)
{
    if (type_mask & TYPE_LAND) return PAL_W;
    if (color_mask & COL_W)    return PAL_W;
    if (color_mask & COL_U)    return PAL_U;
    if (color_mask & COL_B)    return PAL_B;
    if (color_mask & COL_R)    return PAL_R;
    if (color_mask & COL_G)    return PAL_G;
    return PAL_W;
}

u8 uiGetCardIconBase(u8 type_mask, u16 keywords, u8 is_token)
{
    if (is_token)                  return CARD_ICO_TOKEN;
    if (type_mask & TYPE_LAND)     return CARD_ICO_LAND;
    if (type_mask & TYPE_CREATURE) return (keywords & KW_FLYING) ? CARD_ICO_FLYER : CARD_ICO_CREATURE;
    if (type_mask & (TYPE_ENCHANTMENT | TYPE_AURA)) return CARD_ICO_ENCHANT;
    return CARD_ICO_SPELL;
}

u8 uiGetColorBarTile(const CardDef *c)
{
    if (!c) return TILE_BAR_LAND;
    if (c->type_mask & TYPE_LAND) return TILE_BAR_LAND;
    if (c->color_mask & COL_W)    return TILE_BAR_W;
    if (c->color_mask & COL_U)    return TILE_BAR_U;
    if (c->color_mask & COL_B)    return TILE_BAR_B;
    if (c->color_mask & COL_R)    return TILE_BAR_R;
    if (c->color_mask & COL_G)    return TILE_BAR_G;
    return TILE_BAR_LAND;
}

void uiDrawFullCardScreen(u16 def_id, const char *header_text, const char *footer_text)
{
    const CardDef *c = &card_defs[def_id < CARD_COUNT ? def_id : 0];
    u8 color_tile = uiGetColorBarTile(c);
    u8 first_op   = card_bytecode[c->bc_offset];
    u8 x;
    char name_up[28];
    char type_up[28];

    uiToUpperCopy(name_up, c->name, 26);
    uiToUpperCopy(type_up, c->type_str, 26);

    uiClearLayer(ui_bg1_map, TILE_PLAYMAT);
    uiClearLayer(ui_bg2_map, TILE_TRANSP);

    uiDrawBox(ui_bg1_map, 1, 0, 30, 4);
    uiDrawBox(ui_bg1_map, 1, 4, 12, 10);
    for (x = 2; x < 12; x++)
        uiSetTile(ui_bg1_map, x, 5, color_tile);
    /* Arte detalhada 64x48 colocada em BG2 (Paleta 7 via Far DMA Queue) */
    uiPlaceArtGrid(ui_bg2_map, 3, 7);

    uiDrawBox(ui_bg1_map, 13, 4, 18, 10);
    uiDrawBox(ui_bg1_map, 1, 14, 30, 10);
    uiDrawBox(ui_bg1_map, 1, 24, 30, 3);

    uiClearText();

    uiDrawStrCol(3, 1, TXT_GOLD,  header_text);
    uiDrawFmtCol(3, 2, TXT_WHITE, "%-26s", name_up);

    uiDrawStrCol(15, 5, TXT_WHITE, "COST:");
    uiDrawManaCostSymbols(ui_bg2_map, 21, 5, c);
    uiDrawFmtCol(15, 6, TXT_WHITE, "CMC : %d", (u16)c->cmc);
    if (c->type_mask & TYPE_CREATURE)
        uiDrawFmtCol(15, 8, TXT_GOLD, "P/T : %d / %d", (u16)c->power, (u16)c->toughness);
    else if (c->type_mask & TYPE_LAND)
        uiDrawStrCol(15, 8, TXT_GOLD, "KIND: LAND");
    else if (c->type_mask & TYPE_INSTANT)
        uiDrawStrCol(15, 8, TXT_GOLD, "KIND: INSTANT");
    else if (c->type_mask & TYPE_SORCERY)
        uiDrawStrCol(15, 8, TXT_GOLD, "KIND: SORCERY");
    else
        uiDrawStrCol(15, 8, TXT_GOLD, "KIND: ENCHANT");

    uiDrawFmtCol(15, 10, TXT_WHITE, "KW  : 0x%04X", c->keywords);
    uiDrawFmtCol(15, 11, TXT_WHITE, "OP  : 0x%02X (%dB)", (u16)first_op, (u16)c->bc_len);

    uiDrawFmtCol(3, 15, TXT_GOLD, "%-26s", type_up);
    uiDrawWrappedUpper(c->oracle_str, 3, 17, 26, 5);
    uiDrawStrCol(3, 25, TXT_P1, footer_text);

    uiFlushLayers(1, 1, c->id, 0);
}

void uiDrawInspectPopup(u16 def_id, u8 is_token, s8 eff_pow, s8 eff_tgh,
                        u8 is_tapped, const char *extra_status)
{
    const CardDef *c = &card_defs[def_id < CARD_COUNT ? def_id : 0];
    u8 x;
    char name_up[24];
    char type_up[26];

    /* BG1 (tabuleiro) permanece intacto ao fundo! Apenas BG2 desenha o Popup por cima! */
    uiClearLayer(ui_bg2_map, TILE_TRANSP);
    uiDrawBox(ui_bg2_map, 2, 3, 28, 21);

    for (x = 3; x <= 28; x++)
        uiSetTile(ui_bg2_map, x, 5, uiGetColorBarTile(c));

    /* Arte detalhada 64x48 via Far DMA Queue em BG2 (x=4..11, y=7..12) */
    uiPlaceArtGrid(ui_bg2_map, 4, 7);

    for (x = 3; x <= 28; x++)
        uiSetTile(ui_bg2_map, x, 14, TILE_DIVIDER);

    uiClearText();

    if (is_token)
    {
        uiDrawStrCol(4, 4, TXT_GOLD, "SOLDIER CREATURE TOKEN");
        uiDrawStrCol(14, 7, TXT_WHITE, "COST: -");
        uiDrawFmtCol(14, 9, TXT_GOLD, "P/T : %d / %d", (int)eff_pow, (int)eff_tgh);
        uiDrawStrCol(14, 11, is_tapped ? TXT_P2 : TXT_P1, is_tapped ? "STAT: TAPPED" : "STAT: READY");
        if (extra_status && extra_status[0])
            uiDrawFmtCol(14, 12, TXT_GOLD, "%-15s", extra_status);
        uiDrawStrCol(4, 15, TXT_GOLD, "CREATURE TOKEN SOLDIER");
        uiDrawStrCol(4, 17, TXT_WHITE, "1/1 WHITE SOLDIER TOKEN.");
    }
    else
    {
        uiToUpperCopy(name_up, c->name, 20);
        uiToUpperCopy(type_up, c->type_str, 24);

        uiDrawFmtCol(4, 4, TXT_GOLD, "%-20s", name_up);
        uiDrawManaCostSymbols(ui_bg2_map, 24, 4, c);
        uiDrawStrCol(14, 7, TXT_WHITE, "COST:");
        uiDrawManaCostSymbols(ui_bg2_map, 20, 7, c);
        uiDrawFmtCol(14, 8, TXT_WHITE, "CMC : %d", (int)c->cmc);
        if (c->type_mask & TYPE_CREATURE)
            uiDrawFmtCol(14, 10, TXT_GOLD, "P/T : %d / %d", (int)eff_pow, (int)eff_tgh);
        else if (c->type_mask & TYPE_LAND)
            uiDrawStrCol(14, 10, TXT_GOLD, "KIND: LAND");
        else if (c->type_mask & TYPE_INSTANT)
            uiDrawStrCol(14, 10, TXT_GOLD, "KIND: INSTANT");
        else if (c->type_mask & TYPE_SORCERY)
            uiDrawStrCol(14, 10, TXT_GOLD, "KIND: SORCERY");
        else if (c->type_mask & TYPE_AURA)
            uiDrawStrCol(14, 10, TXT_GOLD, "KIND: AURA");
        else
            uiDrawStrCol(14, 10, TXT_GOLD, "KIND: ENCHANT");

        if (extra_status && extra_status[0])
            uiDrawFmtCol(14, 12, TXT_GOLD, "%-15s", extra_status);
        else
            uiDrawStrCol(14, 12, is_tapped ? TXT_P2 : TXT_P1, is_tapped ? "STAT: TAPPED" : "STAT: UNTAPPED");

        uiDrawFmtCol(4, 15, TXT_GOLD, "%-24s", type_up);
        uiDrawWrappedUpper(c->oracle_str, 4, 17, 24, 4);
    }

    uiDrawStrCol(5, 22, TXT_P1, "PRESS B OR Y TO CLOSE");

    /* Apenas faixa BG2 (linhas 3..23 = 1344B) + Arte Far DMA (1536B) + Pal (32B) = 2912B < 3584B NTSC!
       Cabe em 1 UNICO VBlank sem apagar a tela! */
    uiFlushRows(0, 3, 21, c->id, 0);
}
