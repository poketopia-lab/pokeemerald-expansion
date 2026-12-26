# 仕様ベース・ギミック先読み選出エンジン（`HPTB v1.1`）＆ ROM 戦闘中 AI 拡張 実装計画

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** ホスト選出 AI（`mgba-poketopia` `HPTB v1.1`）へタイプ固有仕様・特性文脈優先度・4 大ギミックの 6 体横並び限界効用 `Δ`・テラス理論推定を組み込み、ROM 側（`emerald-poketopia` `src/custom_ai_battle.c`）で選出プラン連携・ダブルススマートテラス／ギミック配分・味方対象コンボ実行・既定 OFF の仲良し度救済オプションまで一貫実装して 640 対戦フルバトル回帰で検証する。

**Architecture:** `HPTB` 464 B パケットの予約領域を後方互換で拡張し（ROM→ホスト: `allowedGimmickMask`, `SelfMon.gimmickFlags`／ホスト→ROM: `outGimmickPlan`）、`ai_meta_gen.py` が `form_change_tables.h` と `battle_dynamax.c` から全変身・キョダイ技を自動抽出して `forms_gimmick_meta.tsv` を生成する。ROM 側の戦闘中 AI 拡張は新規 `src/custom_ai_battle.c` に隔離して上流 `battle_ai_*.c` への変更を最小フックに留め、仲良し度ボーナスは `CustomSaveData.customFlags` bit 15（既定 OFF）で制御する。

**Tech Stack:** C11 (`mgba-poketopia`, `libmgba.so.0.11.0`, `ninja`), C23/ARM GCC (`emerald-poketopia`, `devkitARM`, `make check`), Python 3 (`ai_meta_gen.py`, `test_ai_select.py`, `eval_colosseum_select.py`).

## Global Constraints

- **公開情報原則**: 相手側 `OppMon`（8 B）には公開情報のみを渡し、相手の持ち物・特性・技・実数値・実テラス・キョダイ因子は一切送信しない。
- **ABI 厳守**: `sizeof(AiSelectPacket) == 464`, `sizeof(AiSelectSelfMon) == 32`, `sizeof(AiSelectOppMon) == 8` を `STATIC_ASSERT` / `static_assert` で維持し、旧 ROM（`allowedGimmickMask == 0`）との後方互換を保つ。
- **リポジトリ保護**: `upstream` への push／PR は厳禁（`origin` のみ）。`emerald-poketopia` はブランチ `feat/ai-gimmick-theory-and-battle` 上で作業し `main` へ直接コミットしない。
- **上流差分最小化**: `emerald-poketopia` の戦闘中 AI ロジックは `src/custom_ai_battle.c` に集約し、上流ファイルへの編集は最小フックのみにする。
- **セーブ互換維持**: `CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON` は既存 `customFlags[16]` の空きビット `15` を使用し、`CUSTOM_SAVE_VERSION` は上げない（既存 v4/v5 セーブと前方互換）。
- **テスト・ビルド基準**: C ツールは `-Wall -Wextra -Werror` 警告ゼロ、`test_ai_select.py` 全通過、`eval_colosseum_select.py --compare-no-overrides` 全ゲート通過（平均 `< 1.5 ms`）、`emerald-poketopia` `make -j16 -O all` 警告ゼロ＆ `make check` 予期しない失敗ゼロ。

---

### Task 1: `HPTB v1.1` 後方互換 ABI 拡張と CLI・RPC 配線の更新

**Files:**
- Modify: `/home/jastin/dev/mgba-poketopia/include/mgba/internal/gba/poketopia_ext.h:1137-1195`
- Modify: `/home/jastin/dev/mgba-poketopia/include/mgba/internal/gba/poketopia_ai_select.h:350-496`
- Modify: `/home/jastin/dev/mgba-poketopia/src/gba/poketopia_ext.c:2375-2440`
- Modify: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/poketopia_select_cli.c:1-222`
- Modify: `/home/jastin/dev/emerald-poketopia/include/custom/mgba_ext.h:1565-1635`

**Interfaces:**
- Consumes: 既存 `HPTB` 464 B レイアウトと `enum Gimmick`（`MEGA=1..TERA=5`）
- Produces:
  - `POKE_AI_GIMMICK_MASK_EXPLICIT (0x01u)`, `POKE_AI_GIMMICK_MEGA..TERA (1u << 1..5)`, `POKE_AI_GIMMICK_ALL (0x3Eu)`
  - `POKE_AI_SELF_GFLAG_GIGANTAMAX (0x01u)`, `POKE_AI_SELF_GFLAG_CAN_DYNAMAX (0x02u)`
  - `struct PoketopiaAiGimmickPlan`（`recMegaSlot`, `recDmaxSlot`, `recTeraSlot`, `recZSlot`, `recTeraIntent`, `oppPrimaryMegaIdx`, `oppPrimaryDmaxIdx`, `oppPrimaryTeraIdx`）
  - `struct CustomMgbaAiGimmickPlan`（`emerald-poketopia` 側同型 8 B 構造体）
  - CLI ディレクティブ `GIMMICKS <hex>` および `SELF` 末尾の任意 16 番目引数 `<gimmickFlagsHex>`

- [ ] **Step 1: `poketopia_ai_select.h` と `poketopia_ext.h` に `HPTB v1.1` 定数・構造体フィールドを追加**

`poketopia_ai_select.h` に以下を追加する:
```c
#define POKE_AI_GIMMICK_MASK_EXPLICIT  (1u << 0)
#define POKE_AI_GIMMICK_MEGA           (1u << 1)
#define POKE_AI_GIMMICK_ULTRA_BURST    (1u << 2)
#define POKE_AI_GIMMICK_Z_MOVE         (1u << 3)
#define POKE_AI_GIMMICK_DYNAMAX        (1u << 4)
#define POKE_AI_GIMMICK_TERA           (1u << 5)
#define POKE_AI_GIMMICK_ALL            0x3Eu

