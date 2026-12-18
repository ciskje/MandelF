import AppKit
import MandelCore
import SwiftUI

/// Bitmap view with SPEC §5.5 mouse + §5.6 keyboard (AppKit precision).
struct FractalView: NSViewRepresentable {
    @ObservedObject var model: ViewerModel

    func makeNSView(context: Context) -> FractalNSView {
        let v = FractalNSView()
        v.model = model
        return v
    }

    func updateNSView(_ v: FractalNSView, context: Context) {
        v.model = model
        v.show(model.image)
        v.refreshFrame() // screenshot frame guide may have changed
    }
}

final class FractalNSView: NSView {
    var model: ViewerModel?
    private let iv = FrameImageView()
    private var downPos: NSPoint?
    private var downButton = 0
    private var startZone: ViewZone?
    private var moved = false
    private var lastMagnification = 0.0
    private var lastMagnifyTime = 0.0

    override init(frame: NSRect) {
        super.init(frame: frame)
        iv.owner = self
        iv.imageScaling = .scaleAxesIndependently
        addSubview(iv)
        iv.frame = bounds
        iv.autoresizingMask = [.width, .height]
        addTrackingArea(NSTrackingArea(rect: bounds, options: [.activeAlways,
            .mouseEnteredAndExited, .mouseMoved], owner: self))
    }

    @available(*, unavailable)
    required init?(coder _: NSCoder) { nil }

    override var acceptsFirstResponder: Bool { true }

    override func resetCursorRects() {
        addCursorRect(bounds, cursor: .crosshair)
    }

    override func mouseEntered(with e: NSEvent) {
        window?.makeFirstResponder(self)
    }

    func show(_ img: NSImage?) {
        guard iv.image !== img else { return }
        iv.image = img
    }

    func refreshFrame() { iv.needsDisplay = true }

    /// Dashed screenshot-frame guide, drawn by the image view on top of
    /// the fractal (drawing it here would hide it under the subview).
    func drawFrameGuide(in view: NSView) {
        guard let model, let frame = model.frameSize,
              view.bounds.width > 0, view.bounds.height > 0 else { return }
        let aspect = CGFloat(frame.1) / CGFloat(frame.0)
        var r = view.bounds
        if r.height > r.width * aspect {
            let h = r.width * aspect
            r.origin.y += (r.height - h) / 2
            r.size.height = h
        } else {
            let w = r.height / aspect
            r.origin.x += (r.width - w) / 2
            r.size.width = w
        }
        let path = NSBezierPath(rect: r.insetBy(dx: 0.75, dy: 0.75))
        path.setLineDash([6, 4], count: 2, phase: 0)
        NSColor.white.setStroke()
        path.lineWidth = 1.5
        path.stroke()
    }

    private func topPoint(_ p: NSPoint) -> CGPoint {
        CGPoint(x: p.x, y: bounds.height - p.y)
    }

    // MARK: - Mouse (§5.5)

    override func mouseDown(with e: NSEvent) { press(e, button: 0) }
    override func rightMouseDown(with e: NSEvent) { press(e, button: 1) }

    private func press(_ e: NSEvent, button: Int) {
        window?.makeFirstResponder(self)
        downPos = convert(e.locationInWindow, from: nil)
        downButton = button
        moved = false
        Task { @MainActor in
            self.startZone = self.model?.zone()
        }
    }

    override func mouseDragged(with e: NSEvent) { drag(e) }
    override func rightMouseDragged(with e: NSEvent) { drag(e) }

