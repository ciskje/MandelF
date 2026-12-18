public enum AppVersion {
    public static let major = 7
    public static let minor = 11
    public static let patch = 1
    // Build component (X.Y.Z.B): bumped by packaging/make-app-dmg.sh at
    // every release build (local .build-counter is the source of truth,
    // this constant is stamped from it).
    public static let build = 2
    public static let full = "\(major).\(minor).\(patch).\(build)"
    public static let display = patch == 0 ? "\(major).\(minor)" : "\(major).\(minor).\(patch)"
}
