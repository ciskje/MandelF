using System.Reflection;

namespace MandelbrotViewer;

// Application version in X.Y.Z.B format (lockstep scheme, root AGENTS.md).
// Bump: X = breaking change, Y = new feature, Z = fix/refactor/docs.
// B (build) increments automatically at every compilation (MSBuild target
// in the .csproj, local .build-counter; 0 only for never-compiled sources).
// The UI shows Display: X.Y when Z is 0, else X.Y.Z (build never shown);
// About/log/diagnostics show Full (with build).
public static class AppVersion
{
    public const int Major = 7;
    public const int Minor = 11;
    public const int Patch = 3;
    // Build component: stamped into the assembly version by the
    // IncrementBuildCounter MSBuild target (one increment per compilation).
    public static readonly int Build = Assembly.GetExecutingAssembly().GetName().Version!.Revision;

    public static string Full => $"{Major}.{Minor}.{Patch}.{Build}";

    public static string Display => Patch == 0 ? $"{Major}.{Minor}" : $"{Major}.{Minor}.{Patch}";
}