    private func drag(_ e: NSEvent) {
        guard let start = downPos, let m = model else { return }
        let p = convert(e.locationInWindow, from: nil)
        let dx = p.x - start.x, dy = p.y - start.y
        if hypot(dx, dy) < Spec.dragThreshold { return }
        moved = true
        Task { @MainActor in
            // top-based delta: AppKit y is up.
            m.shiftCurrentImage(dx: dx, dyTop: -dy) // instant feedback (§7.9.0)
            m.panBy(topDelta: CGSize(width: dx, height: -dy))
            m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: true)
        }
        downPos = p
    }

    override func mouseUp(with e: NSEvent) { release(e, button: 0) }
    override func rightMouseUp(with e: NSEvent) { release(e, button: 1) }

    private func release(_ e: NSEvent, button: Int) {
        guard let m = model else { return }
        let p = convert(e.locationInWindow, from: nil)
        let tp = topPoint(p)
        Task { @MainActor [moved, startZone] in
            if !moved {
                let pt = m.complexAt(topPoint: tp, size: m.viewSize)
                if m.julia, button == 0 {
                    m.pushHistory(m.zone())
                    m.jcx = pt.0; m.jcy = pt.1
                } else {
                    m.zoom(at: pt, factor: button == 0 ? 0.5 : 2.0)
                }
                m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: false)
            } else if let z = startZone {
                m.pushHistory(z)
                m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: false)
            }
        }
        downPos = nil
    }

    override func scrollWheel(with e: NSEvent) {
        guard let m = model, e.deltaY != 0 else { return }
        // Natural-scroll (inverted) deltas flip sign so scroll-up always
        // zooms in, like a mouse wheel notch (§5.5).
        let dy = e.isDirectionInvertedFromDevice ? -e.deltaY : e.deltaY
        let p = convert(e.locationInWindow, from: nil)
        let tp = topPoint(p)
        let f: Double
        if e.hasPreciseScrollingDeltas {
            // Trackpad: deltaY is continuous, in pixels — scale by it instead
            // of one full notch step per event (~120 px of travel ≈ 1 notch).
            f = pow(0.7, dy / 120.0)
        } else {
            f = dy > 0 ? 0.7 : 1.43 // mouse wheel notch (§5.5)
        }
        Task { @MainActor in
            let pt = m.complexAt(topPoint: tp, size: m.viewSize)
            m.zoom(at: pt, factor: f)
            m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: false)
        }
    }

    override func magnify(with e: NSEvent) {
        guard let m = model else { return }
        // e.magnification is cumulative since gesture start: apply only the
        // incremental ratio (new pinch = no events for >0.3 s).
        let mag = e.magnification
        let now = Date().timeIntervalSinceReferenceDate
        if now - lastMagnifyTime > 0.3 { lastMagnification = 0 }
        lastMagnifyTime = now
        let prev = lastMagnification
        lastMagnification = mag
        let f = (1 + prev) / (1 + mag)
        guard f != 1 else { return }
        let tp = topPoint(convert(e.locationInWindow, from: nil))
        Task { @MainActor in
            // Pinch zooms at the fingers (§5.5), not at the view center.
            m.zoom(at: m.complexAt(topPoint: tp, size: m.viewSize), factor: f, push: false)
            m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: true)
        }
    }

    // MARK: - Keyboard (§5.6, macOS equivalents per §1.6)

    override func keyDown(with e: NSEvent) {
        guard let m = model else { return }
        let flags = e.modifierFlags.intersection(.deviceIndependentFlagsMask)
        if e.keyCode == 53 { // Esc: cancel back-to-set only
            Task { @MainActor in m.stopBackToSet() }
            return
        }
        if flags.contains(.command) || flags.contains(.control) || flags.contains(.option) {
            super.keyDown(with: e) // menus own these
            return
        }
        guard let ch = e.charactersIgnoringModifiers else { return }
        Task { @MainActor in
            switch ch.lowercased() {
            case "r": m.reset()
            case "s": m.savePNG()
            case "+", "=": m.maxIterManual = Spec.clampIter(m.maxIterManual + 50)
            case "-": m.maxIterManual = Spec.clampIter(m.maxIterManual - 50)
            default: break
            }
            switch e.keyCode {
            case 123: m.arrow(dx: fines(e) ? -0.01 : -0.1, dy: 0) // left, in view units
            case 124: m.arrow(dx: fines(e) ? 0.01 : 0.1, dy: 0)
            case 125: m.arrow(dx: 0, dy: fines(e) ? -0.01 : -0.1)
            case 126: m.arrow(dx: 0, dy: fines(e) ? 0.01 : 0.1)
            default: break
            }
            m.requestRender(w: Int(m.viewW), h: Int(m.viewH), preview: false)
        }
        func fines(_ e: NSEvent) -> Bool {
            e.modifierFlags.contains(.shift)
        }
    }
}

private extension ViewerModel {
    var viewSize: CGSize { CGSize(width: viewW, height: viewH) }
}

/// Image view that draws the screenshot-frame guide on top of the fractal
/// (the owner view's own draw would stay hidden under this subview).
final class FrameImageView: NSImageView {
    weak var owner: FractalNSView?

    override func draw(_ dirtyRect: NSRect) {
        super.draw(dirtyRect)
        owner?.drawFrameGuide(in: self)
    }
}
