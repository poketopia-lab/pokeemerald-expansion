# 仕様ベース・ギミック先読み選出エンジン（`HPTB v1.1`）および ROM 戦闘中 AI 拡張 統合設計書

- 作成日: 2026-12-26
- 対象リポジトリ:
  - ホスト選出エンジン: `mgba-poketopia`（`feat/poketopia-720x480-poc`）
  - ゲーム本体 ROM: `emerald-poketopia`（`feat/ai-gimmick-theory-and-battle`）
- 関連機能: Team Preview AI 選出（`HPTB` 同期 RPC / ROM フォールバック）、コロシアム・通常トレーナー戦闘 AI（シングル 6→3 / ダブル 6→4）

---

## 1. 背景と目的

現行の `HPTB` 選出エンジン（`c25f9bca3`）はコロシアム 640 対戦フルバトル回帰で全 4 手法中 1 位（全 640 戦 52.50%、同帯域 232 戦 53.88%）を達成した一方、実戦データ解析と ROM コード調査で次の構造的課題が明らかになった。

1. **変身ギミック・テラスタルの未反映**:
   - メガ進化（メガゲンガーのかげふみ＋特攻 170／素早さ 130、メガルカリオのてきおうりょく等）・キョダイマックス（キョダイラプラスの攻撃＋オーロラベール、サンパワーキョダイリザードン等）・テラスタル（耐性反転・状態異常無効・一致火力）を選出計算が未評価のため、該当構築で取りこぼしが発生した。
2. **対戦ルール仕様・文脈の掘り下げ不足**:
   - 大会使用率だけに頼るとマイナー種族に対応できず、同じ種族でも隣の 5 体次第で特性やギミック担当が変わる（例: 砂パのドリュウズは砂かきが強いためメガ枠を使わない、素の 600 族ガブリアスは他枠にメガを譲りやすい）。タイプ固有ルール（悪のいたずらごころ無効、草の粉無効、炎のやけど無効、氷の雪防御 1.5 倍、霊のかげふみ／ねこだまし無効等）と 6 体横並びの限界効用 `Δ` から演繹する理論モデルが必要。
3. **格上ティア（禁伝 2 体）の先発テンポ低下**:
   - 上から 2 体で制圧できる盤面でも追い風・サポートを先発に混ぜてしまい、初手圧力を落とすケースがある。
4. **ROM 側戦闘中 AI のダブルス／特殊ギミック未対応**:
   - 上流 `DecideTerastal()` は冒頭 `if (!IsBattle1v1()) return;` によりダブルスで動作せず、1 ターン目にサポート枠がテラスやダイマックスを浪費しやすい。
   - 単体技による味方じゃくほ／じょうききかん起動、`Beat Up`→`Stamina`、`Simple Beam`→味方積みエース、合体ヘイラッシャ後出し投入、ほろびトラップのカウント管理が ROM 戦闘 AI 側で未実装または不足している。

本設計は **「仕様・理論エンジンを中核にし、ROM からのギミック解禁情報と軽量メタ表を組み合わせ、さらに選出から戦闘中 AI まで一貫して連携させる」** 統合アーキテクチャを定義する。

### 設計原則と非目標

- **公開情報原則の厳守**: 相手側 6 体の選出先読みには公開情報（種族・公開タイプ・ルール上解禁されたギミック一覧）のみを使い、相手の持ち物・特性・技・実数値・実テラスタイプ・キョダイ因子は一切渡さない。
- **理論ファースト＋薄い事前確率**: 全種族（マイナー含む）をゲーム仕様・種族値・習得技・特性・タイプ固有ルール・変身差分から統一式で計算する。大会傾向などの定番の偏りだけを `meta_overrides_src.tsv` の小規模な事前確率補正として重ねる。
- **上流差分の最小化**: `emerald-poketopia` 側の戦闘中 AI 拡張は新規モジュール `src/custom_ai_battle.c` に隔離し、上流ファイル（`battle_ai_main.c` / `battle_ai_util.c` / `battle_ai_switch.c` / `battle_gimmick.c`）への変更は最小限のフック呼び出しに抑える。
- **仲良し度ボーナス（`CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON`）の既定無効＋救済オプション化**: プレイヤー側のみ急所率 +2 段階・HP1 耐え・回避・状態異常回復が発動する仲良し度仕様は通常・競技プレイでは既定 OFF（ロック）とし、`CustomSaveData.customFlags` の予約ビット（`bit 15`）および `src/custom_option_menu.c` から、どうしても勝てない人向けの救済（流しプレイ）設定として明示的に ON へ切り替えられる設計とする（セーブ互換維持、進化・おんがえし用の `friendship` 値は不変）。

---

## 2. `HPTB v1.1` 後方互換 ABI 設計（464 B 維持）

