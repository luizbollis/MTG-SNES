ifeq ($(strip $(PVSNESLIB_HOME)),)
$(error "Please create an environment variable PVSNESLIB_HOME pointing to your PVSnesLib installation")
endif

# Configuracao HiROM + FastROM + SRAM 64 Kbit (8 KiB) — 1 MiB (16 bancos de 64 KiB)
export ROMNAME       := MTG_SNES
ROMTITLE             := MTG SNES FAN EDITION
AUTOHDR              := 1
export HIROM         := 1
export FASTROM       := 1
export CARTRIDGETYPE := 02
export SRAMSIZE      := 03
export ROMBANKS      := 16
export ROMSIZE       := 0A

# Inclui __SNES__ no 816-tcc para separar headers C99 portateis (PC vs SNES)
CFLAGS += -D__SNES__ -Isrc/engine -Isrc/ai -Isrc/ui -Isrc/snes

include ${PVSNESLIB_HOME}/devkitsnes/snes_rules

.PHONY: all fetch cards ui test run clean_all

all: ui cards $(ROMNAME).sfc

clean: cleanBuildRes cleanRom cleanGfx

fetch:
	python tools/scryfall_fetch.py

cards: src/engine/cards_db.c src/snes/cards_art.asm

src/engine/cards_db.c src/engine/cards_db.h: data/sets/core_120.json tools/card_compiler.py
	python tools/card_compiler.py

src/snes/cards_art.asm: data/sets/core_120.json tools/art_to_snes.py
	python tools/art_to_snes.py

ui: assets/ui/board_ui.pic assets/ui/font_2bpp.pic assets/ui/pal_all.pal

assets/ui/board_ui.bmp assets/ui/font_2bpp.bmp assets/ui/pal_all.pal: tools/gen_ui_assets.py
	python tools/gen_ui_assets.py

assets/ui/board_ui.pic: assets/ui/board_ui.bmp
	@echo convert bitmap 4bpp ... $(notdir $@)
	$(GFXCONV) -s 8 -o 16 -u 16 -e 0 -p -t bmp -i $<

assets/ui/font_2bpp.pic: assets/ui/font_2bpp.bmp
	@echo convert bitmap 2bpp ... $(notdir $@)
	$(GFXCONV) -s 8 -o 4 -u 4 -e 0 -p -t bmp -i $<

src/snes/ui_data.obj: assets/ui/board_ui.pic assets/ui/font_2bpp.pic assets/ui/pal_all.pal

ENGINE_SRCS := src/engine/cards_db.c src/engine/zones.c src/engine/mana.c \
               src/engine/layers.c src/engine/stack.c src/engine/combat.c src/engine/turn.c \
               src/engine/decks.c

# Testes unitarios nativos no PC (GCC do w64devkit — roda em milissegundos!)
test: $(ENGINE_SRCS) src/ai/ai_basic.c tests/test_cards_db.c tests/test_rules.c tests/test_ai_duel.c
	gcc -std=c99 -Wall -Wextra -Isrc/engine tests/test_cards_db.c src/engine/cards_db.c -o tests/test_cards_db.exe
	./tests/test_cards_db.exe
	gcc -std=c99 -Wall -Wextra -Isrc/engine tests/test_rules.c $(ENGINE_SRCS) -o tests/test_rules.exe
	./tests/test_rules.exe
	gcc -std=c99 -Wall -Wextra -Isrc/engine -Isrc/ai tests/test_ai_duel.c $(ENGINE_SRCS) src/ai/ai_basic.c -o tests/test_ai_duel.exe
	./tests/test_ai_duel.exe

run: all
	"$(PVSNESLIB_HOME)/emulator/Mesen.exe" $(ROMNAME).sfc
