#include "EmojiDB.h"
#include <sqlite3.h>
#include <string>
#include <cstring>
#include <cstdlib>
#include <cstdint>

// ---------------------------------------------------------------------------
// Normalization (mirrors build_emoji_db.py normalize_term)
// ---------------------------------------------------------------------------

static uint32_t decodeUtf8(const std::string &s, size_t &pos) {
    unsigned char b0 = s[pos];
    uint32_t cp;
    if (b0 < 0x80) {
        cp = b0; pos += 1;
    } else if ((b0 & 0xE0) == 0xC0) {
        cp = (b0 & 0x1F) << 6 | (s[pos+1] & 0x3F);
        pos += 2;
    } else if ((b0 & 0xF0) == 0xE0) {
        cp = (b0 & 0x0F) << 12 | (s[pos+1] & 0x3F) << 6 | (s[pos+2] & 0x3F);
        pos += 3;
    } else {
        cp = (b0 & 0x07) << 18 | (s[pos+1] & 0x3F) << 12
           | (s[pos+2] & 0x3F) << 6 | (s[pos+3] & 0x3F);
        pos += 4;
    }
    return cp;
}

static void encodeUtf8(std::string &out, uint32_t cp) {
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

static bool isAsciiPunct(uint32_t cp) {
    const char *punct = "!\"#$%&'()*+,./:;<=>?@[\\]^_`{|}~";
    if (cp > 127) return false;
    return std::strchr(punct, (char)cp) != nullptr;
}

static std::string normalizeTerm(const std::string &input, const std::string &lang) {
    std::string result;
    result.reserve(input.size());
    bool prevSpace = true;
    bool isJa = (lang == "ja");

    size_t pos = 0;
    while (pos < input.size()) {
        uint32_t cp = decodeUtf8(input, pos);

        // Fullwidth ASCII → halfwidth (U+FF01-U+FF5E)
        if (cp >= 0xFF01 && cp <= 0xFF5E) {
            cp = cp - 0xFF01 + 0x0021;
        }
        // Fullwidth space → halfwidth
        if (cp == 0x3000) cp = ' ';
        // ASCII lowercase
        if (cp >= 'A' && cp <= 'Z') {
            cp = cp + ('a' - 'A');
        }

        if (isJa) {
            // Katakana → hiragana (U+30A1-U+30F6)
            if (cp >= 0x30A1 && cp <= 0x30F6) {
                cp = cp - 0x60;
            }
            // Remove long vowel mark
            if (cp == 0x30FC) continue;
            // Small hiragana → normal
            if (cp == 0x3041) cp = 0x3042;  // ぁ→あ
            if (cp == 0x3043) cp = 0x3044;  // ぃ→い
            if (cp == 0x3045) cp = 0x3046;  // ぅ→う
            if (cp == 0x3047) cp = 0x3048;  // ぇ→え
            if (cp == 0x3049) cp = 0x304A;  // ぉ→お
            if (cp == 0x3063) cp = 0x3064;  // っ→つ
            if (cp == 0x3083) cp = 0x3084;  // ゃ→や
            if (cp == 0x3085) cp = 0x3086;  // ゅ→ゆ
            if (cp == 0x3087) cp = 0x3088;  // ょ→よ
            if (cp == 0x308E) cp = 0x308F;  // ゎ→わ
        }

        // Remove general punctuation (U+2000-U+206F)
        if (cp >= 0x2000 && cp <= 0x206F) continue;
        // Remove ASCII punctuation
        if (isAsciiPunct(cp)) continue;

        // Compress whitespace
        if (cp == ' ') {
            if (!prevSpace) {
                result += ' ';
                prevSpace = true;
            }
            continue;
        }

        prevSpace = false;
        encodeUtf8(result, cp);
    }

    // Trim trailing space
    if (!result.empty() && result.back() == ' ') {
        result.pop_back();
    }
    return result;
}

// ---------------------------------------------------------------------------
// Internal C++ class
// ---------------------------------------------------------------------------

class EmojiDBImpl {
public:
    EmojiDBImpl(const std::string &bundle_db_path,
                const std::string &user_db_path);
    ~EmojiDBImpl();

    EmojiDBImpl(const EmojiDBImpl &) = delete;
    EmojiDBImpl &operator=(const EmojiDBImpl &) = delete;

    int search(const char *lang, const char *query_norm,
               EmojiResult *results, int max_count);
    int searchPrefix(const char *lang, const char *prefix_norm,
                     EmojiResult *results, int max_count);
    void recordUsage(int emoji_id);
    void resetAllUsage();

private:
    sqlite3 *db_ = nullptr;

    // Prepared statements
    sqlite3_stmt *stmt_search_exact_  = nullptr;
    sqlite3_stmt *stmt_search_prefix_ = nullptr;
    sqlite3_stmt *stmt_record_usage_  = nullptr;
    sqlite3_stmt *stmt_reset_usage_   = nullptr;

    void prepareStatements();
    void finalizeStatements();
    int executeSearch(sqlite3_stmt *stmt, const char *lang,
                      const char *query, int max_count,
                      EmojiResult *results);
};

// ---------------------------------------------------------------------------
// SQL queries
// ---------------------------------------------------------------------------

static const char *SQL_SEARCH_EXACT = R"SQL(
SELECT e.grapheme, e.emoji_id,
       COALESCE(u.use_count, 0) AS uc,
       MAX(tc.weight * ce.weight) AS score
FROM bundle.term t
JOIN bundle.term_concept tc  ON tc.term_id = t.term_id
JOIN bundle.concept_emoji ce ON ce.concept_id = tc.concept_id
JOIN bundle.emoji e          ON e.emoji_id = ce.emoji_id
LEFT JOIN emoji_usage u      ON u.emoji_id = e.emoji_id
WHERE t.lang = ?1
  AND t.term_norm = ?2
GROUP BY e.emoji_id
ORDER BY uc DESC, score DESC, e.emoji_id
LIMIT ?3;
)SQL";

