#!/usr/bin/env python3
"""
build_emoji_db.py - emojiIME emoji database build tool

Generate a SQLite3 emoji search database (emoji.db) from
Unicode emoji-test.txt and CLDR annotations JSON.

Usage:
    python3 tools/build_emoji_db.py \
        --emoji-test  data/emoji-test.txt \
        --cldr-dir    data/cldr-json \
        --output      emojiIME/emoji.db \
        --locales     ja en

Required data:
    1. emoji-test.txt
       https://unicode.org/Public/emoji/<version>/emoji-test.txt

    2. CLDR annotations (unicode-org/cldr-json repository)
       git clone --depth 1 https://github.com/unicode-org/cldr-json.git
       Required paths:
         cldr-json/cldr-annotations-full/annotations/<lang>/annotations.json
         cldr-json/cldr-annotations-derived-full/annotationsDerived/<lang>/annotations.json
"""

import argparse
import json
import os
import re
import sqlite3
import sys
import unicodedata

try:
    import pykakasi
    HAS_PYKAKASI = True
except ImportError:
    HAS_PYKAKASI = False

# ---------------------------------------------------------------------------
# Schema
# ---------------------------------------------------------------------------

SCHEMA_SQL = """\
PRAGMA foreign_keys = ON;

CREATE TABLE emoji (
  emoji_id      INTEGER PRIMARY KEY,
  grapheme      TEXT NOT NULL UNIQUE,
  codepoints    TEXT NOT NULL,
  group_name    TEXT,
  subgroup_name TEXT,
  use_count     INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX idx_emoji_group     ON emoji(group_name, subgroup_name);
CREATE INDEX idx_emoji_use_count ON emoji(use_count DESC);

CREATE TABLE concept (
  concept_id   INTEGER PRIMARY KEY,
  concept_key  TEXT NOT NULL UNIQUE,
  note         TEXT
);

CREATE TABLE term (
  term_id    INTEGER PRIMARY KEY,
  lang       TEXT NOT NULL,
  term_raw   TEXT NOT NULL,
  term_norm  TEXT NOT NULL,
  UNIQUE(lang, term_norm)
);

CREATE INDEX idx_term_norm ON term(lang, term_norm);

CREATE TABLE term_concept (
  term_id     INTEGER NOT NULL REFERENCES term(term_id),
  concept_id  INTEGER NOT NULL REFERENCES concept(concept_id),
  source      TEXT NOT NULL,
  weight      REAL NOT NULL DEFAULT 1.0,
  PRIMARY KEY(term_id, concept_id)
);

CREATE INDEX idx_term_concept_concept ON term_concept(concept_id);

CREATE TABLE concept_emoji (
  concept_id  INTEGER NOT NULL REFERENCES concept(concept_id),
  emoji_id    INTEGER NOT NULL REFERENCES emoji(emoji_id),
  source      TEXT NOT NULL,
  weight      REAL NOT NULL DEFAULT 1.0,
  PRIMARY KEY(concept_id, emoji_id)
);

CREATE INDEX idx_concept_emoji_emoji ON concept_emoji(emoji_id);
"""

# ---------------------------------------------------------------------------
# Normalization
# ---------------------------------------------------------------------------

# Katakana to hiragana offset
_KATAKANA_START = 0x30A1
_KATAKANA_END = 0x30F6
_KATA_TO_HIRA_OFFSET = 0x60

# Small hiragana to normal hiragana mapping
_KOGAKI_MAP = {
    0x3041: 0x3042,  # small a -> a
    0x3043: 0x3044,  # small i -> i
    0x3045: 0x3046,  # small u -> u
    0x3047: 0x3048,  # small e -> e
    0x3049: 0x304A,  # small o -> o
    0x3063: 0x3064,  # small tsu -> tsu
    0x3083: 0x3084,  # small ya -> ya
    0x3085: 0x3086,  # small yu -> yu
    0x3087: 0x3088,  # small yo -> yo
    0x308E: 0x308F,  # small wa -> wa
}

