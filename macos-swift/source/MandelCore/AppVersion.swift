public enum AppVersion {
    public static let major = 7
    public static let minor = 8
    public static let patch = 5
    public static let full = "\(major).\(minor).\(patch)"
    public static let display = patch == 0 ? "\(major).\(minor)" : full
}
