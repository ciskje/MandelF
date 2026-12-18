import Foundation
import MandelCore

// ponytail: one runnable check (no Xcode here, so no XCTest).
// SPEC §8 math/behavior spot values.
func check(_ cond: Bool, _ msg: String) {
    guard cond else { print("FAIL: \(msg)"); exit(1) }
    print("ok: \(msg)")
}

// SPEC §5.13 EFIGS: every table row has 5 non-empty cells, unknown key falls
// back to English, auto resolves to a supported code.
do {
    let st = L10n.debugStats()
    check(st.rows > 80, "L10n table size: \(st.rows)")
    check(st.badKeys.isEmpty,
          "L10n 5-lang complete\(st.badKeys.isEmpty ? "" : ": \(st.badKeys.prefix(3))")")
    L10n.set("xx")
    check(L10n.code == "en", "L10n unknown -> en")
    L10n.set("auto")
    check(L10n.codes.contains(L10n.code), "L10n auto resolves")
    for c in L10n.codes {
        L10n.set(c)
        check(!L10n.tr("menu.view").isEmpty && !L10n.tr("be.chart").isEmpty,
              "L10n tr(\(c)) non-empty")
    }
    L10n.set("fr"); check(L10n.tr("menu.view") == "Vue", "L10n fr spot")
    L10n.set("de"); check(L10n.tr("menu.stop") == "Stopp (Esc)", "L10n de spot")
    L10n.set("es"); check(L10n.tr("menu.savefav").hasPrefix("Guardar"), "L10n es spot")
    L10n.set("it"); check(L10n.tr("menu.generate") == "Genera", "L10n it spot")
    L10n.set("en")
}

check(Fractal.escapeD(ccx: 0, ccy: 0, z0x: 0, z0y: 0, maxIter: 100).0 == 100,
      "origin inside")
check(Fractal.escapeD(ccx: -1, ccy: 0, z0x: 0, z0y: 0, maxIter: 100).0 == 100,
      "bulb inside")
check(Fractal.escapeD(ccx: 2, ccy: 0, z0x: 0, z0y: 0, maxIter: 100).0 == 2,
      "far point escapes")
check(Fractal.render(RenderParams(width: 4, height: 3, centerX: -0.5,
                                  centerY: 0, scale: 2.8, maxIter: 10,
                                  palette: 0, aa: 1,
                                  useDouble: true))?.count == 48, "render size")

// §2.3 (formula as written: 1011, not 1944)
check(Spec.autoIter(scale: 9.36) == 1011, "autoIter(9.36)=1011")
check(Spec.autoIter(scale: 1.0453474311811176e-04) == 10915, "autoIter(bench)=10915")
check(Spec.autoIter(scale: 1e30) == 50, "autoIter clamps low")
check(Spec.autoIter(scale: 1e-30) == 50000, "autoIter clamps high")

// §6.2 preset 0: 4K long side at the screen aspect
check(Spec.display4K(screenW: 16, screenH: 9) == (3840, 2160), "display4K 16:9")
check(Spec.display4K(screenW: 16, screenH: 10) == (3840, 2400), "display4K 16:10")
check(Spec.display4K(screenW: 9, screenH: 16) == (2160, 3840), "display4K portrait")

// §2.4 palettes + LUT
check(Palette.stops[0][2] == (255, 120, 0), "Fire t=0.5")
check(Palette.stops[1][3] == (130, 215, 255), "Ice t=0.75")
check(Palette.stops[6][0] == (55, 32, 12), "Forest t=0")
let lut = Palette.lut(palette: 0, maxIter: 10915)
check(lut.count == 4096, "LUT size")
check((lut[0] >> 24) == 0xFF, "LUT opaque")

// §2.5 early-out (Mandelbrot only)
check(Fractal.interior(px: -1, py: 0), "bulb c=-1 interior")
check(Fractal.interior(px: 0, py: 0), "cardioid c=0 interior")
check(!Fractal.interior(px: 2, py: 0), "c=2 exterior")

// §5.8/§7.2 zone round-trip + validation
let z = ViewZone(centerX: -0.5, centerY: 0, scale: 9.36, maxIter: 256,
                 julia: true, jcx: -0.4, jcy: 0.6)
let tmp = FileManager.default.temporaryDirectory
    .appendingPathComponent("selfcheck-\(UUID().uuidString).json")
try! Store.writeZone(z, to: tmp)
let back = try! Store.readZone(from: tmp)
check(back == z, "zone round-trip")
try? FileManager.default.removeItem(at: tmp)
let bad = ViewZone(centerX: 0, centerY: 0, scale: 0, maxIter: 256)
check(bad.validated() != nil, "zone scale>0 rejected")

// §6.1 CSV format
let csv = tmp.appendingPathExtension("csv")
try! Benchmark.csvAppend(to: csv, engine: "CPU", device: "Test, X",
                         precision: "64-bit", run: 1, frames: 4,
                         seconds: 8.0, mpixelS: 0.2)
let csvText = try! String(contentsOf: csv)
check(csvText.hasPrefix("timestamp,engine,device,precision,run,frames,seconds,mpixel_s\n"),
      "CSV header")
check(csvText.contains("\"Test, X\""), "CSV quoting")
try? FileManager.default.removeItem(at: csv)

// §1.5 tiling invariance: tile == whole render
let whole = Fractal.render(RenderParams(width: 64, height: 48, centerX: -0.5,
                                        centerY: 0, scale: 9.36, maxIter: 300,
                                        palette: 0, aa: 2, useDouble: true))!
