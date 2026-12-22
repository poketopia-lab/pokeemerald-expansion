# Isolated build hook for in-ROM custom kanji PoC (CUSTOM_FONT_MODE == 1).
# Keeps upstream charmap.txt untouched by generating build/assets/charmap_kanji.txt.

CUSTOM_KANJI_GEN     := tools/custom_kanji/gen_kanji.py
CUSTOM_KANJI_CHARMAP := $(ASSETS_DIR_NAME)/charmap_kanji.txt
CUSTOM_KANJI_INC     := $(ASSETS_DIR_NAME)/custom_kanji_glyphs.inc
CUSTOM_KANJI_SOURCES := $(wildcard src/custom_*.c test/custom_*.c data/scripts/custom_*.inc data/text/custom_*.inc)

ifdef CUSTOM_FONT_MODE
  override CPPFLAGS += -DCUSTOM_FONT_MODE=$(CUSTOM_FONT_MODE)
endif

ifneq ($(CUSTOM_FONT_MODE),0)
  CHARMAP := $(CUSTOM_KANJI_CHARMAP)
  AUTO_GEN_TARGETS += $(CUSTOM_KANJI_CHARMAP) $(CUSTOM_KANJI_INC)
endif

$(CUSTOM_KANJI_CHARMAP): charmap.txt $(CUSTOM_KANJI_GEN) $(CUSTOM_KANJI_SOURCES)
	python3 $(CUSTOM_KANJI_GEN) --base-charmap charmap.txt --out-charmap $(CUSTOM_KANJI_CHARMAP) --out-inc $(CUSTOM_KANJI_INC)

$(CUSTOM_KANJI_INC): $(CUSTOM_KANJI_CHARMAP)
	@:
