import AppKit
import MandelCore
import SwiftUI

/// SPEC §5 main window (macOS mappings per §1.6: Cmd = Ctrl, Cmd+[/] = back).
@main
struct MandelApp: App {
    @StateObject private var model = ViewerModel()
    @State private var sheet: Sheet?
    private static var monitorInstalled = false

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
                    // Form-level plain keys (§5.6): route R/S/+/-/arrows/Esc
                    // even when a control has focus; typing in a text
                    // field keeps its keys (the view handler then owns them).
                    if !Self.monitorInstalled {
                        Self.monitorInstalled = true
                        NSEvent.addLocalMonitorForEvents(matching: .keyDown) { [model] e in
                            guard let win = NSApp.keyWindow,
                                  !(win.firstResponder is NSTextView),
                                  !(win.firstResponder is NSTextField) else { return e }
                            let flags = e.modifierFlags.intersection(.deviceIndependentFlagsMask)
                            if e.keyCode == 53 { // Esc
                                Task { @MainActor in model.stopBackToSet() }
                                return nil
                            }
                            if flags.contains(.command), !flags.contains(.control),
                               !flags.contains(.option),
                               (e.charactersIgnoringModifiers ?? "").lowercased() == "z" {
                                let redo = flags.contains(.shift)
                                Task { @MainActor in
                                    if redo {
                                        if let en = model.doForward() { model.applyHistoryZone(en) }
                                    } else if let en = model.doBack() {
                                        model.applyHistoryZone(en)
                                    }
                                }
                                return nil
                            }
                            guard flags.isDisjoint(with: [.command, .control, .option]) else { return e }
                            let render = { model.requestRender(w: Int(model.viewW), h: Int(model.viewH), preview: false) }
                            switch (e.charactersIgnoringModifiers ?? "").lowercased() {
                            case "r": Task { @MainActor in model.reset(); render() }; return nil
                            case "s": Task { @MainActor in model.savePNG() }; return nil
                            case "+", "=":
                                Task { @MainActor in model.maxIterManual = Spec.clampIter(model.maxIterManual + 50); render() }
                                return nil
                            case "-":
                                Task { @MainActor in model.maxIterManual = Spec.clampIter(model.maxIterManual - 50); render() }
                                return nil
                            default: break
                            }
                            // Arrows: only when the popup/button focus would
                            // not consume them (picker keyboard navigation).
                            guard win.firstResponder is FractalNSView else { return e }
                            let fine = flags.contains(.shift) ? 0.01 : 0.1
                            switch e.keyCode {
                            case 123: Task { @MainActor in model.arrow(dx: -fine, dy: 0); render() }; return nil
                            case 124: Task { @MainActor in model.arrow(dx: fine, dy: 0); render() }; return nil
                            case 125: Task { @MainActor in model.arrow(dx: 0, dy: -fine); render() }; return nil
                            case 126: Task { @MainActor in model.arrow(dx: 0, dy: fine); render() }; return nil
                            default: return e
                            }
                        }
                    }
                    // Restore saved window rect if it intersects a screen (§5.1).
                    if model.savedWinW > 0, let win = NSApp.windows.first {
                        let rect = NSRect(x: model.savedWinX, y: model.savedWinY,
                                          width: model.savedWinW, height: model.savedWinH)
                        if NSScreen.screens.contains(where: { $0.frame.intersects(rect) }) {
                            win.setFrame(rect, display: true)
                            if model.savedMaximized { win.zoom(nil) }
                        }
                    }
                }
                .onDisappear { model.saveSettings() }
                .onChange(of: phase) {
                    if phase == .background { model.saveSettings() }
                }
        }
        .defaultSize(width: 1152, height: 720)
        .commands { MainCommands(model: model, sheet: $sheet) }
    }
}

