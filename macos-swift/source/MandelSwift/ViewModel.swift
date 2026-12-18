import AppKit
import Foundation
import MandelCore
import SwiftUI

/// Main state + render orchestration (§5). All mutations on the main actor.
/// Engine selection (SPEC §5.10, §5.2 row 1).
public enum EngineSel: Hashable {
    case cpu, gpu
}

@MainActor final class ViewerModel: ObservableObject {
    // Settings-backed controls
    @Published var maxIterManual = Spec.defaultIter
    @Published var iterAuto = false
    @Published var palette = 0
    @Published var aaIndex = 0
    @Published var useDouble = true
    @Published var engineSel: EngineSel = .cpu
    @Published var gpuInitFailed = false // §4.9: GPU radio disabled after failure
    @Published var gpuChoice = ""
    var metal: MetalEngine?
    @Published var julia = false
    @Published var jcx = Spec.defaultJcx
    @Published var jcy = Spec.defaultJcy
    @Published var language = "auto" // SPEC §5.13 (observed: submenu checkmark)
    @Published var customW = 0 // last custom export width (persisted; 0 = never used)
    @Published var customH = 0 // last custom export height
    @Published private(set) var frameIndex = -1 // screenshot frame guide selection (-1 = off)
    // View (SPEC §2.2: scale = complex WIDTH)
    @Published var centerX = Spec.homeX
    @Published var centerY = Spec.homeY
    @Published var scale = Spec.fullScale
    // Output
    @Published var image: NSImage?
    @Published var status = L10n.tr("st.ready")
    @Published var alertMsg: String?
    let openedAt = Date()
    private(set) var savedWinX = 0, savedWinY = 0, savedWinW = 0, savedWinH = 0
    private(set) var savedMaximized = false
    @Published var backToSetRunning = false

    var history = History()
    /// Window undo manager (system Edit menu): every history push
    /// registers an undo action, so Edit > Undo/Redo and Cmd+Z work
    /// through the standard responder chain too.
    var undoManager: UndoManager?

    func attachUndoManager(_ um: UndoManager?) {
        undoManager = um
        um?.levelsOfUndo = 200
    }
    @Published private(set) var canBack = false
    @Published private(set) var canForward = false
    private var token = 0
    /// Worker-side mirror of `token`: the progress hook runs off-actor and
    /// can only read Sendable state — a stale render sees the mismatch and
    /// stops itself (§1.5 "superseded renders are aborted").
    private let tokenMirror = Locked(0)
    private var lastPreview = Date.distantPast
    private var backTask: Task<Void, Never>?
    var viewW = 800.0
    var viewH = 600.0

    var aa: Int { 1 << aaIndex }
    var effIter: Int { iterAuto ? Spec.autoIter(scale: scale) : Spec.clampIter(maxIterManual) }

    init() {
        let s = Store.load()
        maxIterManual = s.maxIter; iterAuto = s.iterAuto; palette = s.palette
        aaIndex = s.aaIndex; useDouble = !s.single
        julia = s.julia; jcx = s.jcx; jcy = s.jcy
        gpuChoice = s.gpu
        language = s.language
        customW = s.customW; customH = s.customH
        savedWinX = s.winX; savedWinY = s.winY; savedWinW = s.winW; savedWinH = s.winH
        savedMaximized = s.maximized
        L10n.set(s.language) // SPEC §5.13: auto = system language when EFIGS
        AppLog.shared.add("settings loaded")
        if s.engine == "Gpu" {
            selectEngine(.gpu) // checked only if init succeeds (§5.10)
        }
    }

    func saveSettings() {
        var s = AppSettings()
        s.iterAuto = iterAuto; s.maxIter = maxIterManual; s.palette = palette
        s.aaIndex = aaIndex; s.engine = engineSel == .gpu ? "Gpu" : "Cpu"
        s.gpu = gpuChoice; s.single = !useDouble
        s.julia = julia; s.jcx = jcx; s.jcy = jcy
        s.language = language
        s.customW = customW; s.customH = customH
        if let w = NSApp.keyWindow {
            s.winX = Int(w.frame.origin.x); s.winY = Int(w.frame.origin.y)
            s.winW = Int(w.frame.width); s.winH = Int(w.frame.height)
            s.maximized = w.isZoomed
        }
        Store.save(s)
    }

    /// SPEC §5.13: language submenu; applied live (observing UI rebuilds).
    func setLanguage(_ c: String) {
        language = (c == "auto" || L10n.codes.contains(c)) ? c : "auto"
        L10n.set(language)
        saveSettings()
    }

    /// Export size choices shared by the export sheet and the View
    /// screenshot-frame guide. The last entry is the Custom sentinel
    /// (0x0): `frameSize` resolves it to the remembered custom size.
    var exportSizes: [(String, Int, Int)] {
        let screen = NSScreen.main?.frame.size ?? NSSize(width: 16, height: 9)
        let (dw, dh) = Spec.display4K(screenW: screen.width, screenH: screen.height)
        return [(String(format: L10n.tr("ex.current"), dw, dh), dw, dh),
                ("Full HD 1920×1080", 1920, 1080),
                ("2K 2560×1440", 2560, 1440), ("4K 3840×2160", 3840, 2160),
                ("8K 7680×4320", 7680, 4320), ("Double 4K 7680×2160", 7680, 2160),
                ("Motorola Edge 50 Fusion 1080×2400", 1080, 2400),
                ("Motorola Edge 70 Pro 1272×2772", 1272, 2772),
                ("OnePlus 8 Pro 1440×3168", 1440, 3168),
                ("OnePlus 5 1080×1920", 1080, 1920),
                (L10n.tr("ex.custom"), 0, 0)]
    }

    /// Current screenshot-frame size, or nil when off. The Custom entry
    /// resolves to the remembered custom size, else the current view size.
    var frameSize: (Int, Int)? {
        let sizes = exportSizes
        guard sizes.indices.contains(frameIndex) else { return nil }
        let s = sizes[frameIndex]
        if s.1 == 0, s.2 == 0 {
            if Spec.validExportSize(customW), Spec.validExportSize(customH) {
                return (customW, customH)
            }
            return (max(Spec.exportMin, Int(viewW)), max(240, Int(viewH)))
        }
        return (s.1, s.2)
    }

    func setFrame(index: Int) {
        frameIndex = exportSizes.indices.contains(index) ? index : -1
    }

    /// Persist the last custom export size (written immediately so it
    /// survives even if the app is quit during the render).
    func rememberCustomSize(w: Int, h: Int) {
        guard Spec.validExportSize(w), Spec.validExportSize(h) else { return }
        customW = w; customH = h
        saveSettings()
    }

    func zone() -> ViewZone {
        ViewZone(centerX: centerX, centerY: centerY, scale: scale,
                 maxIter: effIter, julia: julia, jcx: jcx, jcy: jcy)
    }

    func pushHistory(_ z: ViewZone) {
        history.push(entry(for: z))
        syncNav()
        undoManager?.registerUndo(withTarget: self) { $0.performUndo() }
    }

    /// NSUndoManager entry points (Edit menu / Cmd+Z): undo navigates
    /// back and registers the redo, and vice versa. Also used by the
    /// View menu items and the key monitor, so all paths stay in sync.
    func performUndo() {
        guard let e = doBack() else { return }
        applyHistoryZone(e)
        undoManager?.registerUndo(withTarget: self) { $0.performRedo() }
    }

    func performRedo() {
        guard let e = doForward() else { return }
        applyHistoryZone(e)
        undoManager?.registerUndo(withTarget: self) { $0.performUndo() }
    }

    func doBack() -> History.Entry? {
        let r = history.goBack(from: entry(for: zone()))
        syncNav()
        return r
    }

    func doForward() -> History.Entry? {
        let r = history.goForward(from: entry(for: zone()))
        syncNav()
        return r
    }

    /// History entry for a zone, capturing the currently displayed
    /// image (compressed PNG + engine label) for undo/redo restore.
    private func entry(for z: ViewZone) -> History.Entry {
        var png: Data?
        if let img = image, let tiff = img.tiffRepresentation,
           let rep = NSBitmapImageRep(data: tiff) {
            png = rep.representation(using: .png, properties: [:])
        }
        return History.Entry(zone: z, png: png, label: engineLabel())
    }

