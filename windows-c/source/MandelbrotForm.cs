using System.Runtime.InteropServices;
using System.Text.Json;

namespace MandelbrotViewer;

public partial class MandelbrotForm : Form, IMessageFilter
{
    // Initial view: full set with margin (re in [-2.68, 1.68], im in [-2.34, 2.34]).
    internal const double StartCenterX = -0.5;
    internal const double StartCenterY = 0.0;
    internal const double StartScale = 9.36; // width in complex units

    private double _centerX = StartCenterX;
    private double _centerY = StartCenterY;
    private double _scale = StartScale;
    private RenderEngine _engine = RenderEngine.Cpu;
    private AppSettings _settings = new();
    private bool _suspendRender = true; // true until the constructor applies the settings
    private string? _gpuSelection;      // selected video card (null = auto)

    private Bitmap? _fractal;
    private CancellationTokenSource? _renderCts;
    private CancellationTokenSource? _realTimeCts;
    private bool _realTimeActive;
    private System.Windows.Forms.Timer _dxTimer = null!;
    private bool _dxDirty = true; // next DirectX frame to redraw

    // Click = zoom, dragging = pan.
    private const int DragThresholdPx = 5; // below: it's a click, above: it's a drag
    private const int PanThrottleMs = 80;  // resample pan at most every 80 ms
    private bool _dragging;
    private MouseButtons _dragButton;
    private Point _downPos;   // where the button was pressed
    private readonly List<HistEntry> _backZones = new();   // history: previous views
    private readonly Stack<HistEntry> _forwardZones = new(); // history: subsequent views
    private ViewZone? _dragStartZone; // view at drag start (for history)
    private byte[]? _dragSnapshotPng; // image at drag start (snapshot for the committed pan)
    private string? _dragStatusText;  // status line at drag start (snapshot label)
    private const int MaxSnapshots = 32; // SPEC §5.8: at most 32 in-memory snapshots
    private bool _gestureActive;      // pinch gesture in progress (WM_GESTURE)
    private ulong _gestureZoom;       // last cumulative pinch factor *100 (incremental ratio base)
    private long _lastWheelPushTick;  // last continuous-wheel history push (coalescing flood)

    // One history entry: the zone plus an optional compressed PNG snapshot
    // of the image as rendered (memory-only, never persisted; SPEC §5.8).
    private sealed class HistEntry
    {
        public required ViewZone Zone { get; init; }
        public byte[]? SnapshotPng { get; set; }
        public string? StatusText { get; set; } // status/engine label at capture time
    }

    // Pinch-to-zoom via WM_GESTURE (Windows touchpads send zoom gestures,
    // not wheel deltas; SPEC §5.5 incremental magnification).
    private const int WmGesture = 0x0119;
    private const uint GidBegin = 1, GidEnd = 2, GidZoom = 9; // gesture flag/id values (winuser.h)

    [StructLayout(LayoutKind.Sequential)]
    private struct GestureInfo
    {
        public uint CbSize;
        public uint DwFlags;
        public uint DwID;
        public IntPtr HwndTarget;
        public Point PtsLocation; // screen coordinates (POINT)
        public ulong DwArguments;
        public ulong DwOwner;
    }

    [DllImport("user32.dll", SetLastError = true)]
    private static extern bool GetGestureInfo(IntPtr hGestureInfo, ref GestureInfo pGestureInfo);

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool RegisterTouchWindow(IntPtr hwnd, uint flags);
    private ToolStripMenuItem _backItem = null!;
    private ToolStripMenuItem _forwardItem = null!;
    private ToolStripMenuItem _favoritesMenu = null!;
    private ToolStripMenuItem _removeFavMenu = null!;
    private ToolStripMenuItem _juliaItem = null!;
    private ToolStripMenuItem _aspectItem = null!;
    private ToolStripMenuItem _frameMenu = null!;
    private readonly List<(ToolStripMenuItem Item, int W, int H)> _frameItems = new();
    private int _frameW, _frameH; // screenshot frame guide size, 0 = off
    private bool _julia; // Julia mode: c fixed, z(0) = pixel point
    private double _jcx = DefaultJcx, _jcy = DefaultJcy;
    private int _customW, _customH; // last custom export size, persisted (0 = unset)
    private const double DefaultJcx = -0.7;
    private const double DefaultJcy = 0.27015;
    private Point _lastPos;   // last position during drag
    private bool _moved;      // true if drag threshold exceeded
    private long _lastPanTick; // Environment.TickCount64 of last pan render (64-bit: never wraps like the 32-bit TickCount)

    public MandelbrotForm()
    {
        InitializeComponent();
        Text += $" v{AppVersion.Display}";
        Program.ApplyIcon(this);

        _dxTimer = new System.Windows.Forms.Timer { Interval = 16 }; // loop realtime ~60fps
        _dxTimer.Tick += DxTimer_Tick;
        _dxTimer.Start();
        pictureBox.Paint += Frame_Paint;
        // dxPanel has no Paint overlay: its content is the DXGI swapchain
        // (flip model discards GDI); the guide is drawn in the pixel shader.

        Application.AddMessageFilter(this); // WM_GESTURE pinch zoom (PreFilterMessage)
        LoadSettings();
        _suspendRender = false;
        BuildViewMenu();
        BuildEditMenu();
        Lang.Set(_settings.Language);
        ApplyLang();

        Shown += async (s, e) =>
        {
            // GPU dropdown: union of DirectX cards and CUDA devices.
            var dxNames = DxMandelbrot.AdapterNames();
            var cudaNames = await Task.Run(GpuMandelbrot.DeviceNames);
            foreach (string n in dxNames.Concat(cudaNames).Distinct().OrderBy(n => n))
                if (!cmbGpu.Items.Contains(n)) cmbGpu.Items.Add(n);

            string savedGpu = _settings.Gpu;
            if (!string.IsNullOrEmpty(savedGpu) && cmbGpu.Items.Contains(savedGpu))
                cmbGpu.SelectedItem = savedGpu;
            _gpuSelection = cmbGpu.SelectedIndex > 0 ? cmbGpu.SelectedItem!.ToString() : null;

            bool dxOk = DxMandelbrot.TryInitialize(dxPanel.Handle, Math.Max(1, dxPanel.Width), Math.Max(1, dxPanel.Height), _gpuSelection);
            if (dxOk) radioDx.Enabled = true;
            if (_settings.Engine == nameof(RenderEngine.DirectX) && dxOk)
                radioDx.Checked = true;
            ApplyEngineVisibility(); // first paint (bitmap, or DX if preselected)

            bool gpu = await Task.Run(() => GpuMandelbrot.TryInitialize(_gpuSelection));
            if (gpu && !IsDisposed)
            {
                radioCuda.Enabled = true;
                // Use GPU if it's the saved preference (default for new installations).
                if (_settings.Engine == nameof(RenderEngine.Cuda))
                    radioCuda.Checked = true;
            }
            // If a GPU engine is not available, show the reason (previously it stayed gray).
            var issues = new List<string>();
            if (!dxOk) issues.Add(string.Format(Lang.Get("s.dxerr"), DxMandelbrot.LastError.Length > 0 ? DxMandelbrot.LastError : Lang.Get("s.initfail")));
            if (!gpu) issues.Add(string.Format(Lang.Get("s.cudaerr"), GpuMandelbrot.LastError.Length > 0 ? GpuMandelbrot.LastError : Lang.Get("s.nodev")));
            if (issues.Count > 0 && !IsDisposed)
                lblStatus.Text = string.Join("   |   ", issues);
        };
    }

    private int MaxIter => chkIterAuto.Checked ? AutoIter() : (int)numIter.Value;

    // Antialiasing factor from dropdown (1x = disabled, 2x/4x/8x = enabled).
    private int AaFactor => cmbAA.SelectedIndex > 0 ? 1 << cmbAA.SelectedIndex : 1;

    private Palette ActivePalette => cmbPalette.SelectedIndex < 0
        ? Palette.Fire
        : (Palette)cmbPalette.SelectedIndex;

    // User-selected CUDA precision: 64-bit (double) if radio 64, otherwise 32-bit (float).
    private bool UseDoublePrecision => radPrec64.Checked;

    private int AutoIter()
    {
        // The more you zoom in, the more iterations are needed for sharp edges.
        // 2000 at initial view (half side 1.5) + 2000 per 10x: 2000*(1+log10(1.5/half)).
        int iter = Mandelbrot.AutoIterForScale(_scale);
        return Math.Clamp(iter, (int)numIter.Minimum, (int)numIter.Maximum);
    }

    // ---------- Rendering ----------

