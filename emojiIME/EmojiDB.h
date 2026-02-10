#ifndef EmojiDB_h
#define EmojiDB_h

#ifdef __cplusplus
extern "C" {
#endif

typedef void *EmojiDBRef;

// Lifecycle
// bundle_db_path: read-only DB in app bundle (CLDR data)
// user_db_path:   read-write DB in ~/Library/Application Support/hiragaIME/
EmojiDBRef emoji_db_open(const char *bundle_db_path,
                         const char *user_db_path);
void       emoji_db_close(EmojiDBRef ref);

// Search result structure (caller must free grapheme)
typedef struct {
    const char *grapheme;
    int         emoji_id;
    int         use_count;
    double      score;
} EmojiResult;

// Exact match search. Returns actual count of results.
int emoji_db_search(EmojiDBRef ref,
                    const char *lang,
                    const char *query_norm,
                    EmojiResult *results,
                    int max_count);

// Prefix match search (incremental). Returns actual count of results.
int emoji_db_search_prefix(EmojiDBRef ref,
                           const char *lang,
                           const char *prefix_norm,
                           EmojiResult *results,
                           int max_count);

// Normalize a search query. Caller must free() the returned string.
const char *emoji_db_normalize(const char *input, const char *lang);

// Learning: increment use_count for an emoji
void emoji_db_record_usage(EmojiDBRef ref, int emoji_id);

// Learning: reset all use_counts to 0
void emoji_db_reset_all_usage(EmojiDBRef ref);

#ifdef __cplusplus
}
#endif

#endif /* EmojiDB_h */
