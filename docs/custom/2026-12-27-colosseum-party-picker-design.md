# Colosseum Party Picker (`HPTJ`), Entry Badges, and Setup UX Design

Date: 2026-12-27
Status: Implemented & Verified (Pending Interactive Playtest / Merge)
Repositories:
- `poketopia-lab/pokeemerald-expansion` (`feat/colosseum-party-picker`)
- `poketopia-lab/mgba` (`feat/poketopia-party-picker`)

---

## Overview

### Problem Statement

During live play of Poketopia Colosseum, players encountered three related usability gaps around party selection:

1. **Unclear active party identity**: The Colosseum Cup list tab (`HPT7` Tab 0) did not show which party would be entered on `[START]`, and the Setup right pane / Intermission header displayed only a bare label (`teamLabelUtf8`) with no color-independent badge distinguishing Party (`てもち`), Battle Team (`バトルチーム 1..6`), and Rental (`レンタル構築 #1..#8`).
2. **Missing explanation of differences**: There was no in-screen explanation separating Party vs. Battle Team vs. Rental, built-in rental concepts (`sRentalDefs[].themeUtf8`) were not surfaced in the UI, and players had no way to inspect a candidate party's moves, abilities, natures, stats, or Tera types before entering battle.
3. **Setup control friction**: Selecting Party left the Setup "Use Build" row as a dead row, cycling Rentals stepped through locked and cup-ineligible teams, pressing `[A]` on config rows jumped straight to the Start button, and there was no direct round-trip from Colosseum Setup to Box Organizer (`HPTD`) or Battle Team Editor (`HPT2`).

### Scope and Non-Scope

In scope:
- Strict facility entry separation across all 8 Poketopia Colosseum cups:
  - **Factory Colosseum** (`CUSTOM_COLOSSEUM_FACTORY`): Rental-only (`CUSTOM_COLOSSEUM_ENTRY_RENTAL`), allowing all 8 curated rentals (`#1..#8`) and dynamically matching opponent regular pool tier, Battle 7 Leader, and allowed gimmick mask to the selected rental's rule tier (Standard -> Standard / Giovanni / Tera; GS -> GS / Lance / Tera; Unrestricted -> Unrestricted / Red / All-Gimmicks).
  - **All other 7 Colosseums** (Gate, Sunset [No Gimmicks], Castle, Starview, Reverse, Survival, Neon): Own-Pokemon-only (`CUSTOM_COLOSSEUM_ENTRY_PARTY` / `CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM`; Rental rejected with `CUSTOM_COLOSSEUM_ERR_OWN_PARTY_REQUIRED`).
  - Independent saved selections (`ownEntrySource/Index` vs `rentalEntryIndex`) preserved automatically when moving between Factory and other cups.
- Unified color + text party-source badges (`[手持ち]`, `[BT1..6]`, `[レンタル]`) across `HPT7` (Cups, Setup, Intermission), `HPTJ`, and `HPTC` preview deck header.
- Compact "Active Entry Party" strip on `HPT7` Tab 0 (Cups) so players always see their current party before quick-launching with `[START]`.
- New 720x480 HD Party Picker overlay (`HPTJ`, command `0x0013`, 464 B) with facility-aware category locking (`OWN_ONLY` vs `RENTAL_ONLY`), uncluttered status view (no permanent tutorial walls), zero-scroll candidate list with 6-mon mini icons per row, live right-pane detail (ROM concept text, types, Tera/gimmicks, held items, rule status), inline `HPTI` 6-mon summary inspection (`[X]`), and direct round-trip editing/shop jump (`[Y]`).
- First-time mandatory + `[SELECT]` on-demand centered Party & Facility FAQ modal shared across `HPT7` and `HPTJ`, persisted via `CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN` (bit 30 in existing `CustomSaveData.customFlags[]`, `+0 B` SaveBlock3).
- Streamlined 5-row `HPT7` Setup tab (`対戦形式`, `ランク`, `参加パーティ`, `悪魔の釜`, `7連戦に挑戦する！`) with eligible-only quick cycling (`◀/▶`), `[A]` picker launch, `[X]` inline `HPTI` inspection, `[SELECT]` FAQ popup, and safe cursor placement.

Non-scope:
- Free-text custom Battle Team naming (would require `SaveBlock3` expansion and an IME screen).
- Adding Rental teams to the `HPTC` Home Hub `[L/R]` preview deck (Home Hub stays focused on owned Party + Battle Teams 1..6 to keep `[L/R]` concise).
- Changes to `SaveBlock3` layout (`532 B` / v6 unchanged), `HPT7` packet layout (`464 B` unchanged), or upstream `pokeemerald-expansion` C files (0 upstream changes).

### High-Level Flow