    /// Apply a history entry: restore its image snapshot when present
    /// (instant, engine-comparable), else re-render (§5.8).
    func applyHistoryZone(_ e: History.Entry) {
        let z = e.zone
        centerX = z.centerX; centerY = z.centerY; scale = z.scale
        maxIterManual = Spec.clampIter(z.maxIter); iterAuto = false
        julia = z.julia; jcx = z.jcx; jcy = z.jcy
        if let png = e.png, let img = NSImage(data: png) {
            token += 1; tokenMirror.value = token
            image = img
            status = statusText(w: Int(viewW), h: Int(viewH), auto: iterAuto, preview: false)
                + " · \(e.label)"
        } else {
            requestRender(w: Int(viewW), h: Int(viewH), preview: false)
        }
    }

    private func syncNav() {
        canBack = history.canBack
        canForward = history.canForward
    }

    // MARK: - Engine selection (§5.10)

    /// GPU selected only if init succeeds; else revert to CPU with a reason.
    func selectEngine(_ e: EngineSel) {
        if e == .gpu {
            let eng = metal ?? MetalEngine()
            if eng.tryInitialize(deviceName: gpuChoice.isEmpty ? nil : gpuChoice) {
                metal = eng
                // Snapshot the outgoing (CPU) render so Undo restores it
                // for cross-engine comparison (§5.8).
                if engineSel != .gpu, image != nil { pushHistory(zone()) }
                engineSel = .gpu
                gpuInitFailed = false
                status = String(format: L10n.tr("st.gpuready"),
                                          eng.deviceShortName)
            } else {
                metal = nil
                engineSel = .cpu
                gpuInitFailed = true
                let want = gpuChoice.isEmpty ? L10n.tr("tb.autochoice") : gpuChoice
                status = String(format: L10n.tr("st.gpuno"), want, eng.lastError)
                AppLog.shared.add("GPU init failed: \(eng.lastError)")
            }
        } else {
            if engineSel == .gpu, image != nil { pushHistory(zone()) }
            engineSel = .cpu
        }
        syncNav()
        requestRender(w: Int(viewW), h: Int(viewH), preview: false)
    }

    func selectDevice(_ name: String) {
        gpuChoice = name
        if engineSel == .gpu { selectEngine(.gpu) } // re-init or fall back
    }

    func activeMetal() -> MetalEngine? {
        engineSel == .gpu ? metal : nil
    }

    /// Render on the active engine. fellBack=true means the GPU failed and
    /// the CPU result was returned instead (§4.9).
    nonisolated static func renderOn(_ eng: MetalEngine?,
                                     _ p: RenderParams,
                                     progress: ((Int) -> Bool)? = nil) -> (px: [UInt8]?, fellBack: Bool) {
        if let eng {
            if let px = eng.render(p) { return (px, false) }
            return (Fractal.render(p, progress: progress), true)
        }
        return (Fractal.render(p, progress: progress), false)
    }

    /// Status percent tracker for CPU renders: "base N%" hops to the main
    /// actor; stale tokens ignored so superseded renders never touch the
    /// status (§5.4). GPU renders have no per-row progress and keep `base`.
    nonisolated func progressHook(base: String, t: Int, total: Int) -> (Int) -> Bool {
        let lastPct = Locked(-1)
        return { done in
            let pct = done * 100 / max(1, total)
            if pct != lastPct.value {
                lastPct.value = pct
                Task { @MainActor in
                    guard t == self.token else { return }
                    self.status = "\(base) \(pct)%"
                }
            }
            // Abort superseded renders instead of burning cores on them.
            return t == self.tokenMirror.value
        }
    }

    func engineLabel() -> String {
        if engineSel == .gpu, let m = metal {
            if useDouble { return L10n.tr("m.gpu") + "-double \(m.deviceShortName)" }
            return L10n.tr("m.gpu") + "-float \(m.deviceShortName)"
                + (MetalEngine.wantsDouble(scale: scale) ? " " + L10n.tr("st.beyond") : "")
        }
        return L10n.tr("m.cpu") + "-" + (useDouble ? "double" : "float")
    }