`emerald-poketopia/include/custom/mgba_ext.h` と `mgba-poketopia/include/mgba/internal/gba/poketopia_ext.h` の既存 `STATIC_ASSERT`（パケット `464 B`、`SelfMon` `32 B`、`OppMon` `8 B`）を一切変えず、予約バイトのみを定義する。

### 2-1. 送信フィールド拡張（ROM → ホスト）

| 構造体 | オフセット | 既存名 | 新規フィールド名 | 仕様 |
| --- | --- | --- | --- | --- |
| `AiSelectPacket` | `0x01A` | `reserved0[0]` | `u8 allowedGimmickMask` | `bit 0` (`0x01`): 明示指定フラグ（`0`＝旧 ROM 互換で全解禁扱い、`1`＝`bits 1..5` を厳密適用）。`bit 1`: `GIMMICK_MEGA`、`bit 2`: `GIMMICK_ULTRA_BURST`、`bit 3`: `GIMMICK_Z_MOVE`、`bit 4`: `GIMMICK_DYNAMAX`、`bit 5`: `GIMMICK_TERA`（`enum Gimmick` の `1u << g` と完全一致） |
| `AiSelectPacket` | `0x01B` | `reserved0[1]` | `u8 reserved0` | `0` 固定 |
| `AiSelectSelfMon` | `0x1E` | `pad[0]` | `u8 gimmickFlags` | `bit 0` (`0x01`): `GIGANTAMAX_FACTOR`、`bit 1` (`0x02`): `CAN_DYNAMAX`（`dynamaxLevel != BLOCK_AI_DYNAMAX` かつダイマ許可時） |
| `AiSelectSelfMon` | `0x1F` | `pad[1]` | `u8 pad` | `0` 固定 |

- **ROM 側 `allowedGimmickMask` の取得元**:
  - コロシアム戦（`CustomColosseum_IsBattleActive()` またはコロシアム選出呼び出し時）: 各 `g`（`GIMMICK_MEGA..GIMMICK_TERA`）について `CustomColosseum_IsGimmickAllowed(g)` をビット合成し `0x01` を立てる。サンセットカップ等のギミック禁止カップは `0x01` となり、ホストは全ギミック評価を完全に無効化する。
  - 通常戦（オーバーワールドトレーナー等）: 各 `g` について `HasPlayerUnlockedGimmick(g)`（`CustomOmniRing` 準拠）をビット合成し `0x01` を立てる。
- **相手側 `AiSelectOppMon`（`8 B`）は完全無変更**（公開情報のみ）。

### 2-2. 受信フィールド拡張（ホスト → ROM：選出から戦闘中 AI への申し送り）

| オフセット | 既存名 | 新規フィールド名 | 仕様 |
| --- | --- | --- | --- |
| `0x02E` | `reserved1[0]` | `u8 outExtFlags` | `bit 0` (`0x01`): `outGimmickPlan`（`0x120..0x127`）が有効 |
| `0x02F` | `reserved1[1]` | `u8 reserved1` | `0` 固定 |
| `0x120` | `reservedTail[0]` | `u8 recMegaSlot` | 選出後パーティ（`0..outCount-1`、`gBattlerPartyIndexes[battler]` と同一添字）での推奨メガ／ゲンシ担当スロット。なしは `0xFF` |
| `0x121` | `reservedTail[1]` | `u8 recDmaxSlot` | 選出後パーティ（`0..outCount-1`）での推奨ダイマ／キョダイ担当スロット。なしは `0xFF` |
| `0x122` | `reservedTail[2]` | `u8 recTeraSlot` | 選出後パーティ（`0..outCount-1`）での推奨テラス担当スロット。なしは `0xFF` |
| `0x123` | `reservedTail[3]` | `u8 recZSlot` | 選出後パーティ（`0..outCount-1`）での推奨 Z 技／ウルトラバースト担当スロット。なしは `0xFF` |
| `0x124` | `reservedTail[4]` | `u8 recTeraIntent` | `0`: 自動、`1`: 防御重視（弱点反転・耐性）、`2`: 火力重視（一致 2.0x / 天候一致）、`3`: 状態異常・妨害耐性重視 |
| `0x125` | `reservedTail[5]` | `u8 oppPrimaryMegaIdx` | 診断用：相手の最有力メガ／ゲンシ候補スロット（`0..5` / `0xFF`） |
| `0x126` | `reservedTail[6]` | `u8 oppPrimaryDmaxIdx` | 診断用：相手の最有力キョダイ／ダイマ候補スロット（`0..5` / `0xFF`） |
| `0x127` | `reservedTail[7]` | `u8 oppPrimaryTeraIdx` | 診断用：相手の最有力テラス警戒スロット（`0..5` / `0xFF`） |
| `0x128..0x1CF` | `reservedTail[8..175]` | `u8 reservedTail[168]` | 将来拡張用（`0` 埋め） |