```text
HPT7 Tab 0 (Cups)  --[Y]--> HPTJ Party Picker (3 tabs: Party / BT1..6 / Rental 1..8)
   |  [A]                      |   [X] -> Inline HPTI Summary (all 6 mons, moves/abilities/stats) -> [B] back to HPTJ
   v                           |   [Y] -> HPTD (Party) / HPT2 (BT N) / HPT7 Tab 2 (locked Rental BP Shop)
HPT7 Tab 1 (Setup, 5 rows)     |   [A] -> Confirm eligible party -> back to HPT7 Setup (or Cups)
   |-- Row 2 [◀/▶]: quick-cycle eligible parties for current cup
   |-- Row 2 [A] or [Y]: open HPTJ Party Picker
   |-- [X]: open inline HPTI Summary for current party
   |-- [START] / Row 4 [A]: start 7-battle challenge -> Intermission (with source badge + [X] inspect)
```

---

## Technical Details

### 1. Party-Source Visual Identity (Colorblind-Safe)

Every screen pairs distinct hue, contrast, and explicit text tag:
- Party (`CUSTOM_COLOSSEUM_ENTRY_PARTY = 0`): `[手持ち]` — Emerald `#1E9E76`
- Battle Team (`CUSTOM_COLOSSEUM_ENTRY_BATTLE_TEAM = 1`): `[BT1]`..`[BT6]` — Violet `#7C3AED`
- Rental (`CUSTOM_COLOSSEUM_ENTRY_RENTAL = 2`): `[レンタル]` — Cobalt `#2563EB`

### 2. New Modal Packet ABI: `HPTJ` (`0x0013`, 464 B)

- Shared inside `union CustomMgbaModalTransferBuf` (`src/custom_mgba_ext.c`) for **`+0 B` transfer-buffer EWRAM growth**.
- Magic: `0x4A545048u` (`"HPTJ"`), version `1`, screenId `0x0013u`.
- Fixed 464 B layout verified by `STATIC_ASSERT` (ROM) and `static_assert` (mGBA):
  - `0x000..0x01F` (32 B): header (`magic`, `version`, `screenId`, `sequence`), `cupId`, `format`, `category`, `listCursor`, `rowCount`, `activeSource`, `activeIndex`, `flags`, `focusedValid`, `focusedViolation`, `focusedMonCount`, `focusedItemCount`, `teamConfiguredCount`, `rentalUsableCount`, `partyMonCount`, `teamsUnlocked`, `battlePoints`, `totalCostQuarter`.
  - `0x020..0x09F` (128 B): `rows[8]` (`16 B` each: `u16 species[6]`, `u8 monCount`, `u8 rowFlags`, `u8 ruleTierOrViolation`, `u8 bpCostOrItemCount`). Supplies 6-mon mini icons and eligibility/lock status for every visible candidate row in the active tab.
  - `0x0A0..0x0E7` (72 B): `focusedMons[6]` (`12 B` each: `u16 species`, `u16 heldItem`, `u8 type1`, `u8 type2`, `u8 teraType`, `u8 level`, `u8 gimmickFlags`, `u8 speciesCostQuarter`, `u16 abilityId`).
  - `0x0E8..0x117` (48 B): `focusedTitleUtf8[48]` (ROM-authoritative title).
  - `0x118..0x177` (96 B): `conceptUtf8[96]` (ROM-authoritative `sRentalDefs[].themeUtf8` or dynamic Party/BT summary; avoids duplicating rental descriptions in mGBA).
  - `0x178..0x1B7` (64 B): `statusUtf8[64]`.
  - `0x1B8..0x1CF` (24 B): `reserved[24]` (zero-filled).
- Note on rental list row names: `mgba-poketopia` keeps a compact 8-entry short display-name table (`sColosseumRentalNames[8]`) strictly for rendering unselected rows in the 8-row Rental list, while the focused row title, concept text, roster species, unlock state, and eligibility all come directly from ROM.

### 3. Inline `HPTI` Inspection (Zero-Fade Sub-Mode)

- `CustomSummaryUi_InitState(SUMMARY_MODE_LOCK_MOVES, sInspectMons, 0, count - 1, NULL)` already encapsulates a pure state machine + `CustomSummaryUi_BuildPacket()` + `CustomMgbaExt_PublishSummaryUi()`.
- `Task_CustomColosseumUi` polls `sUiState.inSummaryInspect` before picker/lobby handling. When active, it drives `CustomSummaryUi_StepInput(keys)` and republishes `HPTI` without switching `MainCallback2` or clearing hardware state.
- On `[B]` exit from `HPTI`, `sUiState.inSummaryInspect` clears and the parent overlay (`HPTJ` or `HPT7`) immediately republishes on the same frame.
- `sInspectMons[PARTY_SIZE]` is materialized as Lv50 copies (using `CustomColosseum_BuildRentalTeam`, `CustomBattleTeams_BuildParty`, or Lv50-normalized copy of `gParties[B_TRAINER_PLAYER]`) so neither the player's real hand nor PC Box storage is ever mutated. Locked rentals are also inspectable so players can check moves and abilities before spending BP.

### 4. `HPT7` Setup 5-Row Simplification & Eligible Quick-Cycle

