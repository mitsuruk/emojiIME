import Cocoa
import InputMethodKit
import Carbon
import os.log

private let logger = Logger(subsystem: "com.mitsuruk.inputmethod.emojiIME", category: "input")

@objc(EmojiInputController)
class EmojiInputController: IMKInputController {

    // MARK: - State

    private enum InputState {
        case none
        case emojiComposing
        case emojiSelecting
    }
    private var state: InputState = .none

    // Emoji mode state
    private var emojiConverter = RomajiConverter()
    private var emojiRawBuffer: String = ""
    private var emojiCandidates: [EmojiCandidate] = []
    private var selectedCandidateIndex: Int = 0
    private var isNavigatingCandidates = false

    // MARK: - Initialization

    override init!(server: IMKServer!, delegate: Any!, client inputClient: Any!) {
        super.init(server: server, delegate: delegate, client: inputClient)
        NSLog("emojiIME: EmojiInputController initialized")
    }

    // MARK: - IMKStateSetting

    override func activateServer(_ sender: Any!) {
        super.activateServer(sender)
        if let client = sender as? IMKTextInput {
            client.overrideKeyboard(withKeyboardNamed: "com.apple.keylayout.US")
        }
        NSLog("emojiIME: Server activated")
    }

    override func deactivateServer(_ sender: Any!) {
        if let client = sender as? IMKTextInput {
            cancelEmojiComposition(client: client)
        }
        super.deactivateServer(sender)
        NSLog("emojiIME: Server deactivated")
    }

    override func recognizedEvents(_ sender: Any!) -> Int {
        return Int(NSEvent.EventTypeMask.keyDown.rawValue)
    }

    // MARK: - Event Handling

    override func handle(_ event: NSEvent!, client sender: Any!) -> Bool {
        guard let event = event, event.type == .keyDown else { return false }
        guard let client = sender as? IMKTextInput else { return false }

        let keyCode = event.keyCode
        let modifiers = event.modifierFlags.intersection(.deviceIndependentFlagsMask)
        let characters = event.characters ?? ""

        // Command+Enter: cancel emoji composition
        if modifiers.contains(.command) && keyCode == UInt16(kVK_Return) {
            if state != .none {
                cancelEmojiComposition(client: client)
                return true
            }
            return false
        }

        // Pass through Command/Control key combos
        if modifiers.contains(.command) || modifiers.contains(.control) {
            return false
        }

        logger.info("handle event - state=\(String(describing: self.state), privacy: .public) keyCode=\(keyCode, privacy: .public) chars=\(characters, privacy: .public)")

        switch state {
        case .none:
            return handleNoneState(keyCode: keyCode, characters: characters, client: client)
        case .emojiComposing:
            return handleEmojiComposingState(keyCode: keyCode, modifiers: modifiers, characters: characters, client: client)
        case .emojiSelecting:
            return handleEmojiSelectingState(keyCode: keyCode, modifiers: modifiers, characters: characters, client: client)
        }
    }

    // MARK: - State Handlers

    private func handleNoneState(keyCode: UInt16, characters: String, client: IMKTextInput) -> Bool {
        guard let char = characters.first else { return false }

        // Letter, hyphen, underscore: start emoji composing immediately
        if char.isLetter || char == "-" || char == "_" {
            state = .emojiComposing
            emojiConverter.reset()
            emojiRawBuffer = ""
            emojiCandidates = []
            emojiRawBuffer.append(char)
            emojiConverter.processInput(char)
            performEmojiSearch()
            updateEmojiMarkedText(client: client)

            if !emojiCandidates.isEmpty {
                if let candidates = AppDelegate.candidates {
                    candidates.update()
                    candidates.show(kIMKLocateCandidatesBelowHint)
                }
            }
            return true
        }

        // All other keys: pass through to the application
        return false
    }

    // MARK: - Emoji State Handlers

