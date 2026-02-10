#include "RomajiConverter.h"
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <cstring>
#include <cstdlib>
#include <algorithm>

// ---------------------------------------------------------------------------
// Internal C++ class
// ---------------------------------------------------------------------------

class RomajiConverterImpl {
public:
    RomajiConverterImpl();

    std::string processInput(char ch);
    std::string composedString() const;
    std::string finalize();
    void reset();
    void deleteBackward();
    std::vector<std::string> generateCandidates();

    const std::string &getPendingBuffer() const { return romajiBuffer; }
    const std::string &getHiraganaOutput() const { return hiraganaOutput; }

private:
    void resolveBuffer();
    std::string finalizeCopy() const;
    static std::string hiraganaToKatakana(const std::string &hiragana);

    // Remove the last UTF-8 character from a string
    static void removeLastUtf8Char(std::string &s);
    // Return the number of UTF-8 characters in a string
    static size_t utf8Length(const std::string &s);

    static const std::unordered_map<std::string, std::string> conversionTable;
    std::unordered_set<std::string> validPrefixes;

    std::string romajiBuffer;
    std::string hiraganaOutput;
};

// ---------------------------------------------------------------------------
// Conversion table
// ---------------------------------------------------------------------------

const std::unordered_map<std::string, std::string> RomajiConverterImpl::conversionTable = {
    // Combo sounds (3+ characters)
    {"kya", "きゃ"}, {"kyi", "きぃ"}, {"kyu", "きゅ"}, {"kye", "きぇ"}, {"kyo", "きょ"},
    {"sha", "しゃ"}, {"shi", "し"},   {"shu", "しゅ"}, {"she", "しぇ"}, {"sho", "しょ"},
    {"sya", "しゃ"}, {"syi", "しぃ"}, {"syu", "しゅ"}, {"sye", "しぇ"}, {"syo", "しょ"},
    {"cha", "ちゃ"}, {"chi", "ち"},   {"chu", "ちゅ"}, {"che", "ちぇ"}, {"cho", "ちょ"},
    {"tya", "ちゃ"}, {"tyi", "ちぃ"}, {"tyu", "ちゅ"}, {"tye", "ちぇ"}, {"tyo", "ちょ"},
    {"tsu", "つ"},
    {"nya", "にゃ"}, {"nyi", "にぃ"}, {"nyu", "にゅ"}, {"nye", "にぇ"}, {"nyo", "にょ"},
    {"hya", "ひゃ"}, {"hyi", "ひぃ"}, {"hyu", "ひゅ"}, {"hye", "ひぇ"}, {"hyo", "ひょ"},
    {"mya", "みゃ"}, {"myi", "みぃ"}, {"myu", "みゅ"}, {"mye", "みぇ"}, {"myo", "みょ"},
    {"rya", "りゃ"}, {"ryi", "りぃ"}, {"ryu", "りゅ"}, {"rye", "りぇ"}, {"ryo", "りょ"},
    {"gya", "ぎゃ"}, {"gyi", "ぎぃ"}, {"gyu", "ぎゅ"}, {"gye", "ぎぇ"}, {"gyo", "ぎょ"},
    {"jya", "じゃ"}, {"jyi", "じぃ"}, {"jyu", "じゅ"}, {"jye", "じぇ"}, {"jyo", "じょ"},
    {"bya", "びゃ"}, {"byi", "びぃ"}, {"byu", "びゅ"}, {"bye", "びぇ"}, {"byo", "びょ"},
    {"pya", "ぴゃ"}, {"pyi", "ぴぃ"}, {"pyu", "ぴゅ"}, {"pye", "ぴぇ"}, {"pyo", "ぴょ"},
    {"dya", "ぢゃ"}, {"dyi", "ぢぃ"}, {"dyu", "ぢゅ"}, {"dye", "ぢぇ"}, {"dyo", "ぢょ"},

    // Digraph j-sounds
    {"ja", "じゃ"}, {"ju", "じゅ"}, {"je", "じぇ"}, {"jo", "じょ"},

    // Small kana (3-char x/l prefix)
    {"xya", "ゃ"}, {"xyu", "ゅ"}, {"xyo", "ょ"},
    {"lya", "ゃ"}, {"lyu", "ゅ"}, {"lyo", "ょ"},
    {"xtu", "っ"}, {"xtsu", "っ"},
    {"ltu", "っ"}, {"ltsu", "っ"},
    {"xwa", "ゎ"}, {"lwa", "ゎ"},
    {"xka", "ゕ"}, {"xke", "ゖ"},

    // Small kana (2-char x/l prefix)
    {"xa", "ぁ"}, {"xi", "ぃ"}, {"xu", "ぅ"}, {"xe", "ぇ"}, {"xo", "ぉ"},
    {"la", "ぁ"}, {"li", "ぃ"}, {"lu", "ぅ"}, {"le", "ぇ"}, {"lo", "ぉ"},

    // Vowels
    {"a", "あ"}, {"i", "い"}, {"u", "う"}, {"e", "え"}, {"o", "お"},

    // K-row
    {"ka", "か"}, {"ki", "き"}, {"ku", "く"}, {"ke", "け"}, {"ko", "こ"},

    // S-row
    {"sa", "さ"}, {"si", "し"}, {"su", "す"}, {"se", "せ"}, {"so", "そ"},

    // T-row
    {"ta", "た"}, {"ti", "ち"}, {"tu", "つ"}, {"te", "て"}, {"to", "と"},

    // N-row
    {"na", "な"}, {"ni", "に"}, {"nu", "ぬ"}, {"ne", "ね"}, {"no", "の"},

    // H-row
    {"ha", "は"}, {"hi", "ひ"}, {"hu", "ふ"}, {"fu", "ふ"}, {"he", "へ"}, {"ho", "ほ"},

    // M-row
    {"ma", "ま"}, {"mi", "み"}, {"mu", "む"}, {"me", "め"}, {"mo", "も"},

    // Y-row
    {"ya", "や"}, {"yu", "ゆ"}, {"yo", "よ"},

    // R-row
    {"ra", "ら"}, {"ri", "り"}, {"ru", "る"}, {"re", "れ"}, {"ro", "ろ"},

    // W-row
    {"wa", "わ"}, {"wi", "ゐ"}, {"we", "ゑ"}, {"wo", "を"},

    // N standalone
    {"nn", "ん"}, {"xn", "ん"},

    // G-row (dakuten)
    {"ga", "が"}, {"gi", "ぎ"}, {"gu", "ぐ"}, {"ge", "げ"}, {"go", "ご"},

    // Z-row (dakuten)
    {"za", "ざ"}, {"zi", "じ"}, {"ji", "じ"}, {"zu", "ず"}, {"ze", "ぜ"}, {"zo", "ぞ"},

    // D-row (dakuten)
    {"da", "だ"}, {"di", "ぢ"}, {"du", "づ"}, {"de", "で"}, {"do", "ど"},

    // B-row (dakuten)
    {"ba", "ば"}, {"bi", "び"}, {"bu", "ぶ"}, {"be", "べ"}, {"bo", "ぼ"},

    // P-row (handakuten)
    {"pa", "ぱ"}, {"pi", "ぴ"}, {"pu", "ぷ"}, {"pe", "ぺ"}, {"po", "ぽ"},

    // Punctuation
    {"-", "ー"},
};