    // Param preview (bool): True during dragging: no AA and 1/4 of the pixels.
    private async void RenderAsync(bool preview = false)
    {
        if (_suspendRender) return;
        int fullW = Math.Max(1, pictureBox.Width);
        int fullH = Math.Max(1, pictureBox.Height);
        // Fast preview: half per side (= quarter of pixels), no antialiasing.
        int w = preview ? Math.Max(1, fullW / 2) : fullW;
        int h = preview ? Math.Max(1, fullH / 2) : fullH;

        _renderCts?.Cancel();
        _renderCts?.Dispose();
        var cts = new CancellationTokenSource();
        _renderCts = cts;
        var token = cts.Token;

        double cx = _centerX, cy = _centerY, scale = _scale;
        int maxIter = MaxIter;
        Palette palette = ActivePalette;
        int aa = preview ? 1 : AaFactor;
        bool useCuda = _engine == RenderEngine.Cuda && GpuMandelbrot.IsReady;
        bool gpuDouble = false;
        if (chkIterAuto.Checked)
            numIter.Value = maxIter; // in auto the number is disabled but shows the value used

        lblStatus.Text = string.Format(Lang.Get(preview ? "s.compPrev" : "s.comp"), w, h, maxIter);
        SetBusyCursor(true);

        try
        {
            var bmp = new Bitmap(w, h);
            // SPEC §5.4: the Computing line is exactly "Computing [preview ]
            // {W}x{H}, iter={maxIter}..." (no progress percentage appended).
            if (useCuda)
            {
                gpuDouble = await Task.Run(() => GpuMandelbrot.Render(bmp, cx, cy, scale, maxIter, palette, aa, UseDoublePrecision, token, _jcx, _jcy, _julia), token);
            }
            else
                await Task.Run(() => Mandelbrot.Render(bmp, cx, cy, scale, maxIter, palette, aa, token, _jcx, _jcy, _julia, UseDoublePrecision), token);

            if (preview && (bmp.Width != fullW || bmp.Height != fullH))
                bmp = Upscale(bmp, fullW, fullH);

            if (token.IsCancellationRequested) { bmp.Dispose(); return; }

            var old = _fractal;
            _fractal = bmp;
            pictureBox.Image = _fractal;
            old?.Dispose();

            string engineLabel = useCuda ? $"CUDA-{(gpuDouble ? "double" : "float")} {GpuMandelbrot.DeviceShortName}" : $"CPU-{(UseDoublePrecision ? "double" : "float")}";
            string beyond = (useCuda && GpuMandelbrot.WantsDouble(scale)) ? Lang.Get("s.beyond") : "";
            string juliaLabel = _julia ? $"{Lang.Get("s.julia")}{_jcx:+0.000000;-0.000000} {_jcy:+0.000000;-0.000000}i" : "";
            string autoMk = chkIterAuto.Checked ? Lang.Get("s.auto") : "";
            string prevMk = preview ? Lang.Get("s.prev") : "";
            lblStatus.Text = $"{Lang.Get("s.center")} {cx:+0.000000;-0.000000} {cy:+0.000000;-0.000000}i | {Lang.Get("s.width")} {scale:E2} | {Lang.Get("s.iter")} {maxIter}{autoMk} | {ActivePalette}{(aa > 1 ? $" AA{aa}x" : "")} | {Lang.Get("s.engine")} {engineLabel}{beyond}{juliaLabel}{prevMk}";
        }
        catch (OperationCanceledException) { /* rendering superseded, ignore */ }
        finally
        {
            // Only the latest render owns the cursor: stale superseded renders
            // must not touch it, but the latest one must always restore it,
            // even when cancelled (otherwise AppStarting stays stuck on).
            if (ReferenceEquals(_renderCts, cts)) SetBusyCursor(false);
        }
    }

    // Sets (or restores) the busy cursor on the form and all descendants
    // (recursive: covers pictureBox, menus and status bar). Uses AppStarting
    // (arrow+hourglass) not Wait, because during async render the UI stays
    // interactive (pan/zoom cancel and restart the computation); `UseWaitCursor`
    // cannot be used because it forces the full hourglass.
    // On restore, the image panels go back to Cross (their Designer cursor),
    // not Default, otherwise the crosshair is lost after the first render.
    private void SetBusyCursor(bool busy)
    {
        ApplyCursorRecursive(this, busy ? Cursors.AppStarting : Cursors.Default);
        if (!busy)
        {
            pictureBox.Cursor = Cursors.Cross;
            dxPanel.Cursor = Cursors.Cross;
        }
    }

    private static void ApplyCursorRecursive(Control root, Cursor cursor)
    {
        root.Cursor = cursor;
        foreach (Control child in root.Controls)
            ApplyCursorRecursive(child, cursor);
    }

    // Upscales the preview bitmap to full resolution (bilinear).
    private static Bitmap Upscale(Bitmap small, int fullW, int fullH)
    {
        var up = new Bitmap(fullW, fullH);
        using (var g = Graphics.FromImage(up))
        {
            g.InterpolationMode = System.Drawing.Drawing2D.InterpolationMode.Bilinear;
            g.DrawImage(small, 0, 0, fullW, fullH);
        }
        small.Dispose();
        return up;
    }

    // Redraws: realtime if DirectX engine, otherwise bitmap render (optional preview).
    private void InvalidateView(bool preview = false)
    {
        if (_engine == RenderEngine.DirectX && DxMandelbrot.IsReady)
            _dxDirty = true;
        else
            RenderAsync(preview);
    }

    private void ApplyEngineVisibility()
    {
        bool dx = _engine == RenderEngine.DirectX && DxMandelbrot.IsReady;
        dxPanel.Visible = dx;
        pictureBox.Visible = !dx;
        bool gpuEngine = _engine != RenderEngine.Cpu; // the GPU dropdown is shown only with a GPU engine
        lblGpu.Visible = gpuEngine;
        cmbGpu.Visible = gpuEngine;
        bool prec = _engine != RenderEngine.DirectX; // precision choice for CPU and CUDA (DirectX is always float)
        radPrec32.Enabled = prec;
        radPrec64.Enabled = prec;
        if (dx)
            _dxDirty = true;
        else
            RenderAsync();
        // Repaint the frame guide over whichever surface just became visible.
        pictureBox.Invalidate();
        dxPanel.Invalidate();
    }

    private void DxTimer_Tick(object? sender, EventArgs e)
    {
        if (IsDisposed || Disposing) return;
        if (_engine != RenderEngine.DirectX || !DxMandelbrot.IsReady) return;
        if (dxPanel.Width <= 0 || dxPanel.Height <= 0) return;
        try
        {
            DxMandelbrot.Resize(dxPanel.Width, dxPanel.Height);
            if (!_dxDirty) return;
            _dxDirty = false;
            DxMandelbrot.Render(_centerX, _centerY, _scale, dxPanel.Width, dxPanel.Height, MaxIter, AaFactor, ActivePalette, _jcx, _jcy, _julia, _frameW, _frameH);
            UpdateDxStatus();
        }
        catch (Exception ex)
        {
            FallbackToCpu(string.Format(Lang.Get("s.dxerr"), ex.Message));
        }
    }

    private void UpdateDxStatus()
    {
        string warn = GpuMandelbrot.WantsDouble(_scale) ? Lang.Get("s.beyond") : "";
        string juliaLabel = _julia ? $"{Lang.Get("s.julia")}{_jcx:+0.000000;-0.000000} {_jcy:+0.000000;-0.000000}i" : "";
        string autoMk = chkIterAuto.Checked ? Lang.Get("s.auto") : "";
        lblStatus.Text = $"{Lang.Get("s.center")} {_centerX:+0.000000;-0.000000} {_centerY:+0.000000;-0.000000}i | {Lang.Get("s.width")} {_scale:E2} | {Lang.Get("s.iter")} {MaxIter}{autoMk} | {ActivePalette}{(AaFactor > 1 ? $" AA{AaFactor}x" : "")} | {Lang.Get("s.engine")} DirectX (float){warn}{juliaLabel}";
    }

    private void FallbackToCpu(string reason)
    {
        DxMandelbrot.Dispose();
        radioDx.Enabled = false;
        if (_engine == RenderEngine.DirectX)
        {
            _engine = RenderEngine.Cpu;
            radioCpu.Checked = true;
        }
        ApplyEngineVisibility();
        lblStatus.Text = reason + Lang.Get("s.fallback");
    }

    // ---------- Coordinates ----------

    private (double cx, double cy) PixelToComplex(Point p)
    {
        Size vs = ActiveViewSize;
        int w = vs.Width, h = vs.Height;
        double pixelSize = _scale / w;
        double cx = _centerX + (p.X - w * 0.5) * pixelSize;
        double cy = _centerY + (p.Y - h * 0.5) * pixelSize;
        return (cx, cy);
    }

    private void ZoomAt(Point p, double factor, bool pushHistory = true)
    {
        // Zoom centered on the mouse point (factor < 1 = zoom in).
        if (pushHistory) PushHistory();
        var (cx, cy) = PixelToComplex(p);
        _centerX = cx + (_centerX - cx) * factor;
        _centerY = cy + (_centerY - cy) * factor;
        _scale *= factor;
        InvalidateView();
    }

    // Active view dimensions (DirectX panel or bitmap pictureBox).
    private Size ActiveViewSize =>
        (_engine == RenderEngine.DirectX && DxMandelbrot.IsReady) ? dxPanel.Size : pictureBox.Size;

    private void PanBy(Point from, Point to)
    {
        // Moves the view following the mouse: the point under the cursor stays under the cursor.
        double pixelSize = _scale / Math.Max(1, ActiveViewSize.Width);
        _centerX += (from.X - to.X) * pixelSize;
        _centerY += (from.Y - to.Y) * pixelSize;
    }

    // Instant drag feedback: shift the current frame by the mouse delta so the
    // view follows the cursor immediately (the mapping uses square pixels, so a
    // rigid shift is pixel-exact). Exposed strips stay black until the render
    // refines them. Used for the bitmap engine; the DirectX engine redraws
    // full frames on its timer instead.
    private void ShiftView(Point from, Point to)
    {
        var cur = _fractal;
        if (cur == null || IsDisposed) return;
        if (cur.Size != pictureBox.ClientSize) return;
        int dx = to.X - from.X, dy = to.Y - from.Y;
        if (dx == 0 && dy == 0) return;
        var shifted = new Bitmap(cur.Width, cur.Height, System.Drawing.Imaging.PixelFormat.Format32bppArgb);
        using (var g = System.Drawing.Graphics.FromImage(shifted))
        {
            g.Clear(System.Drawing.Color.Black);
            g.DrawImageUnscaled(cur, dx, dy);
        }
        _fractal = shifted;
        pictureBox.Image = shifted;
        cur.Dispose();
    }

    private void Reset()
    {
        PushHistory();
        _jcx = DefaultJcx; // also reset Julia c (the mode stays)
        _jcy = DefaultJcy;
        _centerX = StartCenterX;
        _centerY = StartCenterY;
        _scale = StartScale;
        InvalidateView();
    }