---

## 3. ホスト側自動抽出メタデータ拡張（`ai_meta_gen.py`）

手書きリストを排し、`emerald-poketopia` の実ヘッダから以下を自動抽出する。

### 3-1. 新規テーブル `forms_gimmick_meta.tsv`

抽出元:
- `src/data/pokemon/form_change_tables.h`（および `species_info.h` の `.formChangeTable` 参照）
- `src/battle_dynamax.c`（`sGMaxMoveTable`）
- `src/data/moves_info.h`

生成形式（タブ区切り）:
- 変身行: `FORM\t<baseSpecies>\t<kind>\t<targetSpecies>\t<triggerId>\t<extraFlags>`
  - `kind`: `1=MEGA_ITEM`, `2=MEGA_MOVE`（メガレックウザ等、持ち物枠非消費）, `3=PRIMAL`, `4=ULTRA_BURST`
  - `triggerId`: メガ石／紅藍の玉／ウルトラネクロ Z のアイテム ID、または `MOVE_DRAGON_ASCENT` の技 ID
- キョダイ行: `GMAX\t<baseSpecies>\t<gmaxSpecies>\t<gmaxMoveId>\t<gmaxMoveType>\t<gmaxEffectClass>`
  - `gmaxEffectClass`（技効果から自動分類）:
    - `1 = AURORA_VEIL`（`MOVE_G_MAX_RESONANCE`［ラプラス］）
    - `2 = RESIDUAL_DOT`（`WILDFIRE`, `VINE_LASH`, `CANNONADE`, `VOLCALITH`［リザードン・フシギバナ・カメックス・セキタンザン］）
    - `3 = PIERCE_PROTECT`（`ONE_BLOW`, `RAPID_FLOW`［ウーラオス］）
    - `4 = TEAM_HEAL_OR_BUFF`（`FINALE`, `CHI_STRIKE`, `REPLENISH`）
    - `5 = TRAP_OR_STATUS`（`TERROR`, `SNOOZE`, `SMITE`, `BEFUDDLE`, `STUN_SHOCK`, `CENTIFERNO`, `SANDBLAST`）
    - `6 = HAZARD_OR_FIELD`（`STONESURGE`, `STEELSURGE`, `WIND_RAGE`, `GRAVITAS`）
    - `7 = OTHER`（上記以外）

### 3-2. 軽量メタ上書きの任意拡張（`meta_overrides_src.tsv`）

既存の `MON`・`PAIR` に加え、理論計算の事前確率を微調整したい定番種族だけ任意で記述できる行を追加する（未記述でも理論計算だけで全種族が完結する）。

- `TERA\t<SPECIES_...>\t<TYPE_1>[,<TYPE_2>]\t<bonus>`（理論点に最大 `+18` 程度の軽い事前確率ボーナスを加算）
- `AB_PREF\t<SPECIES_...>\t<ABILITY_...>\t<bonus>`（理論上の特性優先度が拮抗する場合の微調整用）
- `ai_meta_gen.py` の厳格検証を維持し、未解決シンボルや重複はビルドエラーで即検出する。

---

## 4. ホスト側選出エンジン設計（`poketopia_ai_select.c`）

### 4-1. タイプ固有ルール仕様と場補正（Section 2-1）

1. **タイプ固有の無効・耐性仕様（`EvaluateMatchup` に反映）**:
   - **悪タイプ**: 相手先発に `RFLAG_PRANKSTER` かつ妨害／変化技持ちがいる場合、先制変化技無効ボーナス（`+12`）。
   - **草タイプ**: 相手選出に `RFLAG_SLEEP_USER`（胞子／眠り粉）または `RFLAG_REDIRECTOR`（いかりのこな）がいる場合、粉無効ボーナス（`+14`）。
   - **炎タイプ**: 物理アタッカー（`physMoveCount >= specMoveCount`）かつ相手に火傷要員（おにび等）がいる場合、やけど無効ボーナス（`+10`）。
   - **電気タイプ**: 相手に電磁波／麻痺要員がいる場合、麻痺無効ボーナス（`+6`）。
   - **ゴーストタイプ**: 相手に `RFLAG_FAKE_OUT_USER` がいる先発対面でねこだまし無効ボーナス（`+12`）、相手に `RFLAG_PERISH_TRAPPER` またはメガゲンガー候補がいる場合に交代封じ無効ボーナス（`+18`）。
   - **雪・砂のタイプ耐久倍率**: 自分または相手の選出プランに `SNOW_SETTER` がいる場合、氷タイプ（自分・相手とも）の物理防御を `1.5x` 扱い。`SAND_SETTER` がいる場合、岩タイプの特殊防御を `1.5x` 扱いで `CalcDamagePct` 計算に反映。
