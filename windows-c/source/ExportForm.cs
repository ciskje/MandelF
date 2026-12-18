using System.Drawing.Imaging;

namespace MandelbrotViewer;

// High-resolution PNG export of the current view: offscreen render with the
// active engine (CPU/CUDA/DirectX) at the chosen width, saved as PNG.
// Supersampling is computed per tile to keep temporary memory bounded;
// cancellable during the render.
public partial class ExportForm : Form
{
    private const int TileSize = 512;
    private const int CustomPreset = 10; // index of "Custom…" (after the phone presets)

    private readonly double _cx, _cy, _scale;
    private readonly int _maxIter;
    private readonly Palette _palette;
    private readonly int _aa;
    private readonly bool _useCuda;
    private readonly bool _useDirectX;
    private readonly bool _julia;
    private readonly double _jcx, _jcy;
    private readonly int _viewW0, _viewH0;
    private bool _settingCustom; // guards the ctor's initial W/H fill
    private CancellationTokenSource? _cts;
    private bool _rendering;
    private readonly ToolTip _tips = new();

    // Default screenshot name shared by quick-save and export (§5.7):
    // mandelf-{w}x{h}-aa{k}x-{hash}.png — output size, AA factor and a short
    // unique suffix so repeated saves never overwrite.
    internal static string ShotFileName(int w, int h, int aa)
    {
        string hash = Guid.NewGuid().ToString("N")[..8];
        return $"mandelf-{w}x{h}-aa{aa}x-{hash}.png";
    }

    // Shared AA dropdown contents (As view + 1x..8x), preserving selection.
    internal static void FillAaCombo(ComboBox cmb)
    {
        int sel = cmb.SelectedIndex;
        cmb.Items.Clear();
        cmb.Items.Add(Lang.Get("e.a0"));
        foreach (string a in new[] { "1x", "2x", "4x", "8x" }) cmb.Items.Add(a);
        cmb.SelectedIndex = sel;
    }

    public ExportForm(double cx, double cy, double scale, int maxIter, Palette palette, int aa,
        RenderEngine engine, bool useCuda, bool useDouble, Size viewSize,
        bool julia = false, double juliaCx = 0, double juliaCy = 0, int presetDefault = -1,
        int customW = 0, int customH = 0)
    {
        InitializeComponent();
        components.Add(_tips);
        if (presetDefault >= 0 && presetDefault < cmbPreset.Items.Count)
            cmbPreset.SelectedIndex = presetDefault; // screenshot: starts from 4K display, all free
        Program.ApplyIcon(this);

        _cx = cx;
        _cy = cy;
        _scale = scale;
        _maxIter = maxIter;
        _palette = palette;
        _aa = Math.Max(1, aa);
        _useCuda = useCuda;
        _useDirectX = engine == RenderEngine.DirectX && DxMandelbrot.IsReady;
        radPrec32.Checked = !useDouble;
        radPrec64.Checked = useDouble;
        rowPrec.Enabled = _useCuda || UseCpu; // precision matters for CUDA and CPU (DX = float)
        _julia = julia;
        _jcx = juliaCx;
        _jcy = juliaCy;
        _viewW0 = Math.Max(320, viewSize.Width);
        _viewH0 = Math.Max(240, viewSize.Height);
        // Custom boxes start from the last used custom size (persisted),
        // falling back to the view size when none was ever entered.
        bool stored = customW is >= 320 and <= 16384 && customH is >= 320 and <= 16384;
        _settingCustom = true;
        txtW.Text = (stored ? customW : _viewW0).ToString();
        txtH.Text = (stored ? customH : _viewH0).ToString();
        _settingCustom = false;
        ApplyLang();
        UpdateCustomEnabled();
        SyncBoxesToPreset();
        UpdateEngineLabel();
        UpdateInfo();
    }

