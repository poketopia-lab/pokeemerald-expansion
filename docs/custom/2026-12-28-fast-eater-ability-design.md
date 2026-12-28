# オリジナル特性 `ABILITY_CUSTOM_FAST_EATER`（`Fast Eater` / `はやぐい`）設計・実装記録

## 概要

### 目的と位置づけ

ヤナッキー・バオッキー・ヒヤッキーの3匹（イッシュ三猿）向けに、ピンチ木の実や被弾発動木の実を能動的に活かせる専用オリジナル特性 `ABILITY_CUSTOM_FAST_EATER`（英名 `Fast Eater`、日本語名 `はやぐい`、ID `329`）を追加します。

既存の `くいしんぼう`（`ABILITY_GLUTTONY`）は HP `1/2` 以下まで待つため、オボンのみやフィラ系を安全に温存できる代わりにピンチ系木の実の即効性に欠けます。`はやぐい` は「場に出た瞬間および `リサイクル` で取り戻した瞬間に、持っている木の実（`POCKET_BERRIES`）を条件無視で即座に食べてしまう」特性とすることで、ヤタピ・カムラ・イバン・ジャポ・レンブ等の即発動というリターンと、オボン・フィラ系・ラム・半減実まで満タン・未使用で無駄食いしてしまうデメリットの両面を成立させます。

### 対象種族と生態的整合性

- **対象種族（3匹専用）**: `SPECIES_SIMISAGE`（ヤナッキー）、`SPECIES_SIMISEAR`（バオッキー）、`SPECIES_SIMIPOUR`（ヒヤッキー）
- **生態的根拠**: 3系統はいずれもバニラで通常特性1枠目に `ABILITY_GLUTTONY` を持ち、ヤナップは木の実を集めて分ける、バオップは木の実を焼いて食べる、バオッキーは甘いものを炎のエネルギーにするという図鑑描写があります。既存の食性特性の延長として3匹共通で無理なく説明できます。
- **採用しなかった候補と理由**:
  - ハスボー: 対象外（ユーザー明示）。
  - カビゴン: 高ランク帯（`rank 18`）であり、過剰強化になるため除外。
  - ゴンベ: `MOVE_RECYCLE` に加え `MOVE_BELLY_DRUM`・`MOVE_STOCKPILE`・`MOVE_BELCH` を習得でき、`はらだいこ`＋即食いループが過度になるため除外。
  - マッスグマ: `はらだいこ`＋`しんそく` との組み合わせが過度になるため除外。
  - アップリュー／タルップル: `ABILITY_RIPEN`（じゅくせい）＋`MOVE_RECYCLE` と重なると能力 `+2` やジャポ／レンブ `1/4` ダメージ連打になるため除外。
  - クイタラン: 図鑑描写がアイアント捕食中心であり、Wave 3 で既に生態に合う `ABILITY_TOUGH_CLAWS` を持つため除外。

### 割り当て方針とスコープ

- **配置先**: `tools/custom_balance/species_overrides.tsv`（Balance Mode ON 時）の通常特性1枠目で `ABILITY_GLUTTONY` を `ABILITY_CUSTOM_FAST_EATER` に差し替えます。
  - ヤナッキー: `{ ABILITY_CUSTOM_FAST_EATER, ABILITY_TOUGH_CLAWS, ABILITY_OVERGROW }`
  - バオッキー: `{ ABILITY_CUSTOM_FAST_EATER, ABILITY_SHEER_FORCE, ABILITY_BLAZE }`
  - ヒヤッキー: `{ ABILITY_CUSTOM_FAST_EATER, ABILITY_MEGA_LAUNCHER, ABILITY_TORRENT }`
- **通常枠を採用した理由（パッシブ枠を見送った理由）**: パッシブ枠に入れると Wave 3 の火力特性（`TOUGH_CLAWS` / `SHEER_FORCE` / `MEGA_LAUNCHER`）と能力上昇・`1/8` 削りが同時発動して同ランク帯から突出するため、通常枠で火力特性と択一にします。また `ABILITY_GLUTTONY` との重複も防げます。
- **バニラ非破壊**: `src/data/pokemon/species_info/` は変更しません。Balance Mode OFF および `-DCUSTOM_ABILITIES=0` では `ABILITY_GLUTTONY` に自動で戻ります。
- **通常・パッシブ両対応**: エンジン実装は通常スロットとパッシブスロットの両方で同一挙動になるように設計しています（スキル交換・将来のパッシブ検証でも整合します）。

---

## 技術詳細

### 仕様と木の実カテゴリ別挙動

#### 発動タイミング