2. **天候・フィールド実効火力補正および特殊技参照（`CalcDamagePct` / `BestSelfAttackPct`）**:
   - 選出内に自動天候・自動フィールド特性持ちが存在する場合、該当プランのダメージ計算で晴れ（炎 `1.4x`・水 `0.6x`、相手が天候上書き持ちなら係数半減）、雨（水 `1.4x`・炎 `0.6x`）、エレキフィールド（電気 `1.25x`）、サイコフィールド（エスパー `1.25x`）、グラスフィールド（草 `1.25x`・地震 `0.6x`）を反映する。
   - `MOVE_BODY_PRESS`（防御参照＋`Dauntless Shield` 等考慮）および `MOVE_FOUL_PLAY`（相手推定攻撃参照）を正しくダメージ計算する。

### 4-2. 相手 6 体の「特性の文脈優先度」推定（Section 2-2）

相手の各公開種族 `o` について、登録済み特性 `sp->abilities[0..2]` ごとに **特性妥当スコア `AbScore(o, ab, oppParty)`** を算出する。

- **基本競技価値**: 特性フラグ種別ごとの基礎値（例: `INTIMIDATE / PRANKSTER / AUTO_WEATHER / AUTO_TERRAIN / OFFENSIVE_BOOST / DEFENSIVE_TRAIT / UNSEEN_FIST / SHADOW_TRAP / ANTI_FLINCH / PRIORITY_BLOCK` は高スコア、無効果・発動困難系は低スコア）。
- **種族値・習得技との整合**:
  - `PRANKSTER` は補助・変化技スコア（`POKE_AI_RS_SUPPORT` / `POKE_AI_RS_DISRUPT`）が高い種族ほど強く加点（エルフーンは晴れ下でも `いたずらごころ` が `ようりょくそ` を上回る）。
  - 攻撃系倍率特性は攻撃／特攻が高い種族で加点。
- **味方 5 体との文脈**:
  - 相手 6 体に砂始動がいれば `SAND_ABUSER`（ドリュウズのすなかき等）に大幅加点（`+60`）、晴れ始動がいれば `SUN_ABUSER`（サンパワーリザードン、葉緑素フシギバナ等）に加点、雨始動で `RAIN_ABUSER`、雪始動で `SNOW_ABUSER` に加点。
  - ただしサポート型種族（特攻・攻撃とも低く補助技中心）では天候アタッカー特性への加点を抑え、`PRANKSTER` 等を優先させる。
- 最上位特性を主特性（重み `0.75`）、次点特性を副特性（重み `0.25`、単一特性なら `1.00`）として保持し、相手の実効素早さ・火力・無効タイプ・ギミック機会費用の計算に使用する。

### 4-3. 4 大ギミックの 6 体横並び限界効用 `Δ` とテラス理論推定（Section 3）

`allowedGimmickMask` で許可されていないギミックは全スコアを `0` とする。

#### A. 自分側（確定情報）
1. **メガ進化／ゲンシカイキ／ウルトラバースト**:
   - `forms_gimmick_meta.tsv` と所持アイテム（または `MOVE_DRAGON_ASCENT`）が一致した個体は、変身後種族の `baseStats` 差分（Lv50 実数値では `+(megaBase - baseBase)`、レベル比例時は `(megaBase - baseBase) * level / 50` を現在実数値へ加算。HP は変身で不変のため `stats[0]` は維持）、変身後タイプ、変身後特性で評価した **変身後プロファイル** を事前構築する。
   - 選出プラン評価時、`GIMMICK_MEGA` は 1 試合 1 枠のため、選出内にメガ枠が 2 体以上いる場合は **`ΔMega` が最大の 1 体のみ変身後性能、2 体目以降は素の姿** として計算する（メガ重複選出を自然に抑制）。ゲンシカイキとウルトラバーストは別枠として独立適用。
2. **キョダイマックス／ダイマックス**:
   - `gimmickFlags & GIGANTAMAX` かつ `GIMMICK_DYNAMAX` 解禁時は、`gmaxEffectClass` ごとにチーム価値を算出（`AURORA_VEIL`＋ひかりのねんどは大幅加点、`RESIDUAL_DOT`＋サンパワー／晴れは大幅加点、`PIERCE_PROTECT` は中加点、`HAZARD/OTHER` は小加点）。選出内最大 1 体の `ΔDMax` のみを計上する。
3. **テラスタル（自分側実 `teraType`）**:
   - 選出内の各個体について、実 `teraType` の価値 `SelfTeraValue(sm, oppPlan)` を「4 倍・2 倍弱点反転（防御価値）＋ 最高打点技の 2.0x/1.5x 伸び（火力価値）＋ 炎やけど無効／草胞子無効／霊ねこだまし無効（仕様価値）」で算出し、**選出内で最も高い 1 体の 100% ＋ 2 体目の 25%（柔軟性ボーナス）** のみを計上する。