    private void ApplyLang()
    {
        Text = Lang.Get("e.title");
        lblPreset.Text = Lang.Get("e.preset");
        lblCustom.Text = Lang.Get("e.size");
        lblX.Text = Lang.Get("e.by");
        lblAA.Text = Lang.Get("e.aa");
        lblPrec.Text = Lang.Get("e.prec");
        radPrec32.Text = Lang.Get("e.p32");
        radPrec64.Text = Lang.Get("e.p64");
        btnStart.Text = Lang.Get(_rendering ? "b.cancel" : "b.start");
        btnClose.Text = Lang.Get("b.close");
        int preset = cmbPreset.SelectedIndex;
        cmbPreset.Items.Clear();
        for (int i = 0; i <= CustomPreset; i++) cmbPreset.Items.Add(Lang.Get("e.p" + i));
        cmbPreset.SelectedIndex = preset;
        FillAaCombo(cmbAAExp);
        _tips.SetToolTip(cmbPreset, Lang.Get("tt.epreset"));
        _tips.SetToolTip(txtW, Lang.Get("tt.esize"));
        _tips.SetToolTip(txtH, Lang.Get("tt.esize"));
        _tips.SetToolTip(cmbAAExp, Lang.Get("tt.eaa"));
        _tips.SetToolTip(radPrec32, Lang.Get("tt.p32"));
        _tips.SetToolTip(radPrec64, Lang.Get("tt.p64"));
        _tips.SetToolTip(btnStart, Lang.Get("tt.dstart"));
        _tips.SetToolTip(btnClose, Lang.Get("tt.bclose"));
    }

    // Precision selected in this dialog (read on the UI thread; the render
    // worker receives a captured copy). Enabled with CUDA and CPU engines.
    private bool UseDouble => radPrec64.Checked;

    // Last custom size actually rendered (0 until a Custom render starts);
    // the main form persists it to settings after the dialog closes.
    public int LastCustomW { get; private set; }
    public int LastCustomH { get; private set; }

    // CPU engine is active when neither GPU engine is (no stored flag).
    private bool UseCpu => !_useCuda && !_useDirectX;

    private void UpdateEngineLabel()
    {
        string engineLabel = _useCuda ? $"CUDA {(UseDouble ? "64-bit" : "32-bit")}"
            : _useDirectX ? "DirectX" : $"CPU {(UseDouble ? "64-bit" : "32-bit")} {Mandelbrot.CpuSimdLabel}";
        string modeLabel = _julia ? string.Format(Lang.Get("e.julia"), _jcx.ToString("+0.000000;-0.000000"), _jcy.ToString("+0.000000;-0.000000")) : Lang.Get("e.mandel");
        lblInfo.Text = string.Format(Lang.Get("e.engline"), engineLabel, modeLabel, _palette, _maxIter) +
            Lang.Get("e.tilenote");
    }

    private void Prec_CheckedChanged(object? sender, EventArgs e) => UpdateEngineLabel();

    // 4K display preset (SPEC §6.2): long side 3840 at the current screen
    // aspect — wallpaper-ready. Replaces the old "Current view" preset.
    internal static void Display4K(out int w, out int h)
    {
        var scr = (ActiveForm is Control c ? Screen.FromControl(c) : null)?.Bounds
            ?? Screen.PrimaryScreen!.Bounds;
        int sw = Math.Max(1, scr.Width), sh = Math.Max(1, scr.Height);
        if (sw >= sh) { w = 3840; h = Math.Max(1, (int)Math.Round(3840.0 * sh / sw)); }
        else { h = 3840; w = Math.Max(1, (int)Math.Round(3840.0 * sw / sh)); }
    }

