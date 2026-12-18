import AppKit
import MandelCore
import SwiftUI

// MARK: - Export (§6.2)

struct ExportSheet: View {
    @ObservedObject var model: ViewerModel
    @Environment(\.dismiss) private var dismiss
    @State private var preset = 0 // Generate→Screenshot opens at Screen Proportions (§6.2)
    @State private var customW = "3840"
    @State private var customH = "2160"
    @State private var seedingCustom = false
    @State private var seededCustom = false
    @State private var aaSel = 0 // 0 = As view, 1..4 = 1x..8x
    @State private var useDouble = true
    @State private var progress = ""
    @State private var working = false
    @State private var cancel = Locked(false)

    /// Shared with the View screenshot-frame guide (`model.exportSizes`):
    /// preset 0 is 4K at the live screen aspect, the last entry is Custom.
    var presets: [(String, Int, Int)] { model.exportSizes }

    var customPreset: Int { presets.count - 1 }

    // The W/H fields always show the resolved size: with a fixed preset
    // they display (and are overridden by) that preset's dimensions;
    // typing switches to Custom and edits the underlying custom values.
    private var customWBinding: Binding<String> {
        Binding(get: { preset == customPreset ? customW : String(presets[preset].1) },
                set: { customW = $0 })
    }

    private var customHBinding: Binding<String> {
        Binding(get: { preset == customPreset ? customH : String(presets[preset].2) },
                set: { customH = $0 })
    }

    var size: (Int, Int)? {
        if preset == customPreset {
            guard let w = Int(customW), let h = Int(customH),
                  (Spec.exportMin ... Spec.exportMax).contains(w),
                  (Spec.exportMin ... Spec.exportMax).contains(h)
            else { return nil }
            return (w, h)
        }
        return (presets[preset].1, presets[preset].2)
    }

    var aa: Int { aaSel == 0 ? model.aa : 1 << (aaSel - 1) }

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Picker(L10n.tr("ex.size"), selection: $preset) {
                ForEach(0 ..< presets.count, id: \.self) { i in
                    Text(presets[i].0).tag(i)
                }
            }
            HStack {
                TextField("W", text: customWBinding).frame(width: 80)
                Text("×")
                TextField("H", text: customHBinding).frame(width: 80)
            }
            .onChange(of: customW) { _, _ in if !seedingCustom, preset != customPreset { preset = customPreset } }
            .onChange(of: customH) { _, _ in if !seedingCustom, preset != customPreset { preset = customPreset } }
            if size == nil {
                Text(L10n.tr("ex.custommsg"))
                    .foregroundStyle(.red).font(.caption)
            }
            Picker(L10n.tr("ex.aa"), selection: $aaSel) {
                Text(L10n.tr("ex.asview")).tag(0); Text("1x").tag(1)
                Text("2x").tag(2); Text("4x").tag(3); Text("8x").tag(4)
            }
            Picker(L10n.tr("ex.precision"), selection: $useDouble) {
                Text("32").tag(false); Text("64").tag(true)
            }.pickerStyle(.segmented)
            .disabled(model.engineSel == .gpu && !(model.metal?.dsAvailable ?? false))
            Text(String(format: L10n.tr("ex.info"), model.engineLabel(),
                      model.julia ? String(format: L10n.tr("st.julia"), model.jcx, model.jcy) : "Mandelbrot",
                      Palette.names[model.palette], model.effIter))
                .font(.caption).foregroundStyle(.secondary)
            if let (w, h) = size {
                Text(String(format: L10n.tr("ex.samples"),
                            w, h, Double(w * h) / 1e6, aa,
                            Double(w * aa * h * aa) / 1e6))
                    .font(.caption).foregroundStyle(.secondary)
            }
            if !progress.isEmpty { Text(progress).font(.caption) }
            HStack {
                Spacer()
                Button(L10n.tr("d.cancel")) {
                    if working { cancel.value = true } else { dismiss() }
                }.keyboardShortcut(.cancelAction)
                Button(L10n.tr("d.render")) { start() }.disabled(size == nil || working)
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding()
        .frame(width: 420)
        .onAppear { seedCustomFields(); useDouble = model.useDouble }
    }