static const char *SQL_SEARCH_PREFIX = R"SQL(
SELECT e.grapheme, e.emoji_id,
       COALESCE(u.use_count, 0) AS uc,
       MAX(tc.weight * ce.weight) AS score
FROM bundle.term t
JOIN bundle.term_concept tc  ON tc.term_id = t.term_id
JOIN bundle.concept_emoji ce ON ce.concept_id = tc.concept_id
JOIN bundle.emoji e          ON e.emoji_id = ce.emoji_id
LEFT JOIN emoji_usage u      ON u.emoji_id = e.emoji_id
WHERE t.lang = ?1
  AND t.term_norm LIKE ?2 || '%'
GROUP BY e.emoji_id
ORDER BY uc DESC, score DESC, e.emoji_id
LIMIT ?3;
)SQL";

static const char *SQL_RECORD_USAGE = R"SQL(
INSERT INTO emoji_usage (emoji_id, use_count) VALUES (?1, 1)
ON CONFLICT(emoji_id) DO UPDATE SET use_count = use_count + 1;
)SQL";

static const char *SQL_RESET_USAGE = "DELETE FROM emoji_usage;";

static const char *SQL_CREATE_USER_TABLE = R"SQL(
CREATE TABLE IF NOT EXISTS emoji_usage (
    emoji_id  INTEGER PRIMARY KEY,
    use_count INTEGER NOT NULL DEFAULT 0
);
)SQL";

// ---------------------------------------------------------------------------
// EmojiDBImpl implementation
// ---------------------------------------------------------------------------

EmojiDBImpl::EmojiDBImpl(const std::string &bundle_db_path,
                         const std::string &user_db_path) {
    // Open user DB as main connection (read-write)
    int rc = sqlite3_open_v2(user_db_path.c_str(), &db_,
                             SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                             nullptr);
    if (rc != SQLITE_OK) {
        if (db_) sqlite3_close(db_);
        db_ = nullptr;
        return;
    }

    // Create user table
    sqlite3_exec(db_, SQL_CREATE_USER_TABLE, nullptr, nullptr, nullptr);
    sqlite3_exec(db_, "PRAGMA journal_mode = WAL;", nullptr, nullptr, nullptr);

    // ATTACH bundle DB as read-only
    std::string attach_sql = "ATTACH DATABASE '" + bundle_db_path + "' AS bundle;";
    rc = sqlite3_exec(db_, attach_sql.c_str(), nullptr, nullptr, nullptr);
    if (rc != SQLITE_OK) {
        sqlite3_close(db_);
        db_ = nullptr;
        return;
    }

    prepareStatements();
}

EmojiDBImpl::~EmojiDBImpl() {
    finalizeStatements();
    if (db_) {
        sqlite3_exec(db_, "DETACH DATABASE bundle;", nullptr, nullptr, nullptr);
        sqlite3_close(db_);
    }
}

void EmojiDBImpl::prepareStatements() {
    if (!db_) return;
    sqlite3_prepare_v2(db_, SQL_SEARCH_EXACT, -1, &stmt_search_exact_, nullptr);
    sqlite3_prepare_v2(db_, SQL_SEARCH_PREFIX, -1, &stmt_search_prefix_, nullptr);
    sqlite3_prepare_v2(db_, SQL_RECORD_USAGE, -1, &stmt_record_usage_, nullptr);
    sqlite3_prepare_v2(db_, SQL_RESET_USAGE, -1, &stmt_reset_usage_, nullptr);
}