4. **推奨ギミック担当スロットの出力**:
   - ランク 1 に選ばれたプラン内で、各ギミック（Mega / DMax / Tera / Z）の寄与が最も大きいスロットを `outGimmickPlan` に記録し、ROM の戦闘中 AI へ渡す。

#### B. 相手側（公開 6 体からの先読み：限界効用 `Δ` 配分）
1. **メガ進化先読み（`P_mega(i)`）**:
   - メガ可能種族 `i` について `ΔMega(i) = Power(MegaForm_i) - Power(BaseForm_i + ContextBestAbility_i + NormalItemBonus)` を算出。
   - **機会費用モデル**:
     - `MEGA_MOVE`（メガレックウザ）は持ち物を失わないため `NormalItemBonus = 0`（極めて高い `ΔMega`）。
     - 素で 600 族かつメガで素早さが低下する種族（例: ガブリアス 102→92）や、味方との文脈特性がすでに極めて強い種族（例: バンギラス同居時のすなかきドリュウズ）は `BaseForm` 側が高くなり、`ΔMega` が小さく（または低く）出る。
     - 逆にメガで特性と種族値が激変する種族（メガゲンガー、メガルカリオ、メガガルーラ、メガクチート、メガマンダ、メガグロス、メガリザ Y 等）は `ΔMega` が非常に高く出る。
   - 相手 6 体の中で `ΔMega > 20` の候補に対し、最大 `ΔMega` の 1 位へ `65〜85%`（2 位との差に応じて配分）、2 位へ残余を割り当て、その確率重みでメガ後タイプ・メガ後特性（かげふみ・ひでり等）・メガ後火力／素早さを相手脅威度と対面評価にブレンドする。
2. **キョダイ／ダイマックス先読み（`P_dmax(i)`）**:
   - `GMAX` 種族には `gmaxEffectClass` 価値（`AURORA_VEIL`＝高、`RESIDUAL_DOT`＋天候／高特攻＝高、`PIERCE_PROTECT`＝中、サポート専用や低影響技＝低）を算出し、通常ダイマ候補（飛行技持ちダイジェットアタッカー、じゃくほ適性高耐久エース等）と比較して 6 体中で最大の `ΔDMax` を持つ 1〜2 体に配分する。
3. **Z 技／ウルトラバースト先読み（`P_z(i)`）**:
   - ウルトラネクロズマ候補は最優先で警戒（変身＋高威力 Z 技）。一般種族は高威力技または全能力上昇 Z 変化技適性から 6 体中の最有力 1 枠を算出。
4. **テラスタル理論推定（全種族共通＋薄い定番上書き）**:
   - 相手各個体 `o` に対して全 18 タイプを以下 4 軸で採点し、上位 2 タイプ（`predTera[0]`, `predTera[1]`）を自動決定する:
     1. **弱点反転スコア**: 元の 4 倍弱点および複数の 2 倍弱点（特に AI 側 6 体の主要攻撃タイプ）を半減・無効化できるほど高得点（例: ガオガエンの格闘・地面・水弱点を反転する虫・草・霊）。
     2. **タイプ固有仕様の利益**: 物理高火力→炎（やけど無効）、ねこだまし／格闘弱点→ゴースト、胞子警戒→草、高耐久積み→フェアリー・鋼・水。
     3. **火力・天候・フィールド一致**: 自身の主一致タイプを 2.0x に強化、または同居する天候・フィールド（晴れ→炎、雨→水、エレキ→電気、サイコ→エスパー）と重なるタイプを加点（例: コライドンは「4 倍フェアリー等の弱点反転 ＋ 物理やけど無効 ＋ ひひいろのこどう晴れ炎」の 3 軸がすべて炎で一致し、暗記なしで炎テラスが最上位になる）。
     4. **薄いメタ補正**: `meta_overrides_src.tsv` の `TERA` 行があれば小幅の事前確率ボーナスを加算。
   - 相手選出プランの評価時、プラン内で最もテラス価値が高い 1〜2 体に対し **「元タイプ 65% ＋ 推定 1 位テラス 25% ＋ 推定 2 位テラス 10%」** の期待値で AI 側の一貫性とテラス返し被ダメを評価する。

### 4-4. 格上・高火力 2 枚の先発テンポ補正（Section 4）

- ダブルスで AI 先発 2 体がいずれも非サポート（`!isPassiveSupport`）かつ相手先発の推定中速を上回り、かつ合計初手打点が十分高い盤面（「上から 2 枚で縛れる対面」）では、追い風や妨害サポートを無理に先発へ差し込む加点（`selfLeadTW`・`leadDisrupt`）を 50% 減衰させる。これにより、ザシアン＋黒バド、コライドン＋ルナアーラ、カイオーガ＋ザシアン等が初手から制圧できる対面で余計なサポート先発を減らす。

