/// tis_register.swift
/// Call TISRegisterInputSource to update the input source cache.
///
/// Usage:
///   swift tools/tis_register.swift ~/Library/Input\ Methods/emojiIME.app
///
/// Or pre-compile:
///   swiftc -o tools/tis_register tools/tis_register.swift
///   tools/tis_register ~/Library/Input\ Methods/emojiIME.app

import Carbon
import Foundation

guard CommandLine.arguments.count > 1 else {
    fputs("Usage: tis_register <path-to-IME.app>\n", stderr)
    exit(1)
}

let path = CommandLine.arguments[1]
let url = URL(fileURLWithPath: path)

let status = TISRegisterInputSource(url as CFURL)
if status == noErr {
    print("TISRegisterInputSource succeeded: \(path)")
} else {
    fputs("TISRegisterInputSource failed (status=\(status)): \(path)\n", stderr)
    exit(1)
}