- Setup rows (`include/custom/colosseum_ui.h`):
  - `0`: `CUSTOM_COLOSSEUM_SETUP_ROW_FORMAT` (`◀/▶` or `[A]` toggles Singles/Doubles)
  - `1`: `CUSTOM_COLOSSEUM_SETUP_ROW_RANK` (`◀/▶` or `[A]` toggles Standard/Master)
  - `2`: `CUSTOM_COLOSSEUM_SETUP_ROW_PARTY` (`◀/▶` cycles only entries eligible for `selectedCup`, `[A]` opens `HPTJ`)
  - `3`: `CUSTOM_COLOSSEUM_SETUP_ROW_CAULDRON` (`◀/▶` or `[A]` cycles Lv.0..4)
  - `4`: `CUSTOM_COLOSSEUM_SETUP_ROW_START` (`[A]` starts run)
- Entering Setup from Tab 0 places cursor on `ROW_START` when `entryValid == 1`, and on `ROW_PARTY` when `entryValid == 0`.
- `[START]` launches immediately from any Setup row. `[A]` on config rows never jumps to `ROW_START`.

### 5. Round-Trip Edit / Shop Transitions

- `CustomColosseumUiExitAction` extends cleanly with:
  - `CUSTOM_COLOSSEUM_EXIT_TO_BOX_RETRY` (existing)
  - `CUSTOM_COLOSSEUM_EXIT_TO_BOX_SETUP` (`HPTJ` Party `[Y]` -> `HPTD` -> return to `HPT7` Setup)
  - `CUSTOM_COLOSSEUM_EXIT_TO_TEAM_EDITOR` (`HPTJ` BT `[Y]` -> `HPT2` opened directly on `exitTeamId` -> return to `HPT7` Setup)
- `CustomTeamEditor_StartFromHomeOnTeam(u8 teamId)` exposes team-indexed startup while keeping `CustomTeamEditor_StartFromHome()` compatible.
- `HPTJ` Rental `[Y]` on a locked rental switches `HPT7` directly to `CUSTOM_MGBA_COLOSSEUM_TAB_SHOP` with `shopCursor` positioned on the matching rental unlock item (`rentalId == 3 -> shop 5`, `rentalId == 5 -> shop 6`).
- When launched from overworld scripts (`fromHomeHub == FALSE`), `[Y]` edit actions for Party/BT are disabled and show a clear notice rather than dropping script state.

### 6. Memory Budget & Safety Invariants

- EWRAM estimate: `sInspectMons[6]` (`600 B`) + `sPickerState` (`~200 B`) ≈ `+800 B` (leaves `> 17 KB` free out of `256 KB`).
- IWRAM: `+0 B`. `SaveBlock3`: `+0 B` (`532 B` / v6 unchanged).
- Upstream `pokeemerald-expansion` files touched: `0`.
- Stock mGBA / real GBA: unaffected (`CustomMgbaExt_Probe() == FALSE` bypasses all HD overlays).

### 7. Verification Results

- **ROM build** (`make -j8 -O all`): exit 0, 0 compiler warnings in custom files.
  - `EWRAM`: `244,884 B / 256 KB` (`93.42%`, `17,260 B` free)
  - `IWRAM`: `27,992 B / 32 KB` (`85.42%`, `+0 B`)
  - `ROM`: `27,586,660 B / 32 MB` (`82.21%`)
  - `SaveBlock3`: `532 B` / v6 unchanged (`+0 B`; uses free flag bit 30 `CUSTOM_SAVE_FLAG_PARTY_GUIDE_SEEN`); upstream `pokeemerald-expansion` files modified: `0`.
- **ROM tests**:
  - `make -j8 -O check TESTS="Custom"`: `401 / 401 PASS` (including cup-split enforcement, Factory dynamic Standard/GS/Unrestricted tier matching, `CustomPartyPickerUi`, and first-time/`[SELECT]` FAQ modal tests).
  - Full `make -j8 -O check`: `6,063 PASSED`, `18 KNOWN_FAILING`, `393 TO_DO`, `9 EXPECT_FAILING`, `0` unexpected `FAIL` (`6,483 TOTAL`).
- **mGBA build** (`ninja -C build -j8 mgba mgba-qt`): exit 0, `0` warnings in `src/gba/poketopia_ext.c`, `./build/qt/mgba-qt --version` OK.
- **Live 720×480 E2E & Visual / Colorblind Audit** (headless `libmgba.so.0.11.0` against built `pokeemerald.gba`):
  - `45 / 45 PASS`, `validPacketsReceived = 36`, `invalidPacketsRejected = 0`.
  - High-resolution visual inspection of 12 updated PNG frames (`HPTC`, `HPT7` Gate Cups / First-Time FAQ Modal / Clean Gate Setup / Factory Cups / Factory GS-tier Intermission, `HPTJ` Clean Gate Party / Gate BT / `[SELECT]` FAQ Modal / Factory All-Tier Rentals / Factory Locked Rental, `HPTI` Page 0): zero text clipping, zero overlap, zero stale frames.
  - Grayscale (BT.709) and Vienot 1999 Protanopia/Deuteranopia audit confirmed badges, tabs, focus frames, and lock pills stay clearly distinguishable via text labels, shapes, and luminance contrast.
- **Unverified Scope**:
  - Interactive human playtest on WSLg `mgba-qt` / Windows native `mgba-qt.exe` build, audio playback, and physical controller timing remain to be confirmed interactively.