---

## 5. ROM 側設計（`emerald-poketopia`）

### 5-1. `HPTB v1.1` 送受信と戦闘プラン保持（`src/custom_ai_select.c` / `include/custom/ai_team_select.h`）

1. **送信部（`CustomAiTeamSelect_BuildPacket`）**:
   - `allowedGimmickMask` をコロシアム／通常戦ルールから自動設定。
   - 各 `selfParty[i].gimmickFlags` に `MON_DATA_GIGANTAMAX_FACTOR` とダイマックス可否を設定。
2. **受信部および戦闘プラン保持（`gCustomAiBattlePlan`）**:
   - EWRAM に約 24 B の `struct CustomAiBattlePlan` を保持（対戦終了・初期化時にゼロクリア）:
     ```c
     struct CustomAiBattlePlan {
         bool8 valid;
         u8 recMegaSlot;      // 0..5 or 0xFF
         u8 recDmaxSlot;      // 0..5 or 0xFF
         u8 recTeraSlot;      // 0..5 or 0xFF
         u8 recZSlot;         // 0..5 or 0xFF
         u8 recTeraIntent;    // 0=auto, 1=def, 2=off, 3=status
         u8 allowedGimmickMask;
         u32 activeComboMask; // HPTB outDetectedSelfCombo
     };
     ```
   - `HPTB` 成功時はホストの `outDetectedSelfCombo` と `outGimmickPlan` を反映。
   - `HPTB` 不在（stock mGBA / 実機）時は強化版 `SelectIndicesFallbackRom()` が選出と同時に軽量な `gCustomAiBattlePlan`（メガ石・ウルトラネクロ Z・キョダイ因子・最高 BST エースの担当スロット）を自動生成する。
3. **ROM 単体フォールバック（`SelectIndicesFallbackRom()`）強化**:
   - `ScoreSelfCandidateFallback()` にメガ石／紅藍の玉／ウルトラネクロ Z 補正、キョダイ因子補正（ラプラス・リザードン等）、BST 帯域補正、タイプ固有耐性（悪 vs いたずらごころ／草 vs 胞子／霊 vs ねこだまし）、ダブルでのサポート過多抑止を追加する。

### 5-2. 戦闘中 AI 拡張モジュール（新規 `src/custom_ai_battle.c` / `include/custom/ai_battle.h`）

上流ファイルへの差し込みを 1〜3 行のフックに抑え、全ロジックを `src/custom_ai_battle.c` に実装する。

#### A. ダブルス／シングル両対応ギミック判断（`CustomAiBattle_DecideGimmick`）
- **フック箇所**: `src/battle_ai_main.c`（`DecideTerastal(battler)` 直後）および `src/battle_gimmick.c`（`ShouldTrainerBattlerUseGimmick()`）
- **機能 1: 担当枠の温存と優先配分**
  - `gCustomAiBattlePlan.valid` で `recTeraSlot` / `recDmaxSlot` が指定されており、その担当ポケモンがまだ生存している場合、非担当のサポート個体（攻撃技 1 枚以下または低火力サポート）は「切らないと即死し、かつ控え残数が少ない終盤」を除きテラス／ダイマックスを温存する（`SetAIUsingGimmick(battler, DO_NOT_USE_GIMMICK)`）。
  - 逆に担当ポケモン（キョダイラプラス、サンパワーキョダイリザードン、メガ進化枠、禁伝エース等）が場に出たときは、該当ギミックを優先して有効化する。
- **機能 2: ダブルス対応スマート・テラスタル（上流の `IsBattle1v1()` 制限を解消）**
  - ダブルスで `usableGimmick[battler] == GIMMICK_TERA` かつ `AI_FLAG_SMART_TERA` 有効時（コロシアム AI にも `AI_FLAG_SMART_TERA` を付与）:
    - 相手生存 2 体からの最大想定被ダメを「テラスなし」vs「テラスあり」で比較し、(a) 致死圏（`>= 90%`）から生存圏（`< 70%`）へ反転できる防御テラス価値、または (b) 相手 2 体のいずれかに対する自分の一致技がテラスにより 1 発確定（`>= 100%`）へ届く火力テラス価値、または (c) 物理エースが炎テラスで相手のおにび等を無効化できる価値が閾値を超えたときにテラスを切る。
    - 相手 2 体のどちらもこちらに抜群打点を持たず、かつテラスで確定数も変わらない 1 ターン目は温存する。
- **機能 3: 複数ギミック解禁時の選択調停**
  - 同一ターンに `GIMMICK_MEGA` / `GIMMICK_DYNAMAX` / `GIMMICK_TERA` / `GIMMICK_Z_MOVE` が競合する場合、`gCustomAiBattlePlan` の推奨種別（メガ石持ちはメガ最優先、キョダイラプラス／リザードンはキョダイ優先、ウルトラネクロ Z はウルトラバースト優先）を `usableGimmick[battler]` に反映する。