# ASCII punctuation to remove
_ASCII_PUNCT = set('!"#$%&\'()*+,./:;<=>?@[\\]^_`{|}~')


def normalize_term(text, lang):
    """Generate term_norm via normalization.

    Common rules (all languages):
      1. NFC normalization
      2. Fullwidth ASCII to halfwidth (U+FF01-U+FF5E -> U+0021-U+007E)
      3. ASCII lowercase
      4. Whitespace compression (trim leading/trailing)
      5. Remove punctuation/symbols

    Additional rules for Japanese (lang == "ja"):
      1. Katakana to hiragana
      2. Remove long vowel mark
      3. Normalize small kana
    """
    # NFC normalization
    text = unicodedata.normalize("NFC", text)

    result = []
    prev_space = True  # for trimming leading whitespace

    for ch in text:
        cp = ord(ch)

        # Fullwidth ASCII -> halfwidth (U+FF01-U+FF5E)
        if 0xFF01 <= cp <= 0xFF5E:
            cp = cp - 0xFF01 + 0x0021

        # Fullwidth space -> halfwidth
        if cp == 0x3000:
            cp = ord(" ")

        # ASCII lowercase
        if ord("A") <= cp <= ord("Z"):
            cp = cp + (ord("a") - ord("A"))

        # Japanese additional rules
        if lang == "ja":
            # Katakana -> hiragana
            if _KATAKANA_START <= cp <= _KATAKANA_END:
                cp = cp - _KATA_TO_HIRA_OFFSET

            # Remove long vowel mark
            if cp == 0x30FC:
                continue

            # Small hiragana -> normal
            if cp in _KOGAKI_MAP:
                cp = _KOGAKI_MAP[cp]

        # Remove general punctuation (U+2000-U+206F)
        if 0x2000 <= cp <= 0x206F:
            continue

        # Remove ASCII punctuation/symbols
        if chr(cp) in _ASCII_PUNCT:
            continue

        # Compress whitespace
        if cp == ord(" "):
            if not prev_space:
                result.append(" ")
                prev_space = True
            continue

        prev_space = False
        result.append(chr(cp))

    # Trim trailing whitespace
    s = "".join(result)
    return s.rstrip()


# ---------------------------------------------------------------------------
# Step 1: Import emoji-test.txt
# ---------------------------------------------------------------------------