    // Requested resolution and AA: preset or validated custom boxes.
    // SPEC §6.2: custom sizes are accepted over the whole 320..16384 range
    // (no output-size refusal; the tiled render bounds tile memory).
    private string _resolveError = "e.invalid";
    private bool ResolveSettings(out int w, out int h, out int reqAa, out int effAa)
    {
        w = h = reqAa = effAa = 0;
        _resolveError = "e.invalid";
        switch (cmbPreset.SelectedIndex)
        {
            case 0: Display4K(out w, out h); break; // 4K display
            case 1: w = 1920; h = 1080; break; // Full HD
            case 2: w = 2560; h = 1440; break; // 2K
            case 3: w = 3840; h = 2160; break; // 4K
            case 4: w = 7680; h = 4320; break; // 8K
            case 5: w = 7680; h = 2160; break; // double 4K 16:9+16:9
            case 6: w = 1080; h = 2400; break; // Motorola Edge 50 Fusion (portrait)
            case 7: w = 1272; h = 2772; break; // Motorola Edge 70 Pro (portrait)
            case 8: w = 1440; h = 3168; break; // OnePlus 8 Pro (portrait)
            case 9: w = 1080; h = 1920; break; // OnePlus 5 (portrait)
            case CustomPreset: // custom: strict validation
                if (!int.TryParse(txtW.Text.Trim(), out w)
                    || !int.TryParse(txtH.Text.Trim(), out h)
                    || w < 320 || w > 16384 || h < 320 || h > 16384)
                    return false;
                break;
            default: Display4K(out w, out h); break; // 4K display (safe fallback)
        }
        reqAa = cmbAAExp.SelectedIndex <= 0 ? _aa : 1 << (cmbAAExp.SelectedIndex - 1);
        effAa = reqAa;
        return true;
    }

    private void UpdateInfo()
    {
        if (!ResolveSettings(out int w, out int h, out int reqAa, out int effAa))
        {
            lblResult.Text = Lang.Get(_resolveError);
            return;
        }
        double mpixel = w * (double)h / 1e6;
        lblResult.Text = string.Format(Lang.Get("e.info"), w, h, mpixel.ToString("0.#"),
            effAa, (w * (long)effAa * h * effAa / 1e6).ToString("0.#"));
    }

    private void CmbPreset_Changed(object? sender, EventArgs e)
    {
        SyncBoxesToPreset();
        UpdateCustomEnabled();
        UpdateInfo();
    }

    // The W/H boxes always show the currently resolved size: picking a
    // fixed preset copies its dimensions into the boxes (typing in them
    // switches back to Custom, see CmbWidth_Changed).
    private void SyncBoxesToPreset()
    {
        if (cmbPreset.SelectedIndex == CustomPreset) return;
        if (!ResolveSettings(out int w, out int h, out _, out _)) return;
        _settingCustom = true;
        txtW.Text = w.ToString();
        txtH.Text = h.ToString();
        _settingCustom = false;
    }

    private void UpdateCustomEnabled()
    {
        // W/H stay editable in every preset: typing switches to Custom
        // (see CmbWidth_Changed). The boxes double as the Custom template.
        txtW.Enabled = true;
        txtH.Enabled = true;
    }

    private void CmbWidth_Changed(object? sender, EventArgs e)
    {
        // Custom sizes are always reachable: editing W/H while a fixed
        // preset is selected switches to Custom instead of being ignored.
        // (The AA combo shares this handler for its info refresh; only
        // edits from the W/H boxes may switch the preset.)
        if (!ReferenceEquals(sender, txtW) && !ReferenceEquals(sender, txtH))
        {
            UpdateInfo();
            return;
        }
        if (_settingCustom) { UpdateInfo(); return; }
        if (cmbPreset.SelectedIndex != CustomPreset)
            cmbPreset.SelectedIndex = CustomPreset; // fires CmbPreset_Changed -> UpdateInfo
        else
            UpdateInfo();
    }

