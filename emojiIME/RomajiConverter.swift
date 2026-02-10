import Foundation

class RomajiConverter {

    private let ref: RomajiConverterRef

    init() {
        ref = romaji_converter_create()
    }

    deinit {
        romaji_converter_destroy(ref)
    }

    @discardableResult
    func processInput(_ char: Character) -> String {
        let ascii = char.asciiValue ?? 0
        guard let cStr = romaji_converter_process_input(ref, CChar(bitPattern: ascii)) else {
            return ""
        }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    var composedString: String {
        guard let cStr = romaji_converter_composed_string(ref) else { return "" }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    var pendingBuffer: String {
        guard let cStr = romaji_converter_pending_buffer(ref) else { return "" }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    var hiraganaOutput: String {
        guard let cStr = romaji_converter_hiragana_output(ref) else { return "" }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    func finalize() -> String {
        guard let cStr = romaji_converter_finalize(ref) else { return "" }
        let result = String(cString: cStr)
        free(UnsafeMutableRawPointer(mutating: cStr))
        return result
    }

    func reset() {
        romaji_converter_reset(ref)
    }

    func deleteBackward() {
        romaji_converter_delete_backward(ref)
    }

    func generateCandidates() -> [String] {
        let maxCount = 8
        var ptrs = [UnsafePointer<CChar>?](repeating: nil, count: maxCount)
        let count = ptrs.withUnsafeMutableBufferPointer { buf -> Int in
            Int(romaji_converter_generate_candidates(ref, buf.baseAddress!, Int32(maxCount)))
        }
        var candidates = [String]()
        for i in 0..<count {
            if let p = ptrs[i] {
                candidates.append(String(cString: p))
                free(UnsafeMutableRawPointer(mutating: p))
            }
        }
        return candidates
    }
}