    /// Prefill the custom boxes from the remembered size (settings),
    /// without the seeding assignments counting as user typing.
    private func seedCustomFields() {
        guard !seededCustom else { return }
        seededCustom = true
        guard Spec.validExportSize(model.customW), Spec.validExportSize(model.customH) else { return }
        seedingCustom = true
        customW = String(model.customW)
        customH = String(model.customH)
        seedingCustom = false
    }

    private func start() {
        guard let (w, h) = size else { return }
        if preset == customPreset { model.rememberCustomSize(w: w, h: h) }
        working = true
        let base = String(format: L10n.tr("ex.rendering"), w, h, aa)
        progress = base
        let z = model.zone()
        let pal = model.palette, k = aa, it = model.effIter
        let dbl = useDouble
        let eng = model.activeMetal()
        let flag = cancel
        flag.value = false
        let fb = Locked(false)
        let t = Spec.tile
        let totalTiles = max(1, ((w + t - 1) / t) * ((h + t - 1) / t))
        Task.detached(priority: .userInitiated) {
            var big = [UInt8](repeating: 0, count: w * h * 4)
            var doneTiles = 0
            outer: for ty in stride(from: 0, to: h, by: t) {
                for tx in stride(from: 0, to: w, by: t) {
                    if flag.value { break outer }
                    let tw = min(t, w - tx), th = min(t, h - ty)
                    let p = RenderParams(width: tw, height: th, centerX: z.centerX,
                                         centerY: z.centerY, scale: z.scale,
                                         maxIter: it, palette: pal, aa: k,
                                         useDouble: dbl, julia: z.julia,
                                         jcx: z.jcx, jcy: z.jcy,
                                         offsetX: tx, offsetY: ty,
                                         fullWidth: w, fullHeight: h)
                    let (tile, fellBack) = ViewerModel.renderOn(eng, p)
                    if fellBack { fb.value = true }
                    guard let tile = tile else { break outer }
                    for row in 0 ..< th {
                        let src = row * tw * 4
                        let dst = ((ty + row) * w + tx) * 4
                        big.replaceSubrange(dst ..< dst + tw * 4,
                                            with: tile[src ..< src + tw * 4])
                    }
                    doneTiles += 1
                    let pct = doneTiles * 100 / totalTiles
                    await MainActor.run { progress = "\(base) \(pct)%" }
                }
            }
            let result = big
            let note = fb.value ? L10n.tr("m.gpufallback") : ""
            await MainActor.run {
                working = false
                if flag.value {
                    progress = L10n.tr("ex.cancelled")
                    return
                }
                let panel = NSSavePanel()
                panel.allowedContentTypes = [.png]
                panel.nameFieldStringValue = Spec.shotName(w: w, h: h, aa: k)
                if panel.runModal() == .OK, let url = panel.url {
                    if Png.write(rgba: result, width: w, height: h, to: url) {
                        dismiss() // saved: the sheet has done its job
                    } else {
                        progress = note + L10n.tr("ex.savefail")
                    }
                } else {
                    progress = note
                }
            }
        }
    }
}

// MARK: - Video (§6.3)

