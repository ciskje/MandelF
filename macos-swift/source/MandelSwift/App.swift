import AppKit
import MandelCore
import SwiftUI

/// SPEC §5 main window (macOS mappings per §1.6: Cmd = Ctrl, Cmd+[/] = back).
@main
struct MandelApp: App {
    @StateObject private var model = ViewerModel()
    @State private var sheet: Sheet?

    enum Sheet: Identifiable {
        case export, video, benchmark, log, about
        var id: Int { hashValue }
    }

    @Environment(\.scenePhase) private var phase

    var body: some Scene {
        WindowGroup("Mandelbrot Set Viewer v\(AppVersion.display)") {
            ContentView(model: model, sheet: $sheet)
                .frame(minWidth: 640, minHeight: 480)
                .onAppear {
                    // Bare SPM executable: become a regular app
                    // (dock icon, menu bar) once NSApp exists.
                    NSApp.setActivationPolicy(.regular)
                    NSApp.activate(ignoringOtherApps: true)
                }
                .onDisappear { model.saveSettings() }
                .onChange(of: phase) {
                    if phase == .background { model.saveSettings() }
                }
        }
        .defaultSize(width: 1152, height: 720)
        .commands {
            CommandGroup(replacing: .appInfo) {
                Button(L10n.tr("menu.about")) { sheet = .about }
            }
            // Single system menus: File/View items merge into the standard
            // File/View menus instead of duplicate CommandMenus (the Help
            // pattern, v7.7.1). Generate is not a standard menu: unchanged.
            CommandGroup(after: .newItem) {
                Button(L10n.tr("menu.loadzone")) { model.loadZone() }
                    .keyboardShortcut("o", modifiers: .command)
                Button(L10n.tr("menu.savezone")) { model.saveZone() }
                    .keyboardShortcut("s", modifiers: .command)
                Divider()
                Button(L10n.tr("menu.saveimage")) { model.savePNG() }
                    .keyboardShortcut("S", modifiers: [.command, .shift])
                Divider()
                Button(L10n.tr("menu.benchmark")) { sheet = .benchmark }
                    .keyboardShortcut("b", modifiers: .command)
            }
            CommandGroup(after: .toolbar) {
                Button(L10n.tr("menu.back")) { goBack() }.keyboardShortcut("[", modifiers: .command)
                    .disabled(!model.canBack)
                Button(L10n.tr("menu.forward")) { goForward() }.keyboardShortcut("]", modifiers: .command)
                    .disabled(!model.canForward)
                Divider()
                Button((model.julia ? "✓ " : "") + L10n.tr("menu.julia")) { toggleJulia() }
                    .keyboardShortcut("j", modifiers: .command)
                Button(L10n.tr("menu.aspect")) { model.matchScreenAspect() }
                    .keyboardShortcut("t", modifiers: .command)
                Menu(L10n.tr("menu.frame")) {
                    Button((model.frameIndex < 0 ? "✓ " : "") + L10n.tr("menu.frameoff")) {
                        model.setFrame(index: -1)
                    }
                    Divider()
                    ForEach(Array(zip(model.exportSizes.indices, model.exportSizes)), id: \.0) { idx, size in
                        Button((model.frameIndex == idx ? "✓ " : "") + size.0) {
                            model.setFrame(index: idx)
                        }
                    }
                }
                Divider()
                Button(L10n.tr("menu.savefav")) { model.saveFavorite() }
                    .keyboardShortcut("d", modifiers: .command)
                Menu(L10n.tr("menu.favzones")) { favoriteItems(delete: false) }
                Menu(L10n.tr("menu.delfav")) { favoriteItems(delete: true) }
                Divider()
                Menu(L10n.tr("menu.language")) {
                    Button((model.language == "auto" ? "✓ " : "") + L10n.tr("menu.sysdefault")) {
                        model.setLanguage("auto")
                    }
                    Divider()
                    ForEach(Array(zip(["en", "fr", "it", "de", "es"],
                                        ["English", "Français", "Italiano", "Deutsch", "Español"])),
                            id: \.0) { code, name in
                        Button((model.language == code ? "✓ " : "") + name) {
                            model.setLanguage(code)
                        }
                    }
                }
            }
            CommandMenu(L10n.tr("menu.generate")) {
                Button(L10n.tr("menu.screenshot")) { sheet = .export }
                    .keyboardShortcut("E", modifiers: [.command, .shift])
                Button(L10n.tr("menu.zoomvideo")) { sheet = .video }
                    .keyboardShortcut("V", modifiers: [.command, .shift])
                Divider()
                Button(model.backToSetRunning ? L10n.tr("menu.stop") : L10n.tr("menu.backset")) {
                    if model.backToSetRunning { model.cancelBackToSet() } else { model.backToSet() }
                }
                    .keyboardShortcut("R", modifiers: [.command, .shift])
            }
            CommandGroup(replacing: .help) {
                Button(L10n.tr("menu.showlog")) { sheet = .log }
            }
        }
    }

    private func goBack() {
        if let z = model.doBack() { model.apply(z, push: false) }
    }

    private func goForward() {
        if let z = model.doForward() { model.apply(z, push: false) }
    }

    private func toggleJulia() {
        model.pushHistory(model.zone())
        model.julia.toggle()
        model.requestRender(w: Int(model.viewW), h: Int(model.viewH), preview: false)
    }