    private func handleEmojiComposingState(keyCode: UInt16, modifiers: NSEvent.ModifierFlags, characters: String, client: IMKTextInput) -> Bool {
        switch Int(keyCode) {
        case kVK_Space:
            // Transition to selecting and navigate
            if !emojiCandidates.isEmpty {
                if state == .emojiComposing {
                    showEmojiCandidates(client: client)
                }
            }
            return true

        case kVK_Return:
            // Commit first candidate if available
            if !emojiCandidates.isEmpty {
                commitEmojiCandidate(at: 0, client: client)
            } else {
                cancelEmojiComposition(client: client)
            }
            return true

        case kVK_Tab:
            if !emojiCandidates.isEmpty {
                if state == .emojiComposing {
                    showEmojiCandidates(client: client)
                }
            }
            return true

        case kVK_Escape:
            cancelEmojiComposition(client: client)
            return true

        case kVK_Delete:
            if emojiRawBuffer.isEmpty {
                cancelEmojiComposition(client: client)
            } else {
                emojiRawBuffer.removeLast()
                emojiConverter.deleteBackward()
                if emojiRawBuffer.isEmpty {
                    emojiCandidates = []
                    hideCandidates()
                } else {
                    performEmojiSearch()
                    if !emojiCandidates.isEmpty {
                        if let candidates = AppDelegate.candidates {
                            candidates.update()
                            candidates.show(kIMKLocateCandidatesBelowHint)
                        }
                    } else {
                        hideCandidates()
                    }
                }
                updateEmojiMarkedText(client: client)
            }
            return true

        case kVK_UpArrow:
            if !emojiCandidates.isEmpty {
                if state == .emojiComposing {
                    showEmojiCandidates(client: client)
                }
                navigateEmojiCandidate(direction: -1, client: client)
            }
            return true

        case kVK_DownArrow:
            if !emojiCandidates.isEmpty {
                if state == .emojiComposing {
                    showEmojiCandidates(client: client)
                }
                navigateEmojiCandidate(direction: 1, client: client)
            }
            return true

        default:
            if let char = characters.first, char.isLetter || char == "-" || char == "_" {
                emojiRawBuffer.append(char)
                emojiConverter.processInput(char)
                performEmojiSearch()
                updateEmojiMarkedText(client: client)

                // Show candidates inline
                if !emojiCandidates.isEmpty {
                    if let candidates = AppDelegate.candidates {
                        candidates.update()
                        candidates.show(kIMKLocateCandidatesBelowHint)
                    }
                } else {
                    hideCandidates()
                }
                return true
            }
            // Non-letter: cancel emoji mode, pass through
            cancelEmojiComposition(client: client)
            return false
        }
    }

    private func handleEmojiSelectingState(keyCode: UInt16, modifiers: NSEvent.ModifierFlags, characters: String, client: IMKTextInput) -> Bool {
        switch Int(keyCode) {
        case kVK_Tab:
            if modifiers.contains(.shift) {
                navigateEmojiCandidate(direction: -1, client: client)
            } else {
                navigateEmojiCandidate(direction: 1, client: client)
            }
            return true

        case kVK_Space:
            if modifiers.contains(.shift) {
                navigateEmojiCandidate(direction: -1, client: client)
            } else {
                navigateEmojiCandidate(direction: 1, client: client)
            }
            return true

        case kVK_UpArrow:
            navigateEmojiCandidate(direction: -1, client: client)
            return true

        case kVK_DownArrow:
            navigateEmojiCandidate(direction: 1, client: client)
            return true

        case kVK_Return:
            commitEmojiCandidate(at: selectedCandidateIndex, client: client)
            return true

        case kVK_Escape:
            hideCandidates()
            state = .emojiComposing
            updateEmojiMarkedText(client: client)
            return true

        case kVK_Delete:
            hideCandidates()
            state = .emojiComposing
            if emojiRawBuffer.isEmpty {
                cancelEmojiComposition(client: client)
            } else {
                emojiRawBuffer.removeLast()
                emojiConverter.deleteBackward()
                if emojiRawBuffer.isEmpty {
                    emojiCandidates = []
                } else {
                    performEmojiSearch()
                    if !emojiCandidates.isEmpty {
                        if let candidates = AppDelegate.candidates {
                            candidates.update()
                            candidates.show(kIMKLocateCandidatesBelowHint)
                        }
                    }
                }
                updateEmojiMarkedText(client: client)
            }
            return true

        default:
            commitEmojiCandidate(at: selectedCandidateIndex, client: client)
            return false
        }
    }