let tile = Fractal.render(RenderParams(width: 64, height: 48, centerX: -0.5,
                                       centerY: 0, scale: 9.36, maxIter: 300,
                                       palette: 0, aa: 2, useDouble: true,
                                       offsetX: 0, offsetY: 0,
                                       fullWidth: 64, fullHeight: 48))!
check(whole == tile, "tile pixel-identical")

// §3.2 double vector == scalar (lanes on vs off)
Fractal.simdAvailable = true
let vec = Fractal.render(RenderParams(width: 48, height: 32, centerX: -0.75,
                                      centerY: 0.02, scale: 0.01, maxIter: 2000,
                                      palette: 2, aa: 1, useDouble: true))!
Fractal.simdAvailable = false
let sca = Fractal.render(RenderParams(width: 48, height: 32, centerX: -0.75,
                                      centerY: 0.02, scale: 0.01, maxIter: 2000,
                                      palette: 2, aa: 1, useDouble: true))!
Fractal.simdAvailable = true
check(vec == sca, "double vector bit-identical to scalar")

// §5.7/§6.2/§6.3 file naming (7.6.0)
let shot = Spec.shotName(w: 1920, h: 1080, aa: 2)
check(shot.range(of: #"^mandelf-1920x1080-aa2x-[0-9a-f]{8}\.png$"#,
                options: .regularExpression) != nil,
      "shotName format: \(shot)")
check(Spec.zoomMovieName == "mandelf-zoom.mp4", "zoomMovieName")
let vdir = Spec.videoTempDir().lastPathComponent
check(vdir.range(of: #"^mandelf-video-[0-9a-f]{8}$"#,
                options: .regularExpression) != nil,
      "videoTempDir prefix: \(vdir)")

// §2.1/§2.5 Julia CPU render differs from Mandelbrot, honors c, deterministic
let jm = Fractal.render(RenderParams(width: 32, height: 24, centerX: -0.5,
                                     centerY: 0, scale: 3.0, maxIter: 200,
                                     palette: 0, aa: 1, useDouble: true,
                                     julia: true, jcx: -0.7, jcy: 0.27015))!
let mm = Fractal.render(RenderParams(width: 32, height: 24, centerX: -0.5,
                                     centerY: 0, scale: 3.0, maxIter: 200,
                                     palette: 0, aa: 1, useDouble: true))!
check(jm != mm, "julia render differs from mandelbrot")
let jm2 = Fractal.render(RenderParams(width: 32, height: 24, centerX: -0.5,
                                      centerY: 0, scale: 3.0, maxIter: 200,
                                      palette: 0, aa: 1, useDouble: true,
                                      julia: true, jcx: 0.3, jcy: 0.5))!
check(jm != jm2, "julia c changes output")
let jm3 = Fractal.render(RenderParams(width: 32, height: 24, centerX: -0.5,
                                      centerY: 0, scale: 3.0, maxIter: 200,
                                      palette: 0, aa: 1, useDouble: true,
                                      julia: true, jcx: -0.7, jcy: 0.27015))!
check(jm == jm3, "julia render deterministic")

// §4: 88-byte view params, Metal adapters, GPU smoke render.
check(MemoryLayout<GpuViewParams>.size == 88, "GpuViewParams 88 bytes")
let adapters = MetalEngine.adapterNames()
check(!adapters.isEmpty, "Metal adapters present")
let eng = MetalEngine()
check(eng.tryInitialize(deviceName: nil), "Metal init: \(eng.lastError)")
let gp = RenderParams(width: 64, height: 48, centerX: -0.5, centerY: 0,
                      scale: 9.36, maxIter: 300, palette: 0, aa: 1,
                      useDouble: false)
let cpuF = Fractal.render(gp)!
let gpu = eng.render(gp)
check(gpu != nil && gpu!.count == cpuF.count, "GPU render ok")
if let gpu {
    var diff = 0
    for i in stride(from: 0, to: gpu.count, by: 4) {
        if abs(Int(gpu[i]) - Int(cpuF[i])) > 1
            || abs(Int(gpu[i + 1]) - Int(cpuF[i + 1])) > 1
            || abs(Int(gpu[i + 2]) - Int(cpuF[i + 2])) > 1 { diff += 1 }
    }
    let frac = Double(diff) / Double(64 * 48)
    check(frac < 0.02, "GPU near-identical to CPU float (\(diff) px)")
}
// DS (64-bit emulation): render must succeed and match CPU double closely.
var gpDS = gp
gpDS.useDouble = true
let cpuD = Fractal.render(gpDS)!
let gpuDS = eng.render(gpDS)
check(gpuDS != nil && gpuDS!.count == cpuD.count, "GPU DS render ok")
if let gpuDS {
    var diff = 0
    for i in stride(from: 0, to: gpuDS.count, by: 4) {
        if abs(Int(gpuDS[i]) - Int(cpuD[i])) > 1
            || abs(Int(gpuDS[i + 1]) - Int(cpuD[i + 1])) > 1
            || abs(Int(gpuDS[i + 2]) - Int(cpuD[i + 2])) > 1 { diff += 1 }
    }
    let frac = Double(diff) / Double(64 * 48)
    check(frac < 0.02, "GPU DS near-identical to CPU double (\(diff) px)")
}

print("SelfCheck passed")