struct VideoSheet: View {
    @ObservedObject var model: ViewerModel
    @Environment(\.dismiss) private var dismiss
    @State private var frameIdx = 1 // 120
    @State private var fpsIdx = 1 // 30
    @State private var aaSel = 0
    @State private var useDouble = true
    @State private var progress = ""
    @State private var working = false
    @State private var keptDir: URL?
    @State private var cancel = Locked(false)

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Picker(L10n.tr("vi.frames"), selection: $frameIdx) {
                ForEach(0 ..< Spec.videoFrames.count, id: \.self) { i in
                    Text("\(Spec.videoFrames[i])").tag(i)
                }
            }
            Picker(L10n.tr("vi.fps"), selection: $fpsIdx) {
                ForEach(0 ..< Spec.videoFps.count, id: \.self) { i in
                    Text("\(Spec.videoFps[i])").tag(i)
                }
            }
            Picker(L10n.tr("ex.aa"), selection: $aaSel) {
                Text(L10n.tr("ex.asview")).tag(0); Text("1x").tag(1)
                Text("2x").tag(2); Text("4x").tag(3); Text("8x").tag(4)
            }
            Picker(L10n.tr("ex.precision"), selection: $useDouble) {
                Text("32").tag(false); Text("64").tag(true)
            }.pickerStyle(.segmented)
            .disabled(model.engineSel == .gpu && !(model.metal?.dsAvailable ?? false))
            Text(String(format: L10n.tr("vi.info"), model.engineLabel(),
                        model.julia ? String(format: L10n.tr("st.julia"), model.jcx, model.jcy) : "Mandelbrot",
                        max(Spec.exportMin, Int(model.viewW)), max(240, Int(model.viewH)),
                        aaSel == 0 ? model.aa : 1 << (aaSel - 1)))
                .font(.caption).foregroundStyle(.secondary)
            if !progress.isEmpty { Text(progress).font(.caption) }
            if let keptDir {
                Button(L10n.tr("vi.keep")) {
                    NSWorkspace.shared.activateFileViewerSelecting([keptDir])
                }
            }
            HStack {
                Spacer()
                Button(L10n.tr("vi.cancel")) {
                    if working { cancel.value = true } else { dismiss() }
                }.keyboardShortcut(.cancelAction)
                Button(L10n.tr("vi.start")) { start() }.disabled(working)
                    .keyboardShortcut(.defaultAction)
            }
        }
        .padding()
        .frame(width: 400)
        .onAppear { useDouble = model.useDouble }
    }

    private func start() {
        let n = Spec.videoFrames[frameIdx], fps = Spec.videoFps[fpsIdx]
        if Spec.fullScale / model.scale < 2.0 {
            progress = L10n.tr("vi.alreadyfull")
            return
        }
        let w = max(Spec.exportMin, Int(model.viewW))
        let h = max(240, Int(model.viewH))
        let k = aaSel == 0 ? model.aa : 1 << (aaSel - 1)
        let z = model.zone()
        let pal = model.palette
        let dbl = useDouble
        let eng = model.activeMetal()
        let hasFfmpeg = Video.findFFmpeg() != nil
        var outURL: URL?
        if hasFfmpeg {
            let panel = NSSavePanel()
            panel.allowedContentTypes = [.mpeg4Movie]
            panel.nameFieldStringValue = Spec.zoomMovieName
            guard panel.runModal() == .OK, let url = panel.url else { return }
            outURL = url
        }
        let dir = Spec.videoTempDir()
        try? FileManager.default.createDirectory(at: dir, withIntermediateDirectories: true)
        working = true
        keptDir = nil
        let flag = cancel
        flag.value = false
        Task.detached(priority: .userInitiated) {
            let frames = Video.frames(fromScale: z.scale, fromX: z.centerX,
                                      fromY: z.centerY, count: n)
            var ok = true
            for (i, f) in frames.enumerated() {
                if flag.value { ok = false; break }
                await MainActor.run {
                    progress = String(format: L10n.tr("vi.frame"), i + 1, n)
                }
                let p = RenderParams(width: w, height: h, centerX: f.centerX,
                                     centerY: f.centerY, scale: f.scale,
                                     maxIter: f.maxIter, palette: pal, aa: k,
                                     useDouble: dbl, julia: z.julia,
                                     jcx: z.jcx, jcy: z.jcy)
                let (fr, _) = ViewerModel.renderOn(eng, p)
                if let px = fr {
                    let url = dir.appendingPathComponent(String(format: "f%04d.png", i))
                    ok = Png.write(rgba: px, width: w, height: h, to: url) && ok
                } else { ok = false; break }
            }
            let err: String? = if flag.value {
                "cancelled"
            } else if !ok {
                "render failed"
            } else if ok, let outURL, hasFfmpeg {
                Video.encode(framesDir: dir, fps: fps, count: n,
                             out: outURL, cancel: flag)
            } else {
                nil
            }
            let remove = hasFfmpeg && err == nil // keep PNGs when ffmpeg absent OR render failed (§6.3)
            if remove { try? FileManager.default.removeItem(at: dir) }
            await MainActor.run {
                working = false
                if let err {
                    progress = hasFfmpeg
                        ? String(format: L10n.tr("vi.failed"), err)
                        : L10n.tr("ex.cancelled")
                } else if hasFfmpeg {
                    progress = String(format: L10n.tr("st.saved"),
                                       outURL?.lastPathComponent ?? "")
                } else {
                    progress = L10n.tr("vi.noffmpeg")
                    keptDir = dir
                }
            }
        }
    }
}