#define POKE_AI_SELF_GFLAG_GIGANTAMAX  (1u << 0)
#define POKE_AI_SELF_GFLAG_CAN_DYNAMAX (1u << 1)
#define POKE_AI_SLOT_NONE              0xFFu

struct PoketopiaAiGimmickPlan {
	uint8_t recMegaSlot;
	uint8_t recDmaxSlot;
	uint8_t recTeraSlot;
	uint8_t recZSlot;
	uint8_t recTeraIntent;
	uint8_t oppPrimaryMegaIdx;
	uint8_t oppPrimaryDmaxIdx;
	uint8_t oppPrimaryTeraIdx;
};
```
`PoketopiaAiMonFull` に `uint8_t gimmickFlags;`、`PoketopiaAiSelectRequest` に `uint8_t allowedGimmickMask;`、`PoketopiaAiSelectResult` に `struct PoketopiaAiGimmickPlan gimmickPlan;` を追加する。

`poketopia_ext.h` の `PoketopiaAiSelectSelfMon` で `pad[2]` → `uint8_t gimmickFlags; uint8_t pad;`、`PoketopiaAiSelectPacket` で `reserved0[2]` → `uint8_t allowedGimmickMask; uint8_t reserved0;`、`reserved1[2]` → `uint8_t outExtFlags; uint8_t reserved1;`、`reservedTail[176]` → `struct PoketopiaAiGimmickPlan outGimmickPlan; uint8_t reservedTail[168];` に更新し、`static_assert`（32 B / 8 B / 464 B）を維持する。

- [ ] **Step 2: `emerald-poketopia/include/custom/mgba_ext.h` を完全ミラー更新**

`CustomMgbaAiGimmickPlan`（8 B）および定数 `CUSTOM_MGBA_AI_GIMMICK_MASK_EXPLICIT`, `CUSTOM_MGBA_AI_SELF_GFLAG_*`, `CUSTOM_MGBA_AI_EXT_FLAG_GIMMICK_PLAN` を追加し、`STATIC_ASSERT`（32 B / 8 B / 464 B）を保つ。

- [ ] **Step 3: `poketopia_ext.c`（`HandleAiTeamSelectRpc`）と `poketopia_select_cli.c` の送受信を接続**

`HandleAiTeamSelectRpc` で:
- `req.allowedGimmickMask = raw[0x01Au];`
- `sm->gimmickFlags = sb[0x1Eu];`
- 応答書き戻し時に `raw[0x02Eu] = 0x01u;` と `raw[0x120u..0x127u]` へ `res.gimmickPlan` の 8 バイトを書き戻す。

`poketopia_select_cli.c` に `GIMMICKS <hex>` 読み取り、`SELF` の 16 番目任意引数 `gimmickFlags`、JSON 出力への `gimmickPlan` オブジェクト追加を実装する。

- [ ] **Step 4: 既存コンパイル・単体テストで回帰ゼロを確認**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py && ninja -C build -j16 mgba'
```
Expected: `SUMMARY: 20 PASSED, 0 FAILED`, `libmgba` ビルド成功（`static_assert` 全通過）。

- [ ] **Step 5: コミット**

`mgba-poketopia` と `emerald-poketopia`（`feat/ai-gimmick-theory-and-battle`）の ABI 変更をそれぞれコミットする。

---

### Task 2: `ai_meta_gen.py` による `forms_gimmick_meta.tsv` 自動抽出と `TERA`/`AB_PREF` 上書き対応