1. **場に出たとき**（`ABILITYEFFECT_ON_SWITCHIN`、`shouldAbilityTrigger == TRUE`）: 先発登場、手動交代、死に出し、および `かがくへんかガス` 解除や特性コピー等の上流の場出し特性再判定経路で発動します。
2. **`リサイクル` で木の実を取り戻したとき**（`HandleSetEffectRecycle`）: `STRINGID_XFOUNDONEY` 表示直後に即座に `BattleScript_CustomFastEater` を実行します。

#### 抑制条件（発動せず木の実を保持する条件）

- 戦闘不能、場外（`notOnField` / `attackerInParty`）、または持ち物が `POCKET_BERRIES` 以外
- `さしおさえ`（`embargoTimer`）、`マジックルーム`（`STATUS_FIELD_MAGIC_ROOM`）、`ぶきよう`（`ABILITY_KLUTZ`、通常・パッシブ両対応）
- 相手側の `きんちょうかん`／`じんばいったい`（`IsUnnerveBlocked`、通常・パッシブ両対応）。`overrideBerryRequirements` の値に左右されないよう一時的に `0` にして判定します
- 自身の特性無効化（`いえき`・`かがくへんかガス`）

#### 木の実カテゴリ別の処理

| カテゴリ | 代表例 | 挙動 |
| --- | --- | --- |
| 能力上昇・補助系 | チイラ・リュガ・カムラ・ヤタピ・ズア・アッキ・タラプ・サン・スター・ミクル | HP・被弾条件を無視して即発動し消費。既に上限（+6 等）で効果が出ない場合は空食い消費 |
| イバンのみ | `HOLD_EFFECT_CUSTAP_BERRY` | その場で消費し、`battlerState.fastEaterCustap = TRUE` を立てる。次のターン順決定時に `gProtectStructs.fastEaterCustapActive = TRUE` へ昇格して同じ優先度帯で先制行動し、そのターン終了時に失効。交代退場時はクリア |
| ジャポ／レンブのみ | `HOLD_EFFECT_JABOCA_BERRY` / `HOLD_EFFECT_ROWAP_BERRY` | 単体戦は相手1体、ダブル戦は生存している相手からランダム1体（`ABILITY_TRACE` と同じ単体ランダム選出）へ最大HP `1/8` 固定ダメージ（`じゅくせい` で `1/4`）。相手が `マジックガード` または生存相手不在時は 0 ダメージのまま空食い消費 |
| HP回復系 | オレン・オボン・ナゾのみ | HP が減っていて回復封じでなければ回復して消費。HP 満タンまたは回復封じ中は効果なしで空食い消費 |
| 混乱回復系 | フィラ・ウイ・マゴ・バンジ・イア | HP 減少時は通常回復（味不一致なら混乱）。HP 満タンまたは回復封じ中は回復アニメなしで消費し、味不一致なら混乱のみ発生 |
| 状態異常回復・PP回復系 | ラム・カゴ・ヒメリ等 | 対象異常または減った PP があれば回復して消費。該当なしなら空食い消費 |
| 半減実・非バトル木の実 | ヤチェ・オッカ・ザロク等 | 効果なしで空食い消費（`belchActive` / `ateBerry` / `usedHeldItem` / `Unburden` / `Symbiosis` / `Cheek Pouch` / `Cud Chew` は通常の木の実消費と同様に連動） |

### 上流差し込み点とメモリ・ABI 不変条件

- **ゼロ拡張（0 B 増）**:
  - `struct ProtectStruct`（`include/battle.h`）の `padding1:4` から 1 bit を `fastEaterCustapActive:1` に割り当て（構造体サイズ不変）。
  - `struct BattlerState`（`include/battle.h`）の `padding:6` から 1 bit を `fastEaterCustap:1` に割り当て（`struct BattleStruct` サイズ不変）。
  - `src/custom_abilities.c` は可変静的変数を持たず、`0 B` EWRAM を維持。