// ---------------------------------------------------------------------------
// Implementation
// ---------------------------------------------------------------------------

RomajiConverterImpl::RomajiConverterImpl() {
    for (auto &kv : conversionTable) {
        const std::string &key = kv.first;
        for (size_t i = 1; i <= key.size(); ++i) {
            validPrefixes.insert(key.substr(0, i));
        }
    }
}

std::string RomajiConverterImpl::processInput(char ch) {
    char lower = (ch >= 'A' && ch <= 'Z') ? (ch + 32) : ch;
    romajiBuffer += lower;
    resolveBuffer();
    return composedString();
}

std::string RomajiConverterImpl::composedString() const {
    return hiraganaOutput + romajiBuffer;
}

std::string RomajiConverterImpl::finalize() {
    if (romajiBuffer == "n") {
        hiraganaOutput += "ん";
        romajiBuffer.clear();
    } else if (!romajiBuffer.empty()) {
        hiraganaOutput += romajiBuffer;
        romajiBuffer.clear();
    }
    return hiraganaOutput;
}

void RomajiConverterImpl::reset() {
    romajiBuffer.clear();
    hiraganaOutput.clear();
}

void RomajiConverterImpl::deleteBackward() {
    if (!romajiBuffer.empty()) {
        // Romaji buffer is ASCII, so just pop one byte
        romajiBuffer.pop_back();
    } else if (!hiraganaOutput.empty()) {
        removeLastUtf8Char(hiraganaOutput);
    }
}