void EmojiDBImpl::finalizeStatements() {
    if (stmt_search_exact_)  sqlite3_finalize(stmt_search_exact_);
    if (stmt_search_prefix_) sqlite3_finalize(stmt_search_prefix_);
    if (stmt_record_usage_)  sqlite3_finalize(stmt_record_usage_);
    if (stmt_reset_usage_)   sqlite3_finalize(stmt_reset_usage_);
    stmt_search_exact_  = nullptr;
    stmt_search_prefix_ = nullptr;
    stmt_record_usage_  = nullptr;
    stmt_reset_usage_   = nullptr;
}

int EmojiDBImpl::executeSearch(sqlite3_stmt *stmt, const char *lang,
                               const char *query, int max_count,
                               EmojiResult *results) {
    if (!stmt || !db_) return 0;

    sqlite3_reset(stmt);
    sqlite3_bind_text(stmt, 1, lang, -1, SQLITE_STATIC);
    sqlite3_bind_text(stmt, 2, query, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 3, max_count);

    int count = 0;
    while (count < max_count && sqlite3_step(stmt) == SQLITE_ROW) {
        const char *grapheme = (const char *)sqlite3_column_text(stmt, 0);
        results[count].grapheme = grapheme ? strdup(grapheme) : nullptr;
        results[count].emoji_id = sqlite3_column_int(stmt, 1);
        results[count].use_count = sqlite3_column_int(stmt, 2);
        results[count].score = sqlite3_column_double(stmt, 3);
        count++;
    }

    return count;
}

int EmojiDBImpl::search(const char *lang, const char *query_norm,
                        EmojiResult *results, int max_count) {
    return executeSearch(stmt_search_exact_, lang, query_norm, max_count, results);
}

int EmojiDBImpl::searchPrefix(const char *lang, const char *prefix_norm,
                              EmojiResult *results, int max_count) {
    return executeSearch(stmt_search_prefix_, lang, prefix_norm, max_count, results);
}

void EmojiDBImpl::recordUsage(int emoji_id) {
    if (!stmt_record_usage_ || !db_) return;
    sqlite3_reset(stmt_record_usage_);
    sqlite3_bind_int(stmt_record_usage_, 1, emoji_id);
    sqlite3_step(stmt_record_usage_);
}

void EmojiDBImpl::resetAllUsage() {
    if (!stmt_reset_usage_ || !db_) return;
    sqlite3_reset(stmt_reset_usage_);
    sqlite3_step(stmt_reset_usage_);
}

// ---------------------------------------------------------------------------
// C interface
// ---------------------------------------------------------------------------

static char *strdup_result(const std::string &s) {
    char *p = (char *)malloc(s.size() + 1);
    if (p) {
        memcpy(p, s.c_str(), s.size() + 1);
    }
    return p;
}

extern "C" {

EmojiDBRef emoji_db_open(const char *bundle_db_path,
                         const char *user_db_path) {
    auto *impl = new EmojiDBImpl(std::string(bundle_db_path),
                                 std::string(user_db_path));
    return reinterpret_cast<EmojiDBRef>(impl);
}

void emoji_db_close(EmojiDBRef ref) {
    delete reinterpret_cast<EmojiDBImpl *>(ref);
}

int emoji_db_search(EmojiDBRef ref,
                    const char *lang,
                    const char *query_norm,
                    EmojiResult *results,
                    int max_count) {
    auto *impl = reinterpret_cast<EmojiDBImpl *>(ref);
    return impl->search(lang, query_norm, results, max_count);
}

int emoji_db_search_prefix(EmojiDBRef ref,
                           const char *lang,
                           const char *prefix_norm,
                           EmojiResult *results,
                           int max_count) {
    auto *impl = reinterpret_cast<EmojiDBImpl *>(ref);
    return impl->searchPrefix(lang, prefix_norm, results, max_count);
}

const char *emoji_db_normalize(const char *input, const char *lang) {
    std::string result = normalizeTerm(std::string(input), std::string(lang));
    return strdup_result(result);
}

void emoji_db_record_usage(EmojiDBRef ref, int emoji_id) {
    auto *impl = reinterpret_cast<EmojiDBImpl *>(ref);
    impl->recordUsage(emoji_id);
}

void emoji_db_reset_all_usage(EmojiDBRef ref) {
    auto *impl = reinterpret_cast<EmojiDBImpl *>(ref);
    impl->resetAllUsage();
}

} // extern "C"
