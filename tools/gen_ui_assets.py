#!/usr/bin/env python3
"""
Gera assets graficos da Fase 3.5 (BG_MODE1 real de 3 camadas):
  1. assets/ui/board_ui.bmp  -> 128x64 (128 tiles 4bpp: playmat, molduras,
     cartas 24x24 por tipo [Creature, Flyer, Enchant, Spell, Land, Token],
     seta de Tap, icones de Ataque/Bloqueio e simbolos WUBRG).
  2. assets/ui/pal_all.pal   -> 7 paletas de 16 cores BGR555 (CGRAM 0..111):
     Pal 0: Playmat/UI (+ cores 0..3 compartilhadas com BG3 2bpp texto!)
     Pal 1: W (Branco) | Pal 2: U (Azul) | Pal 3: B (Preto)
     Pal 4: R (Vermelho) | Pal 5: G (Verde) | Pal 6: Tapped (Escurecida)
     (Pal 7 CGRAM 112..127 reservada para arte Scryfall 64x48 via DMA!)
  3. assets/ui/font_2bpp.bmp -> 128x48 (96 tiles 2bpp, ASCII 32..127)
     com drop-shadow preto 1px para leitura perfeita em BG3 High Priority!
"""
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_UI = ROOT / "assets" / "ui"


def rgb_to_snes(r: int, g: int, b: int) -> int:
    return ((b >> 3) << 10) | ((g >> 3) << 5) | (r >> 3)


def quantize_snes(rgb: tuple[int, int, int]) -> tuple[int, int, int]:
    r, g, b = rgb
    return ((r >> 3) << 3, (g >> 3) << 3, (b >> 3) << 3)


def write_pal_raw(path: Path, colors: list[tuple[int, int, int]]):
    path.write_bytes(b"".join(struct.pack("<H", rgb_to_snes(*c)) for c in colors))


def write_bmp_8bpp(path: Path, width: int, height: int, pixels: list[list[int]], pal: list[tuple[int, int, int]]):
    full_pal = [quantize_snes(c) for c in pal] + [(0, 0, 0)] * (256 - len(pal))
    stride = (width + 3) & ~3
    data = bytearray()
    for y in range(height - 1, -1, -1):
        data.extend(bytes(pixels[y]))
        data.extend(b"\x00" * (stride - width))
    pal_b = b"".join(struct.pack("<BBBB", b, g, r, 0) for (r, g, b) in full_pal)
    off = 54 + len(pal_b)
    hdr = struct.pack("<2sIHHI", b"BM", off + len(data), 0, 0, off)
    info = struct.pack("<IiiHHIIiiII", 40, width, height, 1, 8, 0, len(data), 2835, 2835, 256, len(pal))
    path.write_bytes(hdr + info + pal_b + data)