std::vector<std::string> RomajiConverterImpl::generateCandidates() {
    std::string hiragana = finalizeCopy();
    if (hiragana.empty()) return {};

    std::vector<std::string> candidates;
    candidates.push_back(hiragana);

    std::string katakana = hiraganaToKatakana(hiragana);
    if (katakana != hiragana) {
        candidates.push_back(katakana);
    }

    return candidates;
}

// ---------------------------------------------------------------------------
// Private helpers
// ---------------------------------------------------------------------------

std::string RomajiConverterImpl::finalizeCopy() const {
    std::string tempOutput = hiraganaOutput;
    if (romajiBuffer == "n") {
        tempOutput += "ん";
    } else {
        tempOutput += romajiBuffer;
    }
    return tempOutput;
}

std::string RomajiConverterImpl::hiraganaToKatakana(const std::string &hiragana) {
    // Hiragana UTF-8: U+3041..U+3096 → 3-byte sequences: E3 81 81 .. E3 82 96
    // Katakana = hiragana code point + 0x60
    // In UTF-8 the offset of 0x60 changes bytes 2 and 3.
    std::string result;
    result.reserve(hiragana.size());

    size_t i = 0;
    while (i < hiragana.size()) {
        unsigned char b0 = hiragana[i];

        // Determine UTF-8 character length
        size_t charLen;
        if (b0 < 0x80) charLen = 1;
        else if ((b0 & 0xE0) == 0xC0) charLen = 2;
        else if ((b0 & 0xF0) == 0xE0) charLen = 3;
        else charLen = 4;

        if (charLen == 3 && i + 2 < hiragana.size()) {
            unsigned char b1 = hiragana[i + 1];
            unsigned char b2 = hiragana[i + 2];

            // Decode UTF-8 to code point
            uint32_t cp = ((b0 & 0x0F) << 12) | ((b1 & 0x3F) << 6) | (b2 & 0x3F);

            if (cp >= 0x3041 && cp <= 0x3096) {
                // Shift to katakana
                cp += 0x60;
                // Re-encode to UTF-8
                result += (char)(0xE0 | ((cp >> 12) & 0x0F));
                result += (char)(0x80 | ((cp >> 6) & 0x3F));
                result += (char)(0x80 | (cp & 0x3F));
                i += 3;
                continue;
            }
        }

        // Copy character as-is
        for (size_t j = 0; j < charLen && i + j < hiragana.size(); ++j) {
            result += hiragana[i + j];
        }
        i += charLen;
    }

    return result;
}

void RomajiConverterImpl::removeLastUtf8Char(std::string &s) {
    if (s.empty()) return;
    // Walk backwards to find the start of the last UTF-8 character
    size_t i = s.size() - 1;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) {
        --i;
    }
    s.erase(i);
}