**Files:**
- Modify: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/ai_meta_gen.py`
- Modify: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/meta_overrides_src.tsv`
- Modify: `/home/jastin/dev/mgba-poketopia/include/mgba/internal/gba/poketopia_ai_select.h`
- Modify: `/home/jastin/dev/mgba-poketopia/src/gba/poketopia_ai_select.c`
- Test: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/test_ai_select.py`

**Interfaces:**
- Consumes: `emerald-poketopia/src/data/pokemon/form_change_tables.h`, `src/data/pokemon/species_info.h`, `src/battle_dynamax.c`, `src/data/moves_info.h`
- Produces:
  - 生成 TSV `build/poketopia_assets/forms_gimmick_meta.tsv`（`FORM\t...` / `GMAX\t...`）
  - `PoketopiaAiDatabase` 内 `forms`（変身エントリ配列・species 別インデックス）と `gmax[POKE_AI_MAX_SPECIES_CAP]`
  - `PoketopiaAiSpeciesMeta` 拡張フィールド: `metaTeraTypes[2]`, `metaTeraBonus`, `metaPrefAbility`, `metaPrefAbilityBonus`

- [ ] **Step 1: `forms_gimmick_meta.tsv` の検証テストを `test_ai_select.py` に先行追加（失敗確認）**

`test_ai_select.py` のテスト 19 として、`build/poketopia_assets/forms_gimmick_meta.tsv` の存在と主要エントリ（`SPECIES_GENGAR -> SPECIES_GENGAR_MEGA`, `SPECIES_RAYQUAZA -> SPECIES_RAYQUAZA_MEGA (MOVE_DRAGON_ASCENT)`, `SPECIES_NECROZMA_DUSK_MANE -> SPECIES_NECROZMA_ULTRA`, `SPECIES_LAPRAS -> MOVE_G_MAX_RESONANCE (class=1)`, `SPECIES_CHARIZARD -> MOVE_G_MAX_WILDFIRE (class=2)`）を検査するテストを書く。

Run: `wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py'`
Expected: FAIL（`forms_gimmick_meta.tsv` 未生成）。

- [ ] **Step 2: `ai_meta_gen.py` に自動抽出ロジックと `TERA`/`AB_PREF` 厳格検証を実装**

1. `species_info.h` から各 `SPECIES_*` の `.formChangeTable = s<Name>FormChangeTable` を収集。
2. `form_change_tables.h` をプリプロセス／解析し、`FORM_CHANGE_BATTLE_MEGA_EVOLUTION_ITEM`（`kind=1`）、`FORM_CHANGE_BATTLE_MEGA_EVOLUTION_MOVE`（`kind=2`）、`FORM_CHANGE_BATTLE_PRIMAL_REVERSION`（`kind=3`）、`FORM_CHANGE_BATTLE_ULTRA_BURST`（`kind=4`）をすべて `FORM\t<baseId>\t<kind>\t<targetId>\t<triggerId>\t<flags>` へ書き出す。
3. `src/battle_dynamax.c` の `sGMaxMoveTable` と `FORM_CHANGE_BATTLE_GIGANTAMAX` を突合し、全キョダイ対象種族を `GMAX\t<baseId>\t<gmaxId>\t<moveId>\t<moveTypeId>\t<effectClass>` として書き出す。
4. `meta_overrides_src.tsv` パーサに `TERA\t<SPECIES>\t<TYPE1>[,<TYPE2>]\t<bonus>` と `AB_PREF\t<SPECIES>\t<ABILITY>\t<bonus>` を追加（未解決シンボル・重複は `ValueError`）。
5. `meta_overrides_src.tsv` に代表的な定番偏り（例: `KORAIDON TERA TYPE_FIRE 14`, `INCINEROAR TERA TYPE_BUG,TYPE_GRASS 10`, `WHIMSICOTT AB_PREF ABILITY_PRANKSTER 15` 等の少数精鋭エントリ）を追加。

- [ ] **Step 3: `poketopia_ai_select.h` / `poketopia_ai_select.c` に `LoadFormsGimmickMeta` と `TERA`/`AB_PREF` 読み込みを実装**

`PoketopiaAiDbInit()` で `forms_gimmick_meta.tsv` を読み込み（ファイル欠落時もクラッシュせず後方互換動作）、`LoadMetaOverrides()` で `TERA\t`・`AB_PREF\t` 行を読み込む。

- [ ] **Step 4: アセット再生成とテスト通過確認**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/ai_meta_gen.py --emerald /home/jastin/dev/emerald-poketopia --out build/poketopia_assets && python3 tools/poketopia_assets/test_ai_select.py'
```
Expected: `forms_gimmick_meta.tsv` に全メガ・ゲンシ・ウルトラ・キョダイが出力され、`test_ai_select.py` 全通過。

- [ ] **Step 5: コミット**

`mgba-poketopia` にコミットする。

---

### Task 3: タイプ固有仕様エンジン・場補正・相手特性の文脈優先度推定

**Files:**
- Modify: `/home/jastin/dev/mgba-poketopia/src/gba/poketopia_ai_select.c`
- Test: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/test_ai_select.py`

