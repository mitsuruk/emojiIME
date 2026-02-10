# EmojiDB: 多言語対応 絵文字検索データベース設計

## 目的

入力語（例: 「笑」「笑顔」「smile」等）から同一の絵文字集合を取得するためのデータベース。CLDR の *Short names and keywords*（tts/keywords）を基礎データとして SQLite3 上で検索可能な構造で管理する。

設計目標:

- **多言語対応**: 複数ロケール（`ja`, `en` 等）の語彙で検索できること
- **同義・言い回し対応**: 「笑」「笑顔」「爆笑」等の近縁語から同一の絵文字集合を導出できること
- **高速アクセス**: SQLite3 からの前方一致クエリで 10ms 以内にレスポンスを返せること
- **学習機能**: ユーザーの使用頻度に応じて候補の並び順を最適化すること

## 二段階写像

入力語から絵文字集合を得るため、以下の二段階写像を採用する。

```
入力語（term）→ concept（概念）→ 絵文字集合（emoji）
```

これにより、「笑顔」「smile」「grin」等を同一 concept に束ねることで、言語差・表記差に依存しない検索が可能となる。

## スキーマ

### 1) emoji テーブル（絵文字マスタ）

```sql
CREATE TABLE emoji (
  emoji_id      INTEGER PRIMARY KEY,
  grapheme      TEXT NOT NULL UNIQUE,   -- "😂" 等
  codepoints    TEXT NOT NULL,          -- "U+1F602" 等
  group_name    TEXT,                   -- 分類（Smileys & Emotion 等）
  subgroup_name TEXT,
  use_count     INTEGER NOT NULL DEFAULT 0  -- 学習用（使用回数）
);

CREATE INDEX idx_emoji_group     ON emoji(group_name, subgroup_name);
CREATE INDEX idx_emoji_use_count ON emoji(use_count DESC);
```

### 2) concept テーブル（概念マスタ）

```sql
CREATE TABLE concept (
  concept_id   INTEGER PRIMARY KEY,
  concept_key  TEXT NOT NULL UNIQUE,  -- 英小文字 snake_case（例: grinning_face）
  note         TEXT
);
```

`concept_key` は英語ロケールの `tts`（短い名前）を snake_case 化して生成する。

### 3) term テーブル（入力語彙マスタ）

```sql
CREATE TABLE term (
  term_id    INTEGER PRIMARY KEY,
  lang       TEXT NOT NULL,   -- BCP-47: "ja", "en" 等
  term_raw   TEXT NOT NULL,   -- 生の語彙（表示用）
  term_norm  TEXT NOT NULL,   -- 検索用正規化済み文字列
  UNIQUE(lang, term_norm)
);

CREATE INDEX idx_term_norm ON term(lang, term_norm);
```

### 4) term_concept テーブル（語彙→概念）

```sql
CREATE TABLE term_concept (
  term_id     INTEGER NOT NULL REFERENCES term(term_id),
  concept_id  INTEGER NOT NULL REFERENCES concept(concept_id),
  source      TEXT NOT NULL,           -- "cldr_tts", "cldr_keyword", "pykakasi" 等
  weight      REAL NOT NULL DEFAULT 1.0,
  PRIMARY KEY(term_id, concept_id)
);
```

### 5) concept_emoji テーブル（概念→絵文字）

```sql
CREATE TABLE concept_emoji (
  concept_id  INTEGER NOT NULL REFERENCES concept(concept_id),
  emoji_id    INTEGER NOT NULL REFERENCES emoji(emoji_id),
  source      TEXT NOT NULL,           -- "cldr", "manual" 等
  weight      REAL NOT NULL DEFAULT 1.0,
  PRIMARY KEY(concept_id, emoji_id)
);
```

### weight の基準

| source | weight | 備考 |
|--------|--------|------|
| `cldr_tts` | 1.0 | CLDR 短い名前（最も正式な名称） |
| `cldr_keyword` | 0.8 | CLDR キーワード |
| `pykakasi` | 0.7 | pykakasi による漢字→ひらがな読み |
| `app_alias` | 0.6 | アプリ独自の別名 |
| `manual` | 0.5–1.0 | 手動キュレーション |

## 検索クエリ

### 前方一致検索（インクリメンタルサーチ）