    // MARK: - Emoji Search & Candidates

    private func performEmojiSearch() {
        guard let db = AppDelegate.emojiDB else {
            emojiCandidates = []
            return
        }

        var merged: [EmojiCandidate] = []
        var seen = Set<String>()

        // Japanese search: hiragana output from emojiConverter
        let hiragana = emojiConverter.composedString
        if !hiragana.isEmpty {
            let normalized = EmojiDB.normalize(input: hiragana, lang: "ja")
            if !normalized.isEmpty {
                let jaResults = db.searchPrefix(lang: "ja", prefixNorm: normalized)
                for c in jaResults {
                    if seen.insert(c.grapheme).inserted {
                        merged.append(c)
                    }
                }
            }
        }

        // English search: raw romaji buffer
        if !emojiRawBuffer.isEmpty {
            let normalized = EmojiDB.normalize(input: emojiRawBuffer, lang: "en")
            if !normalized.isEmpty {
                let enResults = db.searchPrefix(lang: "en", prefixNorm: normalized)
                for c in enResults {
                    if seen.insert(c.grapheme).inserted {
                        merged.append(c)
                    }
                }
            }
        }

        // Sort: use_count DESC, score DESC
        merged.sort { a, b in
            if a.useCount != b.useCount { return a.useCount > b.useCount }
            return a.score > b.score
        }

        emojiCandidates = merged
    }

    private func updateEmojiMarkedText(client: IMKTextInput) {
        let displayText = emojiRawBuffer
        let attrs = mark(
            forStyle: Int(kTSMHiliteRawText),
            at: NSRange(location: 0, length: displayText.count)
        ) as? [NSAttributedString.Key: Any] ?? [:]
        let attrStr = NSAttributedString(string: displayText, attributes: attrs)
        client.setMarkedText(
            attrStr,
            selectionRange: NSRange(location: displayText.count, length: 0),
            replacementRange: NSRange(location: NSNotFound, length: NSNotFound)
        )
    }

    private func showEmojiCandidates(client: IMKTextInput) {
        guard !emojiCandidates.isEmpty else { return }
        state = .emojiSelecting
        selectedCandidateIndex = 0
        logger.info("showEmojiCandidates - count=\(self.emojiCandidates.count, privacy: .public) state=\(String(describing: self.state), privacy: .public)")
        updateMarkedTextWithCandidate(emojiCandidates[0].grapheme, client: client)

        if let candidates = AppDelegate.candidates {
            candidates.update()
            candidates.show(kIMKLocateCandidatesBelowHint)
        }
    }

    private func navigateEmojiCandidate(direction: Int, client: IMKTextInput) {
        guard !emojiCandidates.isEmpty else { return }
        let newIndex = selectedCandidateIndex + direction
        // リストの端に到達したら止まる（IMKCandidates のハイライトと同期するため）
        guard newIndex >= 0 && newIndex < emojiCandidates.count else { return }
        let oldIndex = selectedCandidateIndex
        selectedCandidateIndex = newIndex
        logger.info("navigateEmojiCandidate - dir=\(direction, privacy: .public) \(oldIndex, privacy: .public)->\(self.selectedCandidateIndex, privacy: .public) emoji=\(self.emojiCandidates[self.selectedCandidateIndex].grapheme, privacy: .public)")
        isNavigatingCandidates = true
        updateMarkedTextWithCandidate(emojiCandidates[selectedCandidateIndex].grapheme, client: client)
        sendArrowKeyToCandidates(direction: direction)
        isNavigatingCandidates = false
    }

    private func sendArrowKeyToCandidates(direction: Int) {
        guard let candidates = AppDelegate.candidates else { return }
        let keyCode: UInt16 = direction > 0 ? UInt16(kVK_DownArrow) : UInt16(kVK_UpArrow)
        guard let event = NSEvent.keyEvent(
            with: .keyDown,
            location: .zero,
            modifierFlags: [],
            timestamp: ProcessInfo.processInfo.systemUptime,
            windowNumber: 0,
            context: nil,
            characters: "",
            charactersIgnoringModifiers: "",
            isARepeat: false,
            keyCode: keyCode
        ) else { return }
        candidates.handleKeyboardEvent(event)
    }