// MARK: - Benchmark (§6.1)

struct BenchmarkSheet: View {
    @ObservedObject var model: ViewerModel
    @Environment(\.dismiss) private var dismiss
    @State private var preview: NSImage?
    @State private var progress = L10n.tr("be.starting")
    @State private var result = ""
    @State private var detail = ""
    @State private var runs: [(frames: Int, seconds: Double)] = []
    @State private var running = true
    @State private var cancel = Locked(false)

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text(String(format: L10n.tr("be.info"), model.engineSel == .gpu
                ? L10n.tr("m.gpu") + " " + (model.useDouble ? "64-bit" : "32-bit")
                : L10n.tr("m.cpu") + " " + (model.useDouble ? "64-bit" : "32-bit")))
                .font(.caption).foregroundStyle(.secondary)
            HStack {
                if let preview {
                    Image(nsImage: preview).resizable()
                        .frame(width: 320, height: 180)
                }
                VStack(alignment: .leading) {
                    Text(progress).font(.body)
                    if !result.isEmpty {
                        Text(result).font(.title2)
                        Text(detail).font(.caption).foregroundStyle(.secondary)
                    }
                    Spacer()
                }
            }
            chart
            HStack {
                Spacer()
                // Single Start/Cancel button, always visible (windows-c
                // pattern): Start when idle, Cancel while running.
                Button(running ? L10n.tr("d.cancel") : L10n.tr("be.start")) {
                    if running { cancel.value = true } else { start() }
                }
                Button(L10n.tr("be.csv")) { exportCSV() }.disabled(runs.isEmpty)
                Button(L10n.tr("d.close")) { dismiss() }.disabled(running)
            }
        }
        .padding()
        .frame(width: 640)
        .onKeyPress(.escape) {
            if running { cancel.value = true } else { dismiss() }
            return .handled
        }
        .onAppear { start() }
    }

    private var chart: some View {
        // Risultato + windows-c reference bars, sorted desc (§6.1).
        Canvas { ctx, size in
            var entries: [(label: String, value: Double, color: Color)] =
                Benchmark.referenceBars.map {
                    ($0.label, $0.value, barColor($0.kind))
                }
            if let last = runs.last {
                let mpix = Double(last.frames * Benchmark.samples) / last.seconds / 1e6
                entries.append((L10n.tr("be.result"), mpix, barColor(.current)))
            }
            entries.sort { $0.value > $1.value }
            guard !entries.isEmpty else { return }
            let top = entries[0].value * 1.15
            let L: Double = 180, R: Double = 64, T: Double = 24
            let plotW = max(1, size.width - L - R)
            let rowH = 22.0
            ctx.draw(Text(L10n.tr("be.chart")).font(.headline),
                     at: CGPoint(x: L, y: 11), anchor: .leading)
            for (i, e) in entries.enumerated() {
                let midY = T + Double(i) * rowH + rowH / 2
                let bw = max(1, plotW * e.value / top)
                let bh = min(22.0, rowH * 0.62)
                ctx.fill(Path(CGRect(x: L, y: midY - bh / 2, width: bw, height: bh)),
                         with: .color(e.color))
                ctx.draw(Text(e.label).font(.caption),
                         at: CGPoint(x: L - 6, y: midY), anchor: .trailing)
                let vtxt = Text(fmtMPix(e.value)).font(.caption)
                if L + bw + 52 > size.width - 4 {
                    ctx.draw(vtxt.foregroundStyle(.white),
                             at: CGPoint(x: L + bw - 4, y: midY), anchor: .trailing)
                } else {
                    ctx.draw(vtxt, at: CGPoint(x: L + bw + 4, y: midY),
                             anchor: .leading)
                }
            }
            // two gridlines at 1/3 and 2/3 of max (§6.1)
            var grid = Path()
            let bottom = T + Double(entries.count) * rowH
            for f in [1.0 / 3, 2.0 / 3] {
                let gx = L + plotW * f
                grid.move(to: CGPoint(x: gx, y: T))
                grid.addLine(to: CGPoint(x: gx, y: bottom))
            }
            ctx.stroke(grid, with: .color(.gray.opacity(0.4)), lineWidth: 1)
            ctx.draw(Text("0").font(.caption),
                     at: CGPoint(x: L, y: bottom + 8), anchor: .leading)
            ctx.draw(Text(fmtMPix(top)).font(.caption),
                     at: CGPoint(x: L + plotW, y: bottom + 8), anchor: .trailing)
        }
        .frame(height: 24 + 10 * 22 + 20)
    }

    private func fmtMPix(_ v: Double) -> String {
        v == v.rounded() ? String(format: "%.0f", v) : String(format: "%.1f", v)
    }

    private func barColor(_ kind: Benchmark.BarKind) -> Color {
        switch kind {
        case .current: return Color(red: 36 / 255, green: 113 / 255, blue: 163 / 255)
        case .cuda: return Color(red: 226 / 255, green: 126 / 255, blue: 34 / 255)
        case .dx: return Color(red: 74 / 255, green: 143 / 255, blue: 87 / 255)
        case .cpu: return Color(red: 112 / 255, green: 128 / 255, blue: 144 / 255)
        }
    }

    private func start() {
        running = true
        result = ""; detail = ""
        progress = L10n.tr("be.starting")
        let eng = model.activeMetal()
        let p = RenderParams(width: 320, height: 180,
                             centerX: Benchmark.centerX, centerY: Benchmark.centerY,
                             scale: Benchmark.scale, maxIter: Benchmark.maxIter,
                             palette: 0, aa: 1, useDouble: model.useDouble)
        if let px = (eng != nil ? eng?.render(p) : Fractal.render(p)),
           let cg = Png.cgImage(rgba: px, width: 320, height: 180) {
            preview = NSImage(cgImage: cg, size: NSSize(width: 320, height: 180))
        }
        let dbl = model.useDouble
        let flag = cancel
        flag.value = false
        let lastTick = Locked(Date())
        let report: (Double, Int) -> Bool = { el, frames in
            if flag.value { return false }
            let now = Date()
            if now.timeIntervalSince(lastTick.value) >= 1.0 {
                lastTick.value = now
                let rate = Double(frames * Benchmark.samples) / max(el, 0.2)
                let pct = min(100, Int(el / Benchmark.budget * 100))
                Task { @MainActor in
                    progress = "\(pct)%  |  \(Benchmark.formatRate(rate))"
                }
            }
            return true
        }
        Task.detached(priority: .userInitiated) {
            let out: (frames: Int, seconds: Double)? = if let eng {
                eng.bench(maxIter: Benchmark.maxIter, useDouble: dbl, tick: report, isCancelled: { flag.value })
                    .map { ($0.frames, $0.seconds) }
            } else {
                Benchmark.run(useDouble: dbl, tick: report).map { ($0.frames, $0.seconds) }
            }
            guard let r = out else {
                await MainActor.run {
                    running = false
                    progress = flag.value || eng == nil
                        ? L10n.tr("be.cancelled") : L10n.tr("be.failed")
                    AppLog.shared.add("Benchmark \(eng != nil ? "GPU" : "CPU"): \(progress)")
                }
                return
            }
            let dev = eng?.deviceShortName ?? Diagnostics.cpuName()
            await MainActor.run {
                running = false
                let mpix = Double(r.frames * Benchmark.samples) / r.seconds / 1e6
                runs.append((r.frames, r.seconds))
                result = String(format: L10n.tr("be.mpix"), mpix)
                detail = String(format: L10n.tr("be.detail"),
                                r.frames, Double(r.frames) / r.seconds, r.seconds, dev)
                progress = L10n.tr("be.done")
            }
        }
    }

    private func exportCSV() {
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.commaSeparatedText]
        panel.nameFieldStringValue = "benchmark.csv"
        guard panel.runModal() == .OK, let url = panel.url else { return }
        let isGPU = model.engineSel == .gpu
        let dev = isGPU ? (model.metal?.deviceShortName ?? "GPU") : Diagnostics.cpuName()
        let prec = model.useDouble ? "64-bit" : "32-bit"
        for (i, run) in runs.enumerated() {
            let mpix = Double(run.frames * Benchmark.samples) / run.seconds / 1e6
            try? Benchmark.csvAppend(to: url, engine: isGPU ? "GPU" : "CPU",
                                     device: dev, precision: prec,
                                     run: i + 1, frames: run.frames,
                                     seconds: run.seconds, mpixelS: mpix)
        }
    }
}

