public enum AppVersion {
    public static let major = 7
    public static let minor = 7
    public static let patch = 1
    public static let full = "\(major).\(minor).\(patch)"
    public static let display = patch == 0 ? "\(major).\(minor)" : full
}
