import AppKit

private let tankNames = ["Black", "Cyan", "Magenta", "Yellow"]

struct InkReport {
    let levels: [String: Int]
    let message: String

    static func decode(_ data: Data) throws -> InkReport {
        let plist = try PropertyListSerialization.propertyList(from: data, options: [], format: nil)
        guard let root = plist as? [String: Any],
              let test = (root["Tests"] as? [[String: Any]])?.last,
              test["Successful"] as? Bool == true,
              test["Skipped"] as? Bool != true,
              let response = test["ResponseAttributes"] as? [[String: Any]],
              let supplies = response.first(where: { $0["marker-levels"] != nil }),
              let names = supplies["marker-names"] as? [String],
              let values = supplies["marker-levels"] as? [Int],
              names.count == values.count else {
            throw UtilityError("CUPS did not return a completed ink-level report.")
        }
        var levels: [String: Int] = [:]
        for (name, value) in zip(names, values) where (0...100).contains(value) {
            levels[name] = value
        }
        let message = supplies["marker-message"] as? String ??
            (levels.isEmpty ? "The printer did not report levels. Check the tank windows." : "")
        return InkReport(levels: levels, message: message)
    }
}

struct UtilityError: LocalizedError {
    let errorDescription: String?

    init(_ message: String) {
        errorDescription = message
    }
}

private func runMaintenance(_ action: String) throws -> Data {
    guard let script = Bundle.main.url(forResource: "maintenance", withExtension: "sh") else {
        throw UtilityError("The printer maintenance script is missing.")
    }
    let process = Process()
    let output = Pipe()
    process.executableURL = URL(fileURLWithPath: "/bin/sh")
    process.arguments = [script.path, action]
    process.standardOutput = output
    process.standardError = output
    try process.run()
    let data = output.fileHandleForReading.readDataToEndOfFile()
    process.waitUntilExit()
    guard process.terminationStatus == 0 else {
        let detail = String(decoding: data.suffix(512), as: UTF8.self)
            .trimmingCharacters(in: .whitespacesAndNewlines)
        throw UtilityError(detail.isEmpty ? "The maintenance job failed." : detail)
    }
    return data
}

@MainActor
final class UtilityController: NSObject, NSApplicationDelegate {
    private let window = NSWindow(
        contentRect: NSRect(x: 0, y: 0, width: 440, height: 310),
        styleMask: [.titled, .closable, .miniaturizable],
        backing: .buffered,
        defer: false
    )
    private let refresh = NSButton(title: "Refresh Ink Levels", target: nil, action: nil)
    private let clean = NSButton(title: "Clean Print Heads", target: nil, action: nil)
    private let status = NSTextField(wrappingLabelWithString: "Press Refresh Ink Levels to query the printer.")
    private var values: [String: NSTextField] = [:]

    func applicationDidFinishLaunching(_ notification: Notification) {
        window.title = "Brother DCP-T300 Utility"
        window.isReleasedWhenClosed = false
        let heading = NSTextField(labelWithString: "Ink Levels")
        heading.font = .preferredFont(forTextStyle: .headline)
        let rows = NSStackView(views: [heading])
        rows.orientation = .vertical
        rows.alignment = .leading
        rows.spacing = 10
        for (name, color) in zip(tankNames, [NSColor.labelColor, .systemCyan, .systemPink, .systemYellow]) {
            let swatch = NSView()
            swatch.wantsLayer = true
            swatch.layer?.backgroundColor = color.cgColor
            swatch.layer?.cornerRadius = 5
            swatch.widthAnchor.constraint(equalToConstant: 10).isActive = true
            swatch.heightAnchor.constraint(equalToConstant: 10).isActive = true
            let label = NSTextField(labelWithString: name)
            label.widthAnchor.constraint(equalToConstant: 76).isActive = true
            let value = NSTextField(labelWithString: "Unknown")
            value.setAccessibilityLabel("(name) ink level")
            values[name] = value
            let row = NSStackView(views: [swatch, label, value])
            row.alignment = .centerY
            row.spacing = 10
            rows.addArrangedSubview(row)
        }

        refresh.target = self
        refresh.action = #selector(refreshInk)
        refresh.bezelStyle = .rounded
        clean.target = self
        clean.action = #selector(cleanHeads)
        clean.bezelStyle = .rounded
        let actions = NSStackView(views: [refresh, clean])
        actions.spacing = 12

        status.textColor = .secondaryLabelColor
        status.maximumNumberOfLines = 3
        let separator = NSBox()
        separator.boxType = .separator
        let content = NSStackView(views: [rows, separator, actions, status])
        content.orientation = .vertical
        content.alignment = .leading
        content.spacing = 16
        content.edgeInsets = NSEdgeInsets(top: 24, left: 24, bottom: 20, right: 24)
        content.translatesAutoresizingMaskIntoConstraints = false
        let host = NSView()
        host.addSubview(content)
        window.contentView = host
        NSLayoutConstraint.activate([
            content.leadingAnchor.constraint(equalTo: host.leadingAnchor),
            content.trailingAnchor.constraint(equalTo: host.trailingAnchor),
            content.topAnchor.constraint(equalTo: host.topAnchor),
            content.bottomAnchor.constraint(lessThanOrEqualTo: host.bottomAnchor),
            status.widthAnchor.constraint(equalTo: host.widthAnchor, constant: -48),
            separator.widthAnchor.constraint(equalTo: status.widthAnchor)
        ])
        window.center()
        window.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }

    func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool {
        true
    }

    @objc private func refreshInk() {
        run("ink-xml", statusText: "Reading ink levels…")
    }

    @objc private func cleanHeads() {
        run("clean", statusText: "Submitting head cleaning…")
    }

    private func run(_ action: String, statusText: String) {
        refresh.isEnabled = false
        clean.isEnabled = false
        status.stringValue = statusText
        DispatchQueue.global(qos: .userInitiated).async {
            let result = Result {
                let output = try runMaintenance(action)
                return action == "ink-xml" ? try InkReport.decode(output) : nil
            }
            DispatchQueue.main.async {
                self.refresh.isEnabled = true
                self.clean.isEnabled = true
                switch result {
                case .success(let report?):
                    for (name, label) in self.values {
                        label.stringValue = report.levels[name].map { "\($0)%" } ?? "Unknown"
                    }
                    self.status.stringValue = report.message
                case .success(nil):
                    self.status.stringValue = "Head cleaning was queued."
                case .failure(let error):
                    if action == "ink-xml" {
                        for label in self.values.values { label.stringValue = "Unknown" }
                    }
                    self.status.stringValue = error.localizedDescription
                }
            }
        }
    }
}

@main
struct PrinterUtility {
    @MainActor
    static func main() {
        let application = NSApplication.shared
        let controller = UtilityController()
        application.delegate = controller
        application.setActivationPolicy(.regular)
        application.run()
        withExtendedLifetime(controller) {}
    }
}