- **`overrideBerryRequirements` の消費問題への対処**: `Cmd_removeitem` は `overrideBerryRequirements != 0` のあいだ持ち物を消去しません。`BS_CustomFastEaterConsume` では `ItemBattleEffects(...)` 呼び出し直後に `overrideBerryRequirements` を元の値へ戻すため、後続で実行されるバトルスクリプト内の `removeitem BS_SCRIPTING` が確実にアイテム消費・`usedHeldItem` 記録・連動特性発火を行います。
- **主な変更ファイル（ROM）**:
  - `include/constants/abilities.h`: `ABILITY_CUSTOM_FAST_EATER`（ID `329`、`ABILITIES_COUNT_CUSTOM = 330`）
  - `include/battle.h`: 既存パディング領域に `fastEaterCustap` / `fastEaterCustapActive` 各 1 bit
  - `include/battle_scripts.h`, `data/battle_scripts_1.s`: `BattleScript_CustomFastEater*`（7 スクリプト）
  - `src/data/custom/custom_abilities.h`: 英語名 `Fast Eater`、説明文 `Eats held Berry on entry or Recycle.`、`aiRating = 7`、`breakable = FALSE`
  - `include/custom/abilities.h`, `src/custom_abilities.c`: 判定・発動・消費ヘルパ（`-DCUSTOM_ABILITIES=0` 用スタブ含む）
  - `src/battle_util.c`: `ABILITYEFFECT_ON_SWITCHIN` に 6 行フック
  - `src/battle_set_effect.c`: `HandleSetEffectRecycle` に 6 行フック
  - `src/battle_main.c`: 交代クリア、ターン順昇格、先制判定、ターン終了クリアの各最小フック
  - `tools/custom_balance/species_overrides.tsv`, `src/data/custom/generated_balance.h`: 三猿 1 枠目差替（`-DCUSTOM_ABILITIES=0` では `CUSTOM_BALANCE_ABILITY_KEEP` へ自動フォールバック）
  - `test/battle/ability/custom_abilities.c`, `test/custom_balance.c`: 自動テスト追加
- **主な変更ファイル（mGBA）**:
  - `tools/poketopia_assets/build_assets.py`: 日本語名 `はやぐい`、日本語説明文登録
  - `tools/poketopia_assets/ai_meta_gen.py`: `AFLAG_OFFENSIVE_BOOST` 登録
  - `tools/poketopia_assets/test_build_assets.py`: 10 種目のカスタム特性メタデータ検証を追加

### 検証結果（2026-12-28）

- **ジェネレータ自己テスト**:
  - `python3 tools/custom_balance/gen_balance.py --self-test`: PASS（`species=222, items=31, moves=21, bonus=201, test_battle_collisions=0`）
  - `python3 tools/custom_passive/gen_passive.py --self-test`: PASS（`active=1571, curated=143, custom=8, negative_fixtures=12`）
- **ROM ビルド・メモリ**:
  - `make -j8 -O all`: PASS（C 警告 `0` 件）
  - `arm-none-eabi-size build/emerald/src/custom_abilities.o`: `data = 0 B`, `bss = 0 B`（`0 B` EWRAM）
  - `arm-none-eabi-size build/emerald/src/custom_passive.o`: `bss = 96 B`（不変）
  - `pokeemerald.elf` EWRAM 合計: `.ewram (4 B) + .ewram.sbss (245,060 B) = 245,064 B / 262,144 B`（`93.48% < 96%`）
- **二重コンパイルアウト**（`-Wall -Werror`、`custom_abilities.c` / `custom_balance.c` / `custom_passive.c` / `battle_util.c` / `battle_main.c` / `battle_set_effect.c` / `battle_hold_effects.c` / `battle_script_commands.c`）:
  - `-DCUSTOM_ABILITIES=0`: 8/8 OK
  - `-DCUSTOM_PASSIVE_ABILITY=0`: 8/8 OK
- **ROM 自動テスト（`make -j8 -O check`）**:
  - `TESTS="Custom"`: **543 / 543 PASS**（内 `CustomAbilities` **56 / 56 PASS**、`CustomBalance` **30 / 30 PASS**）
  - `TESTS="Ability names"`: **2 / 2 PASS**（Ability Pop-Up / Summary Screen 幅チェック通過）
  - `TESTS="Ability descriptions"`: **1 / 1 PASS**（Summary Screen 説明文幅チェック通過）
  - `TESTS="SaveBlock"`: **3 / 3 PASS**
  - `TESTS="AI thinking time"`: **6 / 6 PASS**
  - バニラ回帰（`Custap` `3/3`、`Jaboca` `3/3`、`Rowap` `3/3`、`Recycle` `1/1`、`Unnerve` `7/7`）: 全 PASS
- **mGBA 資産・AI テスト**:
  - `build_assets.py --emerald-root <emerald-poketopia-worktree>`: PASS（`abilities: 330 names, 330 descs, 330 symbols`、ID `329` = `はやぐい` / `ABILITY_CUSTOM_FAST_EATER` / `0x80000000`）
  - `test_build_assets.py`: **10 / 10 OK**
  - `test_ai_select.py`: **61 / 61 PASS**
- **未検証範囲**:
  - バニラ全件テスト（`TESTS` 無指定の 6,500 件超）および mGBA GUI（720×480 実画面）での目視確認は本作業では未実施。