    private func updateMarkedTextWithCandidate(_ candidateText: String, client: IMKTextInput) {
        let attrs = mark(
            forStyle: Int(kTSMHiliteSelectedConvertedText),
            at: NSRange(location: 0, length: candidateText.count)
        ) as? [NSAttributedString.Key: Any] ?? [:]

        let attrStr = NSAttributedString(string: candidateText, attributes: attrs)
        client.setMarkedText(
            attrStr,
            selectionRange: NSRange(location: candidateText.count, length: 0),
            replacementRange: NSRange(location: NSNotFound, length: NSNotFound)
        )
    }

    private func commitEmojiCandidate(at index: Int, client: IMKTextInput) {
        guard index < emojiCandidates.count else {
            resetEmojiState()
            return
        }
        let candidate = emojiCandidates[index]
        client.insertText(candidate.grapheme, replacementRange: NSRange(location: NSNotFound, length: NSNotFound))
        AppDelegate.emojiDB?.recordUsage(emojiId: candidate.emojiId)
        resetEmojiState()
    }

    private func cancelEmojiComposition(client: IMKTextInput) {
        client.setMarkedText(
            "",
            selectionRange: NSRange(location: 0, length: 0),
            replacementRange: NSRange(location: NSNotFound, length: NSNotFound)
        )
        resetEmojiState()
    }

    private func resetEmojiState() {
        emojiConverter.reset()
        emojiRawBuffer = ""
        emojiCandidates = []
        state = .none
        selectedCandidateIndex = 0
        hideCandidates()
    }

    private func hideCandidates() {
        AppDelegate.candidates?.hide()
    }

    // MARK: - IMKInputController Protocol

    override func composedString(_ sender: Any!) -> Any! {
        return emojiRawBuffer as NSString
    }

    override func candidates(_ sender: Any!) -> [Any]! {
        return emojiCandidates.map { $0.grapheme as NSString }
    }

    override func candidateSelected(_ candidateString: NSAttributedString!) {
        guard let selected = candidateString?.string else { return }
        guard let client = self.client() else { return }
        if let index = emojiCandidates.firstIndex(where: { $0.grapheme == selected }) {
            commitEmojiCandidate(at: index, client: client)
        }
    }

    override func candidateSelectionChanged(_ candidateString: NSAttributedString!) {
        guard !isNavigatingCandidates else { return }
        guard let selected = candidateString?.string else { return }
        guard let client = self.client() else { return }
        if let index = emojiCandidates.firstIndex(where: { $0.grapheme == selected }) {
            selectedCandidateIndex = index
            updateMarkedTextWithCandidate(selected, client: client)
        }
    }

    override func commitComposition(_ sender: Any!) {
        if let client = sender as? IMKTextInput {
            cancelEmojiComposition(client: client)
        }
    }

    // MARK: - Menu

    override func menu() -> NSMenu! {
        let menu = NSMenu(title: "emojiIME")
        let resetItem = NSMenuItem(
            title: NSLocalizedString("menu.reset_learning", comment: "Menu item"),
            action: #selector(resetLearning(_:)),
            keyEquivalent: ""
        )
        resetItem.target = self
        menu.addItem(resetItem)
        return menu
    }

    @objc private func resetLearning(_ sender: Any?) {
        NSApp.activate(ignoringOtherApps: true)

        let alert = NSAlert()
        alert.messageText = NSLocalizedString("alert.reset.title", comment: "Alert title")
        alert.informativeText = NSLocalizedString("alert.reset.message", comment: "Alert message")
        alert.alertStyle = .warning
        alert.icon = NSImage(named: NSImage.cautionName)
        let resetButton = alert.addButton(withTitle: NSLocalizedString("alert.reset.confirm", comment: "Confirm button"))
        resetButton.keyEquivalent = "\r"
        let cancelButton = alert.addButton(withTitle: NSLocalizedString("alert.reset.cancel", comment: "Cancel button"))
        cancelButton.keyEquivalent = "\u{1b}"
        let response = alert.runModal()
        if response == .alertFirstButtonReturn {
            AppDelegate.emojiDB?.resetAllUsage()
            NSLog("emojiIME: Learning data reset")
        }
    }

}
