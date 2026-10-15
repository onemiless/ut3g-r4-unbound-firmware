import AppKit
import CryptoKit
import Foundation
import UniformTypeIdentifiers

enum GeneratorError: LocalizedError {
  case template(String)
  case output(String)
  var errorDescription: String? {
    switch self {
    case .template(let text): return "内置模板验证失败：\(text)"
    case .output(let text): return "固件生成失败：\(text)"
    }
  }
}

enum FirmwareBuilder {
  static let templateSHA = "99db5e2ec62c2b24124385ca7cbab2f9dd63872f773b7c92cb0c483bbc129af4"
  static let suggestedName = "UT3G_R4_UNBOUND.bin"

  static func sha(_ data: Data) -> String {
    SHA256.hash(data: data).map { String(format: "%02x", $0) }.joined()
  }

  static func generate() throws -> Data {
    guard let url = Bundle.main.url(forResource: "r4_unbound_template", withExtension: "bin") else {
      throw GeneratorError.template("应用资源中缺少模板")
    }
    let data = try Data(contentsOf: url)
    // Exact identity also preserves the reviewed wrapper length, checksum and CRC.
    guard data.count == 98_016, sha(data) == templateSHA else {
      throw GeneratorError.template("与原版R4无UID绑定固件不一致")
    }
    return data
  }
}

final class AppDelegate: NSObject, NSApplicationDelegate {
  private var window: NSWindow!
  private let statusLabel = NSTextField(labelWithString: "无需输入UID，点击按钮保存固件")
  private let hashLabel = NSTextField(labelWithString: "")
  private let generateButton = NSButton(title: "生成无UID固件…", target: nil, action: nil)

  func applicationDidFinishLaunching(_ notification: Notification) {
    window = NSWindow(contentRect: NSRect(x: 0, y: 0, width: 640, height: 330),
                      styleMask: [.titled, .closable, .miniaturizable], backing: .buffered, defer: false)
    window.title = "UT3G 无UID固件生成器"
    window.center()
    window.isReleasedWhenClosed = false
    let title = NSTextField(labelWithString: "UT3G 无UID固件生成器")
    title.font = .systemFont(ofSize: 24, weight: .semibold)
    let subtitle = NSTextField(wrappingLabelWithString: "导出原版 A3.1 R4 固件，不读取、写入或校验设备UID。所有设备导出的固件内容相同。")
    subtitle.textColor = .secondaryLabelColor
    let format = NSTextField(wrappingLabelWithString: "输出：98,016 字节固件槽文件（.bin）。此文件不包含目标板配置，不是256 KiB整片Flash镜像。")
    format.textColor = .secondaryLabelColor
    generateButton.target = self
    generateButton.action = #selector(generateFirmware)
    generateButton.bezelStyle = .rounded
    generateButton.controlSize = .large
    generateButton.keyEquivalent = "\r"
    statusLabel.textColor = .secondaryLabelColor
    hashLabel.font = .monospacedSystemFont(ofSize: 11, weight: .regular)
    hashLabel.textColor = .secondaryLabelColor
    hashLabel.lineBreakMode = .byTruncatingMiddle
    let note = NSTextField(wrappingLabelWithString: "使用已固定校验值的R4原版模板，仅导出文件，不连接或刷写设备。本次恢复未加入8516b768补丁。")
    note.textColor = .tertiaryLabelColor
    note.font = .systemFont(ofSize: 11)
    let stack = NSStackView(views: [title, subtitle, format, generateButton, statusLabel, hashLabel, note])
    stack.orientation = .vertical
    stack.alignment = .leading
    stack.spacing = 14
    stack.translatesAutoresizingMaskIntoConstraints = false
    window.contentView!.addSubview(stack)
    NSLayoutConstraint.activate([
      stack.leadingAnchor.constraint(equalTo: window.contentView!.leadingAnchor, constant: 32),
      stack.trailingAnchor.constraint(equalTo: window.contentView!.trailingAnchor, constant: -32),
      stack.topAnchor.constraint(equalTo: window.contentView!.topAnchor, constant: 28),
      generateButton.widthAnchor.constraint(equalToConstant: 180),
      note.widthAnchor.constraint(equalTo: stack.widthAnchor),
      subtitle.widthAnchor.constraint(equalTo: stack.widthAnchor),
      format.widthAnchor.constraint(equalTo: stack.widthAnchor),
      hashLabel.widthAnchor.constraint(equalTo: stack.widthAnchor),
    ])
    window.makeKeyAndOrderFront(nil)
    NSApp.activate(ignoringOtherApps: true)
  }

  @objc private func generateFirmware() {
    do {
      let data = try FirmwareBuilder.generate()
      let panel = NSSavePanel()
      panel.title = "保存R4无UID绑定固件"
      panel.nameFieldStringValue = FirmwareBuilder.suggestedName
      panel.allowedContentTypes = [.data]
      panel.canCreateDirectories = true
      guard panel.runModal() == .OK, let url = panel.url else { return }
      try data.write(to: url, options: [.atomic])
      guard try Data(contentsOf: url) == data else {
        throw GeneratorError.output("保存后回读不一致")
      }
      statusLabel.stringValue = "生成成功：\(url.path)"
      statusLabel.textColor = .systemGreen
      hashLabel.stringValue = "SHA-256  \(FirmwareBuilder.sha(data))"
    } catch {
      statusLabel.stringValue = error.localizedDescription
      statusLabel.textColor = .systemRed
      hashLabel.stringValue = ""
      NSSound.beep()
    }
  }

  func applicationShouldTerminateAfterLastWindowClosed(_ sender: NSApplication) -> Bool { true }
}

@main
enum Main {
  static func main() {
    if CommandLine.arguments.count == 3, CommandLine.arguments[1] == "--self-test" {
      do {
        let data = try FirmwareBuilder.generate()
        try data.write(to: URL(fileURLWithPath: CommandLine.arguments[2]), options: [.atomic])
        print("\(FirmwareBuilder.sha(data)) \(data.count)")
        exit(0)
      } catch {
        fputs("\(error.localizedDescription)\n", stderr)
        exit(2)
      }
    }
    let app = NSApplication.shared
    let delegate = AppDelegate()
    app.delegate = delegate
    app.setActivationPolicy(.regular)
    app.run()
  }
}