    func apply(_ z: ViewZone, push: Bool) {
        if push { pushHistory(zone()) }
        centerX = z.centerX; centerY = z.centerY; scale = z.scale
        maxIterManual = Spec.clampIter(z.maxIter); iterAuto = false
        julia = z.julia; jcx = z.jcx; jcy = z.jcy
        requestRender(w: Int(viewW), h: Int(viewH), preview: false)
    }

    // MARK: - Render pipeline (§3.1, §5.10)

    func requestRender(w: Int, h: Int, preview: Bool) {
        viewW = Double(max(1, w)); viewH = Double(max(1, h))
        if preview {
            if Date().timeIntervalSince(lastPreview) * 1000 < Double(Spec.previewThrottleMs) {
                return // §5.5 throttle
            }
            lastPreview = Date()
        }
        token += 1
        let t = token
        tokenMirror.value = t
        let rw = max(1, preview ? w / 2 : w)
        let rh = max(1, preview ? h / 2 : h)
        let params = RenderParams(width: rw, height: rh, centerX: centerX,
                                  centerY: centerY, scale: scale,
                                  maxIter: effIter, palette: palette,
                                  aa: preview ? 1 : aa, useDouble: useDouble,
                                  julia: julia, jcx: jcx, jcy: jcy)
        let auto = iterAuto
        let eng = activeMetal()
        let base = String(format: L10n.tr("st.computing"),
                          preview ? L10n.tr("st.preview") + " " : "",
                          rw, rh, params.maxIter)
        status = base
        Task.detached(priority: .userInitiated) {
            let hook = self.progressHook(base: base, t: t, total: rh)
            let (px, fellBack) = Self.renderOn(eng, params, progress: hook)
            await MainActor.run {
                guard t == self.token, let px, !px.isEmpty else { return }
                if let cg = Png.cgImage(rgba: px, width: rw, height: rh) {
                    self.image = NSImage(cgImage: cg,
                                         size: NSSize(width: rw, height: rh))
                }
                self.status = (fellBack ? L10n.tr("m.gpufallback") + " — " : "")
                    + self.statusText(w: rw, h: rh, auto: auto, preview: preview)
            }
        }
    }

    // MARK: - Status (§5.4, CPU form)

    static func sign6(_ v: Double) -> String {
        String(format: v < 0 ? "%.6f" : "+%.6f", v)
    }

    func statusText(w: Int, h: Int, auto: Bool, preview: Bool) -> String {
        var s = "\(L10n.tr("st.center")) \(Self.sign6(centerX)) \(Self.sign6(centerY))i"
        s += String(format: " | \(L10n.tr("st.width")) %.2E", scale)
        s += " | \(L10n.tr("st.iter")) \(effIter)"
            + (auto ? " (\(L10n.tr("st.auto")))" : "")
        s += " | \(Palette.names[palette])"
        if aa > 1 { s += " AA\(aa)x" }
        s += " | \(L10n.tr("st.engine")) " + engineLabel()
        if julia { s += " " + String(format: L10n.tr("st.julia"), jcx, jcy) }
        if preview { s += " (\(L10n.tr("st.preview")))" }
        return s
    }

    // MARK: - Navigation (§5.5–§5.8, §5.11)

    func complexAt(topPoint: CGPoint, size: CGSize) -> (Double, Double) {
        let px = centerX + (topPoint.x / size.width - 0.5) * scale
        let aspect = size.height / size.width
        let py = centerY + (topPoint.y / size.height - 0.5) * scale * aspect
        return (px, py)
    }

    func zoom(at p: (Double, Double), factor: Double, push: Bool = true) {
        if push { pushHistory(zone()) }
        centerX = p.0 + (centerX - p.0) * factor
        centerY = p.1 + (centerY - p.1) * factor
        scale *= factor
    }

    func panBy(topDelta: CGSize) {
        let step = scale / viewW
        centerX -= topDelta.width * step
        centerY -= topDelta.height * step
    }

