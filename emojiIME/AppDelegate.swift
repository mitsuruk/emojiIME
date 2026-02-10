import Cocoa
import InputMethodKit

@main
class AppDelegate: NSObject, NSApplicationDelegate {

    private var server: IMKServer?
    static var candidates: IMKCandidates?
    static var emojiDB: EmojiDB?

    static func main() {
        let app = NSApplication.shared
        let delegate = AppDelegate()
        app.delegate = delegate
        app.run()
    }

    func applicationDidFinishLaunching(_ notification: Notification) {
        let connectionName = "com.mitsuruk.inputmethod.emojiIME_Connection"
        let bundleIdentifier = Bundle.main.bundleIdentifier ?? "com.mitsuruk.inputmethod.emojiIME"

        server = IMKServer(name: connectionName, bundleIdentifier: bundleIdentifier)

        if server == nil {
            NSLog("emojiIME: Failed to create IMKServer with connection: \(connectionName)")
        } else {
            NSLog("emojiIME: IMKServer started successfully")
        }

        if let server = server {
            AppDelegate.candidates = IMKCandidates(
                server: server,
                panelType: kIMKSingleColumnScrollingCandidatePanel
            )
            NSLog("emojiIME: IMKCandidates window initialized")
        }

        // Initialize EmojiDB
        let bundleDBPath = Bundle.main.path(forResource: "emoji", ofType: "db")
        let appSupport = FileManager.default.urls(
            for: .applicationSupportDirectory, in: .userDomainMask
        ).first!
        let emojiDir = appSupport.appendingPathComponent("emojiIME")
        try? FileManager.default.createDirectory(
            at: emojiDir, withIntermediateDirectories: true
        )
        let userDBPath = emojiDir.appendingPathComponent("emoji_user.db").path

        if let bPath = bundleDBPath {
            AppDelegate.emojiDB = EmojiDB(bundleDBPath: bPath, userDBPath: userDBPath)
            if AppDelegate.emojiDB != nil {
                NSLog("emojiIME: EmojiDB initialized")
            } else {
                NSLog("emojiIME: Failed to initialize EmojiDB")
            }
        } else {
            NSLog("emojiIME: emoji.db not found in bundle")
        }
    }

    func applicationWillTerminate(_ notification: Notification) {
        AppDelegate.emojiDB = nil
        NSLog("emojiIME: Application terminating")
    }
}
