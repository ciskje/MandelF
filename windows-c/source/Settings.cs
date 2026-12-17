using System.Text.Json;

namespace MandelbrotViewer;

// Settings persisted between launches
// (%APPDATA%\MandelbrotViewer\settings.json).
public sealed class AppSettings
{
    public bool IterAuto { get; set; }
    public int MaxIter { get; set; } = 256;
    public int Palette { get; set; }
    public int AaIndex { get; set; }
    public string Engine { get; set; } = nameof(RenderEngine.Cuda);
    // Chosen video card ("" = auto).
    public string Gpu { get; set; } = "";
    // CUDA precision: true = single 32-bit (float), false = double 64-bit (default).
    public bool Single { get; set; }
    // Active Julia mode.
    public bool Julia { get; set; }
    // Julia constant c (real part).
    public double Jcx { get; set; } = -0.7;
    // Julia constant c (imaginary part).
    public double Jcy { get; set; } = 0.27015;
    public int WinX { get; set; }
    public int WinY { get; set; }
    public int WinW { get; set; }
    public int WinH { get; set; }
    public bool Maximized { get; set; }
    // UI language: "auto" = system UI language when EFIGS, else English;
    // or an explicit "en|fr|it|de|es" code (SPEC §5.13).
    public string Language { get; set; } = "auto";
    // Last custom export size (0 = never used; valid range 320...16384).
    public int CustomW { get; set; }
    public int CustomH { get; set; }

    private static string FilePath => Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData),
        "MandelbrotViewer", "settings.json");

    public static AppSettings Load()
    {
        try
        {
            string path = FilePath;
            if (!File.Exists(path)) return new AppSettings();
            string json = File.ReadAllText(path);
            return JsonSerializer.Deserialize<AppSettings>(json) ?? new AppSettings();
        }
        catch
        {
            return new AppSettings(); // missing or corrupt file: defaults
        }
    }

    public void Save()
    {
        // Minimal validation: never persist absurd values.
        MaxIter = Math.Clamp(MaxIter, 50, 50000);
        if (CustomW < 320 || CustomW > 16384 || CustomH < 320 || CustomH > 16384)
        {
            CustomW = 0;
            CustomH = 0;
        }

        string path = FilePath;
        Directory.CreateDirectory(Path.GetDirectoryName(path)!);
        string json = JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true });
        // Crash-safe: write temp + rename, so a kill mid-write never leaves
        // a truncated settings.json behind (linux-c does the same).
        string tmp = path + ".tmp";
        File.WriteAllText(tmp, json);
        File.Move(tmp, path, overwrite: true);
    }
}