**Interfaces:**
- Consumes: `db->abilities`, `db->species`, `db->moves`, `OppMonProfile`, `SelfMonProfile`
- Produces:
  - `OppMonProfile`: `primaryAbility`, `secondaryAbility`, `primaryAbWeightPct`, `effAbilityFlags`（文脈推定済み特性フラグ）
  - `CalcDamagePct` 拡張（天候・フィールド倍率、雪氷防御 1.5x、砂岩特防 1.5x、`MOVE_BODY_PRESS` 防御参照、`MOVE_FOUL_PLAY` 相手攻撃参照）
  - `EvaluateMatchup` 内タイプ固有仕様スコア（悪 vs いたずらごころ、草 vs 粉／胞子、炎 vs 火傷、電気 vs 麻痺、霊 vs ねこだまし／交代封じ）

- [ ] **Step 1: タイプ固有仕様・特性文脈優先度のテストシナリオを `test_ai_select.py` に追加（失敗確認）**

以下 2 シナリオを追加する:
- **悪・草・霊のタイプ固有耐性シナリオ**: 相手が「エルフーン（いたずらごころ）＋モロバレル（胞子）＋メガゲンガー（かげふみ）＋ガオガエン（ねこだまし）」のとき、悪／草／霊の耐性を持つメンバーが非耐性枠より優先選出されること。
- **特性文脈優先度シナリオ（`--no-overrides`）**: 相手パーティに「バンギラス＋ドリュウズ」がある場合はドリュウズの脅威度が「砂なしドリュウズ」より大きく上昇すること、また「コータス＋エルフーン」でもエルフーンはサポート役として扱われ続けること。

Run: `wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py'`
Expected: 新規テストが FAIL または未反映。

- [ ] **Step 2: 相手特性の文脈優先度推定関数 `InferOpponentContextualAbilities(ctx)` を実装**

`AnalyzeOpponentParty()` の末尾で各相手 `o` の `abilities[0..2]` を採点する:
- 基礎点: `INTIMIDATE (+55)`, `PRANKSTER (+50 + support*0.4)`, `AUTO_WEATHER/AUTO_TERRAIN (+55)`, `OFFENSIVE_BOOST (+48)`, `DEFENSIVE_TRAIT (+42)`, `SHADOW_TRAP (+55)`, `UNSEEN_FIST (+48)`, `PRIORITY_BLOCK (+42)`, `ANTI_FLINCH/ANTI_TAUNT (+28)`, `TYPE_IMMUNE (+30)`。
- 文脈点: 相手 6 体に該当天候始動がいれば `SAND_ABUSER (+60)`, `RAIN_ABUSER (+55)`, `SUN_ABUSER (+50 * (offHigh ? 1 : 0.35))`, `SNOW_ABUSER (+50)`。
- `metaPrefAbility` 一致時は `+metaPrefAbilityBonus`。
- 1 位（`75%`）と 2 位（`25%`）から `effAbilityFlags` と実効素早さ／火力（例: 砂かきドリュウズ・サンパワーリザードン）を更新する。

- [ ] **Step 3: タイプ固有仕様・天候／フィールド倍率・ボディプレス／イカサマを `poketopia_ai_select.c` に実装**

- `CalcDamagePct` に `uint8_t activeWeather`, `uint8_t activeTerrain` を渡すヘルパを追加し、雪氷 1.5x 防御・砂岩 1.5x 特防・晴れ炎 1.4x/水 0.6x・雨水 1.4x/炎 0.6x・各フィールド 1.25x を反映する。
- `BestSelfAttackPct` で `MOVE_BODY_PRESS`（技フラグまたは効果）時は `s->stats[2]`（防御、さらに `DAUNTLESS_SHIELD` 持ちなら 1.35x）、`MOVE_FOUL_PLAY` 時は `o->estAtk` を参照する。
- `EvaluateMatchup` にタイプ固有仕様（悪 vs いたずらごころ、草 vs 胞子／怒りの粉、物理炎 vs 火傷、電気 vs 麻痺、霊 vs ねこだまし／交代封じ）を加算する。

- [ ] **Step 4: テスト・640 対戦オフライン監査で確認**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py && python3 tools/poketopia_assets/eval_colosseum_select.py --compare-no-overrides'
```
Expected: 全シナリオ PASS、`AUDIT GATES: ALL PASS`。

- [ ] **Step 5: コミット**

`mgba-poketopia` にコミットする。

---

### Task 4: 4 大ギミック限界効用 `Δ`・テラス理論推定・先発テンポ補正・`outGimmickPlan` 生成

**Files:**
- Modify: `/home/jastin/dev/mgba-poketopia/src/gba/poketopia_ai_select.c`
- Modify: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/test_ai_select.py`
- Modify: `/home/jastin/dev/mgba-poketopia/tools/poketopia_assets/eval_colosseum_select.py`

