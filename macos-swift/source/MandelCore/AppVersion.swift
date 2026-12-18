public enum AppVersion {
    public static let major = 7
    public static let minor = 12
    public static let patch = 0
    // Build component (X.Y.Z.B): bumped by packaging/make-app-dmg.sh at
    // every release build (local .build-counter is the source of truth,
    // this constant is stamped from it).
    public static let build = 10
    public static let full = "\(major).\(minor).\(patch).\(build)"
    public static let display = patch == 0 ? "\(major).\(minor)" : "\(major).\(minor).\(patch)"
}
