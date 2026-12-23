# Custom Features

Upstream base tag: `expansion/1.18.0`

Use `git diff --stat expansion/1.18.0..main` as the source of truth for touched upstream files.

| Feature | Config Flag | New Files | Hooked Upstream Files | Origin / Notes |
| --- | --- | --- | --- | --- |
| Repo bootstrap | - | `AGENTS.md`, `docs/custom/README.md`, `scripts/hooks/pre-commit` | - | Initial rules and direct-commit guard |
| mGBA HD Ext PoC | `CUSTOM_MGBA_EXT` (`include/custom/general_overrides.h`) | `include/custom/general_overrides.h`, `include/custom/mgba_ext.h`, `src/custom_mgba_ext.c`, `test/custom_mgba_ext.c`, `tools/custom_mgba_ext/` | `include/config/general.h`, `src/main_menu.c` | Unused I/O (`0x04FFF800..0x04FFF808`) + `HPT1` EWRAM packet + `enum TypeDisplayPolicy` + `720x480` v4 Lua verification harness |
| SaveBlock `FREE_*` overrides | 12 official `FREE_*` flags (`include/custom/save_overrides.h`) | `include/custom/save_overrides.h` | `include/config/save.h`, `test/save.c` | Reclaims 3,756 B (SB1 `-2,416 B` / SB2 `-1,340 B`); `FREE_TRAINER_TOWER` omitted (FRLG-only, 0 B on Emerald); breaks pre-change `.sav` compatibility |
| Item / TM flag audit tool | - | `tools/custom_flags/audit_item_flags.py` | - | Reproducible Emerald audit for `FLAG_ITEM_*` / `FLAG_HIDDEN_ITEM_*` / `FLAG_RECEIVED_TM_*` and `FLAG_*UNUSED*` capacity (vanilla maps kept untouched; 395 slots immediately reusable) |
| Trim TM script flags | 26 retired flags (`include/custom/flag_overrides.h`) | `include/custom/flag_overrides.h` | `include/constants/flags.h`, 22 `data/maps/*/scripts.inc` | Comment out/redirect all 21 `FLAG_RECEIVED_TM_*` in `.inc` scripts without infinite TM loops; redirect 21 `FLAG_RECEIVED_TM_*` + 5 unreferenced `FLAG_ITEM_*` to `0` (`416` reusable slots) |
| Poryscript setup | - | `tools/custom_poryscript/`, `data/scripts/custom_poryscript_sample.pory` (+ generated `.inc`) | `Makefile`, `.gitignore` | Opt-in Poryscript `3.6.1` pipeline for new custom scripts (`fetch_poryscript.sh` SHA-256 pinned, binary gitignored); linter forbids inline `MAP_SCRIPT_*` blocks that auto-append `return` instead of `end` |
| Custom SaveData (v1) | - | `include/custom/save_data.h`, `src/custom_save.c`, `test/custom_save.c` | `include/global.h`, `src/load_save.c`, `src/save.c`, `test/save.c` | `struct CustomSaveData` (24 B: `PTC1` magic, `CUSTOM_SAVE_VERSION 1`, 128 custom bit flags) appended to `SaveBlock3` (4 -> 28 B); initialized in `ClearSav3`, validated/migrated in `LoadGameSave` |
| Custom owned-item bitset (v2) | `enum CustomOwnedItemsMode` (runtime, `customFlags` bit 0) | `include/custom/save_data.h`, `src/custom_save.c`, `test/custom_save.c` | `test/save.c` | Appends `ownedItemFlags[64]` (512 stable 1-bit infinite-item slots), adds `.sav`-safe runtime ON/OFF toggle (`OFF` default), bumps `CUSTOM_SAVE_VERSION` `1 -> 2` (`CustomSaveData` 24 -> 88 B, `SaveBlock3` 28 -> 92 B) |