**Interfaces:**
- Consumes: `db->forms`, `db->gmax`, `req->allowedGimmickMask`, `selfParty[i].gimmickFlags`, `selfParty[i].teraType`
- Produces:
  - 自分側変身後プロファイル（メガ・ゲンシ・ウルトラバースト）と 1 枠競合制御
  - 相手側 6 体横並び `oppMegaProb[6]`, `oppDmaxProb[6]`, `oppZProb[6]`, `oppPredTera[6][2]`
  - `out->gimmickPlan`（`recMegaSlot`, `recDmaxSlot`, `recTeraSlot`, `recZSlot`, `recTeraIntent`, `oppPrimary*Idx`）

- [ ] **Step 1: ギミック先読み・テラス理論推定・`allowedGimmickMask` の 6 シナリオを `test_ai_select.py` に追加（失敗確認）**

1. **メガ進化後性能**: `[26] セレナ` 構成で `GENGAR`（`GENGARITE`）がメガ後特攻 170・素早さ 130・かげふみで高く評価され選出されること。
2. **6 体横並びメガ枠競合（`--no-overrides`）**: 相手 6 体に「バンギラス＋ドリュウズ＋ガブリアス＋ゲンガー」がいるとき、`oppPrimaryMegaIdx` がドリュウズ／ガブリアスではなくゲンガーを指すこと。
3. **キョダイマックス限界効用**: キョダイラプラス（`AURORA_VEIL`＋ひかりのねんど）は選出＆`recDmaxSlot` 推奨され、サンパワーリザードン＋晴れ始動は相手脅威度が大幅上昇すること。対照的にカジリガメ／オーロンゲは高火力エースより優先してキョダイ枠を奪わないこと。
4. **テラスタル理論推定（`--no-overrides`）**: コライドンは炎テラス、ガオガエンは虫／草／霊のいずれかが理論推定上位 2 候補に入ること。
5. **`allowedGimmickMask = 0x01`（全ギミック禁止）**: メガ石・キョダイ因子・テラスの加点が 0 になり、`rec*Slot == 0xFF` となること。
6. **高火力 2 枚先発テンポ**: ザシアン＋黒バドが上から縛れる対面で先発に並びやすいこと。

Run: `wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py'`
Expected: 新規 6 シナリオが FAIL。

- [ ] **Step 2: 自分側変身プロファイル・1 枠競合・テラス評価・`outGimmickPlan` 生成を実装**

- `AnalyzeSelfParty()` で、有効 `allowedGimmickMask` に従い `forms_gimmick_meta` 一致個体の変身後スペック（Lv50 実数値差分 `+(megaBase - baseBase) * level / 50`、HP 不変、変身後タイプ・特性）を `SelfMonProfile.megaAlt` に格納し、`deltaMega`, `deltaDmax`, `deltaZ` を計算。
- `EvaluateMatchup()` で:
  - 選出内メガ候補が複数あれば最大 `deltaMega` の 1 体のみ変身後性能（`MEGA_ITEM`/`MEGA_MOVE` 枠）、ゲンシ／ウルトラバーストは別枠で適用。
  - 選出内最大 1 体の `deltaDmax`（`AURORA_VEIL`＋`LIGHT_CLAY` で `+85`、`RESIDUAL_DOT`＋`SUN_ABUSER` で `+75`、`PIERCE_PROTECT` で `+45` 等）を計上。
  - 自分側 `teraType` による弱点反転＋一致 2.0x/1.5x＋炎やけど／草胞子／霊ねこだまし耐性の最大 1 体（100%）＋2 体目（25%）を計上。
  - 先発 2 体とも非サポートかつ相手先発中速を上回り初手打点が高い場合、`selfLeadTW` / `leadDisrupt` ボーナスを 50% 減衰。
- ランク 1 決定後、選出後インデックス `0..outCount-1` 基準で `out->gimmickPlan` を出力。

- [ ] **Step 3: 相手側 6 体横並び `ΔMega` / `ΔDMax` / `ΔZ` 配分とテラス 4 軸理論推定を実装**

- `AnalyzeOpponentParty()` 内で `allowedGimmickMask` を見て:
  - 各候補の `ΔMega(i)` を算出（`MEGA_MOVE` は持ち物喪失ペナルティ 0、素 600 族でメガ後素早さ低下や文脈特性が強い個体［砂かきドリュウズ等］は機会費用を大きく引く）。6 体中の最大 `ΔMega` を `oppPrimaryMegaIdx` に記録し、確率重みでメガ後脅威度・特性（かげふみ・ひでり等）を反映。
  - 各候補の `ΔDMax(i)` をキョダイ効果分類＋サンパワー／ダイジェット／じゃくほ適性から算出し、`oppPrimaryDmaxIdx` へ配分。
  - 全 18 タイプに対する 4 軸（弱点反転・タイプ固有仕様・一致／天候／フィールド火力・薄い `metaTera` 補正）で各相手個体の `predTera[0..1]` を算出し、相手プラン内上位 1〜2 体の防御・被ダメ評価に「元タイプ 65%＋1 位テラス 25%＋2 位テラス 10%」の期待値ブレンドを適用。

