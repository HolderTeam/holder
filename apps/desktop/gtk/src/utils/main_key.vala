namespace HolderLinux {

// The key that shortcuts are pressed with: ⌘ on a Mac, Ctrl elsewhere. GTK's <Primary> is Ctrl on a
// Mac too.
internal class MainKey {
    public static Gdk.ModifierType mask(bool mac = PLATFORM == "darwin") {
        return mac ? Gdk.ModifierType.META_MASK : Gdk.ModifierType.CONTROL_MASK;
    }

    public static bool held(Gdk.ModifierType state, bool mac = PLATFORM == "darwin") {
        return (state & mask(mac)) != 0;
    }

    public static string accel(string key, bool mac = PLATFORM == "darwin") {
        return (mac ? "<Meta>" : "<Primary>") + key;
    }

    // ⌘H hides the app on a Mac.
    public static string[] find_replace_accels(bool mac = PLATFORM == "darwin") {
        if (mac) return { accel("f", mac) };
        return { accel("f", mac), accel("h", mac) };
    }

    // The state as it would be with Ctrl as the main key, so that one table of keys does for all.
    // On a Mac, Ctrl itself is then one of the other keys, as Super is.
    public static Gdk.ModifierType as_ctrl(Gdk.ModifierType state, bool mac = PLATFORM == "darwin") {
        if (!mac) return state;
        var same = state & ~(Gdk.ModifierType.META_MASK | Gdk.ModifierType.CONTROL_MASK);
        if ((state & Gdk.ModifierType.META_MASK) != 0) same |= Gdk.ModifierType.CONTROL_MASK;
        if ((state & Gdk.ModifierType.CONTROL_MASK) != 0) same |= Gdk.ModifierType.SUPER_MASK;
        return same;
    }

    // In a terminal Ctrl belongs to the program in it, so elsewhere than on a Mac it takes Shift too.
    public static bool held_in_terminal(Gdk.ModifierType state, bool mac = PLATFORM == "darwin") {
        var ctrl_shift = Gdk.ModifierType.CONTROL_MASK | Gdk.ModifierType.SHIFT_MASK;
        if (!mac) return (state & ctrl_shift) == ctrl_shift;
        var all = ctrl_shift | Gdk.ModifierType.ALT_MASK | Gdk.ModifierType.META_MASK;
        return (state & all) == Gdk.ModifierType.META_MASK;
    }
}

}