```sql
SELECT
  e.grapheme,
  e.emoji_id,
  e.use_count,
  MAX(tc.weight * ce.weight) AS score
FROM term t
JOIN term_concept tc  ON tc.term_id = t.term_id
JOIN concept_emoji ce ON ce.concept_id = tc.concept_id
JOIN emoji e          ON e.emoji_id = ce.emoji_id
WHERE t.lang = :lang
  AND t.term_norm LIKE :prefix || '%'
GROUP BY e.emoji_id
ORDER BY e.use_count DESC, score DESC, e.emoji_id
LIMIT 200;
```

`idx_term_norm` インデックスにより、`LIKE 'prefix%'` は B-Tree の範囲スキャンで処理される。

### ソート順

1. **`use_count DESC`**: ユーザーが頻繁に使用する絵文字を最優先
2. **`score DESC`**: 同一使用回数内では関連度が高い絵文字を上位に
3. **`emoji_id`**: 安定ソート用

## 正規化（term_norm）

アプリ側で正規化して `term_norm` を生成し、DB には正規化済み文字列を格納する。

### 全言語共通ルール

1. **NFC 正規化**
2. **全角英数字→半角化**（`U+FF01–U+FF5E` → `U+0021–U+007E`）
3. **英字の小文字化**（ASCII 範囲のみ）
4. **空白の圧縮**（先頭・末尾除去、連続空白→単一スペース）
5. **句読点・記号の除去**（`U+2000–U+206F` + ASCII 句読点）

### 日本語追加ルール

1. **カタカナのひらがな化**（`U+30A1–U+30F6` → `U+3041–U+3096`）
2. **長音記号（ー）の除去**
3. **小書き文字の正規化**（ぁ→あ、ぃ→い、ぅ→う、ぇ→え、ぉ→お、っ→つ、ゃ→や、ゅ→ゆ、ょ→よ、ゎ→わ）

## 2 ファイル構成

アプリバンドルはコード署名の対象であり、バンドル内のファイルを変更すると署名が無効になる。そのため、読み取り専用 DB とユーザー DB を分離する。

| ファイル | 配置場所 | モード | 内容 |
|----------|----------|--------|------|
| **初期 DB** | `emojiIME.app/Contents/Resources/emoji.db` | 読み取り専用 | CLDR データ（スキーマ・絵文字・concept・term） |
| **ユーザー DB** | `~/Library/Application Support/emojiIME/emoji_user.db` | 読み書き | `use_count` 等の学習データ |

## C++17 実装

`RomajiConverter` と同じパターンで、C++17 内部クラスを `extern "C"` インターフェースで Swift に公開する。

```
EmojiDB.cpp           -- C++17 内部実装（EmojiDBImpl クラス）
EmojiDB.h             -- extern "C" インターフェース
EmojiDB.swift          -- Swift ラッパー（EmojiCandidate 構造体、検索メソッド）
emojiIME-Bridging-Header.h に #include "EmojiDB.h"
```

---

## 元データの取得

絵文字データベースの生成には以下の 2 種類のデータが必要である。

### 1) emoji-test.txt

Unicode.org が公開する絵文字テストデータ。全絵文字のコードポイント・グループ・サブグループ情報を含む。

**取得先:**

```
https://unicode.org/Public/emoji/<version>/emoji-test.txt
```

**取得方法:**

```bash
cd data/
curl -O https://unicode.org/Public/emoji/15.1/emoji-test.txt
```

**現在のバージョン:** Emoji 15.1（2023-06-05）

**ファイル形式:**

```
# group: Smileys & Emotion
# subgroup: face-smiling
1F600                                      ; fully-qualified     # 😀 E1.0 grinning face
1F603                                      ; fully-qualified     # 😃 E0.6 grinning face with big eyes
...
```

- `# group:` と `# subgroup:` で分類が切り替わる
- データ行の形式: `<codepoints> ; <status> # <grapheme> <E-version> <name>`
- **取り込み対象は `fully-qualified` のみ**

**ファイルサイズ:** 約 628 KB

### 2) CLDR annotations（unicode-org/cldr-json）

CLDR の絵文字アノテーション（tts / keywords）。GitHub の `unicode-org/cldr-json` リポジトリで JSON 形式で提供される。

**リポジトリ:**

```
https://github.com/unicode-org/cldr-json
```

**取得方法:**

```bash
cd data/
git clone --depth 1 https://github.com/unicode-org/cldr-json.git
```

**サイズ:** 約 1.0 GB（全ロケールを含む）

**ディレクトリ構造:**