- [ ] **Step 4: `test_ai_select.py`、`eval_colosseum_select.py`、`ninja -C build -j16 mgba mgba-qt` 実行**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/mgba-poketopia && python3 tools/poketopia_assets/test_ai_select.py && python3 tools/poketopia_assets/eval_colosseum_select.py --compare-no-overrides && ninja -C build -j16 mgba mgba-qt'
```
Expected: 全 27+ シナリオ PASS、`AUDIT GATES: ALL PASS`（平均 `< 1.5 ms`）、`libmgba.so.0.11.0` & `mgba-qt` 警告増加なしビルド成功。

- [ ] **Step 5: コミット**

`mgba-poketopia` にコミットする。

---

### Task 5: ROM 側 `HPTB v1.1` 送受信・`gCustomAiBattlePlan`・フォールバック強化・仲良し度救済オプション・パートナー AI バグ修正

**Files:**
- Modify: `/home/jastin/dev/emerald-poketopia/include/custom/ai_team_select.h`
- Modify: `/home/jastin/dev/emerald-poketopia/src/custom_ai_select.c`
- Modify: `/home/jastin/dev/emerald-poketopia/include/custom/save_data.h:40-62`
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_util.c:1609-1626`
- Modify: `/home/jastin/dev/emerald-poketopia/include/custom/option_menu.h`
- Modify: `/home/jastin/dev/emerald-poketopia/src/custom_option_menu.c`
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_ai_util.c:6298-6308`
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_ai_items.c:200-212`
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_controller_player_partner.c:281-312`
- Modify: `/home/jastin/dev/emerald-poketopia/test/custom_ai_select.c`（または既存 `CustomAiTeamSelect` テストファイル）

**Interfaces:**
- Consumes: `CustomColosseum_IsBattleActive()`, `CustomColosseum_IsGimmickAllowed()`, `HasPlayerUnlockedGimmick()`, `CustomSave_GetFlag()` / `SetFlag()` / `ClearFlag()`
- Produces:
  - `struct CustomAiBattlePlan`（`CustomAiTeamSelect_GetBattlePlan()`, `CustomAiTeamSelect_ResetBattlePlan()`）
  - `CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON (15u)`
  - `CUSTOM_OPT_AFFECTION_ASSIST` オプション項目（既定 OFF）

- [ ] **Step 1: `CustomAiTeamSelect` と `CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON` のテストを先行追加**

1. `CustomAiTeamSelect_BuildPacket` が `allowedGimmickMask`（`bit 0` 明示フラグ付き）と `SelfMon.gimmickFlags`（キョダイ因子・ダイマ可否）を正しく詰めるテスト。
2. ROM フォールバックが `gCustomAiBattlePlan` を生成し、メガ石持ち（メガゲンガー等）・キョダイラプラスを優先選出するテスト。
3. 既定 OFF で `friendship = 255` でも `GetBattlerAffectionHearts()` が `AFFECTION_NO_HEARTS` を返し、フラグ ON 時のみ `AFFECTION_FIVE_HEARTS` を返すテスト。

- [ ] **Step 2: `save_data.h`・`battle_util.c`・`custom_option_menu.c` へ仲良し度救済オプションを実装**

- `save_data.h`: `#define CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON 15u`
- `battle_util.c`（`GetBattlerAffectionHearts`）:
  ```c
  if (!CustomSave_IsValid() || !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON))
      return AFFECTION_NO_HEARTS;
  ```
- `custom_option_menu.c` / `option_menu.h`: `affectionAssist` ドラフト項目と「なかよしほせい（`OFF` 既定／`ON`）」選択肢を既存 `colosseumSandbox` / `battleBagEnabled` と同じパターンで配線する。

- [ ] **Step 3: `custom_ai_select.c` に `HPTB v1.1` 送受信、`gCustomAiBattlePlan` 保存、フォールバック強化を実装**

- `ComputeCurrentAllowedGimmickMask()` でコロシアム／通常戦の解禁ビットを収集し `pkt.allowedGimmickMask` へ格納。
- `MON_DATA_GIGANTAMAX_FACTOR` と `MON_DATA_DYNAMAX_LEVEL` から `selfParty[i].gimmickFlags` を格納。
- `HPTB` 成功時は `resp.outDetectedSelfCombo` と `resp.outGimmickPlan` を `sActiveBattlePlan` へ保存。
- `SelectIndicesFallbackRom()` 側でもメガ石・ウルトラネクロ Z・キョダイ因子・BST 帯域・タイプ固有耐性・ダブルサポート過多抑止を加点し、`sActiveBattlePlan` を軽量生成する。

