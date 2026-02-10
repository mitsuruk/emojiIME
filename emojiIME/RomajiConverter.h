#ifndef RomajiConverter_h
#define RomajiConverter_h

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void *RomajiConverterRef;

RomajiConverterRef romaji_converter_create(void);
void romaji_converter_destroy(RomajiConverterRef ref);

// Returns composed string (hiragana output + pending romaji).
// Caller must free() the returned pointer.
const char *romaji_converter_process_input(RomajiConverterRef ref, char ch);
const char *romaji_converter_composed_string(RomajiConverterRef ref);
const char *romaji_converter_finalize(RomajiConverterRef ref);
void romaji_converter_reset(RomajiConverterRef ref);
void romaji_converter_delete_backward(RomajiConverterRef ref);

// Candidates: returns count, fills buffer pointers.
// Each returned string must be freed by caller.
int romaji_converter_generate_candidates(RomajiConverterRef ref, const char **out, int maxCount);

// Returns the pending romaji buffer (not yet converted to hiragana).
// Caller must free().
const char *romaji_converter_pending_buffer(RomajiConverterRef ref);

// Returns the hiragana output (already converted portion).
// Caller must free().
const char *romaji_converter_hiragana_output(RomajiConverterRef ref);

#ifdef __cplusplus
}
#endif

#endif /* RomajiConverter_h */