#### B. 味方対象コンボ・特殊戦術の実行補完（`CustomAiBattle_AdjustMoveScore` / `CustomAiBattle_ScoreSwitchIn`）
- **フック箇所**:
  - `src/battle_ai_main.c`: パートナー対象技採点（`IsTargetingPartner` ブロック内）および `EFFECT_BEAT_UP`・`EFFECT_PERISH_SONG`・`EFFECT_PROTECT` 周辺
  - `src/battle_ai_switch.c`: `GetMostSuitableMonToSwitchInto()` / `ShouldSwitch()` のスコア加算フック
- **対象ギミック（5 系統）**:
  1. **単体技での味方じゃくほ／じょうききかん／みずがため起動**:
     - 条件: ダブルス、味方が `HOLD_EFFECT_WEAKNESS_POLICY` または `ABILITY_STEAM_ENGINE` / `ABILITY_WATER_COMPACTION` を持ち未発動、味方が守る予定なし、味方への想定被ダメが残り HP の 35% 未満（倒さない）、かつ抜群（じゃくほ）または水／炎技（じょうききかん／みずがため）。
     - 動作: 味方ターゲットへ高スコア（`GOOD_EFFECT + DECENT_EFFECT`）を付与し、こおりのつぶて→ドサイドン、アクアジェット→セキタンザン、かげうち→メタグロス等を実戦で確実に起動させる。
  2. **ふくろだたき → じきゅうりょく／びびり／くだけるよろい**:
     - 条件: `EFFECT_BEAT_UP` で味方対象時、味方が `ABILITY_STAMINA`（バンバドロ・ブリジュラス等）、`ABILITY_RATTLED`、または `ABILITY_WEAK_ARMOR`（物理耐久確保時）を持ち、想定総ダメで倒れない。
     - 動作: 既存の `ShouldBeatUpForJustified` と同様に高スコアを付与。
  3. **シンプルビーム → 味方積みエース／アシストパワー**:
     - 条件: `MOVE_SIMPLE_BEAM`（`EFFECT_OVERWRITE_ABILITY`）で味方対象時、味方の現在特性が `ABILITY_SIMPLE` でなく、味方が能力上昇技（剣舞・瞑想・コスモパワー・鉄壁・ビルドアップ・ジオコントロール等）またはアシストパワー／つけあがるを所持しており、かつ味方の元特性が不可欠な固有特性（`HUGE_POWER`, `PURE_POWER`, `SHADOW_TAG`, `COMMANDER`, `WONDER_GUARD`, `DISGUISE`, `PROTOSYNTHESIS`, `QUARK_DRIVE`, `HADRON_ENGINE`, `ORICHALCUM_PULSE` 等）でない。
     - 動作: 味方ターゲットへ高スコア（`GOOD_EFFECT`）を付与。
  4. **合体ヘイラッシャ（`COMMANDER`）後出し連携**:
     - 条件: ダブルスで味方の場に `SPECIES_DONDOZO` が生存し未合体、かつ控えに `ABILITY_COMMANDER`（シャリタツ）が生存している。
     - 動作: `GetMostSuitableMonToSwitchInto()` の死に出し・交代先選定でシャリタツに最優先ボーナスを付与し、初手で並べられなかった展開でも合体を完成させる。
  5. **ほろびトラップ（`PERISH_TRAP`）のターン管理**:
     - 条件: 相手がほろびのうた状態かつ交代不能（`SHADOW_TAG` / `ARENA_TRAP` / バインド・くろいまなざし等）。
     - 動作: 自分側のほろびカウントが 2〜3 の間は `PROTECT` / `FAKE_OUT` / 交代技の評価を上げ、自分のカウントが 1 で控えが生存している場合は `ShouldSwitch()` で交代を強く促す。

#### C. パートナー AI・マルチバトルの片側判定バグ修正
- `src/battle_ai_util.c`: `AI_OpponentCanFaintAiWithMod()` の `IsOnPlayerSide(battlerIndex)` → `!IsBattlerAlly(battlerIndex, battler)`
- `src/battle_ai_items.c`: 同様に `IsOnPlayerSide(battlerIndex)` → `!IsBattlerAlly(battlerIndex, battler)`
- `src/battle_controller_player_partner.c`: `PlayerPartnerHandleChoosePokemon()` の `gParties[B_TRAINER_PARTNER]` → `gParties[GetBattlerTrainer(battler)]`