    private void SavePng()
    {
        Bitmap? captured = null;
        try
        {
            Bitmap? src = (_engine == RenderEngine.DirectX && DxMandelbrot.IsReady)
                ? (captured = DxMandelbrot.Capture()) // from the DirectX backbuffer
                : _fractal;
            if (src == null) return;
            using var dlg = new SaveFileDialog
            {
                Filter = Lang.Get("f.png"),
                FileName = ExportForm.ShotFileName(src.Width, src.Height, AaFactor)
            };
            if (dlg.ShowDialog() == DialogResult.OK)
            {
                src.Save(dlg.FileName, System.Drawing.Imaging.ImageFormat.Png);
                lblStatus.Text = string.Format(Lang.Get("s.savedto"), dlg.FileName);
            }
        }
        catch (Exception ex)
        {
            MessageBox.Show(this, string.Format(Lang.Get("g.saveerr"), ex.Message),
                Lang.Get("d.savePng"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
        finally
        {
            captured?.Dispose();
        }
    }

    // ---------- Zones (saving/loading view as JSON) ----------

    // Saved view: center, complex width, iterations and Julia mode
    // (Julia fields have defaults: old files load as Mandelbrot).
    private sealed record ViewZone(double CenterX, double CenterY, double Scale, int MaxIter,
        bool Julia = false, double Jcx = DefaultJcx, double Jcy = DefaultJcy);

    private void SaveZone()
    {
        var zone = new ViewZone(_centerX, _centerY, _scale, MaxIter);
        using var dlg = new SaveFileDialog
        {
            Filter = Lang.Get("f.zone"),
            FileName = "zone.json",
            DefaultExt = "json"
        };
        if (dlg.ShowDialog() != DialogResult.OK) return;
        string json = JsonSerializer.Serialize(zone, new JsonSerializerOptions { WriteIndented = true });
        File.WriteAllText(dlg.FileName, json);
        lblStatus.Text = string.Format(Lang.Get("s.zsaved"), dlg.FileName);
    }

    private void LoadZone()
    {
        using var dlg = new OpenFileDialog
        {
            Filter = Lang.Get("f.zone"),
            DefaultExt = "json"
        };
        if (dlg.ShowDialog() != DialogResult.OK) return;
        string json;
        try
        {
            json = File.ReadAllText(dlg.FileName);
        }
        catch (Exception ex) when (ex is IOException or UnauthorizedAccessException)
        {
            WarnZone(Lang.Get("d.loadzone"), ex.Message);
            return;
        }
        if (!TryParseZone(json, out var zone, out string error) || zone == null)
        {
            WarnZone(Lang.Get("d.loadzone"), error);
            return;
        }
        PushHistory();
        ApplyZone(zone);
        lblStatus.Text = string.Format(Lang.Get("s.zloaded"), dlg.FileName);
    }

    private static bool TryParseZone(string json, out ViewZone? zone, out string error)
    {
        zone = null;
        error = "";
        try
        {
            zone = JsonSerializer.Deserialize<ViewZone>(json);
        }
        catch (JsonException ex)
        {
            error = ex.Message;
            return false;
        }
        if (zone == null || !double.IsFinite(zone.CenterX) || !double.IsFinite(zone.CenterY)
            || !double.IsFinite(zone.Scale) || zone.Scale <= 0)
        {
            error = Lang.Get("g.zonebad");
            return false;
        }
        return true;
    }

    private void WarnZone(string title, string message) =>
        MessageBox.Show(this, string.Format(Lang.Get("g.zoneerr"), message),
            title, MessageBoxButtons.OK, MessageBoxIcon.Warning);

    // Applies a zone's fields (history, favorites, file): explicit iterations.
    private void ApplyZoneFields(ViewZone zone)
    {
        _centerX = zone.CenterX;
        _centerY = zone.CenterY;
        _scale = zone.Scale;
        _julia = zone.Julia;
        _jcx = zone.Jcx;
        _jcy = zone.Jcy;
        _juliaItem.Checked = _julia;
        chkIterAuto.Checked = false; // the zone saves explicit iterations
        numIter.Value = Math.Clamp(zone.MaxIter, (int)numIter.Minimum, (int)numIter.Maximum);
    }

    private void ApplyZone(ViewZone zone)
    {
        ApplyZoneFields(zone);
        InvalidateView();
    }

    // ---------- History and favorites ----------

    private ViewZone CurrentZone() => new(_centerX, _centerY, _scale, MaxIter, _julia, _jcx, _jcy);

    // PNG snapshot of the-as-rendered image (bitmap surface, or the DirectX
    // backbuffer capture) + capture of the status/engine label. Null when
    // nothing has been rendered yet; failures degrade to no snapshot.
    private byte[]? CaptureCurrentPng()
    {
        try
        {
            bool dx = _engine == RenderEngine.DirectX && DxMandelbrot.IsReady;
            Bitmap? src = dx ? DxMandelbrot.Capture() : _fractal;
            if (src == null) return null;
            try
            {
                using var ms = new MemoryStream();
                src.Save(ms, System.Drawing.Imaging.ImageFormat.Png);
                return ms.ToArray();
            }
            finally
            {
                if (dx) src.Dispose(); // Capture() hands over ownership; _fractal does not
            }
        }
        catch
        {
            return null;
        }
    }

    // Entry for the view currently on screen (zone + its snapshot).
    private HistEntry CurrentEntry()
    {
        byte[]? png = CaptureCurrentPng();
        return new HistEntry
        {
            Zone = CurrentZone(),
            SnapshotPng = png,
            StatusText = png != null ? lblStatus.Text : null,
        };
    }

    // Keeps at most MaxSnapshots snapshots overall, evicting the oldest
    // first (back stack from its bottom, then forward stack from its bottom).
    private void TrimSnapshots()
    {
        int count = _backZones.Count(e => e.SnapshotPng != null)
            + _forwardZones.Count(e => e.SnapshotPng != null);
        foreach (var e in _backZones)
        {
            if (count <= MaxSnapshots) break;
            if (e.SnapshotPng != null) { e.SnapshotPng = null; e.StatusText = null; count--; }
        }
        if (count <= MaxSnapshots) return;
        var fwd = _forwardZones.Reverse().ToList(); // bottom-first
        foreach (var e in fwd)
        {
            if (count <= MaxSnapshots) break;
            if (e.SnapshotPng != null) { e.SnapshotPng = null; e.StatusText = null; count--; }
        }
    }

    // Records the current view before a committed change (max 200). The entry
    // also snapshots the image still on screen (and its engine/status label)
    // so Back/Undo can restore it without re-rendering (SPEC §5.8); the drag
    // commit passes the snapshot taken at button-down instead.
    private void PushHistory(ViewZone? z = null, byte[]? png = null, string? status = null)
    {
        byte[]? snap = z == null ? (png ?? CaptureCurrentPng()) : png;
        _backZones.Add(new HistEntry
        {
            Zone = z ?? CurrentZone(),
            SnapshotPng = snap,
            StatusText = snap != null ? (status ?? lblStatus.Text) : null,
        });
        _forwardZones.Clear();
        while (_backZones.Count > 200)
            _backZones.RemoveAt(0);
        TrimSnapshots();
        UpdateHistoryMenu();
    }

    // Restores a history entry: with a snapshot (and a bitmap engine active)
    // the stored image is shown directly and in-flight renders are
    // invalidated; without one the zone is re-rendered normally.
    private void RestoreEntry(HistEntry entry)
    {
        ApplyZoneFields(entry.Zone);
        bool dxActive = _engine == RenderEngine.DirectX && DxMandelbrot.IsReady;
        if (entry.SnapshotPng == null || dxActive)
        {
            InvalidateView();
            return;
        }
        try
        {
            _renderCts?.Cancel();
            _renderCts?.Dispose();
            _renderCts = null;
            using var ms = new MemoryStream(entry.SnapshotPng);
            using var img = Image.FromStream(ms);
            var bmp = new Bitmap(img); // clone: FromStream locks the stream
            var old = _fractal;
            _fractal = bmp;
            pictureBox.Image = bmp;
            old?.Dispose();
            if (entry.StatusText != null) lblStatus.Text = entry.StatusText;
            SetBusyCursor(false);
        }
        catch
        {
            InvalidateView(); // unreadable snapshot: fall back to a re-render
        }
    }

    private void GoBack()
    {
        if (_backZones.Count == 0) return;
        _forwardZones.Push(CurrentEntry());
        if (_forwardZones.Count > 200)
        {
            // Drop the oldest (bottom) entries: Take keeps the newest 200
            // (top-first), Reverse replays them oldest-first so the newest
            // stays on top. Materialize before Clear (lazy enumeration).
            var keep = _forwardZones.Take(200).Reverse().ToList();
            _forwardZones.Clear();
            foreach (var z in keep) _forwardZones.Push(z);
        }
        TrimSnapshots();
        var prev = _backZones[^1];
        _backZones.RemoveAt(_backZones.Count - 1);
        RestoreEntry(prev);
        UpdateHistoryMenu();
    }

    private void GoForward()
    {
        if (_forwardZones.Count == 0) return;
        _backZones.Add(CurrentEntry());
        while (_backZones.Count > 200)
            _backZones.RemoveAt(0);
        TrimSnapshots();
        RestoreEntry(_forwardZones.Pop());
        UpdateHistoryMenu();
    }

    // Toggles Julia mode (CheckOnClick has already updated the check).
    private void ToggleJulia()
    {
        PushHistory();
        _julia = _juliaItem.Checked;
        InvalidateView();
    }

    // One-shot WYSIWYG framing (parity with macos-swift 7.8.5): resize the
    // window so the view aspect matches the screen aspect, ready for the
    // 4K display export preset. No history push (like Configure resizes).
    private void MatchScreenAspect()
    {
        var scr = Screen.FromControl(this);
        double saW = scr.Bounds.Width, saH = scr.Bounds.Height;
        if (saW <= 0 || saH <= 0) return;
        int cw = ClientSize.Width;
        int ch = (int)Math.Round(cw * saH / saW);
        int maxW = (int)(scr.WorkingArea.Width * 0.95);
        int maxH = (int)(scr.WorkingArea.Height * 0.9);
        if (ch > maxH) { ch = maxH; cw = (int)Math.Round(ch * saW / saH); }
        if (cw > maxW) { cw = maxW; ch = (int)Math.Round(cw * saH / saW); }
        ClientSize = new Size(Math.Max(400, cw), Math.Max(200, ch));
    }

    // Screenshot frame guide (View menu): same sizes/orientations as the
    // export presets, drawn as a dashed rectangle over the view so the
    // screenshot area can be framed precisely before exporting.
    private void AddFrameItem(string text, int w, int h)
    {
        var item = new ToolStripMenuItem(text, null, (s, e) =>
        {
            if (w < 0) // Custom: ask the size directly (the frame is for measuring BEFORE the shot)
            {
                if (!TryAskCustomFrameSize(out int cw, out int ch)) return; // cancelled: keep previous frame
                _customW = cw;
                _customH = ch;
                SaveSettings(); // remembered like an export custom size (persisted)
                int idx = _frameItems.FindIndex(t => ReferenceEquals(t.Item, s));
                if (idx >= 0) _frameItems[idx] = (_frameItems[idx].Item, cw, ch);
                SetFrame(cw, ch);
            }
            else SetFrame(w, h);
        })
        { ToolTipText = Lang.Get("tt.frameitem") };
        _frameItems.Add((item, w, h));
        _frameMenu.DropDownItems.Add(item);
    }

    // Modal W x H prompt for the Custom screenshot frame (integers
    // 320..16384, SPEC §6.2 export range): prefilled with the remembered
    // custom size, else the view size. Invalid input shows the SPEC
    // validation message in place; Cancel keeps the previous frame.
    private bool TryAskCustomFrameSize(out int w, out int h)
    {
        w = h = 0;
        int dw = Math.Clamp(_customW > 0 ? _customW : ActiveViewSize.Width, 320, 16384);
        int dh = Math.Clamp(_customH > 0 ? _customH : ActiveViewSize.Height, 320, 16384);
        using var dlg = new Form
        {
            // Menu strings carry an & mnemonic; a window title would show it literally.
            Text = Lang.Get("m.frame").Replace("&", ""),
            StartPosition = FormStartPosition.CenterParent,
            FormBorderStyle = FormBorderStyle.FixedDialog,
            MaximizeBox = false,
            MinimizeBox = false,
            ClientSize = new Size(284, 150),
        };
        Program.ApplyIcon(dlg);
        var lbl = new Label { Text = Lang.Get("e.size"), Location = new Point(12, 14), AutoSize = true };
        var txtW = new TextBox { Location = new Point(12, 38), Width = 70, Text = dw.ToString() };
        var lblX = new Label { Text = "×", Location = new Point(88, 41), AutoSize = true };
        var txtH = new TextBox { Location = new Point(108, 38), Width = 70, Text = dh.ToString() };
        var hint = new Label { Location = new Point(12, 68), AutoSize = true, ForeColor = Color.Firebrick, Text = "" };
        var ok = new Button { Text = Lang.Get("b.apply"), Location = new Point(112, 108), Size = new Size(80, 23) };
        var cancel = new Button { Text = Lang.Get("b.cancel"), DialogResult = DialogResult.Cancel, Location = new Point(198, 108), Size = new Size(80, 23) };
        int resultW = 0, resultH = 0; // out params cannot be set inside the lambda
        ok.Click += (s, e) =>
        {
            if (!int.TryParse(txtW.Text.Trim(), out int pw) || !int.TryParse(txtH.Text.Trim(), out int ph)
                || pw is < 320 or > 16384 || ph is < 320 or > 16384)
            {
                hint.Text = Lang.Get("e.invalid");
                return;
            }
            resultW = pw;
            resultH = ph;
            dlg.DialogResult = DialogResult.OK;
            dlg.Close();
        };
        dlg.Controls.AddRange(new Control[] { lbl, txtW, lblX, txtH, hint, ok, cancel });
        dlg.AcceptButton = ok; // Enter = Apply (validation runs in the handler)
        dlg.CancelButton = cancel;
        dlg.Shown += (s, e) => { txtW.SelectAll(); txtW.Focus(); };
        if (dlg.ShowDialog(this) != DialogResult.OK) return false;
        w = resultW;
        h = resultH;
        return true;
    }

    private void SetFrame(int w, int h)
    {
        _frameW = w;
        _frameH = h;
        foreach (var (item, fw, fh) in _frameItems)
            item.Checked = fw == w && fh == h;
        // DirectX presents only on _dxDirty ticks: without this the shader
        // guide appears only after an engine switch or another redraw.
        _dxDirty = true;
        pictureBox.Invalidate();
        dxPanel.Invalidate();
    }

    private void Frame_Paint(object? sender, PaintEventArgs e)
    {
        if (sender is Control ctl)
            DrawFrameGuide(e.Graphics, ctl.ClientRectangle);
    }

    private void DrawFrameGuide(Graphics g, Rectangle area)
    {
        if (_frameW <= 0 || _frameH <= 0) return;
        if (area.Width <= 0 || area.Height <= 0) return;
        double aspect = (double)_frameH / _frameW;
        int rw = area.Width;
        int rh = (int)Math.Round(rw * aspect);
        if (rh > area.Height) { rh = area.Height; rw = (int)Math.Round(rh / aspect); }
        int x = area.X + (area.Width - rw) / 2;
        int y = area.Y + (area.Height - rh) / 2;
        using var pen = new Pen(Color.White, 1.5f)
        { DashStyle = System.Drawing.Drawing2D.DashStyle.Dash };
        g.DrawRectangle(pen, x, y, Math.Max(0, rw - 1), Math.Max(0, rh - 1));
    }

    private void UpdateHistoryMenu()
    {
        if (_backItem == null) return;
        _backItem.Enabled = _backZones.Count > 0;
        _forwardItem.Enabled = _forwardZones.Count > 0;
        // Edit-menu Undo/Redo alias the same stacks (SPEC §5.3/§5.8).
        if (_undoItem is { } undo) undo.Enabled = _backZones.Count > 0;
        if (_redoItem is { } redo) redo.Enabled = _forwardZones.Count > 0;
    }

    private static string ZonesDir => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "MandelbrotViewer", "zone");

    // Edit menu (SPEC §5.3): between File and View on every platform.
    // Undo/Redo alias the Back/Forward stacks; the text items act on the
    // focused text field (no-op elsewhere).
    private ToolStripMenuItem _editMenu = null!;
    private ToolStripMenuItem _undoItem = null!;
    private ToolStripMenuItem _redoItem = null!;
    private ToolStripMenuItem _cutItem = null!;
    private ToolStripMenuItem _copyItem = null!;
    private ToolStripMenuItem _pasteItem = null!;
    private ToolStripMenuItem _selAllItem = null!;

    private void BuildEditMenu()
    {
        _editMenu = new ToolStripMenuItem(Lang.Get("m.edit")) { Name = "editMenu" };
        _undoItem = new ToolStripMenuItem(Lang.Get("m.undo"), null, (s, e) => GoBack())
        {
            ShortcutKeys = Keys.Control | Keys.Z,
            ToolTipText = Lang.Get("tt.undo"),
        };
        _redoItem = new ToolStripMenuItem(Lang.Get("m.redo"), null, (s, e) => GoForward())
        {
            ShortcutKeys = Keys.Control | Keys.Shift | Keys.Z,
            ToolTipText = Lang.Get("tt.redo"),
        };
        _cutItem = new ToolStripMenuItem(Lang.Get("m.cut"), null, (s, e) => EditTextOp("cut"))
        {
            ShortcutKeys = Keys.Control | Keys.X,
            ToolTipText = Lang.Get("tt.cut"),
        };
        _copyItem = new ToolStripMenuItem(Lang.Get("m.copy"), null, (s, e) => EditTextOp("copy"))
        {
            ShortcutKeys = Keys.Control | Keys.C,
            ToolTipText = Lang.Get("tt.copy"),
        };
        _pasteItem = new ToolStripMenuItem(Lang.Get("m.paste"), null, (s, e) => EditTextOp("paste"))
        {
            ShortcutKeys = Keys.Control | Keys.V,
            ToolTipText = Lang.Get("tt.paste"),
        };
        _selAllItem = new ToolStripMenuItem(Lang.Get("m.selall"), null, (s, e) => EditTextOp("selall"))
        {
            ShortcutKeys = Keys.Control | Keys.A,
            ToolTipText = Lang.Get("tt.selall"),
        };
        _editMenu.DropDownOpening += (s, e) => UpdateEditTextItems();
        _editMenu.DropDownItems.AddRange(new ToolStripItem[] {
            _undoItem, _redoItem, new ToolStripSeparator(),
            _cutItem, _copyItem, _pasteItem, _selAllItem });
        menuStrip.Items.Insert(1, _editMenu); // File | Edit | View | Generate | Help
        UpdateHistoryMenu();
    }

    // The text box that has (or contains) the focus, if any: a TextBoxBase
    // directly, or the inner text box of the iterations NumericUpDown.
    private static TextBoxBase? FocusedTextBox()
    {
        for (Control? c = ActiveForm?.ActiveControl; c != null; c = (c as ContainerControl)?.ActiveControl)
        {
            if (c is TextBoxBase tb) return tb;
            if (c is NumericUpDown nud)
            {
                var inner = nud.Controls.OfType<TextBox>().FirstOrDefault();
                if (inner != null) return inner;
            }
        }
        return null;
    }

    private static void EditTextOp(string op)
    {
        var tb = FocusedTextBox();
        if (tb == null) return; // no text field focused: no-op (SPEC §5.3)
        switch (op)
        {
            case "cut": tb.Cut(); break;
            case "copy": tb.Copy(); break;
            case "paste": tb.Paste(); break;
            case "selall": tb.SelectAll(); tb.Focus(); break;
        }
    }

    private void UpdateEditTextItems()
    {
        bool hasText = FocusedTextBox() != null;
        _cutItem.Enabled = _copyItem.Enabled = _pasteItem.Enabled = _selAllItem.Enabled = hasText;
        UpdateHistoryMenu();
    }

    // View menu: history + favorites + language (built in code because
    // the favorites list is dynamic and all texts are localized).
    private ToolStripMenuItem _langMenu = null!;
    private void BuildViewMenu()
    {
        var viewMenu = new ToolStripMenuItem(Lang.Get("m.view")) { Name = "viewMenu" };
        _backItem = new ToolStripMenuItem(Lang.Get("m.back"), null, (s, e) => GoBack())
        {
            ShortcutKeys = Keys.Alt | Keys.Left,
            ToolTipText = Lang.Get("tt.vback"),
        };
        _forwardItem = new ToolStripMenuItem(Lang.Get("m.fwd"), null, (s, e) => GoForward())
        {
            ShortcutKeys = Keys.Alt | Keys.Right,
            ToolTipText = Lang.Get("tt.vfwd"),
        };
        _juliaItem = new ToolStripMenuItem(Lang.Get("m.julia"), null, (s, e) => ToggleJulia())
        {
            ShortcutKeys = Keys.Control | Keys.J,
            ToolTipText = Lang.Get("tt.julia"),
            Checked = _julia,
            CheckOnClick = true,
        };
        _aspectItem = new ToolStripMenuItem(Lang.Get("m.aspect"), null, (s, e) => MatchScreenAspect())
        {
            ShortcutKeys = Keys.Control | Keys.T,
            ToolTipText = Lang.Get("tt.aspect"),
        };
        _frameMenu = new ToolStripMenuItem(Lang.Get("m.frame"))
        {
            Name = "frameMenu",
            ToolTipText = Lang.Get("tt.frame"),
        };
        ExportForm.Display4K(out int fw4k, out int fh4k);
        AddFrameItem(Lang.Get("m.frameoff"), 0, 0);
        AddFrameItem(Lang.Get("e.p0"), fw4k, fh4k);
        var presetDims = new (int W, int H)[] {
            (1920, 1080), (2560, 1440), (3840, 2160), (7680, 4320), (7680, 2160),
            (1080, 2400), (1272, 2772), (1440, 3168), (1080, 1920) };
        for (int i = 0; i < presetDims.Length; i++)
            AddFrameItem(Lang.Get("e.p" + (i + 1)), presetDims[i].W, presetDims[i].H);
        AddFrameItem(Lang.Get("e.p10"), -1, -1); // Custom: resolved at click time
        var addFav = new ToolStripMenuItem(Lang.Get("m.addfav"), null, (s, e) => SaveFavorite())
        {
            Name = "addFav",
            ShortcutKeys = Keys.Control | Keys.D,
            ToolTipText = Lang.Get("tt.addfav"),
        };
        _favoritesMenu = new ToolStripMenuItem(Lang.Get("m.favs"))
        {
            Name = "favsMenu",
            ToolTipText = Lang.Get("tt.favs"),
        };
        _favoritesMenu.DropDownOpening += (s, e) => RebuildFavoritesMenu(_favoritesMenu, delete: false);
        _removeFavMenu = new ToolStripMenuItem(Lang.Get("m.delfav"))
        {
            Name = "delFavMenu",
            ToolTipText = Lang.Get("tt.delfav"),
        };
        _removeFavMenu.DropDownOpening += (s, e) => RebuildFavoritesMenu(_removeFavMenu, delete: true);
        _langMenu = new ToolStripMenuItem(Lang.Get("m.lang")) { Name = "langMenu" };
        viewMenu.DropDownItems.AddRange(new ToolStripItem[] {
            _backItem, _forwardItem, new ToolStripSeparator(),
            _juliaItem, _aspectItem, _frameMenu, new ToolStripSeparator(),
            addFav, _favoritesMenu, _removeFavMenu,
            new ToolStripSeparator(), _langMenu });
        menuStrip.Items.Insert(1, viewMenu);
        RebuildLanguageMenu();
        UpdateHistoryMenu();
        SetFrame(0, 0); // frame guide off by default (Off item checked)
    }

    private void RebuildLanguageMenu()
    {
        _langMenu.DropDownItems.Clear();
        void AddLang(string code, string name)
        {
            var item = new ToolStripMenuItem(name, null, (s, e) => SelectLanguage(code))
            {
                Checked = _settings.Language == code,
            };
            _langMenu.DropDownItems.Add(item);
        }
        AddLang("auto", Lang.Get("m.langsys"));
        for (int i = 0; i < Lang.Codes.Length; i++)
            AddLang(Lang.Codes[i], Lang.Names[i]);
    }

    private void SelectLanguage(string code)
    {
        _settings.Language = code;
        Lang.Set(code);
        ApplyLang();
    }

    // Re-applies every localizable main-window string (SPEC §5.13, live switch).
    private void ApplyLang()
    {
        fileMenu.Text = Lang.Get("m.file");
        _editMenu.Text = Lang.Get("m.edit");
        _undoItem.Text = Lang.Get("m.undo"); _undoItem.ToolTipText = Lang.Get("tt.undo");
        _redoItem.Text = Lang.Get("m.redo"); _redoItem.ToolTipText = Lang.Get("tt.redo");
        _cutItem.Text = Lang.Get("m.cut"); _cutItem.ToolTipText = Lang.Get("tt.cut");
        _copyItem.Text = Lang.Get("m.copy"); _copyItem.ToolTipText = Lang.Get("tt.copy");
        _pasteItem.Text = Lang.Get("m.paste"); _pasteItem.ToolTipText = Lang.Get("tt.paste");
        _selAllItem.Text = Lang.Get("m.selall"); _selAllItem.ToolTipText = Lang.Get("tt.selall");
        loadZoneItem.Text = Lang.Get("m.load");
        saveZoneItem.Text = Lang.Get("m.save");
        saveImageItem.Text = Lang.Get("m.image");
        benchmarkItem.Text = Lang.Get("m.bench");
        exitItem.Text = Lang.Get("m.exit");
        generaMenu.Text = Lang.Get("m.gen");
        exportItem.Text = Lang.Get("m.shot");
        videoItem.Text = Lang.Get("m.video");
        realTimeItem.Text = _realTimeActive ? Lang.Get("m.stop") : Lang.Get("m.backset");
        helpMenu.Text = Lang.Get("m.help");
        aboutItem.Text = Lang.Get("m.about");
        logItem.Text = Lang.Get("m.log");
        var viewMenu = menuStrip.Items.Find("viewMenu", false).FirstOrDefault() as ToolStripMenuItem;
        if (viewMenu != null) viewMenu.Text = Lang.Get("m.view");
        _backItem.Text = Lang.Get("m.back"); _backItem.ToolTipText = Lang.Get("tt.vback");
        _forwardItem.Text = Lang.Get("m.fwd"); _forwardItem.ToolTipText = Lang.Get("tt.vfwd");
        _juliaItem.Text = Lang.Get("m.julia"); _juliaItem.ToolTipText = Lang.Get("tt.julia");
        _aspectItem.Text = Lang.Get("m.aspect"); _aspectItem.ToolTipText = Lang.Get("tt.aspect");
        _frameMenu.Text = Lang.Get("m.frame"); _frameMenu.ToolTipText = Lang.Get("tt.frame");
        for (int i = 0; i < _frameItems.Count; i++)
        {
            _frameItems[i].Item.Text = i == 0 ? Lang.Get("m.frameoff") : Lang.Get("e.p" + (i - 1));
            _frameItems[i].Item.ToolTipText = Lang.Get("tt.frameitem");
        }
        if (viewMenu != null)
        {
            var addFav = viewMenu.DropDownItems.Find("addFav", false).FirstOrDefault();
            if (addFav != null) { addFav.Text = Lang.Get("m.addfav"); addFav.ToolTipText = Lang.Get("tt.addfav"); }
        }
        _favoritesMenu.Text = Lang.Get("m.favs"); _favoritesMenu.ToolTipText = Lang.Get("tt.favs");
        _removeFavMenu.Text = Lang.Get("m.delfav"); _removeFavMenu.ToolTipText = Lang.Get("tt.delfav");
        _langMenu.Text = Lang.Get("m.lang");
        RebuildLanguageMenu();
        btnHome.Text = Lang.Get("t.home");
        btnReset.Text = Lang.Get("t.reset");
        btnBenchmark.Text = Lang.Get("t.bench");
        lblIter.Text = Lang.Get("t.iter");
        chkIterAuto.Text = Lang.Get("t.auto");
        lblPalette.Text = Lang.Get("t.pal");
        lblAA.Text = Lang.Get("t.aa");
        lblEngine.Text = Lang.Get("t.eng");
        radioCpu.Text = Lang.Get("t.cpu");
        radioCuda.Text = Lang.Get("t.cuda");
        radioDx.Text = Lang.Get("t.dx");
        lblPrec.Text = Lang.Get("t.prec");
        radPrec32.Text = Lang.Get("t.b32");
        radPrec64.Text = Lang.Get("t.b64");
        lblGpu.Text = Lang.Get("t.gpu");
        if (cmbGpu.Items.Count > 0) cmbGpu.Items[0] = Lang.Get("t.autodev");
        statusHelp.Text = Lang.Get("s.hint");
        toolTip.SetToolTip(btnHome, Lang.Get("tt.home"));
        toolTip.SetToolTip(btnReset, Lang.Get("tt.reset"));
        toolTip.SetToolTip(btnBenchmark, Lang.Get("tt.bench"));
        toolTip.SetToolTip(numIter, Lang.Get("tt.iter"));
        toolTip.SetToolTip(chkIterAuto, Lang.Get("tt.auto"));
        toolTip.SetToolTip(cmbPalette, Lang.Get("tt.pal"));
        toolTip.SetToolTip(cmbAA, Lang.Get("tt.aa"));
        toolTip.SetToolTip(cmbGpu, Lang.Get("tt.gpu"));
        toolTip.SetToolTip(radPrec32, Lang.Get("tt.p32"));
        toolTip.SetToolTip(radPrec64, Lang.Get("tt.p64"));
        toolTip.SetToolTip(radioCpu, Lang.Get("tt.cpu"));
        toolTip.SetToolTip(radioCuda, Lang.Get("tt.cuda"));
        toolTip.SetToolTip(radioDx, Lang.Get("tt.dx"));
        loadZoneItem.ToolTipText = Lang.Get("tt.fload");
        saveZoneItem.ToolTipText = Lang.Get("tt.fsave");
        saveImageItem.ToolTipText = Lang.Get("tt.fimg");
        benchmarkItem.ToolTipText = Lang.Get("tt.fbench");
        generaMenu.ToolTipText = Lang.Get("tt.gen");
        exportItem.ToolTipText = Lang.Get("tt.shot");
        videoItem.ToolTipText = Lang.Get("tt.vid");
        realTimeItem.ToolTipText = Lang.Get("tt.back");
        aboutItem.ToolTipText = Lang.Get("tt.about");
    }

    private void SaveFavorite()
    {
        try
        {
            Directory.CreateDirectory(ZonesDir);
            using var dlg = new SaveFileDialog
            {
                Filter = Lang.Get("f.zone"),
                DefaultExt = "json",
                InitialDirectory = ZonesDir,
                FileName = "favorite.json",
            };
            if (dlg.ShowDialog() != DialogResult.OK) return;
            // Stay inside ZonesDir: the raw StartsWith also matches siblings
            // like "...\zone-evil" (prefix without separator).
            string zonesRoot = Path.GetFullPath(ZonesDir);
            if (!zonesRoot.EndsWith(Path.DirectorySeparatorChar))
                zonesRoot += Path.DirectorySeparatorChar;
            if (!Path.GetFullPath(dlg.FileName).StartsWith(
                    zonesRoot, StringComparison.OrdinalIgnoreCase))
            {
                MessageBox.Show(this, string.Format(Lang.Get("g.favdir"), ZonesDir),
                    Lang.Get("d.fav"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
                return;
            }
            string json = JsonSerializer.Serialize(CurrentZone(),
                new JsonSerializerOptions { WriteIndented = true });
            File.WriteAllText(dlg.FileName, json);
            lblStatus.Text = string.Format(Lang.Get("s.favsaved"), Path.GetFileName(dlg.FileName));
        }
        catch (Exception ex)
        {
            MessageBox.Show(this, string.Format(Lang.Get("g.faverr"), ex.Message),
                Lang.Get("d.fav"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
        }
    }

    private static string[] FavoriteFiles()
    {
        try
        {
            if (!Directory.Exists(ZonesDir)) return Array.Empty<string>();
            return Directory.GetFiles(ZonesDir, "*.json")
                .OrderBy(f => f, StringComparer.OrdinalIgnoreCase).ToArray();
        }
        catch (Exception)
        {
            return Array.Empty<string>();
        }
    }

    private void RebuildFavoritesMenu(ToolStripMenuItem menu, bool delete)
    {
        menu.DropDownItems.Clear();
        string[] files = FavoriteFiles();
        if (files.Length == 0)
        {
            menu.DropDownItems.Add(new ToolStripMenuItem(Lang.Get("m.none")) { Enabled = false });
            return;
        }
        foreach (string file in files)
        {
            string name = Path.GetFileNameWithoutExtension(file);
            string captured = file;
            var item = new ToolStripMenuItem(name, null, (s, e) =>
            {
                if (!delete) { LoadFavoriteFile(captured); return; }
                try
                {
                    File.Delete(captured);
                    lblStatus.Text = string.Format(Lang.Get("s.favdel"), name);
                }
                catch (Exception ex)
                {
                    MessageBox.Show(this, string.Format(Lang.Get("g.favdel"), ex.Message),
                        Lang.Get("d.fav"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
                }
            }) { ToolTipText = captured };
            menu.DropDownItems.Add(item);
        }
    }

    private void LoadFavoriteFile(string path)
    {
        string json;
        try
        {
            json = File.ReadAllText(path);
        }
        catch (Exception ex)
        {
            WarnZone(Lang.Get("d.fav"), ex.Message);
            return;
        }
        if (!TryParseZone(json, out var zone, out string error) || zone == null)
        {
            WarnZone(Lang.Get("d.fav"), error);
            return;
        }
        PushHistory();
        ApplyZone(zone);
        lblStatus.Text = string.Format(Lang.Get("s.favopen"), Path.GetFileNameWithoutExtension(path));
    }

    private void ShowAbout()
    {
        // About/log show the full X.Y.Z.B version (root AGENTS.md Versioning;
        // resolves the §6.5 "Display" wording conflict in favour of Full).
        MessageBox.Show(this, string.Format(Lang.Get("a.body"), AppVersion.Full, EngineDescription()),
            Lang.Get("d.about"), MessageBoxButtons.OK, MessageBoxIcon.Information);
    }

    private string EngineDescription() => _engine switch
    {
        RenderEngine.DirectX when DxMandelbrot.IsReady => Lang.Get("a.engdx"),
        RenderEngine.Cuda when GpuMandelbrot.IsReady => string.Format(Lang.Get("a.engcuda"), GpuMandelbrot.DeviceShortName),
        _ => string.Format(Lang.Get("a.engcpu"), Mandelbrot.CpuSimdLabel),
    };

    // Applies saved settings (without rendering: Shown handles that).
    private void LoadSettings()
    {
        _settings = AppSettings.Load();
        // The view is not persisted: always starts from the full set.
        numIter.Value = Math.Clamp(_settings.MaxIter, (int)numIter.Minimum, (int)numIter.Maximum);
        chkIterAuto.Checked = _settings.IterAuto;
        cmbPalette.SelectedIndex = Math.Clamp(_settings.Palette, 0, cmbPalette.Items.Count - 1);
        cmbAA.SelectedIndex = Math.Clamp(_settings.AaIndex, 0, cmbAA.Items.Count - 1);
        radPrec32.Checked = _settings.Single; // 32-bit if Single, otherwise stays 64-bit
        _julia = _settings.Julia;
        _jcx = double.IsFinite(_settings.Jcx) ? _settings.Jcx : DefaultJcx;
        _jcy = double.IsFinite(_settings.Jcy) ? _settings.Jcy : DefaultJcy;
        _customW = _settings.CustomW is >= 320 and <= 16384 ? _settings.CustomW : 0;
        _customH = _settings.CustomH is >= 320 and <= 16384 ? _settings.CustomH : 0;
        _gpuSelection = string.IsNullOrEmpty(_settings.Gpu) ? null : _settings.Gpu;

        var r = new Rectangle(_settings.WinX, _settings.WinY, _settings.WinW, _settings.WinH);
        if (r.Width > 0 && r.Height > 0 && Screen.AllScreens.Any(s => s.Bounds.IntersectsWith(r)))
        {
            StartPosition = FormStartPosition.Manual;
            Bounds = r;
        }
        if (_settings.Maximized) WindowState = FormWindowState.Maximized;
    }

    private void SaveSettings()
    {
        try
        {
            var r = WindowState == FormWindowState.Normal ? Bounds : RestoreBounds;
            _settings.IterAuto = chkIterAuto.Checked;
            _settings.MaxIter = (int)numIter.Value;
            _settings.Palette = cmbPalette.SelectedIndex;
            _settings.AaIndex = cmbAA.SelectedIndex;
            _settings.Single = radPrec32.Checked; // true = 32-bit (float)
            _settings.CustomW = _customW;
            _settings.CustomH = _customH;
            _settings.Julia = _julia;
            _settings.Jcx = _jcx;
            _settings.Jcy = _jcy;
            _settings.Engine = _engine.ToString();
            _settings.Gpu = _gpuSelection ?? "";
            _settings.WinX = r.X;
            _settings.WinY = r.Y;
            _settings.WinW = r.Width;
            _settings.WinH = r.Height;
            _settings.Maximized = WindowState == FormWindowState.Maximized;
            _settings.Save();
        }
        catch
        {
            // Never block closing because of settings.
        }
    }

    // ---------- UI Events ----------

    private void BtnReset_Click(object? sender, EventArgs e) => Reset();

    private void SaveImageItem_Click(object? sender, EventArgs e) => SavePng(); // File menu → "Save image..." (Ctrl+Shift+S)

    private void ExportShotItem_Click(object? sender, EventArgs e)
    {
        bool useCuda = _engine == RenderEngine.Cuda && GpuMandelbrot.IsReady;
        using var dlg = new ExportForm(_centerX, _centerY, _scale, MaxIter, ActivePalette,
            AaFactor, _engine, useCuda, UseDoublePrecision, ActiveViewSize, _julia, _jcx, _jcy,
            presetDefault: 0, customW: _customW, customH: _customH); // screenshot: starts from 4K display, free preset and AA
        dlg.ShowDialog(this);
        if (dlg.LastCustomW > 0)
        {
            _customW = dlg.LastCustomW;
            _customH = dlg.LastCustomH;
            SaveSettings(); // persist the custom size right away
        }
    }

    private void VideoItem_Click(object? sender, EventArgs e)
    {
        bool useCuda = _engine == RenderEngine.Cuda && GpuMandelbrot.IsReady;
        using var dlg = new ZoomVideoForm(_centerX, _centerY, _scale, ActivePalette, AaFactor,
            _engine, useCuda, UseDoublePrecision, ActiveViewSize, _julia, _jcx, _jcy);
        dlg.ShowDialog(this);
    }

    private async void RealTimeItem_Click(object? sender, EventArgs e)
    {
        if (_realTimeActive) { _realTimeCts?.Cancel(); return; }

        if (StartScale / _scale < 2.0)
        {
            MessageBox.Show(this,
                Lang.Get("s.already"),
                Lang.Get("d.backset"), MessageBoxButtons.OK, MessageBoxIcon.Warning);
            return;
        }

        _realTimeActive = true;
        _realTimeCts = new CancellationTokenSource();
        var token = _realTimeCts.Token;
        const int frames = 120;
        const int fps = 30;
        int frameMs = 1000 / fps;
        double startCx = _centerX, startCy = _centerY, startScale = _scale;
        int savedAa = cmbAA.SelectedIndex;
        cmbAA.SelectedIndex = 0;
        realTimeItem.Text = Lang.Get("m.stop");
        lblStatus.Text = Lang.Get("s.backstart");

        try
        {
            for (int i = 0; i < frames; i++)
            {
                token.ThrowIfCancellationRequested();
                double t = frames > 1 ? i / (double)(frames - 1) : 1.0;
                double te = 1.0 - Math.Pow(1.0 - t, 3.0);
                double scale = startScale * Math.Pow(StartScale / startScale, te);
                double span = StartScale - startScale;
                double u = span > 0 ? (scale - startScale) / span : 1.0;
                _centerX = startCx + (StartCenterX - startCx) * u;
                _centerY = startCy + (StartCenterY - startCy) * u;
                _scale = scale;
                InvalidateView();
                lblStatus.Text = string.Format(Lang.Get("s.backprog"), i + 1, frames);
                if (i < frames - 1)
                    await Task.Delay(frameMs, token);
            }
            lblStatus.Text = Lang.Get("s.backdone");
        }
        catch (OperationCanceledException)
        {
            lblStatus.Text = Lang.Get("s.backint");
        }
        catch (Exception ex)
        {
            lblStatus.Text = string.Format(Lang.Get("e.error"), ex.Message);
        }
        finally
        {
            _realTimeCts?.Dispose();
            _realTimeCts = null;
            _realTimeActive = false;
            cmbAA.SelectedIndex = savedAa;
            realTimeItem.Text = Lang.Get("m.backset");
        }
    }

    private void SaveZoneItem_Click(object? sender, EventArgs e) => SaveZone();

    private void LoadZoneItem_Click(object? sender, EventArgs e) => LoadZone();

    private void AboutItem_Click(object? sender, EventArgs e) => ShowAbout();

    private void LogItem_Click(object? sender, EventArgs e)
    {
        var dlg = new LogForm(BuildDiagnosticLog()) { Owner = this };
        dlg.ShowDialog(this);
    }

    private string BuildDiagnosticLog()
    {
        var sb = new System.Text.StringBuilder();
        sb.AppendLine(string.Format(Lang.Get("l.hdr"), AppVersion.Full));
        sb.AppendLine(string.Format(Lang.Get("l.opened"), DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss")));
        sb.AppendLine(string.Format(Lang.Get("l.os"), Environment.OSVersion.VersionString));
        sb.AppendLine(string.Format(Lang.Get("l.rt"), Environment.Version));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.engine"));
        sb.AppendLine(string.Format(Lang.Get("l.selected"), RenderEngineInfo.DisplayName(_engine)));
        sb.AppendLine(string.Format(Lang.Get("l.inuse"), EngineDescription()));
        sb.AppendLine(string.Format(Lang.Get("l.simd"), Mandelbrot.CpuSimdLabel));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.dx"));
        sb.AppendLine(string.Format(Lang.Get("l.ready"), DxMandelbrot.IsReady ? Lang.Get("l.yes") : Lang.Get("l.no")));
        sb.AppendLine(string.Format(Lang.Get("l.card"), DxMandelbrot.AdapterName.Length > 0 ? DxMandelbrot.AdapterName : Lang.Get("l.none")));
        sb.AppendLine(string.Format(Lang.Get("l.lasterr"), DxMandelbrot.LastError.Length > 0 ? DxMandelbrot.LastError : Lang.Get("l.none")));
        sb.AppendLine(string.Format(Lang.Get("l.dxgi"), JoinOrNone(DxMandelbrot.AdapterNames())));
        sb.AppendLine(string.Format(Lang.Get("l.denum"), DxMandelbrot.EnumerationError.Length > 0 ? DxMandelbrot.EnumerationError : Lang.Get("l.none")));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.cuda"));
        sb.AppendLine(string.Format(Lang.Get("l.ready"), GpuMandelbrot.IsReady ? Lang.Get("l.yes") : Lang.Get("l.no")));
        sb.AppendLine(string.Format(Lang.Get("l.devuse"), GpuMandelbrot.DeviceName.Length > 0 ? GpuMandelbrot.DeviceName : Lang.Get("l.none")));
        sb.AppendLine(string.Format(Lang.Get("l.details"), GpuMandelbrot.DeviceDetails.Length > 0 ? GpuMandelbrot.DeviceDetails : Lang.Get("l.none")));
        sb.AppendLine(string.Format(Lang.Get("l.lasterr"), GpuMandelbrot.LastError.Length > 0 ? GpuMandelbrot.LastError : Lang.Get("l.none")));
        sb.AppendLine(string.Format(Lang.Get("l.devcuda"), JoinOrNone(GpuMandelbrot.DeviceNames())));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.gpusel"));
        sb.AppendLine(string.Format(Lang.Get("l.selcard"), (_gpuSelection ?? Lang.Get("t.autodev"))));
        sb.AppendLine(string.Format(Lang.Get("l.selprec"), UseDoublePrecision ? "64-bit (double)" : "32-bit (float)"));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.saved"));
        sb.AppendLine(string.Format(Lang.Get("l.sengine"), _settings.Engine));
        sb.AppendLine(string.Format(Lang.Get("l.sgpio"), _settings.Gpu.Length > 0 ? _settings.Gpu : Lang.Get("t.autodev")));
        sb.AppendLine(string.Format(Lang.Get("l.spai"), _settings.Palette, _settings.AaIndex, _settings.MaxIter, _settings.IterAuto));
        sb.AppendLine(string.Format(Lang.Get("l.ssingle"), _settings.Single));
        sb.AppendLine();
        sb.AppendLine(Lang.Get("l.evlog"));
        sb.Append(AppLog.GetText());
        return sb.ToString();
    }

    private static string JoinOrNone(IReadOnlyList<string> items)
        => items.Count > 0 ? string.Join(",  ", items) : Lang.Get("l.none");

    private void BenchmarkItem_Click(object? sender, EventArgs e)
    {
        bool pauseDirectX = _engine == RenderEngine.DirectX && DxMandelbrot.IsReady;
        if (pauseDirectX)
        {
            _dxTimer.Stop();
            // During the benchmark the swapchain shows the gray sample frame:
            // hides the DX panel to avoid confusing the main view.
            dxPanel.Visible = false;
        }
        try
        {
            using var dlg = new BenchmarkForm(_engine, UseDoublePrecision);
            dlg.ShowDialog(this);
        }
        finally
        {
            if (pauseDirectX)
            {
                dxPanel.Visible = true;
                _dxDirty = true;
                _dxTimer.Start();
            }
        }
    }

    private void NumIter_ValueChanged(object? sender, EventArgs e)
    {
        if (!chkIterAuto.Checked) InvalidateView(); // in auto iterations are decided by zoom
    }

    private void ChkIterAuto_CheckedChanged(object? sender, EventArgs e)
    {
        numIter.Enabled = !chkIterAuto.Checked;
        InvalidateView();
    }

    private void CmbAA_SelectedIndexChanged(object? sender, EventArgs e) => InvalidateView();

    private void CmbPalette_SelectedIndexChanged(object? sender, EventArgs e) => InvalidateView();

    private void PrecRadio_CheckedChanged(object? sender, EventArgs e)
    {
        if (sender is RadioButton r && !r.Checked) return;
        if (_suspendRender) return; // settings load in the constructor
        PushHistory(); // snapshot the outgoing precision render (SPEC §5.8)
        InvalidateView();
    }

    // Label of the GPU selected in the dropdown ("Auto" if index 0).
    private string GpuLabel() => cmbGpu.SelectedIndex > 0 ? cmbGpu.SelectedItem?.ToString() ?? Lang.Get("t.autodev") : Lang.Get("t.autodev");

    private void CmbGpu_SelectedIndexChanged(object? sender, EventArgs e)
    {
        if (cmbGpu.SelectedIndex < 0) return;
        _gpuSelection = cmbGpu.SelectedIndex > 0 ? cmbGpu.SelectedItem!.ToString() : null;
        string name = GpuLabel();

        if (_engine == RenderEngine.DirectX)
        {
            if (DxMandelbrot.TryInitialize(dxPanel.Handle, Math.Max(1, dxPanel.Width), Math.Max(1, dxPanel.Height), _gpuSelection))
            {
                _dxDirty = true;
                lblStatus.Text = string.Format(Lang.Get("s.gpudx"), name);
            }
            else
            {
                FallbackToCpu(string.Format(Lang.Get("s.dxon"), name, DxMandelbrot.LastError));
            }
        }
        else if (_engine == RenderEngine.Cuda)
        {
            if (GpuMandelbrot.TryInitialize(_gpuSelection))
            {
                InvalidateView();
                lblStatus.Text = string.Format(Lang.Get("s.gpucuda"), name, GpuMandelbrot.DeviceShortName);
            }
            else
            {
                _engine = RenderEngine.Cpu;
                radioCpu.Checked = true;
                ApplyEngineVisibility();
                lblStatus.Text = string.Format(Lang.Get("s.cudaon"), name, GpuMandelbrot.LastError) + Lang.Get("s.switch");
            }
        }
        else
        {
            // CPU engine: selection remembered, applied when engine changes.
            lblStatus.Text = string.Format(Lang.Get("s.gpulate"), name, RenderEngineInfo.DisplayName(_engine));
        }
    }

    private void EngineRadio_CheckedChanged(object? sender, EventArgs e)
    {
        if (sender is not RadioButton r || !r.Checked) return;
        var oldEngine = _engine;
        _engine = r == radioCuda ? RenderEngine.Cuda
            : r == radioDx ? RenderEngine.DirectX
            : RenderEngine.Cpu;

        // GPU engine not yet initialized: initialize now on the selected card.
        if (_engine == RenderEngine.Cuda && !GpuMandelbrot.IsReady)
        {
            Cursor = Cursors.WaitCursor;
            bool ok = GpuMandelbrot.TryInitialize(_gpuSelection);
            Cursor = Cursors.Default;
            if (!ok)
            {
                _engine = RenderEngine.Cpu;
                radioCpu.Checked = true;
                if (_engine != oldEngine) PushHistory(); // snapshot the outgoing engine render
                ApplyEngineVisibility();
                lblStatus.Text = string.Format(Lang.Get("s.nocuda"), GpuMandelbrot.LastError);
                return;
            }
        }
        if (_engine == RenderEngine.DirectX && !DxMandelbrot.IsReady)
        {
            if (!DxMandelbrot.TryInitialize(dxPanel.Handle, Math.Max(1, dxPanel.Width), Math.Max(1, dxPanel.Height), _gpuSelection))
            {
                radioDx.Enabled = false;
                _engine = RenderEngine.Cpu;
                radioCpu.Checked = true;
                if (_engine != oldEngine) PushHistory();
                ApplyEngineVisibility();
                lblStatus.Text = string.Format(Lang.Get("s.nodx"), DxMandelbrot.LastError);
                return;
            }
        }

        if (!RenderEngineInfo.IsAvailable(_engine)) _engine = RenderEngine.Cpu;
        if (_engine != oldEngine) PushHistory(); // snapshot the outgoing engine render (SPEC §5.8)
        ApplyEngineVisibility();
    }

    private void ExitItem_Click(object? sender, EventArgs e) => Close();

    private void PictureBox_Resize(object? sender, EventArgs e)
    {
        if (_suspendRender || IsDisposed) return;
        RenderAsync();
    }

    private void PictureBox_MouseDown(object? sender, MouseEventArgs e)
    {
        ((Control?)sender)?.Focus();
        if (e.Button is MouseButtons.Left or MouseButtons.Right)
        {
            _dragging = true;
            _dragButton = e.Button;
            _downPos = _lastPos = e.Location;
            _moved = false;
            _dragStartZone = CurrentZone();
            _dragSnapshotPng = CaptureCurrentPng(); // snapshot of the pre-drag image
            _dragStatusText = lblStatus.Text;
        }
    }

    private void PictureBox_MouseMove(object? sender, MouseEventArgs e)
    {
        if (!_dragging) return;
        if (!_moved && Distance(_downPos, e.Location) < DragThresholdPx) return; // still a possible click

        _moved = true;
        var from = _lastPos;
        PanBy(from, e.Location);
        _lastPos = e.Location;
        ShiftView(from, e.Location); // instant feedback under the cursor (linux-c parity); the throttled preview below refines it

        // Throttle: avoids queuing a render for every pixel of movement.
        long now = Environment.TickCount64;
        if (now - _lastPanTick >= PanThrottleMs)
        {
            _lastPanTick = now;
            InvalidateView(preview: true); // bitmap: preview; DirectX: full realtime frame
        }
    }

    private void PictureBox_MouseUp(object? sender, MouseEventArgs e)
    {
        if (!_dragging || e.Button != _dragButton) return;
        _dragging = false;

        if (!_moved)
        {
            // Click without drag: in Julia sets c at point, otherwise zoom.
            if (_julia && e.Button == MouseButtons.Left)
            {
                PushHistory();
                (_jcx, _jcy) = PixelToComplex(e.Location);
                InvalidateView();
            }
            else if (e.Button == MouseButtons.Left)
                ZoomAt(e.Location, 0.5); // zoom in 2x
            else
                ZoomAt(e.Location, 2.0); // zoom out 2x
        }
        else
        {
            if (_dragStartZone != null)
                PushHistory(_dragStartZone, _dragSnapshotPng, _dragStatusText); // pan is committed: can go back
            InvalidateView(); // ensures rendering of the final pan position
        }
    }

    private static double Distance(Point a, Point b)
    {
        double dx = a.X - b.X, dy = a.Y - b.Y;
        return Math.Sqrt(dx * dx + dy * dy);
    }

    private void PictureBox_MouseWheel(object? sender, MouseEventArgs e)
    {
        // Discrete wheel: one 0.7 / 1.43 step per notch (unchanged). Precision
        // trackpads send continuous sub-notch deltas: scale the factor with
        // 0.7^(delta/120) instead of a full step per event (SPEC §5.5).
        // Continuous floods coalesce history entries (and their PNG snapshot
        // capture) to at most one per 400 ms; the zoom itself is unthrottled.
        bool continuous = e.Delta % 120 != 0;
        double factor = continuous
            ? Math.Pow(0.7, e.Delta / 120.0)
            : (e.Delta > 0 ? 0.7 : 1.43);
        bool push = true;
        if (continuous)
        {
            long now = Environment.TickCount64;
            push = now - _lastWheelPushTick >= 400;
            if (push) _lastWheelPushTick = now;
        }
        ZoomAt(e.Location, factor, pushHistory: push);
    }

    private void PictureBox_MouseEnter(object? sender, EventArgs e)
    {
        // The wheel arrives at the focused control: gets focus on mouse enter.
        if (sender is Control c && !c.Focused) c.Focus();
    }

    private void MandelbrotForm_KeyDown(object? sender, KeyEventArgs e)
    {
        if (e.Control || e.Alt) return; // Ctrl+/Alt+ combinations belong to menus (Ctrl+Esc must not cancel)
        if (e.KeyCode == Keys.Escape && _realTimeActive) { _realTimeCts?.Cancel(); return; }
        if (e.KeyCode == Keys.R) Reset();
        else if (e.KeyCode == Keys.S) SavePng();
        else if (e.KeyCode == Keys.Add || e.KeyCode == Keys.Oemplus)
            numIter.Value = Math.Min(numIter.Maximum, numIter.Value + 50);
        else if (e.KeyCode == Keys.Subtract || e.KeyCode == Keys.OemMinus)
            numIter.Value = Math.Max(numIter.Minimum, numIter.Value - 50);
        else if (e.KeyCode is Keys.Left or Keys.Right or Keys.Up or Keys.Down)
        {
            // Keyboard pan (not when adjusting iterations, which
            // already uses up/down arrows): 1/10 of the view, Shift = fine step 1/100.
            if (numIter.Focused) return;
            PushHistory();
            double step = (e.Shift ? 0.01 : 0.1) * _scale;
            if (e.KeyCode == Keys.Left) _centerX -= step;
            else if (e.KeyCode == Keys.Right) _centerX += step;
            else if (e.KeyCode == Keys.Up) _centerY -= step;
            else _centerY += step;
            e.Handled = true;
            InvalidateView();
        }
    }

    protected override void OnHandleCreated(EventArgs e)
    {
        base.OnHandleCreated(e);
        // Enable gesture delivery on the form and both view surfaces
        // (touch messages arrive at the window under the fingers).
        try
        {
            RegisterTouchWindow(Handle, 0);
            RegisterTouchWindow(pictureBox.Handle, 0);
            RegisterTouchWindow(dxPanel.Handle, 0);
        }
        catch
        {
            // No touch support: pinch zoom stays unavailable, wheel still works.
        }
    }

    // Pinch zoom: WM_GESTURE carries GID_ZOOM with a cumulative factor
    // (x100 since gesture begin); each event applies the incremental ratio
    // around the gesture centre. One history entry per gesture (at BEGIN).
    public bool PreFilterMessage(ref Message m)
    {
        if (m.Msg != WmGesture || IsDisposed) return false;
        try { return HandleGesture(m); }
        catch { return false; }
    }

    private bool HandleGesture(Message m)
    {
        // The filter is application-wide: never zoom while a modal dialog
        // owns the UI or while the back-to-set animation is running.
        if (ActiveForm != this || _realTimeActive) return false;
        var gi = new GestureInfo { CbSize = (uint)Marshal.SizeOf<GestureInfo>() };
        if (!GetGestureInfo(m.LParam, ref gi) || gi.DwID != GidZoom) return false;

        Control surface = (_engine == RenderEngine.DirectX && DxMandelbrot.IsReady) ? dxPanel : pictureBox;
        Point p = surface.PointToClient(gi.PtsLocation);

        if ((gi.DwFlags & GidBegin) != 0)
        {
            _gestureZoom = gi.DwArguments;
            _gestureActive = _gestureZoom > 0;
            if (_gestureActive) PushHistory(); // one entry for the whole gesture
            return true;
        }
        if ((gi.DwFlags & GidEnd) != 0)
        {
            _gestureActive = false;
            return true;
        }
        if (!_gestureActive || gi.DwArguments == 0 || _gestureZoom == 0) return true;
        double factor = (double)_gestureZoom / gi.DwArguments; // <1 = fingers spread = zoom in
        _gestureZoom = gi.DwArguments;
        factor = Math.Clamp(factor, 0.5, 2.0);
        if (Math.Abs(factor - 1.0) > 1e-12)
            ZoomAt(p, factor, pushHistory: false);
        return true;
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        Application.RemoveMessageFilter(this);
        SaveSettings();
        _dxTimer.Stop();
        _renderCts?.Cancel();
        _realTimeCts?.Cancel();
        DxMandelbrot.Dispose();
        GpuMandelbrot.Dispose();
        base.OnFormClosing(e);
    }
}