# ============================================================================
# Fonte 5x7 limpa (ASCII 32..95) -> renderizada em 8x8 2bpp com drop-shadow!
# ============================================================================
FONT_5X7: dict[str, list[str]] = {
    " ": [".....", ".....", ".....", ".....", ".....", ".....", "....."],
    "!": ["..#..", "..#..", "..#..", "..#..", "..#..", ".....", "..#.."],
    '"': [".#.#.", ".#.#.", ".....", ".....", ".....", ".....", "....."],
    "#": [".#.#.", "#####", ".#.#.", ".#.#.", "#####", ".#.#.", "....."],
    "$": ["..#..", ".####", "#.#..", ".###.", "..#.#", "####.", "..#.."],
    "%": ["##..#", "##.#.", "..#..", ".#...", "#.##.", "..##.", "....."],
    "&": [".##..", "#..#.", ".##..", "#.#.#", "#..#.", ".##.#", "....."],
    "'": ["..#..", "..#..", ".....", ".....", ".....", ".....", "....."],
    "(": ["...#.", "..#..", ".#...", ".#...", ".#...", "..#..", "...#."],
    ")": [".#...", "..#..", "...#.", "...#.", "...#.", "..#..", ".#..."],
    "*": [".....", ".#.#.", "..#..", "#####", "..#..", ".#.#.", "....."],
    "+": [".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."],
    ",": [".....", ".....", ".....", ".....", ".....", "..#..", ".#..."],
    "-": [".....", ".....", ".....", "#####", ".....", ".....", "....."],
    ".": [".....", ".....", ".....", ".....", ".....", ".##..", ".##.."],
    "/": ["....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#...."],
    "0": [".###.", "#..##", "#.#.#", "#.#.#", "##..#", "#...#", ".###."],
    "1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "2": [".###.", "#...#", "....#", "..##.", ".#...", "#....", "#####"],
    "3": [".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###."],
    "4": ["...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."],
    "5": ["#####", "#....", "####.", "....#", "....#", "#...#", ".###."],
    "6": [".###.", "#....", "####.", "#...#", "#...#", "#...#", ".###."],
    "7": ["#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."],
    "8": [".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."],
    "9": [".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."],
    ":": [".....", "..#..", "..#..", ".....", "..#..", "..#..", "....."],
    ";": [".....", "..#..", "..#..", ".....", "..#..", "..#..", ".#..."],
    "<": ["...#.", "..#..", ".#...", "#....", ".#...", "..#..", "...#."],
    "=": [".....", ".....", "#####", ".....", "#####", ".....", "....."],
    ">": [".#...", "..#..", "...#.", "....#", "...#.", "..#..", ".#..."],
    "?": [".###.", "#...#", "....#", "..##.", "..#..", ".....", "..#.."],
    "@": [".###.", "#...#", "#.###", "#.#.#", "#.###", "#....", ".###."],
    "A": [".###.", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "B": ["####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."],
    "C": [".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."],
    "D": ["####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."],
    "E": ["#####", "#....", "#....", "####.", "#....", "#....", "#####"],
    "F": ["#####", "#....", "#....", "####.", "#....", "#....", "#...."],
    "G": [".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###."],
    "H": ["#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"],
    "I": [".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
    "J": ["..###", "...#.", "...#.", "...#.", "#..#.", "#..#.", ".##.."],
    "K": ["#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"],
    "L": ["#....", "#....", "#....", "#....", "#....", "#....", "#####"],
    "M": ["#...#", "##.##", "#.#.#", "#.#.#", "#...#", "#...#", "#...#"],
    "N": ["#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"],
    "O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "P": ["####.", "#...#", "#...#", "####.", "#....", "#....", "#...."],
    "Q": [".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
    "R": ["####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"],
    "S": [".####", "#....", "#....", ".###.", "....#", "....#", "####."],
    "T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
    "V": ["#...#", "#...#", "#...#", "#...#", ".#.#.", ".#.#.", "..#.."],
    "W": ["#...#", "#...#", "#...#", "#.#.#", "#.#.#", "##.##", "#...#"],
    "X": ["#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"],
    "Y": ["#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."],
    "Z": ["#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
    "[": [".###.", ".#...", ".#...", ".#...", ".#...", ".#...", ".###."],
    "\\": ["#....", ".#...", ".#...", "..#..", "...#.", "...#.", "....#"],
    "]": [".###.", "...#.", "...#.", "...#.", "...#.", "...#.", ".###."],
    "^": ["..#..", ".#.#.", "#...#", ".....", ".....", ".....", "....."],
    "_": [".....", ".....", ".....", ".....", ".....", ".....", "#####"],
    "`": [".#...", "..#..", ".....", ".....", ".....", ".....", "....."],
    "{": ["..##.", ".#...", ".#...", "#....", ".#...", ".#...", "..##."],
    "|": ["..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
    "}": [".##..", "...#.", "...#.", "....#", "...#.", "...#.", ".##.."],
    "~": [".....", ".....", ".#.#.", "#.#.#", ".....", ".....", "....."],
}


def build_font_2bpp():
    """
    Gera 4 bancos de 96 tiles 8x8 em 2bpp (384 tiles = 6144 bytes, 128x192 px):
      Banco 0 (tiles   0.. 95, BG3 Pal 0): cor 1 = MARFIM (neutro)   + sombra cor 3
      Banco 1 (tiles  96..191, BG3 Pal 0): cor 2 = OURO (destaque)   + sombra cor 3
      Banco 2 (tiles 192..287, BG3 Pal 7): cor 2 = CIANO (Player 1)  + sombra cor 3
      Banco 3 (tiles 288..383, BG3 Pal 7): cor 1 = CORAL (Player 2)  + sombra cor 3
    """
    w, h = 128, 192  # 16 x 24 = 384 tiles
    img = [[0 for _ in range(w)] for _ in range(h)]
    pal4 = [
        (0, 0, 0),       # 0: transparente
        (248, 240, 224), # 1: corpo banco 0 / banco 3
        (240, 196, 72),  # 2: corpo banco 1 / banco 2
        (8, 8, 12),      # 3: drop-shadow preto solido
    ]

    bank_fg = [1, 2, 2, 1]

    for bank in range(4):
        fg = bank_fg[bank]
        for code in range(32, 128):
            tid = bank * 96 + (code - 32)
            tx = (tid % 16) * 8
            ty = (tid // 16) * 8
            ch = chr(code)
            if "a" <= ch <= "z":
                ch = ch.upper()
            glyph = FONT_5X7.get(ch, FONT_5X7[" "])

            for gy in range(7):
                for gx in range(5):
                    if glyph[gy][gx] == "#":
                        sx = tx + 1 + gx + 1
                        sy = ty + gy + 1
                        if sx < tx + 8 and sy < ty + 8:
                            img[sy][sx] = 3

            for gy in range(7):
                for gx in range(5):
                    if glyph[gy][gx] == "#":
                        img[ty + gy][tx + 1 + gx] = fg

    write_bmp_8bpp(OUT_UI / "font_2bpp.bmp", w, h, img, pal4)


def make_card_palette(border_dark, border_mid, border_hi, fill_dark, fill_mid, icon_dark, icon_mid, icon_hi):
    """
    Layout padronizado de 16 cores para TODAS as paletas de carta (Pal 1..6):
      0: transparente
      1: preto contorno / sombra
      2: fundo escuro da carta
      3: fundo medio da carta
      4: borda escura da cor
      5: borda media da cor
      6: borda clara da cor
      7: brilho / branco-marfim
      8: ouro escuro (destaque)
      9: ouro claro (destaque/selecao)
     10: icone escuro
     11: icone medio
     12: icone claro
     13: vermelho ataque (espada)
     14: azul bloqueio (escudo)
     15: amarelo seta de tap
    """
    return [
        (0, 0, 0),
        (12, 10, 16),
        fill_dark,
        fill_mid,
        border_dark,
        border_mid,
        border_hi,
        (244, 236, 216),
        (168, 120, 40),
        (248, 224, 112),
        icon_dark,
        icon_mid,
        icon_hi,
        (224, 56, 48),
        (64, 144, 240),
        (248, 216, 64),
    ]


def build_board_and_palettes():
    # Paleta 0: Playmat Dark Fantasy + Janelas + Esferas Oficiais de Mana MTG!
    # Indices 0..3 compartilhados com BG3 2bpp texto (0=transp, 1=marfim, 2=ouro, 3=preto)
    pal0 = [
        (12, 10, 18),    # 0: fundo abissal (e transparente)
        (248, 240, 224), # 1: [BG3 cor 1] branco-marfim
        (240, 196, 72),  # 2: [BG3 cor 2] ouro brilho
        (8, 8, 12),      # 3: [BG3 cor 3] preto solido (icones internos de mana + sombra)
        (20, 18, 30),    # 4: interior janela escura
        (30, 26, 42),    # 5: textura mesa sutil
        (52, 48, 68),    # 6: borda ferro escuro / faixa destaque
        (104, 100, 120), # 7: borda ferro medio
        (184, 184, 192), # 8: borda ferro claro / esfera mana generica {1}..{6},{X}
        (152, 108, 40),  # 9: ouro escuro
        (248, 240, 192), # 10 (A): esfera {W} creme-amarelo oficial MTG
        (128, 196, 248), # 11 (B): esfera {U} azul-celeste oficial MTG
        (168, 156, 176), # 12 (C): esfera {B} cinza-lavanda oficial MTG
        (240, 132, 96),  # 13 (D): esfera {R} coral-fogo oficial MTG
        (128, 204, 140), # 14 (E): esfera {G} verde-menta oficial MTG
        (160, 120, 72),  # 15 (F): marrom terreno (barra Land)
    ]

    # Paletas 1..6: Cartas W, U, B, R, G e Tapped (escurecida!)
    pal1_w = make_card_palette((136, 124, 96), (192, 180, 148), (240, 232, 208),
                               (48, 44, 36), (72, 66, 54),
                               (160, 136, 80), (216, 196, 144), (248, 240, 216))
    # Em PAL 1 (CGRAM 16..31), indices 13/14/15 (CGRAM 29/30/31) tambem alimentam BG3 Pal 7:
    #   29 = Coral P2/CPU, 30 = Ciano P1, 31 = Preto sombra (Tap sempre usa PAL 6!)
    pal1_w[13] = (248, 112, 96)
    pal1_w[14] = (96, 216, 248)
    pal1_w[15] = (8, 8, 12)
    pal2_u = make_card_palette((24, 64, 128), (48, 112, 196), (112, 176, 240),
                               (16, 28, 56), (24, 44, 84),
                               (48, 112, 184), (96, 176, 232), (184, 232, 248))
    pal3_b = make_card_palette((56, 32, 72), (104, 56, 136), (160, 104, 196),
                               (22, 14, 30), (36, 24, 48),
                               (96, 56, 120), (152, 104, 184), (216, 184, 232))
    pal4_r = make_card_palette((120, 28, 24), (192, 48, 40), (240, 112, 80),
                               (48, 16, 16), (72, 24, 20),
                               (168, 48, 32), (232, 112, 48), (248, 216, 112))
    pal5_g = make_card_palette((24, 80, 40), (48, 136, 68), (104, 196, 112),
                               (16, 36, 20), (24, 56, 32),
                               (40, 112, 56), (88, 176, 88), (176, 232, 144))
    pal6_tap = make_card_palette((40, 40, 48), (72, 72, 84), (104, 104, 120),
                                 (18, 18, 24), (28, 28, 36),
                                 (56, 56, 68), (88, 88, 104), (128, 128, 144))

    all_pals = pal0 + pal1_w + pal2_u + pal3_b + pal4_r + pal5_g + pal6_tap
    write_pal_raw(OUT_UI / "pal_all.pal", all_pals)

    # 128x64 = 128 tiles 8x8 (4bpp, usando pal0 como referencia de indices 0..15)
    w, h = 128, 64
    img = [[0 for _ in range(w)] for _ in range(h)]
    cmap = {
        ".": 0, "1": 1, "2": 2, "3": 3, "4": 4, "5": 5, "6": 6, "7": 7,
        "8": 8, "9": 9, "A": 10, "B": 11, "C": 12, "D": 13, "E": 14, "F": 15,
    }

    def put(tid: int, art: list[str]):
        tx = (tid % 16) * 8
        ty = (tid // 16) * 8
        for dy, row in enumerate(art):
            for dx, ch in enumerate(row):
                img[ty + dy][tx + dx] = cmap[ch]

    def put_3x3(base_tid: int, art24: list[str]):
        """Grava uma carta 24x24 (3x3 tiles) a partir de 24 linhas de 24 chars."""
        for ty in range(3):
            for tx in range(3):
                sub = [art24[ty * 8 + dy][tx * 8 : tx * 8 + 8] for dy in range(8)]
                put(base_tid + ty * 3 + tx, sub)

    # --- TILES 0..15: Playmat & Janelas (usados com Paleta 0) ---
    # 0: Transparente (para BG2 overlay!)
    put(0, ["........"] * 8)
    # 1: Playmat textura sutil dark fantasy
    put(1, [
        "44444444",
        "45444444",
        "44444444",
        "44444544",
        "44444444",
        "44544444",
        "44444444",
        "44444454",
    ])
    # 2..10: Janela 9-slice (4=interior, 6/7/8=borda ferro, 9/2=cantos ouro)
    put(2,  ["........", ".9298888", ".2977777", ".9766666", ".8764444", ".8764444", ".8764444", ".8764444"])
    put(3,  ["........", "88888888", "77777777", "66666666", "44444444", "44444444", "44444444", "44444444"])
    put(4,  ["........", "8888929.", "7777729.", "6666679.", "4444678.", "4444678.", "4444678.", "4444678."])
    put(5,  [".8764444"] * 8)
    put(6,  ["44444444"] * 8)
    put(7,  ["4444678."] * 8)
    put(8,  [".8764444", ".8764444", ".8764444", ".8764444", ".9766666", ".2977777", ".9298888", "........"])
    put(9,  ["44444444", "44444444", "44444444", "44444444", "66666666", "77777777", "88888888", "........"])
    put(10, ["4444678.", "4444678.", "4444678.", "4444678.", "6666679.", "7777729.", "8888929.", "........"])

    # 11: Barra de fase central (fundo azul-noite escuro com filete dourado fino no topo)
    put(11, [
        "92222229",
        "33333333",
        "33333333",
        "33333333",
        "33333333",
        "33333333",
        "33333333",
        "66666666",
    ])
    # 12: Faixa de destaque / carta focada (fundo ardósia limpo de alto contraste, sem riscar texto!)
    put(12, [
        "33333333",
        "66666666",
        "66666666",
        "66666666",
        "66666666",
        "66666666",
        "66666666",
        "33333333",
    ])
    # 13: Fundo solido preto-azulado (barra HUD)
    put(13, ["33333333", "44444444", "44444444", "44444444", "44444444", "44444444", "44444444", "66666666"])
    # 14: Cursor seta dourada para baixo (indica carta selecionada no campo!)
    put(14, [
        "........",
        ".922229.",
        "..9229..",
        "...22...",
        "....2...",
        "........",
        "........",
        "........",
    ])
    # 15: Fundo popup escuro solido (para BG2)
    put(15, ["44444444"] * 8)

    # --- TILES 16..20: 5 Simbolos Oficiais de Mana MTG 8x8 (Esfera Colorida + Icone Preto!) ---
    # 16: {W} Sol de 8 raios preto em esfera creme-amarela (A)
    put(16, [
        "..AAAA..",
        ".AA3AAA.",
        "A3A3A3AA",
        "AA3333AA",
        "A3A3333A",
        "AA3A3A3A",
        ".AAA3AA.",
        "..AAAA..",
    ])
    # 17: {U} Gota d'agua preta em esfera azul-celeste (B)
    put(17, [
        "..BBBB..",
        ".BB3BBB.",
        "BBB3BBBB",
        "BB333BBB",
        "B33333BB",
        "B33133BB",
        ".BB33BB.",
        "..BBBB..",
    ])
    # 18: {B} Caveira preta em esfera cinza-lavanda (C)
    put(18, [
        "..CCCC..",
        ".C3333C.",
        "C333333C",
        "C3C33C3C",
        "C333333C",
        "CC3C3C3C",
        ".CC33CC.",
        "..CCCC..",
    ])
    # 19: {R} Chama curva preta em esfera coral-fogo (D)
    put(19, [
        "..DDDD..",
        ".DDD3DD.",
        "DDD33DDD",
        "DD3333DD",
        "D33D333D",
        "D33333DD",
        ".DD33DD.",
        "..DDDD..",
    ])
    # 20: {G} Arvore preta (copa + tronco + raizes) em esfera verde-menta (E)
    put(20, [
        "..EEEE..",
        ".E3333E.",
        "E333333E",
        "E333333E",
        "EE3333EE",
        "EEE33EEE",
        ".E3333E.",
        "..EEEE..",
    ])

    # --- TILES 21..26: Faixas de cor para Popup/Menu (W, U, B, R, G, Land) em Pal 0 ---
    for idx, ch in enumerate(["A", "B", "C", "D", "E", "F"]):
        put(21 + idx, ["92222229"] + [ch * 8] * 6 + ["92222229"])

    # --- TILES 27..31: Overlays de Canto/Estado para Cartas 24x24 (Pal 1..6!) ---
    # 27: Canto superior direito com SETA DE TAP curvada (cor F=amarelo vibrante!)
    put(27, [
        "6666661.",
        "55FFFF51",
        "4F555FF1",
        "3F3335F1",
        "33333351",
        "33333351",
        "33333351",
        "33333351",
    ])
    # 28: Canto superior esquerdo com ESPADA DE ATAQUE (cor D=vermelho!)
    put(28, [
        ".1666666",
        "15DD5555",
        "15DDD444",
        "155DDD33",
        "1535D333",
        "15333333",
        "15333333",
        "15333333",
    ])
    # 29: Canto superior esquerdo com ESCUDO DE BLOQUEIO (cor E=azul!)
    put(29, [
        ".1666666",
        "15EEEE55",
        "15E77E44",
        "15EEEE33",
        "153EE333",
        "15333333",
        "15333333",
        "15333333",
    ])
    # 30: Canto superior esquerdo DOURADO (selecao)
    put(30, [
        ".1999999",
        "19888888",
        "19844444",
        "19833333",
        "19833333",
        "19833333",
        "19833333",
        "19833333",
    ])
    # 31: Canto superior direito DOURADO (selecao)
    put(31, [
        "9999991.",
        "88888891",
        "44444891",
        "33333891",
        "33333891",
        "33333891",
        "33333891",
        "33333891",
    ])

    # ========================================================================
    # HELPER PARA DESENHAR CARTAS QUADRADAS 24x24 (3x3 tiles) COM ICONE 14x12!
    # ========================================================================
    def make_card_24x24(icon_14x12: list[str], selected: bool = False) -> list[str]:
        b_hi = "9" if selected else "6"
        b_md = "8" if selected else "5"
        b_dk = "8" if selected else "4"
        grid = [["3" for _ in range(24)] for _ in range(24)]
        # Moldura externa (2px) + cantos arredondados
        for x in range(1, 23):
            grid[0][x]  = b_hi
            grid[23][x] = "1"
            grid[1][x]  = b_md
            grid[22][x] = b_dk
        for y in range(1, 23):
            grid[y][0]  = "1"
            grid[y][23] = "1"
            grid[y][1]  = b_md
            grid[y][22] = b_md
        grid[0][0] = "."; grid[0][23] = "."; grid[23][0] = "."; grid[23][23] = "."
        # Caixa de arte interna (y=3..15, x=3..20) com fundo escuro '2'
        for y in range(3, 16):
            for x in range(3, 21):
                grid[y][x] = "2"
        # Faixa inferior (y=17..21, x=3..20) escura para o P/T ou custo em BG3!
        for y in range(17, 22):
            for x in range(3, 21):
                grid[y][x] = "2"
        # Desenha icone 14x12 em (x=5..18, y=4..15)
        for iy, row in enumerate(icon_14x12):
            for ix, ch in enumerate(row):
                if ch != ".":
                    grid[4 + iy][5 + ix] = ch
        return ["".join(r) for r in grid]

    # Icone 1: CRIATURA TERRESTRE (Espada & Garra/Elmo)
    ico_creature = [
        "......CC......",
        ".....CCCC.....",
        ".....CBB......",
        "....CCBBC.....",
        "...CCCBBCC....",
        "....BBBBBB....",
        "..AAABBBBAAA..",
        "...AABBBBAA...",
        "....AA77AA....",
        ".....A77A.....",
        "....AA..AA....",
        "...AA....AA...",
    ]
    # Icone 2: CRIATURA VOADORA (Asas / Dragao)
    ico_flyer = [
        "CC..........CC",
        "CCC........CCC",
        "CBBC..CC..CBBC",
        ".CBBCBBBBCCBC.",
        ".CBBBB77BBBBC.",
        "..BBBBBBBBBB..",
        "..AABBBBBAAA..",
        "...AABBBBAA...",
        ".....BBBB.....",
        "....BB..BB....",
        ".....A..A.....",
        "..............",
    ]
    # Icone 3: ENCANTAMENTO / AURA (Cristal Arcano)
    ico_enchant = [
        "......CC......",
        ".....C77C.....",
        "....C7BB7C....",
        "...CB7BB7BC...",
        "..CBB7777BBC..",
        ".CBBBB77BBBBC.",
        "..ABBBBBBBBA..",
        "...AABBBBAA...",
        "....AAABAA....",
        ".....AAAA.....",
        "......AA......",
        "..............",
    ]
    # Icone 4: INSTANT / SORCERY (Raio / Chama Magica)
    ico_spell = [
        "........CCC...",
        ".......C77C...",
        "......C7BC....",
        ".....C7BC.....",
        "....C7B7CCC...",
        "...C777777C...",
        "......C7BC....",
        ".....C7BC.....",
        "....CBBC......",
        "...CBB........",
        "..AA..........",
        "..............",
    ]
    # Icone 5: TERRENO (Montanha / Cristal de Mana)
    ico_land = [
        "..............",
        "......CC......",
        ".....C7BC.....",
        "....C7BBBC....",
        "...CBB7BBBC...",
        "..CBBBBBBBBC..",
        ".ABBBBBBBBBBA.",
        "AAABBBBBBBBAAA",
        "AAAABBBBBBAAAA",
        "AAAAAAAAAAAAAA",
        "..............",
        "..............",
    ]
    # Icone 6: TOKEN SOLDADO (Escudo)
    ico_token = [
        "..CCCCCCCCCC..",
        "..C77777777C..",
        "..C7BB77BB7C..",
        "..C7BB77BB7C..",
        "..C77777777C..",
        "..C77777777C..",
        "...CBB77BBC...",
        "...CBB77BBC...",
        "....CB77BC....",
        ".....C77C.....",
        "......CC......",
        "..............",
    ]

    # Grava as 6 cartas 24x24 (9 tiles cada = 54 tiles: 32..85)
    put_3x3(32, make_card_24x24(ico_creature)) # 32..40: Creature
    put_3x3(41, make_card_24x24(ico_flyer))    # 41..49: Flyer
    put_3x3(50, make_card_24x24(ico_enchant))  # 50..58: Enchantment / Aura
    put_3x3(59, make_card_24x24(ico_spell))    # 59..67: Instant / Sorcery
    put_3x3(68, make_card_24x24(ico_land))     # 68..76: Land
    put_3x3(77, make_card_24x24(ico_token))    # 77..85: Token

    # --- TILES 86..93: Esferas de Mana Generica {0}..{6} e {X} (circulo cinza '8' + digito preto '3') ---
    generic_glyphs = {
        86: [  # {0}
            "..8888..",
            ".883388.",
            "88388388",
            "88388388",
            "88388388",
            "88388388",
            ".883388.",
            "..8888..",
        ],
        87: [  # {1}
            "..8888..",
            ".888388.",
            "88833888",
            "88883888",
            "88883888",
            "88833388",
            ".888888.",
            "..8888..",
        ],
        88: [  # {2}
            "..8888..",
            ".883388.",
            "88388388",
            "88883888",
            "88838888",
            "88333388",
            ".888888.",
            "..8888..",
        ],
        89: [  # {3}
            "..8888..",
            ".883388.",
            "88888388",
            "88833888",
            "88888388",
            "88333888",
            ".888888.",
            "..8888..",
        ],
        90: [  # {4}
            "..8888..",
            ".883838.",
            "88388388",
            "88333388",
            "88888388",
            "88888388",
            ".888888.",
            "..8888..",
        ],
        91: [  # {5}
            "..8888..",
            ".833338.",
            "88388888",
            "88333888",
            "88888388",
            "88333888",
            ".888888.",
            "..8888..",
        ],
        92: [  # {6}
            "..8888..",
            ".883388.",
            "88388888",
            "88333888",
            "88388388",
            "88333888",
            ".888888.",
            "..8888..",
        ],
        93: [  # {X}
            "..8888..",
            ".838838.",
            "88388388",
            "88833888",
            "88388388",
            "88388388",
            ".888888.",
            "..8888..",
        ],
    }
    for tid, art in generic_glyphs.items():
        put(tid, art)

    # 94: Overlay de Aura/Pacifism no canto superior esquerdo (corrente/gema branca-dourada)
    put(94, [
        ".1666666",
        "15999955",
        "15977944",
        "15977933",
        "15999933",
        "15399333",
        "15333333",
        "15333333",
    ])

    write_bmp_8bpp(OUT_UI / "board_ui.bmp", w, h, img, pal0)


def main():
    OUT_UI.mkdir(parents=True, exist_ok=True)
    build_font_2bpp()
    build_board_and_palettes()
    print("Generated 3-layer BG_MODE1 assets (board_ui.bmp, pal_all.pal, font_2bpp.bmp) in:", OUT_UI)


if __name__ == "__main__":
    main()