    private async void BtnStart_Click(object? sender, EventArgs e)
    {
        if (_rendering) { _cts?.Cancel(); return; }
        if (!ResolveSettings(out int w, out int h, out _, out int effAa))
        {
            lblResult.Text = Lang.Get(_resolveError);
            return;
        }
        if (cmbPreset.SelectedIndex == CustomPreset) { LastCustomW = w; LastCustomH = h; }

        _rendering = true;
        _cts = new CancellationTokenSource();
        var token = _cts.Token;
        bool useDouble = UseDouble; // capture on the UI thread (worker must not touch controls)
        btnStart.Text = Lang.Get("b.cancel");
        btnClose.Enabled = false;
        // Live tile progress (parity with macos-swift 7.8.3): determinate bar.
        int tilesX = (w + TileSize - 1) / TileSize, tilesY = (h + TileSize - 1) / TileSize;
        progressBar.Style = ProgressBarStyle.Continuous;
        progressBar.Maximum = Math.Max(1, tilesX * tilesY);
        progressBar.Value = 0;
        progressBar.Visible = true;
        var tileProgress = new Progress<int>(done =>
        {
            if (!token.IsCancellationRequested && !IsDisposed)
                progressBar.Value = Math.Min(progressBar.Maximum, done);
        });
        lblResult.Text = string.Format(Lang.Get("e.rendering"), w, h, effAa);

        try
        {
            Bitmap? bmp = await Task.Run(() => RenderExport(w, h, effAa, useDouble, token, tileProgress), token);
            try
            {
                if (IsDisposed) return;
                token.ThrowIfCancellationRequested();
                if (bmp == null)
                {
                    lblResult.Text = Lang.Get("e.failed");
                    return;
                }
                using var dlg = new SaveFileDialog
                {
                    Filter = Lang.Get("f.png"),
                    FileName = ShotFileName(w, h, effAa),
                    DefaultExt = "png",
                };
                if (dlg.ShowDialog(this) != DialogResult.OK) return;
                bmp.Save(dlg.FileName, ImageFormat.Png);
                lblResult.Text = string.Format(Lang.Get("e.saved"), w, h, effAa, Path.GetFileName(dlg.FileName));
                // No auto-close after save (SPEC §6.2 does not specify one):
                // the dialog stays open for another export or explicit Close.
            }
            finally
            {
                bmp?.Dispose();
            }
        }
        catch (OperationCanceledException)
        {
            lblResult.Text = Lang.Get("e.cancelled");
        }
        catch (Exception ex)
        {
            lblResult.Text = string.Format(Lang.Get("e.error"), ex.Message);
        }
        finally
        {
            _cts?.Dispose();
            _cts = null;
            _rendering = false;
            btnStart.Text = Lang.Get("b.start");
            btnClose.Enabled = true;
            progressBar.Visible = false;
        }
    }

    // Renders the view at the chosen resolution with the active engine
    // (null when DirectX is not ready; the DX preview is synchronous and not cancellable
    // - closing discards the result).
    private Bitmap? RenderExport(int w, int h, int aa, bool useDouble, CancellationToken ct, IProgress<int>? progress = null)
    {
        ct.ThrowIfCancellationRequested();
        var result = new Bitmap(w, h, PixelFormat.Format32bppArgb);
        int done = 0;
        try
        {
            for (int y = 0; y < h; y += TileSize)
            {
                int tileH = Math.Min(TileSize, h - y);
                for (int x = 0; x < w; x += TileSize)
                {
                    ct.ThrowIfCancellationRequested();
                    int tileW = Math.Min(TileSize, w - x);
                    using var tile = new Bitmap(tileW, tileH, PixelFormat.Format32bppArgb);
                    if (_useCuda)
                    {
                        GpuMandelbrot.RenderTile(tile, _cx, _cy, _scale, _maxIter, _palette, aa, useDouble,
                            ct, x, y, w, h, _jcx, _jcy, _julia);
                    }
                    else if (_useDirectX)
                    {
                        using Bitmap? rendered = DxMandelbrot.RenderPreviewToBitmap(_cx, _cy, _scale, tileW, tileH,
                            _maxIter, aa, _palette, w, h, x, y, _jcx, _jcy, _julia);
                        if (rendered == null)
                            throw new InvalidOperationException("DirectX tile render failed.");
                        CopyTile(rendered, tile, 0, 0);
                    }
                    else
                    {
                        Mandelbrot.RenderTile(tile, _cx, _cy, _scale, _maxIter, _palette, aa, ct,
                            x, y, w, h, _jcx, _jcy, _julia, useDouble);
                    }
                    CopyTile(tile, result, x, y);
                    progress?.Report(Interlocked.Increment(ref done));
                }
            }
            return result;
        }
        catch
        {
            result.Dispose();
            throw;
        }
    }

    private static void CopyTile(Bitmap source, Bitmap destination, int destinationX, int destinationY)
    {
        using var g = Graphics.FromImage(destination);
        g.DrawImageUnscaled(source, destinationX, destinationY);
    }

    private void BtnClose_Click(object? sender, EventArgs e)
    {
        _cts?.Cancel();
        Close();
    }

    protected override void OnFormClosing(FormClosingEventArgs e)
    {
        _cts?.Cancel();
        base.OnFormClosing(e);
    }
}