    /// Instant drag feedback (v7.9.0 parity with windows-c): shift the
    /// current full-size frame by the mouse delta so the view follows the
    /// cursor immediately; exposed strips stay black until the throttled
    /// preview refines them. dx/dyTop are screen deltas (dyTop down-positive).
    func shiftCurrentImage(dx: Double, dyTop: Double) {
        guard let cur = image, Int(cur.size.width) == Int(viewW),
              Int(cur.size.height) == Int(viewH),
              dx != 0 || dyTop != 0 else { return }
        let shifted = NSImage(size: cur.size)
        shifted.lockFocus()
        NSColor.black.setFill()
        NSRect(origin: .zero, size: cur.size).fill()
        cur.draw(at: NSPoint(x: dx, y: -dyTop), from: .zero,
                 operation: .sourceOver, fraction: 1)
        shifted.unlockFocus()
        image = shifted
    }

    func reset() {
        pushHistory(zone())
        centerX = Spec.homeX; centerY = Spec.homeY; scale = Spec.fullScale
        if julia { jcx = Spec.defaultJcx; jcy = Spec.defaultJcy }
    }

    /// Arrow pan in fractions of the view (§5.6: 1/10, Shift 1/100).
    func arrow(dx: Double, dy: Double) {
        pushHistory(zone())
        centerX += dx * scale
        centerY += dy * scale
    }

    /// One-shot WYSIWYG framing: resize the window so the view aspect
    /// matches the current screen — exactly what export preset 0 (§6.2)
    /// will contain, just with fewer pixels.
    func matchScreenAspect() {
        guard let win = NSApp.keyWindow,
              let screen = win.screen ?? NSScreen.main else { return }
        let sa = screen.frame.size
        guard sa.width > 0, sa.height > 0 else { return }
        let content = win.contentLayoutRect
        let chrome = win.frame.height - content.height
        var cw = content.width
        var ch = cw * sa.height / sa.width
        let maxW = screen.visibleFrame.width * 0.95
        let maxH = screen.visibleFrame.height * 0.9
        if ch > maxH { ch = maxH; cw = ch * sa.width / sa.height }
        if cw > maxW { cw = maxW; ch = cw * sa.height / sa.width }
        var f = win.frame
        f.size = NSSize(width: max(400, cw), height: max(200, ch + chrome))
        win.setFrame(f, display: true, animate: true)
    }

    func backToSet() {
        if Spec.fullScale / scale < 2.0 {
            status = L10n.tr("st.alreadyfull")
            return
        }
        backTask?.cancel()
        backToSetRunning = true
        backTask = Task { @MainActor in
            let savedAA = aaIndex
            aaIndex = 0 // forced 1x during animation (§5.11)
            let w = max(1, Int(viewW) / 2), h = max(1, Int(viewH) / 2)
            for (i, f) in Video.frames(fromScale: scale, fromX: centerX, fromY: centerY,
                                       count: Spec.backFrames).enumerated() {
                if Task.isCancelled { break }
                scale = f.scale; centerX = f.centerX; centerY = f.centerY
                status = String(format: L10n.tr("st.backprog"), i + 1, Spec.backFrames)
                // Render off-main: a deep-zoom frame must not freeze Esc.
                let p = RenderParams(width: w, height: h, centerX: f.centerX,
                                     centerY: f.centerY, scale: f.scale,
                                     maxIter: effIter, palette: palette, aa: 1,
                                     useDouble: useDouble, julia: julia,
                                     jcx: jcx, jcy: jcy)
                let eng = activeMetal()
                let (px, _) = await Task.detached(priority: .userInitiated) {
                    Self.renderOn(eng, p)
                }.value
                if Task.isCancelled { break }
                if let px = px,
                   let cg = Png.cgImage(rgba: px, width: w, height: h) {
                    image = NSImage(cgImage: cg, size: NSSize(width: w, height: h))
                }
                try? await Task.sleep(nanoseconds: 33_000_000)
            }
            // Keep the user's change if AA was touched mid-animation.
            if aaIndex == 0 { aaIndex = savedAA }
            if Task.isCancelled {
                status = L10n.tr("st.backcancel")
            } else {
                status = statusText(w: Int(viewW), h: Int(viewH),
                                    auto: iterAuto, preview: false)
            }
            backToSetRunning = false
            requestRender(w: Int(viewW), h: Int(viewH), preview: false)
        }
    }

