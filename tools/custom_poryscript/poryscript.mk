# Isolated Poryscript build rules for opt-in custom .pory scripts under data/.
# Included via a single line from Makefile. Vanilla hand-authored .inc files are untouched.

PORYSCRIPT_DIR := $(TOOLS_DIR)/custom_poryscript
PORYSCRIPT_BIN := $(PORYSCRIPT_DIR)/poryscript$(EXE)
PORYSCRIPT_FC  := $(PORYSCRIPT_DIR)/font_config.json
PORYSCRIPT_CC  := $(PORYSCRIPT_DIR)/command_config.json
PORYSCRIPT_LINT := $(PORYSCRIPT_DIR)/verify_poryscript.py

PORYSCRIPT_SRCS := $(shell find $(DATA_ASM_SUBDIR)/ -type f -name '*.pory' 2>/dev/null)
PORYSCRIPT_TARGETS := $(PORYSCRIPT_SRCS:.pory=.inc)

ifneq ($(strip $(PORYSCRIPT_TARGETS)),)
generated: $(PORYSCRIPT_TARGETS)

# Static pattern rule ensures Make ONLY compiles .inc files that actually have a .pory source
# and never attempts to match vanilla hand-authored .inc files (e.g. data/script_cmd_table.inc).
$(PORYSCRIPT_TARGETS): %.inc: %.pory $(PORYSCRIPT_FC) $(PORYSCRIPT_CC) $(PORYSCRIPT_LINT)
	@if [ ! -x "$(PORYSCRIPT_BIN)" ]; then \
		echo "ERROR: $(PORYSCRIPT_BIN) not found. Run: bash tools/custom_poryscript/fetch_poryscript.sh" >&2; \
		exit 1; \
	fi
	python3 $(PORYSCRIPT_LINT) --lint $<
	$(PORYSCRIPT_BIN) -i $< -o $@ -fc $(PORYSCRIPT_FC) -cc $(PORYSCRIPT_CC) -lm=false
endif