```
cldr-json/
└── cldr-json/
    ├── cldr-annotations-full/
    │   └── annotations/
    │       ├── ja/
    │       │   └── annotations.json     # 日本語の基本絵文字アノテーション
    │       ├── en/
    │       │   └── annotations.json     # 英語の基本絵文字アノテーション
    │       └── ... (170 ロケール)
    └── cldr-annotations-derived-full/
        └── annotationsDerived/
            ├── ja/
            │   └── annotations.json     # 日本語の派生絵文字アノテーション
            ├── en/
            │   └── annotations.json     # 英語の派生絵文字アノテーション
            └── ... (168 ロケール)
```

**必要なファイル（ロケールごとに 2 ファイル）:**

| ファイル | 内容 |
|----------|------|
| `cldr-annotations-full/annotations/<lang>/annotations.json` | 基本絵文字の tts と keywords |
| `cldr-annotations-derived-full/annotationsDerived/<lang>/annotations.json` | 派生絵文字（肌色バリエーション・ZWJ 合成等）の tts と keywords |

**JSON 構造（annotations.json）:**

```json
{
  "annotations": {
    "identity": { ... },
    "annotations": {
      "😀": {
        "default": ["スマイル", "ナイス", "にっこり", "にっこり笑う",
                     "ハッピー", "笑う", "笑顔", "顔"],
        "tts": ["にっこり笑う"]
      },
      "😂": {
        "default": ["うれし泣き", "笑い", "涙", "顔"],
        "tts": ["うれし泣き"]
      }
    }
  }
}
```

**JSON 構造（annotationsDerived の annotations.json）:**

```json
{
  "annotationsDerived": {
    "identity": { ... },
    "annotations": {
      "👋🏻": {
        "default": ["あいさつ", "さようなら", "バイバイ", ...],
        "tts": ["手を振る: 薄い肌色"]
      }
    }
  }
}
```

各エントリの構造:

- **キー**: 絵文字の grapheme 文字列
- **`default`**: キーワードの配列（検索語彙として使用）
- **`tts`**: 短い名前の配列（通常 1 要素。最も正式な名称）

`annotations.json` はトップレベルキーが `"annotations"`、派生版は `"annotationsDerived"` である点に注意。

### 3) pykakasi（オプション）

漢字を含む日本語 term からひらがな読みを自動生成するための Python ライブラリ。DB ビルド時（オフライン）にのみ使用する。

```bash
pip install pykakasi
```

pykakasi がインストールされていない場合、ひらがな読みの生成はスキップされる。この場合、漢字で検索できる term（例: `"笑顔"` → 😀）はヒットするが、ひらがな入力（例: `"えがお"`）ではヒットしなくなる。

### 配置場所

取得したデータは以下のディレクトリ構成で配置する。

```
emojiIME/
└── data/
    ├── emoji-test.txt                     # curl で取得
    ├── keyword.txt                        # build_db.sh で自動生成
    └── cldr-json/                         # git clone で取得
        └── cldr-json/
            ├── cldr-annotations-full/
            │   └── annotations/
            │       ├── ja/annotations.json
            │       └── en/annotations.json
            └── cldr-annotations-derived-full/
                └── annotationsDerived/
                    ├── ja/annotations.json
                    └── en/annotations.json
```

---

## データベースの生成

### build_db.sh（推奨）

プロジェクトルートの `build_db.sh` で、前提条件チェックと DB 生成を一括実行できる。

```bash
./build_db.sh                    # デフォルト（ja en ロケール）
./build_db.sh --no-pykakasi      # pykakasi をスキップ
./build_db.sh --locales ja en zh  # ロケールを指定
```

スクリプトは以下を行う:
1. `python3`、`data/emoji-test.txt`、`data/cldr-json/` の存在を確認（不足時はエラーメッセージと取得方法を表示）
2. `tools/build_emoji_db.py` を実行して `emojiIME/emoji.db` を生成
3. 全キーワードリストを `data/keyword.txt` に出力

生成後は `./install.sh` で再ビルド・インストールする。

### 手動実行

```bash
cd /Users/mitsuruk/devs/Xcode/emojiIME

python3 tools/build_emoji_db.py \
    --emoji-test  data/emoji-test.txt \
    --cldr-dir    data/cldr-json/cldr-json \
    --output      emojiIME/emoji.db \
    --locales     ja en
```

### 前提条件