    func cancelBackToSet() { stopBackToSet() }

    func stopBackToSet() { backTask?.cancel(); backTask = nil; backToSetRunning = false }

    // MARK: - Zones / favorites / PNG (§5.7, §5.9)

    func saveZone() {
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.json]
        panel.nameFieldStringValue = "zone.json"
        if panel.runModal() == .OK, let url = panel.url {
            do { try Store.writeZone(zone(), to: url) }
            catch {
                status = String(format: L10n.tr("st.savezonefail"),
                                 error.localizedDescription)
                alertMsg = status
            }
        }
    }

    func loadZone() {
        let panel = NSOpenPanel()
        panel.allowedContentTypes = [.json]
        if panel.runModal() == .OK, let url = panel.url {
            do {
                let z = try Store.readZone(from: url)
                if let reason = z.validated() {
                    status = String(format: L10n.tr("st.loadzonefail"), reason)
                    alertMsg = status
                } else {
                    apply(z, push: true)
                }
            } catch {
                status = String(format: L10n.tr("st.loadzonefail"),
                                 error.localizedDescription)
                alertMsg = status
            }
        }
    }

    func saveFavorite() {
        do {
            try FileManager.default.createDirectory(at: Store.zoneDir,
                                                    withIntermediateDirectories: true)
        } catch {
            status = String(format: L10n.tr("st.favfail"), error.localizedDescription)
            alertMsg = status
            return
        }
        let panel = NSSavePanel()
        panel.directoryURL = Store.zoneDir
        panel.allowedContentTypes = [.json]
        panel.nameFieldStringValue = "favorite.json"
        if panel.runModal() == .OK, let url = panel.url {
            // Must stay inside the zone folder (§5.9): standardized + trailing
            // separator, so `zone-evil/…` no longer passes the prefix test.
            guard url.standardizedFileURL.path.hasPrefix(
                Store.zoneDir.standardizedFileURL.path + "/") else {
                status = L10n.tr("st.favinside")
                alertMsg = status
                return
            }
            do { try Store.writeZone(zone(), to: url) }
            catch {
                status = String(format: L10n.tr("st.favfail"), error.localizedDescription)
                alertMsg = status
            }
        }
    }

    func savePNG() {
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.png]
        panel.nameFieldStringValue = Spec.shotName(w: Int(viewW), h: Int(viewH), aa: aa)
        guard panel.runModal() == .OK, let url = panel.url else { return }
        // Capture the currently displayed frame first (§5.7); re-render
        // at full quality only when nothing is on screen yet.
        if let img = image, let tiff = img.tiffRepresentation,
           let rep = NSBitmapImageRep(data: tiff),
           let png = rep.representation(using: .png, properties: [:]) {
            let ok = (try? png.write(to: url)) != nil
            status = ok ? String(format: L10n.tr("st.saved"), url.lastPathComponent)
                : L10n.tr("m.savepngfail")
            if !ok { alertMsg = status }
            return
        }
        let p = RenderParams(width: Int(viewW), height: Int(viewH),
                             centerX: centerX, centerY: centerY, scale: scale,
                             maxIter: effIter, palette: palette, aa: aa,
                             useDouble: useDouble, julia: julia,
                             jcx: jcx, jcy: jcy)
        let eng = activeMetal()
        Task.detached(priority: .userInitiated) {
            let (px, fellBack) = Self.renderOn(eng, p)
            guard let px = px else { return }
            let ok = Png.write(rgba: px, width: p.width, height: p.height, to: url)
            await MainActor.run {
                self.status = ok ? String(format: L10n.tr("st.saved"),
                                           url.lastPathComponent)
                    + (fellBack ? " (\(L10n.tr("m.cpu")) \(L10n.tr("st.fallback")))" : "")
                    : L10n.tr("m.savepngfail")
            }
        }
    }
}