    @ViewBuilder
    private func favoriteItems(delete: Bool) -> some View {
        let favs = Store.favorites()
        if favs.isEmpty {
            Text("(none)").disabled(true)
        } else {
            ForEach(favs, id: \.self) { url in
                Button(url.deletingPathExtension().lastPathComponent) {
                    if delete {
                        try? FileManager.default.removeItem(at: url)
                    } else if let z = try? Store.readZone(from: url),
                              z.validated() == nil {
                        model.pushHistory(model.zone())
                        model.apply(z, push: false)
                    }
                }
            }
        }
    }
}

struct ContentView: View {
    @ObservedObject var model: ViewerModel
    @Binding var sheet: MandelApp.Sheet?

    var body: some View {
        VStack(spacing: 0) {
            toolbarRow0
            toolbarRow1
            GeometryReader { geo in
                FractalView(model: model)
                    .onAppear {
                        model.requestRender(w: Int(geo.size.width),
                                            h: Int(geo.size.height), preview: false)
                    }
                    .onChange(of: geo.size) {
                        model.requestRender(w: Int(geo.size.width),
                                            h: Int(geo.size.height), preview: false)
                    }
            }
            statusBar
        }
        .sheet(item: $sheet) { s in
            switch s {
            case .export: ExportSheet(model: model)
            case .video: VideoSheet(model: model)
            case .benchmark: BenchmarkSheet(model: model)
            case .log: LogSheet(model: model)
            case .about: AboutSheet()
            }
        }
    }

    // MARK: - Toolbar (§5.2, two rows)

    private var toolbarRow0: some View {
        HStack(spacing: 8) {
            Button(L10n.tr("tb.home")) { model.backToSet() }
                .help(L10n.tr("tip.home"))
            Button(L10n.tr("tb.reset")) {
                model.reset()
                model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                    preview: false)
            }.help(L10n.tr("tip.reset"))
            Button(L10n.tr("tb.benchmark")) { sheet = .benchmark }
                .help(L10n.tr("tip.bench"))
            Text(L10n.tr("tb.iter"))
            TextField("", value: $model.maxIterManual, format: .number)
                .frame(width: 70)
                .help(L10n.tr("tip.iter"))
                .onSubmit {
                    model.maxIterManual = Spec.clampIter(model.maxIterManual)
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }
            Toggle(L10n.tr("tb.auto"), isOn: $model.iterAuto)
                .help(L10n.tr("tip.auto"))
                .onChange(of: model.iterAuto) {
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }
            Text(L10n.tr("tb.palette"))
            Picker("", selection: $model.palette) {
                ForEach(0 ..< Palette.names.count, id: \.self) { i in
                    Text(Palette.names[i]).tag(i)
                }
            }
            .frame(width: 110)
            .help(L10n.tr("tip.palette"))
            .onChange(of: model.palette) {
                model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                    preview: false)
            }
            Text(L10n.tr("tb.aa"))
            Picker("", selection: $model.aaIndex) {
                Text("1x").tag(0); Text("2x").tag(1)
                Text("4x").tag(2); Text("8x").tag(3)
            }
            .frame(width: 60)
            .help(L10n.tr("tip.aa"))
            .onChange(of: model.aaIndex) {
                model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                    preview: false)
            }
            Spacer()
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 4)
    }

    private var toolbarRow1: some View {
        HStack(spacing: 8) {
            Text(L10n.tr("tb.engine"))
            Picker("", selection: $model.engineSel) {
                Text(L10n.tr("tb.cpu")).tag(EngineSel.cpu)
                Text(L10n.tr("tb.gpu")).tag(EngineSel.gpu)
            }
            .pickerStyle(.segmented)
            .frame(width: 130)
            .help(L10n.tr("tip.engine"))
            .onChange(of: model.engineSel) { model.selectEngine(model.engineSel) }
            if model.engineSel == .gpu {
                Text(L10n.tr("tb.gpulabel"))
                Picker("", selection: $model.gpuChoice) {
                    Text(L10n.tr("tb.autochoice")).tag("")
                    ForEach(MetalEngine.adapterNames(), id: \.self) { name in
                        Text(name).tag(name)
                    }
                }
                .frame(width: 200)
                .help(L10n.tr("tip.gpu"))
                .onChange(of: model.gpuChoice) { model.selectDevice(model.gpuChoice) }
            }
            Text(L10n.tr("tb.precision"))
            Picker("", selection: $model.useDouble) {
                Text("32").tag(false)
                Text("64").tag(true)
            }
            .pickerStyle(.segmented)
            .frame(width: 90)
            .disabled(model.engineSel == .gpu) // GPU backend is 32-bit only on this platform
            .help(L10n.tr(model.engineSel == .gpu ? "tip.precgpu" : "tip.prec"))
            .onChange(of: model.useDouble) {
                if model.engineSel == .gpu { model.useDouble = false }
                model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                    preview: false)
            }
            if model.julia {
                Text(String(format: L10n.tr("st.julia"), model.jcx, model.jcy))
                    .font(.caption).foregroundStyle(.secondary)
            }
            Spacer()
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 4)
    }

    private var statusBar: some View {
        HStack {
            Text(model.status).font(.caption).lineLimit(1).truncationMode(.tail)
            Spacer()
            Text(L10n.tr("tb.hint"))
                .font(.caption).foregroundStyle(.secondary)
        }
        .padding(.horizontal, 8)
        .padding(.vertical, 2)
    }
}
