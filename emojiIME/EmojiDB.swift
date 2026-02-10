import Foundation

struct EmojiCandidate {
    let grapheme: String
    let emojiId: Int
    let useCount: Int
    let score: Double
}

class EmojiDB {

    private let ref: EmojiDBRef

    init?(bundleDBPath: String, userDBPath: String) {
        guard let r = emoji_db_open(bundleDBPath, userDBPath) else {
            return nil
        }
        self.ref = r
    }

    deinit {
        emoji_db_close(ref)
    }

    func searchPrefix(lang: String, prefixNorm: String) -> [EmojiCandidate] {
        return executeSearch(lang: lang, query: prefixNorm, prefix: true)
    }

    func search(lang: String, queryNorm: String) -> [EmojiCandidate] {
        return executeSearch(lang: lang, query: queryNorm, prefix: false)
    }

    func recordUsage(emojiId: Int) {
        emoji_db_record_usage(ref, Int32(emojiId))
    }

    func resetAllUsage() {
        emoji_db_reset_all_usage(ref)
    }

    static func normalize(input: String, lang: String) -> String {
        guard let cStr = emoji_db_normalize(input, lang) else { return "" }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    // MARK: - Private

    private func executeSearch(lang: String, query: String, prefix: Bool) -> [EmojiCandidate] {
        let maxCount: Int32 = 200
        var results = [EmojiResult](
            repeating: EmojiResult(grapheme: nil, emoji_id: 0, use_count: 0, score: 0),
            count: Int(maxCount)
        )
        let count: Int
        if prefix {
            count = Int(results.withUnsafeMutableBufferPointer { buf in
                emoji_db_search_prefix(ref, lang, query, buf.baseAddress!, maxCount)
            })
        } else {
            count = Int(results.withUnsafeMutableBufferPointer { buf in
                emoji_db_search(ref, lang, query, buf.baseAddress!, maxCount)
            })
        }
        var candidates = [EmojiCandidate]()
        for i in 0..<count {
            if let p = results[i].grapheme {
                candidates.append(EmojiCandidate(
                    grapheme: String(cString: p),
                    emojiId: Int(results[i].emoji_id),
                    useCount: Int(results[i].use_count),
                    score: results[i].score
                ))
                free(UnsafeMutableRawPointer(mutating: p))
            }
        }
        return candidates
    }
}