// MARK: - Log / diagnostics (§6.4, CPU-only adaptation)

struct LogSheet: View {
    @ObservedObject var model: ViewerModel
    @Environment(\.dismiss) private var dismiss

    var text: String {
        let m = model.metal
        var s = "Mandelbrot Set Viewer   v\(AppVersion.full)\n"
        s += "\(Diagnostics.osString())   Swift (no .NET runtime)\n"
        s += "opened: " + DateFormatter.localizedString(
            from: model.openedAt, dateStyle: .short, timeStyle: .medium) + "\n\n"
        s += L10n.tr("lg.engine", model.engineSel == .gpu
            ? L10n.tr("m.gpu") : L10n.tr("m.cpu")) + "\n\n"
        s += L10n.tr("lg.gpu") + "\n"
        if let m {
            s += String(format: L10n.tr("lg.ready"), m.deviceName, m.details) + "\n"
        } else {
            s += L10n.tr("lg.notinit") + "\n"
        }
        s += "\n" + L10n.tr("lg.gpusel") + "\ndevice=" +
            (model.gpuChoice.isEmpty ? L10n.tr("tb.autochoice") : model.gpuChoice) + " " +
            "precision=\(model.useDouble ? "64" : "32")\n\n"
        let cur = Store.load()
        s += L10n.tr("lg.saved") + "\nengine=\(cur.engine) gpu=\(cur.gpu.isEmpty ? L10n.tr("tb.autochoice") : cur.gpu) palette=\(cur.palette) " +
            "aa=\(cur.aaIndex) iter=\(cur.maxIter)\(cur.iterAuto ? " (\(L10n.tr("st.auto")))" : "") " +
            "precision=\(cur.single ? "32" : "64") julia=\(cur.julia) language=\(cur.language) " +
            "custom=\(cur.customW)x\(cur.customH) win=\(cur.winW)x\(cur.winH)\n\n"
        s += L10n.tr("lg.log") + "\n"
        let lines = AppLog.shared.all
        s += lines.isEmpty ? L10n.tr("lg.empty") : lines.joined(separator: "\n")
        return s
    }

    var body: some View {
        VStack {
            ScrollView {
                Text(text).font(.system(size: 9.75, design: .monospaced))
                    .frame(maxWidth: .infinity, alignment: .leading)
                    .textSelection(.enabled).padding()
            }
            HStack {
                Spacer()
                Button(L10n.tr("lg.copy")) {
                    NSPasteboard.general.clearContents()
                    NSPasteboard.general.setString(text, forType: .string)
                }
                Button(L10n.tr("lg.close")) { dismiss() }.keyboardShortcut(.defaultAction)
            }.padding()
        }
        .frame(width: 720, height: 480)
    }
}

// MARK: - About (§6.5)

struct AboutSheet: View {
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        VStack(alignment: .leading, spacing: 8) {
            Text("Mandelbrot Set Viewer v\(AppVersion.display)").font(.title2)
            Text(L10n.tr("ab.engine"))
                .foregroundStyle(.secondary)
            Divider()
            Text(L10n.tr("ab.body")).font(.caption)
            HStack {
                Spacer()
                Button(L10n.tr("d.close")) { dismiss() }.keyboardShortcut(.defaultAction)
            }
        }
        .padding()
        .frame(width: 460)
    }
}
