.include "hdr.asm"

.section ".rodata_ui" superfree

gfx_board_ui:
.incbin "assets/ui/board_ui.pic"
gfx_board_ui_end:

pal_all_ui:
.incbin "assets/ui/pal_all.pal"
pal_all_ui_end:

gfx_font_2bpp:
.incbin "assets/ui/font_2bpp.pic"
gfx_font_2bpp_end:

.ends
