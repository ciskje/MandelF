import Foundation

/// SPEC §1–§2 shared constants. Fidelity spot values live here.
public enum Spec {
    public static let fullScale = 9.36
    public static let homeX = -0.5
    public static let homeY = 0.0
    public static let defaultJcx = -0.7
    public static let defaultJcy = 0.27015
    public static let gamma = 0.35
    public static let lutSize = 4096
    public static let minIter = 50
    public static let maxIterLimit = 50000
    public static let defaultIter = 256
    public static let bulbTest: Double = 0.0625
    public static let cardioidTest: Double = 0.25
    public static let wantsDoubleScale = 1e-3
    public static let dragThreshold = 5.0
    public static let previewThrottleMs = 80
    public static let historyLimit = 200
    public static let logLines = 200
    public static let tile = 512
    public static let exportMin = 320
    public static let exportMax = 16384
    /// SPEC §6.2 export preset 0: 4K on the long side at the current
    /// screen aspect (wallpaper-ready; on macOS points-vs-pixels changes
    /// density only, never the aspect).
    public static let display4KLong = 3840
    public static func display4K(screenW: Double, screenH: Double) -> (Int, Int) {
        let long = Double(display4KLong)
        if screenW >= screenH {
            return (display4KLong, max(1, Int((long * screenH / max(screenW, 1)).rounded())))
        }
        return (max(1, Int((long * screenW / max(screenH, 1)).rounded())), display4KLong)
    }

    /// Strict custom export bounds (320...16384 px per side, SPEC §6.2).
    public static func validExportSize(_ v: Int) -> Bool {
        (exportMin ... exportMax).contains(v)
    }

    public static let videoFrames = [60, 120, 240, 480]
    public static let videoFps = [24, 30, 60]
    public static let backFrames = 120

    /// SPEC §2.3. Known: evaluates to 1011 at 9.36 (prose says ≈1944),
    /// 10915 at the benchmark scale. Formula kept exactly as written.
    public static func autoIter(scale: Double) -> Int {
        let half = max(Double.leastNormalMagnitude, scale * 0.5)
        let v = 2000.0 * (1.0 + log10(1.5 / half))
        return min(maxIterLimit, max(minIter, Int(v)))
    }

    public static func clampIter(_ v: Int) -> Int {
        min(maxIterLimit, max(minIter, v))
    }

    /// SPEC §5.7/§6.2: `mandelf-{w}x{h}-aa{k}x-{hash}.png` — short unique
    /// hash so repeated saves never overwrite (same scheme as windows-c).
    public static func unique8() -> String {
        String(UUID().uuidString.replacingOccurrences(of: "-", with: "").prefix(8).lowercased())
    }

    public static func shotName(w: Int, h: Int, aa: Int) -> String {
        "mandelf-\(w)x\(h)-aa\(aa)x-\(unique8()).png"
    }

    /// SPEC §6.3 video defaults.
    public static let zoomMovieName = "mandelf-zoom.mp4"

    public static func videoTempDir() -> URL {
        FileManager.default.temporaryDirectory
            .appendingPathComponent("mandelf-video-\(unique8())", isDirectory: true)
    }
}