size_t RomajiConverterImpl::utf8Length(const std::string &s) {
    size_t count = 0;
    for (size_t i = 0; i < s.size(); ) {
        unsigned char b = s[i];
        if (b < 0x80) i += 1;
        else if ((b & 0xE0) == 0xC0) i += 2;
        else if ((b & 0xF0) == 0xE0) i += 3;
        else i += 4;
        ++count;
    }
    return count;
}

void RomajiConverterImpl::resolveBuffer() {
    while (!romajiBuffer.empty()) {
        // 1. Exact match
        auto it = conversionTable.find(romajiBuffer);
        if (it != conversionTable.end()) {
            hiraganaOutput += it->second;
            romajiBuffer.clear();
            return;
        }

        // 2. Valid prefix — wait for more input
        if (validPrefixes.count(romajiBuffer)) {
            return;
        }

        // 3. No valid prefix — resolve

        // 3a. Sokuon: double consonant
        if (romajiBuffer.size() >= 2) {
            char first = romajiBuffer[0];
            char second = romajiBuffer[1];
            bool isVowel = (first == 'a' || first == 'i' || first == 'u'
                            || first == 'e' || first == 'o');

            if (first == second && !isVowel && first != 'n') {
                hiraganaOutput += "っ";
                romajiBuffer.erase(0, 1);
                continue;
            }
        }

        // 3b. N before consonant
        if (romajiBuffer.size() >= 2 && romajiBuffer[0] == 'n') {
            char second = romajiBuffer[1];
            bool isVowel = (second == 'a' || second == 'i' || second == 'u'
                            || second == 'e' || second == 'o');
            bool isException = (second == 'n' || second == 'y');

            if (!isVowel && !isException) {
                hiraganaOutput += "ん";
                romajiBuffer.erase(0, 1);
                continue;
            }
        }

        // 3c. Try longest matching prefix from conversion table
        bool matched = false;
        for (int length = (int)romajiBuffer.size() - 1; length >= 1; --length) {
            std::string prefix = romajiBuffer.substr(0, length);
            auto pit = conversionTable.find(prefix);
            if (pit != conversionTable.end()) {
                hiraganaOutput += pit->second;
                romajiBuffer.erase(0, length);
                matched = true;
                break;
            }
        }
        if (matched) continue;

        // 3d. No conversion — pass through first character
        hiraganaOutput += romajiBuffer[0];
        romajiBuffer.erase(0, 1);
    }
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

RomajiConverterRef romaji_converter_create(void) {
    return reinterpret_cast<RomajiConverterRef>(new RomajiConverterImpl());
}

void romaji_converter_destroy(RomajiConverterRef ref) {
    delete reinterpret_cast<RomajiConverterImpl *>(ref);
}

const char *romaji_converter_process_input(RomajiConverterRef ref, char ch) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    return strdup_result(impl->processInput(ch));
}

const char *romaji_converter_composed_string(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    return strdup_result(impl->composedString());
}

const char *romaji_converter_finalize(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    return strdup_result(impl->finalize());
}

void romaji_converter_reset(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    impl->reset();
}

void romaji_converter_delete_backward(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    impl->deleteBackward();
}

int romaji_converter_generate_candidates(RomajiConverterRef ref, const char **out, int maxCount) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    auto candidates = impl->generateCandidates();
    int count = std::min((int)candidates.size(), maxCount);
    for (int i = 0; i < count; ++i) {
        out[i] = strdup_result(candidates[i]);
    }
    return count;
}

const char *romaji_converter_pending_buffer(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    return strdup_result(impl->getPendingBuffer());
}

const char *romaji_converter_hiragana_output(RomajiConverterRef ref) {
    auto *impl = reinterpret_cast<RomajiConverterImpl *>(ref);
    return strdup_result(impl->getHiraganaOutput());
}

} // extern "C"