- [ ] **Step 4: パートナー AI・マルチバトルの片側バグ 3 箇所を修正**

- `battle_ai_util.c:6301`: `IsOnPlayerSide(battlerIndex)` → `!IsBattlerAlly(battlerIndex, battler)`
- `battle_ai_items.c:204`: `IsOnPlayerSide(battlerIndex)` → `!IsBattlerAlly(battlerIndex, battler)`
- `battle_controller_player_partner.c:290,293,300`: `gParties[B_TRAINER_PARTNER]` → `gParties[GetBattlerTrainer(battler)]`

- [ ] **Step 5: ビルドと `make check`（関連テスト）確認＆コミット**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/emerald-poketopia && make -j16 -O all && make -j16 -O check TESTS="Custom"'
```
Expected: コンパイル警告 0 件、`Custom` テスト全通過。`feat/ai-gimmick-theory-and-battle` にコミットする。

---

### Task 6: 戦闘中 AI 拡張モジュール `src/custom_ai_battle.c` 新設と自動バトルテスト

**Files:**
- Create: `/home/jastin/dev/emerald-poketopia/include/custom/ai_battle.h`
- Create: `/home/jastin/dev/emerald-poketopia/src/custom_ai_battle.c`
- Create: `/home/jastin/dev/emerald-poketopia/test/battle/ai/custom_ai_battle.c`
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_ai_main.c`（最小フック 3 箇所）
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_ai_switch.c`（最小フック 2 箇所）
- Modify: `/home/jastin/dev/emerald-poketopia/src/battle_gimmick.c`（最小フック 1 箇所）
- Modify: `/home/jastin/dev/emerald-poketopia/src/custom_colosseum.c`（`AI_FLAG_SMART_TERA` 付与＋対戦終了時 `CustomAiTeamSelect_ResetBattlePlan()`）

**Interfaces:**
- Consumes: `CustomAiTeamSelect_GetBattlePlan()`, `gBattleMons`, `gAiLogicData`, `gAiBattleData`, `gBattleStruct->gimmick`
- Produces:
  - `void CustomAiBattle_DecideGimmick(enum BattlerId battler)`
  - `s32 CustomAiBattle_AdjustPartnerMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score)`
  - `s32 CustomAiBattle_AdjustTacticalMoveScore(enum BattlerId battlerAtk, enum BattlerId battlerDef, enum Move move, s32 score)`
  - `bool32 CustomAiBattle_ShouldSwitchForTactics(enum BattlerId battler)`
  - `enum PartySlot CustomAiBattle_GetPrioritySwitchIn(enum BattlerId battler)`

- [ ] **Step 1: `test/battle/ai/custom_ai_battle.c` に 7 本の自動戦闘 AI テストを先行作成（失敗確認）**

1. **ダブルススマート・テラスタル（温存＋実行）**: サポート枠（攻撃技なし／低火力）は 1 ターン目にテラスを浪費せず温存し、防御反転または確 1 圏内へ届くエースのみテラスを切ること。
2. **単体味方じゃくほ起動**: ニューラ（こおりのつぶて）が味方じゃくほドサイドンを倒さず起動すること。
3. **単体味方じょうききかん起動**: 味方セキタンザン（じょうききかん）へ高速アクアジェットを撃つこと。
4. **ふくろだたき→じきゅうりょく**: マニューラ（ふくろだたき）が味方バンバドロ（じきゅうりょく）へ撃つこと。
5. **シンプルビーム→味方積みエース**: タブンネ（シンプルビーム）が味方めいそう＆アシストパワー持ちエーフィへ撃つこと（かつ `HUGE_POWER` 味方へは撃たないこと）。
6. **合体ヘイラッシャ後出し**: 場にヘイラッシャが生存し控えにシャリタツがいる状態で死に出し時にシャリタツを優先投入すること。
7. **ほろびトラップ管理**: かげふみ拘束中のほろびカウント 1 で控えがいれば確実に交代すること。

Run: `wsl -e bash -lc 'cd /home/jastin/dev/emerald-poketopia && make -j16 -O check TESTS="CustomAiBattle"'`
Expected: 未実装のため FAIL。

- [ ] **Step 2: `include/custom/ai_battle.h` と `src/custom_ai_battle.c` を実装**

設計書 Section 5-2 の全ロジックを関数単位の明確な責務で実装する:
- `CustomAiBattle_DecideGimmick`: ダブルス 2 対 2 盤面での防御／火力／やけど耐性テラス評価、`gCustomAiBattlePlan` の担当枠温存、複数ギミック競合時の優先調停。
- `CustomAiBattle_AdjustPartnerMoveScore`: 単体味方じゃくほ／じょうききかん／みずがため（味方残 HP 35% 未満かつ守らない条件）、`Beat Up`→`Stamina`/`Rattled`/`Weak Armor`、`Simple Beam`→味方積みエース（重要特性保護ガード付き）。
- `CustomAiBattle_AdjustTacticalMoveScore`: ほろびトラップ拘束中の `PROTECT` / `FAKE_OUT` / 交代技ボーナス。
- `CustomAiBattle_GetPrioritySwitchIn` & `CustomAiBattle_ShouldSwitchForTactics`: ヘイラッシャ生存時のシャリタツ最優先投入、ほろびカウント 1 の安全退避交代。

- [ ] **Step 3: 上流ファイルへ最小フックを配線し、コロシアム AI に `AI_FLAG_SMART_TERA` を付与**

- `src/battle_ai_main.c`: `DecideTerastal(battler);` 直後に `CustomAiBattle_DecideGimmick(battler);`、パートナー技採点に `CustomAiBattle_AdjustPartnerMoveScore(...)`、一般技採点末尾に `CustomAiBattle_AdjustTacticalMoveScore(...)`。
- `src/battle_ai_switch.c`: `ShouldSwitch()` に `CustomAiBattle_ShouldSwitchForTactics(battler)`、`GetMostSuitableMonToSwitchInto()` に `CustomAiBattle_GetPrioritySwitchIn(battler)`。
- `src/custom_colosseum.c`: `sRunState.activeAiFlags` に `AI_FLAG_SMART_TERA` を追加（注: `AI_FLAG_DEEP_PARTNER_THINKING` は既存知見どおり絶対に追加しない）、戦闘終了時に `CustomAiTeamSelect_ResetBattlePlan()` を呼ぶ。

- [ ] **Step 4: 全 `make check` テスト通過を確認＆コミット**

Run:
```bash
wsl -e bash -lc 'cd /home/jastin/dev/emerald-poketopia && make -j16 -O all && make -j16 -O check TESTS="CustomAiBattle" && make -j16 -O check TESTS="AI_FLAG_SMART_TERA"'
```
Expected: コンパイル警告 0 件、新規 7 テスト＋既存 `AI_FLAG_SMART_TERA` テスト全通過。さらに `make -j16 -O check` フルスイートで既存テスト回帰 0 件を確認してコミットする。

---

### Task 7: 実 ROM E2E 9 経路・コロシアム 640 対戦フルバトル回帰（v3 → v4）・最終整備＆ KB 記録

**Files:**
- Build & Verify: `/home/jastin/dev/emerald-poketopia/pokeemerald.gba`, `/home/jastin/dev/mgba-poketopia/build/libmgba.so.0.11.0`
- Temporary bench (deleted after verification): `/tmp/emerald-battle-bench`

- [ ] **Step 1: 実 ROM E2E 9 経路を実行**

`e2e_hptb_verify`（Script 8・Colosseum D/S）と `e2e_overworld_trainer_verify`（通常トレーナー 4 種・`HPT9`・`POKE_HD_ASSETS` 欠落フォールバック）を最新 ROM＋最新 `libmgba.so.0.11.0` で実行し全通過を確認する。

- [ ] **Step 2: 対称ベンチによるコロシアム 640 対戦フルバトル回帰（v4、2,600 戦）を実行**

`feat/ai-gimmick-theory-and-battle` から一時 worktree `/tmp/emerald-battle-bench` を作成し、ヘッドレスベンチハーネスのみ当てて（仲良し度は本体既定 OFF なので追加パッチ不要！）、ミラー 40 戦＋全 640 対戦 × 4 手法（計 2,600 戦）を 16 並列で計測し、`colosseum_640_results_v4_gimmick_battle.csv` として保存・解析する。

Expected:
- ミラー校正が ~50/50（統計的対称性維持）
- v3（全 640 戦 52.50%、同帯域 232 戦 53.88%）との前後比較、特に `[26] セレナ`・`[27] クロード`・`[10] ナディア`・`[13] ギデオン`・`[38] レオン` の勝率改善を確認。

- [ ] **Step 3: 一時 worktree・`/tmp` 清掃、push（`origin` のみ）、Engram KB 記録**

- `/tmp/emerald-battle-bench` を `git worktree remove --force` で削除し、`emerald-poketopia`・`mgba-poketopia` の作業ツリーが clean であることを確認。
- `mgba-poketopia`（`feat/poketopia-720x480-poc`）と `emerald-poketopia`（`feat/ai-gimmick-theory-and-battle`）を `origin` へ push（`upstream` 厳禁）。
- Engram KB（`20_projects/pokeemerald-expansion/decisions.md`）へ設計・実装・v4 実測結果を記録する。
