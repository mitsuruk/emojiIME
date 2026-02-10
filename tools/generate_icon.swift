#!/usr/bin/env swift
//
// generate_icon.swift
// Generate a menu bar template TIFF from SF Symbols "number.square.fill".
//
// Usage: swift generate_icon.swift <output.tiff>
//

import Cocoa

guard CommandLine.arguments.count > 1 else {
    fputs("Usage: swift generate_icon.swift <output.tiff>\n", stderr)
    exit(1)
}

let outputPath = CommandLine.arguments[1]

// Menu bar icons: 18pt (36px @2x) — same size as other input source icons (A, etc.)
let ptSize: CGFloat = 18
let sizes: [(Int, Int)] = [(18, 1), (36, 2)]  // (pixels, scale)

guard let sfImage = NSImage(systemSymbolName: "number.square.fill",
                            accessibilityDescription: nil) else {
    fputs("Error: SF Symbol 'number.square.fill' not found\n", stderr)
    exit(1)
}

let config = NSImage.SymbolConfiguration(pointSize: 18, weight: .medium)
guard let configuredImage = sfImage.withSymbolConfiguration(config) else {
    fputs("Error: failed to apply SymbolConfiguration\n", stderr)
    exit(1)
}

// Create multi-representation TIFF (1x + 2x)
let finalImage = NSImage(size: NSSize(width: ptSize, height: ptSize))

for (px, _) in sizes {
    let rep = NSBitmapImageRep(
        bitmapDataPlanes: nil,
        pixelsWide: px,
        pixelsHigh: px,
        bitsPerSample: 8,
        samplesPerPixel: 4,
        hasAlpha: true,
        isPlanar: false,
        colorSpaceName: .deviceRGB,
        bytesPerRow: 0,
        bitsPerPixel: 0
    )!
    rep.size = NSSize(width: ptSize, height: ptSize)  // points

    NSGraphicsContext.saveGraphicsState()
    let ctx = NSGraphicsContext(bitmapImageRep: rep)!
    NSGraphicsContext.current = ctx

    // Draw slightly larger to compensate for SF Symbols internal padding
    let drawSize: CGFloat = 22
    let offset = (ptSize - drawSize) / 2
    NSColor.black.set()
    configuredImage.draw(
        in: NSRect(x: offset, y: offset, width: drawSize, height: drawSize),
        from: .zero,
        operation: .sourceOver,
        fraction: 1.0
    )

    NSGraphicsContext.restoreGraphicsState()
    finalImage.addRepresentation(rep)
}

finalImage.isTemplate = true

guard let tiffData = finalImage.tiffRepresentation else {
    fputs("Error: failed to generate TIFF\n", stderr)
    exit(1)
}

do {
    try tiffData.write(to: URL(fileURLWithPath: outputPath))
    print("Generated: \(outputPath)")
} catch {
    fputs("Error: failed to write file: \(error)\n", stderr)
    exit(1)
}
