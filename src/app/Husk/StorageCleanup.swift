// SPDX-License-Identifier: GPL-2.0-or-later
import SwiftUI

/// What Husk keeps that nothing uses any more, and what it keeps on purpose, with their sizes.
///
/// Removing an app deletes its own folder. Copies made on the way in can outlive it: picked and dropped files in tmp, what
/// the share sheet left in Documents/Inbox and Caches/Incoming, downloaded APKs that were never taken in, and app folders an
/// interrupted import left without an APK (invisible in the library, so nothing else deletes them).
/// Game files in Shared Storage, saves and installed apps are never touched.
enum StorageCleanup {
    /// Files changed since Husk started may still be in use.
    static let launched = Date()

    struct Item: Identifiable {
        let id: String
        let urls: [URL]
        let bytes: Int64
    }

    private static func dir(_ d: FileManager.SearchPathDirectory) -> URL {
        FileManager.default.urls(for: d, in: .userDomainMask)[0]
    }

    private static func children(_ url: URL) -> [URL] {
        (try? FileManager.default.contentsOfDirectory(at: url, includingPropertiesForKeys: nil)) ?? []
    }

    static func size(_ url: URL) -> Int64 {
        let keys: Set<URLResourceKey> = [.totalFileAllocatedSizeKey, .isRegularFileKey]
        if let v = try? url.resourceValues(forKeys: keys), v.isRegularFile == true {
            return Int64(v.totalFileAllocatedSize ?? 0)
        }
        var total: Int64 = 0
        let walk = FileManager.default.enumerator(at: url, includingPropertiesForKeys: Array(keys))
        while let file = walk?.nextObject() as? URL {
            if let v = try? file.resourceValues(forKeys: keys), v.isRegularFile == true {
                total += Int64(v.totalFileAllocatedSize ?? 0)
            }
        }
        return total
    }

    private static func older(_ url: URL) -> Bool {
        let changed = (try? url.resourceValues(forKeys: [.contentModificationDateKey]))?.contentModificationDate
        return (changed ?? .distantPast) < launched
    }

    /// `keepIncoming`: files are waiting to be added. `keepDownloads`: an APK download is unfinished.
    static func junk(keepIncoming: Bool, keepDownloads: Bool) -> [Item] {
        var found: [Item] = []
        func add(_ name: String, _ urls: [URL]) {
            let bytes = urls.reduce(0) { $0 + size($1) }
            if bytes > 0 { found.append(Item(id: name, urls: urls, bytes: bytes)) }
        }
        add("Temporary files", children(FileManager.default.temporaryDirectory).filter(older))
        if !keepIncoming {
            add("Shared file copies", children(IncomingFiles.folder) + children(dir(.documentDirectory).appendingPathComponent("Inbox")))
        }
        if !keepDownloads { add("Downloaded APKs", children(Downloads.stateDir.appendingPathComponent("incoming"))) }
        // ps4-* folders hold PS4 games' data and never have an APK
        add("Leftovers of removed or failed imports", children(TranslationLayer.root).filter { folder in
            var isFolder: ObjCBool = false
            guard FileManager.default.fileExists(atPath: folder.path, isDirectory: &isFolder), isFolder.boolValue,
                  !folder.lastPathComponent.hasPrefix("ps4-"), older(folder) else { return false }
            return !children(folder).contains { $0.pathExtension.lowercased() == "apk" }
        })
        return found
    }

    static func delete(_ items: [Item]) {
        for item in items {
            for url in item.urls {
                do { try FileManager.default.removeItem(at: url) }
                catch { HuskLog.log("storage", "could not delete \(url.lastPathComponent): \(error.localizedDescription)") }
            }
            HuskLog.log("storage", "cleaned \(item.id): \(item.bytes) bytes")
        }
    }
}

struct StorageSettings: View {
    @ObservedObject private var store = TranslationLayerStore.shared
    @State private var junk: [StorageCleanup.Item] = []
    @State private var appsBytes: Int64 = 0
    @State private var sharedBytes: Int64 = 0
    @State private var aotBytes: Int64 = 0
    @State private var measuring = true
    @State private var confirming = false

    private var junkBytes: Int64 { junk.reduce(0) { $0 + $1.bytes } }

    private func text(_ bytes: Int64) -> String { ByteCountFormatter.string(fromByteCount: bytes, countStyle: .file) }

    var body: some View {
        HuskForm {
            Section {
                DetailRow(label: "Installed apps and their data", value: text(appsBytes), mono: false)
                DetailRow(label: "Shared Storage (game files)", value: text(sharedBytes), mono: false)
            } footer: {
                Text("Not touched by cleaning. Remove an app from its own page; manage game files in the Files app.")
            }

            Section {
                ForEach(junk) { item in DetailRow(label: item.id, value: text(item.bytes), mono: false) }
                Button(role: .destructive) { confirming = true } label: {
                    Label(measuring ? "Measuring…" : junk.isEmpty ? "Nothing to clean" : "Delete unnecessary files (\(text(junkBytes)))",
                          systemImage: "trash")
                }
                .disabled(measuring || junk.isEmpty || store.busy != nil)
            } header: {
                Text("Unnecessary files")
            }

            if aotBytes > 0 {
                Section {
                    Button(role: .destructive) {
                        JITLess.clearCache()
                        measure()
                    } label: {
                        Label("Delete converted libraries (\(text(aotBytes)))", systemImage: "bolt.slash")
                    }
                } footer: {
                    Text("Only used to play without JIT. They are made again when needed.")
                }
            }
        }
        .huskForm()
        .navigationTitle("Storage")
        .onAppear { measure() }
        .alert("Delete \(text(junkBytes)) of unnecessary files?", isPresented: $confirming) {
            Button("Delete", role: .destructive) {
                StorageCleanup.delete(junk)
                measure()
            }
            Button("Cancel", role: .cancel) {}
        }
    }

    private func measure() {
        measuring = true
        let keepIncoming = !IncomingFiles.shared.waiting.isEmpty || !IncomingFiles.shared.forAndroid.isEmpty
            || IncomingFiles.shared.preparing != nil
        let keepDownloads = Downloads.shared.jobs.contains { $0.kind == .apk && !$0.complete }
        let importing = store.busy != nil
        Task.detached(priority: .userInitiated) {
            let junk = importing ? [] : StorageCleanup.junk(keepIncoming: keepIncoming, keepDownloads: keepDownloads)
            let apps = StorageCleanup.size(TranslationLayer.root)
            let shared = StorageCleanup.size(TranslationLayer.sharedStorage)
            let aot = StorageCleanup.size(JITLess.cacheDirectory)
            await MainActor.run {
                self.junk = junk
                self.appsBytes = apps
                self.sharedBytes = shared
                self.aotBytes = aot
                self.measuring = false
            }
        }
    }
}