def import_emoji_test(db, filepath):
    """Parse emoji-test.txt and insert fully-qualified emoji into the emoji table."""
    group = ""
    subgroup = ""
    count = 0

    with open(filepath, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line.startswith("# group:"):
                group = line.split(":", 1)[1].strip()
                continue
            if line.startswith("# subgroup:"):
                subgroup = line.split(":", 1)[1].strip()
                continue
            if not line or line.startswith("#"):
                continue

            # Data line: "1F600 ; fully-qualified # U+1F600 grinning face"
            parts = line.split(";", 1)
            cp_hex = parts[0].strip()
            rest = parts[1].strip()
            status = rest.split("#")[0].strip()
            if status != "fully-qualified":
                continue

            after_hash = rest.split("#", 1)[1].strip()
            # Grapheme is the first token (emoji string)
            grapheme = after_hash.split(" ")[0]
            codepoints = " ".join(f"U+{c}" for c in cp_hex.split())

            db.execute(
                "INSERT OR IGNORE INTO emoji "
                "(grapheme, codepoints, group_name, subgroup_name) "
                "VALUES (?, ?, ?, ?)",
                (grapheme, codepoints, group, subgroup),
            )
            count += 1

    print(f"  emoji-test.txt: {count} emoji registered")


# ---------------------------------------------------------------------------
# Step 2: Import CLDR annotations
# ---------------------------------------------------------------------------

def load_annotations(filepath):
    """Load annotations.json / annotationsDerived and return
    {grapheme: {"tts": [...], "default": [...]}} dict."""
    with open(filepath, encoding="utf-8") as f:
        data = json.load(f)
    # Top-level key is "annotations" or "annotationsDerived"
    top = data.get("annotations") or data.get("annotationsDerived")
    return top.get("annotations", {})


def find_annotation_files(cldr_dir, lang):
    """Find annotation JSON paths for a locale in the CLDR directory.

    Returns: (base_files, derived_files) tuple (each a list)
    """
    base_files = []
    derived_files = []

    # cldr-annotations-full/annotations/<lang>/annotations.json
    base_path = os.path.join(
        cldr_dir,
        "cldr-annotations-full", "annotations", lang, "annotations.json",
    )
    if os.path.exists(base_path):
        base_files.append(base_path)

    # cldr-annotations-derived-full/annotationsDerived/<lang>/annotations.json
    derived_path = os.path.join(
        cldr_dir,
        "cldr-annotations-derived-full", "annotationsDerived", lang, "annotations.json",
    )
    if os.path.exists(derived_path):
        derived_files.append(derived_path)

    return base_files, derived_files


def import_cldr(db, cldr_dir, locales):
    """Load CLDR annotations and build concept / term / link tables.

    1. Generate concepts from the English locale (snake_case of tts)
    2. Register tts/keywords from all locales as terms and link to concepts
    """
    # --- Create concepts from English locale ---
    en_base, en_derived = find_annotation_files(cldr_dir, "en")
    en_files = en_base + en_derived

    if not en_files:
        print("  Warning: English locale annotations not found", file=sys.stderr)
        return

    en_annots = {}
    for fp in en_files:
        en_annots.update(load_annotations(fp))

    concept_count = 0
    for grapheme, entry in en_annots.items():
        row = db.execute(
            "SELECT emoji_id FROM emoji WHERE grapheme = ?",
            (grapheme,),
        ).fetchone()
        if not row:
            continue
        emoji_id = row[0]

        tts_en = entry.get("tts", [""])[0]
        concept_key = re.sub(r"[^a-z0-9]+", "_", tts_en.lower()).strip("_")

        db.execute(
            "INSERT OR IGNORE INTO concept (concept_key) VALUES (?)",
            (concept_key,),
        )
        concept_id = db.execute(
            "SELECT concept_id FROM concept WHERE concept_key = ?",
            (concept_key,),
        ).fetchone()[0]

        db.execute(
            "INSERT OR IGNORE INTO concept_emoji "
            "(concept_id, emoji_id, source, weight) "
            "VALUES (?, ?, 'cldr', 1.0)",
            (concept_id, emoji_id),
        )
        concept_count += 1

    print(f"  concept: {concept_count} created")

    # --- Register tts/keywords from each locale as terms ---
    term_count = 0
    for lang in locales:
        base_files, derived_files = find_annotation_files(cldr_dir, lang)
        all_files = base_files + derived_files

        if not all_files:
            print(f"  Warning: annotations not found for locale '{lang}'", file=sys.stderr)
            continue

        annots = {}
        for fp in all_files:
            annots.update(load_annotations(fp))

        for grapheme, entry in annots.items():
            row = db.execute(
                "SELECT emoji_id FROM emoji WHERE grapheme = ?",
                (grapheme,),
            ).fetchone()
            if not row:
                continue
            emoji_id = row[0]

            concept_row = db.execute(
                "SELECT concept_id FROM concept_emoji "
                "WHERE emoji_id = ?",
                (emoji_id,),
            ).fetchone()
            if not concept_row:
                continue
            concept_id = concept_row[0]

            # Register tts
            for tts_text in entry.get("tts", []):
                norm = normalize_term(tts_text, lang)
                db.execute(
                    "INSERT OR IGNORE INTO term "
                    "(lang, term_raw, term_norm) VALUES (?, ?, ?)",
                    (lang, tts_text, norm),
                )
                term_id = db.execute(
                    "SELECT term_id FROM term "
                    "WHERE lang = ? AND term_norm = ?",
                    (lang, norm),
                ).fetchone()[0]
                db.execute(
                    "INSERT OR IGNORE INTO term_concept "
                    "(term_id, concept_id, source, weight) "
                    "VALUES (?, ?, 'cldr_tts', 1.0)",
                    (term_id, concept_id),
                )
                term_count += 1

            # Register keywords
            for kw in entry.get("default", []):
                norm = normalize_term(kw, lang)
                db.execute(
                    "INSERT OR IGNORE INTO term "
                    "(lang, term_raw, term_norm) VALUES (?, ?, ?)",
                    (lang, kw, norm),
                )
                term_id = db.execute(
                    "SELECT term_id FROM term "
                    "WHERE lang = ? AND term_norm = ?",
                    (lang, norm),
                ).fetchone()[0]
                db.execute(
                    "INSERT OR IGNORE INTO term_concept "
                    "(term_id, concept_id, source, weight) "
                    "VALUES (?, ?, 'cldr_keyword', 0.8)",
                    (term_id, concept_id),
                )
                term_count += 1

        print(f"  term ({lang}): done")

    print(f"  term total: {term_count} registered")


# ---------------------------------------------------------------------------
# Step 2.5: Generate hiragana readings via pykakasi
# ---------------------------------------------------------------------------

def contains_kanji(text):
    """Check if the string contains kanji characters."""
    for ch in text:
        cp = ord(ch)
        if 0x4E00 <= cp <= 0x9FFF:  # CJK Unified Ideographs
            return True
        if 0x3400 <= cp <= 0x4DBF:  # CJK Extension A
            return True
    return False


def generate_pykakasi_readings(db):
    """Generate hiragana readings for Japanese terms containing kanji via pykakasi."""
    kakasi = pykakasi.kakasi()

    rows = db.execute(
        "SELECT term_id, term_raw, term_norm FROM term WHERE lang = 'ja'"
    ).fetchall()

    added = 0
    for term_id, term_raw, term_norm in rows:
        if not contains_kanji(term_raw):
            continue

        result = kakasi.convert(term_raw)
        reading = "".join(item["hira"] for item in result)
        reading_norm = normalize_term(reading, "ja")

        if reading_norm == term_norm or not reading_norm:
            continue

        # Add new term
        db.execute(
            "INSERT OR IGNORE INTO term (lang, term_raw, term_norm) "
            "VALUES (?, ?, ?)",
            ("ja", reading, reading_norm),
        )
        new_row = db.execute(
            "SELECT term_id FROM term WHERE lang = ? AND term_norm = ?",
            ("ja", reading_norm),
        ).fetchone()
        if not new_row:
            continue
        new_term_id = new_row[0]

        # Link to same concepts as the original term
        concepts = db.execute(
            "SELECT concept_id FROM term_concept WHERE term_id = ?",
            (term_id,),
        ).fetchall()
        for (concept_id,) in concepts:
            db.execute(
                "INSERT OR IGNORE INTO term_concept "
                "(term_id, concept_id, source, weight) "
                "VALUES (?, ?, 'pykakasi', 0.7)",
                (new_term_id, concept_id),
            )
        added += 1

    print(f"  pykakasi: generated hiragana readings for {added} kanji terms")


# ---------------------------------------------------------------------------
# Keyword list export
# ---------------------------------------------------------------------------

def export_keyword_list(db, filepath):
    """Export all terms sorted by language with associated emoji to a text file.

    Format (tab-separated):
      lang<TAB>term_raw<TAB>term_norm<TAB>emoji1 emoji2 ...
    """
    rows = db.execute("""\
        SELECT sub.lang, sub.term_raw, sub.term_norm,
               GROUP_CONCAT(sub.grapheme, ' ') AS emojis
        FROM (
            SELECT DISTINCT t.term_id, t.lang, t.term_raw, t.term_norm,
                   e.grapheme, e.emoji_id
            FROM term t
            JOIN term_concept tc ON tc.term_id = t.term_id
            JOIN concept_emoji ce ON ce.concept_id = tc.concept_id
            JOIN emoji e ON e.emoji_id = ce.emoji_id
        ) sub
        GROUP BY sub.term_id
        ORDER BY sub.lang, sub.term_norm
    """).fetchall()

    with open(filepath, "w", encoding="utf-8") as f:
        f.write("# emojiIME keyword list\n")
        f.write("# lang\\tterm_raw\\tterm_norm\\temojis\n")
        for lang, term_raw, term_norm, emojis in rows:
            f.write(f"{lang}\t{term_raw}\t{term_norm}\t{emojis}\n")

    print(f"  {len(rows)} keywords exported")


# ---------------------------------------------------------------------------
# Main
# ---------------------------------------------------------------------------

def main():
    parser = argparse.ArgumentParser(
        description="emojiIME emoji database build tool",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""\
Examples:
  # Download data
  curl -O https://unicode.org/Public/emoji/15.1/emoji-test.txt
  git clone --depth 1 https://github.com/unicode-org/cldr-json.git

  # Build DB
  python3 tools/build_emoji_db.py \\
      --emoji-test  emoji-test.txt \\
      --cldr-dir    cldr-json/cldr-json \\
      --output      emojiIME/emoji.db \\
      --locales     ja en
""",
    )
    parser.add_argument(
        "--emoji-test", required=True,
        help="Path to emoji-test.txt",
    )
    parser.add_argument(
        "--cldr-dir", required=True,
        help="Path to CLDR JSON root directory "
             "(containing cldr-annotations-full/ and cldr-annotations-derived-full/)",
    )
    parser.add_argument(
        "--output", default="emoji.db",
        help="Output SQLite3 database file path (default: emoji.db)",
    )
    parser.add_argument(
        "--locales", nargs="+", default=["ja", "en"],
        help="Locales to import (default: ja en)",
    )
    parser.add_argument(
        "--no-pykakasi", action="store_true",
        help="Skip hiragana reading generation via pykakasi",
    )
    parser.add_argument(
        "--keyword-file",
        help="Output file path for keyword list (e.g. data/keyword.txt)",
    )

    args = parser.parse_args()

    # Check input files exist
    if not os.path.isfile(args.emoji_test):
        print(f"Error: emoji-test.txt not found: {args.emoji_test}", file=sys.stderr)
        sys.exit(1)
    if not os.path.isdir(args.cldr_dir):
        print(f"Error: CLDR directory not found: {args.cldr_dir}", file=sys.stderr)
        sys.exit(1)

    # Remove existing DB file and regenerate
    if os.path.exists(args.output):
        os.remove(args.output)
        print(f"Removed existing {args.output}")

    print(f"Generating database: {args.output}")
    print(f"Locales: {', '.join(args.locales)}")
    print()

    db = sqlite3.connect(args.output)

    # Create schema
    db.executescript(SCHEMA_SQL)
    print("Schema created")

    # Step 1: emoji-test.txt
    print("\n[1/4] Importing emoji-test.txt...")
    import_emoji_test(db, args.emoji_test)

    # Step 2: CLDR annotations
    print("\n[2/4] Importing CLDR annotations...")
    import_cldr(db, args.cldr_dir, args.locales)

    # Step 2.5: Generate hiragana readings via pykakasi
    if not args.no_pykakasi:
        if HAS_PYKAKASI:
            print("\n[3/4] Generating hiragana readings via pykakasi...")
            generate_pykakasi_readings(db)
        else:
            print("\n[3/4] Skipping pykakasi (not installed; pip install pykakasi)")
    else:
        print("\n[3/4] Skipping pykakasi (--no-pykakasi)")

    # Step 3: Finalize
    print("\n[4/4] Finalizing DB...")
    db.execute("PRAGMA journal_mode = WAL")
    db.commit()

    # Export keyword list
    if args.keyword_file:
        print(f"\nExporting keyword list: {args.keyword_file}")
        export_keyword_list(db, args.keyword_file)

    db.execute("VACUUM")
    db.close()

    # Display file size
    size_bytes = os.path.getsize(args.output)
    if size_bytes < 1024 * 1024:
        size_str = f"{size_bytes / 1024:.1f} KB"
    else:
        size_str = f"{size_bytes / (1024 * 1024):.1f} MB"

    print(f"\nDone: {args.output} ({size_str})")


if __name__ == "__main__":
    main()