/// Menu commands as a dedicated Commands struct so @FocusedValue
/// tracks live nav state (canBack/canForward) for menu enablement.
struct MainCommands: Commands {
    // @ObservedObject here (not @StateObject in App) so menu enablement
    // re-evaluates on canBack/canForward changes.
    @ObservedObject var model: ViewerModel
    @Binding var sheet: MandelApp.Sheet?

    var body: some Commands {
            CommandGroup(replacing: .appInfo) {
                Button(L10n.tr("menu.about")) { sheet = .about }
                    .keyboardShortcut(KeyEquivalent("\u{F704}"), modifiers: []) // F1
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
                Button(L10n.tr("menu.undo")) { goBack() }.keyboardShortcut("z", modifiers: .command)
                    .disabled(!model.canBack)
                Button(L10n.tr("menu.redo")) { goForward() }.keyboardShortcut("Z", modifiers: [.command, .shift])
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

    private func goBack() {
        if let z = model.doBack() { model.applyHistoryZone(z) }
    }

    private func goForward() {
        if let z = model.doForward() { model.applyHistoryZone(z) }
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
        .alert("MandelF", isPresented: Binding(
            get: { model.alertMsg != nil },
            set: { if !$0 { model.alertMsg = nil } })) {
            Button("OK") { model.alertMsg = nil }
        } message: {
            Text(model.alertMsg ?? "")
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
            Button(L10n.tr("tb.home")) {
                if model.backToSetRunning { model.cancelBackToSet() } else { model.backToSet() }
            }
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
                .disabled(model.iterAuto)
                .help(L10n.tr("tip.iter"))
                .onSubmit {
                    model.maxIterManual = Spec.clampIter(model.maxIterManual)
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }
            Stepper("", value: Binding(
                get: { model.maxIterManual },
                set: { v in
                    model.maxIterManual = Spec.clampIter(v)
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }), in: 50 ... 50000, step: 50)
            .labelsHidden()
            .frame(width: 36)
            .disabled(model.iterAuto)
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

    private func engineButton(_ title: String, selected: Bool, disabled: Bool = false,
                              action: @escaping () -> Void) -> some View {
        Button(title) { action() }
            .buttonStyle(.plain)
            .padding(.horizontal, 10)
            .padding(.vertical, 4)
            .background(selected ? Color.accentColor : Color.clear,
                        in: RoundedRectangle(cornerRadius: 6))
            .foregroundStyle(selected ? .white : .primary)
            .overlay(RoundedRectangle(cornerRadius: 6)
                .stroke(Color.secondary.opacity(selected ? 0 : 0.5)))
            .disabled(disabled)
            .opacity(disabled ? 0.45 : 1)
    }

    private var toolbarRow1: some View {
        HStack(spacing: 8) {
            Text(L10n.tr("tb.engine"))
            // Two buttons instead of a segmented Picker so the GPU
            // segment can be disabled alone after a failed init (§4.9);
            // the selected one is filled accent so it reads at a glance.
            HStack(spacing: 2) {
                engineButton(L10n.tr("tb.cpu"), selected: model.engineSel == .cpu) {
                    model.selectEngine(.cpu)
                }
                engineButton(L10n.tr("tb.gpu"), selected: model.engineSel == .gpu,
                             disabled: model.gpuInitFailed) {
                    model.selectEngine(.gpu)
                }
            }
            .help(L10n.tr("tip.engine"))
            Text(L10n.tr("tb.precision"))
            HStack(spacing: 2) {
                engineButton("32", selected: !model.useDouble) {
                    if model.useDouble, model.image != nil { model.pushHistory(model.zone()) }
                    model.useDouble = false
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }
                engineButton("64", selected: model.useDouble) {
                    if !model.useDouble, model.image != nil { model.pushHistory(model.zone()) }
                    model.useDouble = true
                    model.requestRender(w: Int(model.viewW), h: Int(model.viewH),
                                        preview: false)
                }
            }
            .help(L10n.tr("tip.prec"))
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