- Python 3.8 以降
- pykakasi（オプション、`pip install pykakasi`）

### オプション

| オプション | デフォルト | 説明 |
|-----------|----------|------|
| `--emoji-test` | （必須） | emoji-test.txt のパス |
| `--cldr-dir` | （必須） | CLDR JSON ルートディレクトリ |
| `--output` | `emoji.db` | 出力先パス |
| `--locales` | `ja en` | 取り込むロケール |
| `--no-pykakasi` | （無効） | pykakasi によるひらがな読み生成をスキップ |
| `--keyword-file` | （なし） | キーワードリストの出力先パス |

### キーワードリスト（keyword.txt）

DB 生成時に全キーワードをタブ区切りテキストとして出力する。`build_db.sh` ではデフォルトで `data/keyword.txt` に出力される。

**出力形式（タブ区切り）:**

```
lang	term_raw	term_norm	emojis
```

**出力例:**

```
en	cat	cat	🐱 🐈 🐈‍⬛
en	grinning face	grinning face	😀
ja	えがお	えがお	😀 😃 😄
ja	ねこ	ねこ	🐱 🐈
ja	笑顔	えがお	😀 😃 😄
```

言語別・正規化済み term のアルファベット順でソートされる。

### 処理ステップ

ツールは以下の 4 ステップを順に実行する。

**[1/4] emoji-test.txt の取り込み**

emoji-test.txt をパースし、`fully-qualified` の絵文字を `emoji` テーブルに登録する。

- `# group:` / `# subgroup:` を検出し、現在のグループ・サブグループ名を保持
- データ行をセミコロンで分割、`status` が `fully-qualified` の行のみ処理
- コードポイントを `U+XXXX` 形式に整形して `codepoints` カラムに格納

**[2/4] CLDR annotations の取り込み**

CLDR annotations JSON から concept と term を生成する。

1. **英語ロケールから concept を生成**
   - 各絵文字の `tts` を snake_case 化して `concept_key` として登録（例: `"grinning face"` → `grinning_face`）
   - concept と絵文字を `concept_emoji` テーブルで紐付け（`source = "cldr"`, `weight = 1.0`）

2. **各ロケールの tts/keywords を term として登録**
   - `tts` 由来: `source = "cldr_tts"`, `weight = 1.0`
   - `default`（keywords）由来: `source = "cldr_keyword"`, `weight = 0.8`
   - `term_raw` に生テキスト、`term_norm` に正規化後テキストを格納

**[3/4] pykakasi によるひらがな読み生成**

漢字を含む日本語 term からひらがな読みを自動生成し、追加 term として登録する。

- 日本語 term のうち漢字を含むものを抽出
- pykakasi で漢字→ひらがな変換
- 元の term と同じ concept に紐付け（`source = "pykakasi"`, `weight = 0.7`）

生成例:

| 元の term | 生成されるひらがな読み |
|-----------|---------------------|
| 笑顔 | えがお |
| 笑う | わらう |
| にっこり笑う | にっこりわらう |
| 顔 | かお |

これにより、ユーザーが `egao` と入力 → RomajiConverter が `えがお` に変換 → DB の `term_norm = "えがお"` にマッチ → concept 経由で 😀 に到達、という検索パスが成立する。

**[4/4] 最終処理**

- WAL モード設定（`PRAGMA journal_mode = WAL`）
- COMMIT、VACUUM

### 生成されるデータベースの規模

| 項目 | 値 |
|------|-----|
| 絵文字数（fully-qualified, Emoji 15.1） | 約 3,700 |
| concept 数 | 約 3,700 |
| term 数（ja + en, tts + keywords + pykakasi） | 約 30,000–50,000 |
| DB ファイルサイズ | 約 4.8 MB |

### データの更新

CLDR の新バージョンに追随する手順:

1. 新バージョンの emoji-test.txt を取得

   ```bash
   cd data/
   curl -O https://unicode.org/Public/emoji/<new-version>/emoji-test.txt
   ```

2. CLDR annotations を更新

   ```bash
   cd data/cldr-json/
   git pull   # または git clone --depth 1 で再取得
   ```

3. DB を再生成

   ```bash
   ./build_db.sh
   ```

4. 再ビルド・インストール

   ```bash
   ./install.sh
   ```

既存の `emoji.db` は自動的に削除されてから再生成される。ユーザーの学習データ（`emoji_user.db`）は別ファイルのため影響を受けない。