#### D. 仲良し度ボーナス（既定 OFF・救済オプション切替）
- `include/custom/save_data.h` の `customFlags[16]` 空きビット `15` に **`CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON`**（`15u`）を定義する（既定 `0`＝OFF、セーブバージョン番号の変更なし、既存 v4/v5 セーブと前方互換）。
- `src/battle_util.c` の `GetBattlerAffectionHearts()` 冒頭に 2 行ガードを追加し、フラグが OFF のときは無条件で `AFFECTION_NO_HEARTS` を返す:
  ```c
  if (!CustomSave_IsValid() || !CustomSave_GetFlag(CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON))
      return AFFECTION_NO_HEARTS;
  ```
  - 既定 OFF 時はコロシアム戦・通常戦ともに仲良し度 5 ハート効果（急所率 +2 段階・HP1 耐え・回避・状態異常回復）が一切発動しない。
  - 進化条件や「おんがえし」用の `friendship` 値（`MAX_FRIENDSHIP` 等）は維持される。
- `src/custom_option_menu.c` の救済／バトル補助オプション群（`CUSTOM_SAVE_FLAG_BATTLE_BAG_ENABLED`・`CUSTOM_SAVE_FLAG_COLOSSEUM_SANDBOX_UNLOCK` と同系統）に「なかよしほせい（`OFF` 既定／`ON`）」を追加し、どうしても勝てないプレイヤーが流しプレイ用に明示解禁できるようにする。

---

## 6. テスト・検証基準（完了定義）

1. **ホスト単体シナリオ（`mgba-poketopia/tools/poketopia_assets/test_ai_select.py`）**:
   - 既存 20 シナリオ全通過に加え、以下 8 シナリオ以上を追加して全通過（`-Wall -Wextra -Werror`）:
     1. メガ進化後性能の反映（メガゲンガーがかげふみ＋特攻 170 として採用される）
     2. 6 体横並びメガ枠競合（砂かきドリュウズ＋バンギラスやガブリアスよりメガ伸び幅が大きい相方がメガ担当と推定される）
     3. キョダイラプラス（壁展開高評価）vs カジリガメ・オーロンゲ（キョダイ優先度低）
     4. サンパワーキョダイリザードン＋晴れ始動の高脅威度判定
     5. コライドン炎テラスおよびガオガエン虫／草／霊テラスの理論推定（`--no-overrides` でも妥当な上位候補に入る）
     6. タイプ固有仕様（悪 vs いたずらごころ、草 vs キノコのほうし、霊 vs かげふみ・ねこだまし、氷雪・岩砂耐久）
     7. `allowedGimmickMask` によるギミック禁止（サンセットカップ相当 `0x01` でメガ・キョダイ・テラス加点が完全に消える）
     8. `outGimmickPlan` の推奨スロット出力整合
2. **ホスト 640 対戦オフライン選出監査（`eval_colosseum_select.py --compare-no-overrides`）**:
   - 全 1,280 評価 `AUDIT GATES: ALL PASS`、回避可能な全員一貫弱点 `0/1,280`、平均応答時間 `< 1.5 ms`。
3. **ROM 戦闘 AI 単体テスト（`emerald-poketopia` `make check`）**:
   - `test/battle/ai/` に以下を追加し全通過（既存テスト回帰 0 件）:
     - ダブルススマート・テラスタル（サポート枠の無駄テラス抑止＋エースの防御／火力テラス実行）
     - 単体技での味方じゃくほ／じょうききかん起動（こおりのつぶて→ドサイドン、アクアジェット→セキタンザン）
     - ふくろだたき→じきゅうりょく（バンバドロ／ブリジュラス）
     - シンプルビーム→味方積みエース（タブンネ→エーフィ）
     - 合体ヘイラッシャへのシャリタツ後出し投入
     - ほろびトラップのまもる稼ぎ＆カウント 1 退避
     - `CustomAiTeamSelect`（`allowedGimmickMask`・`gimmickFlags`・`gCustomAiBattlePlan` 往復＋ROM フォールバック）
     - `CUSTOM_SAVE_FLAG_AFFECTION_ASSIST_ON` の動作検証（既定 OFF で `friendship = 255` でも `GetBattlerAffectionHearts() == AFFECTION_NO_HEARTS`、ON 切替時のみ通常どおりハート数を返すこと）
4. **実 ROM E2E ＆ コロシアム 640 対戦フルバトル回帰（v3 → v4）**:
   - 実 ROM E2E 9 経路（Script 8・Colosseum D/S・通常トレーナー 4 種・`HPT9`・フォールバック）全通過。
   - 同一対称ベンチ（2,600 戦 = ミラー 40 戦 + 640 戦 × 4 手法）で、v3（全 640 戦 52.50%、同帯域 232 戦 53.88%）に対する勝率変化と、`[26] セレナ`（メガゲンガー）・`[27] クロード`（メガルカリオ＆キョダイラプラス）・`[10] ナディア`・`[13] ギデオン`・`[38] レオン` での改善を確認する。
