namespace HolderLinux {

// Lets a view put text on the clipboard without owning the display, so tests can record what was
// copied (or simulate a session with no clipboard).
public interface ITextClipboard : Object {
    // Returns false when no clipboard is available, for example when there is no display.
    public abstract bool set_text(string text);

    // Whether set_secret takes the password off again.
    public virtual bool clears_secrets {
        get { return true; }
    }

    // For a password: clipboard managers are asked not to keep it, and it is taken off again after
    // PasswordClipboard.SECONDS, unless something else has been copied.
    public virtual bool set_secret(string text) {
        return set_text(text);
    }
}

namespace PasswordClipboard {
    internal const uint SECONDS = 60;

    // What to tell the person.
    internal string copy(ITextClipboard clipboard, string password) {
        if (!clipboard.set_secret(password)) return "Couldn't copy the password.";
        return clipboard.clears_secrets ? "Copied. Holder clears it again in a minute."
                                        : "Copied. Once you've pasted it, copy something else over it.";
    }
}

// LCOV_EXCL_START
// GCOVR_EXCL_START
// Thin Gdk clipboard shim: it needs a real display, so it is not unit-testable.
internal class GtkTextClipboard : Object, ITextClipboard {
    // On a Mac, GTK doesn't notice when another app copies something, so clearing could take that
    // off instead of the password.
    public bool clears_secrets {
        get { return PLATFORM != "darwin"; }
    }

    public bool set_text(string text) {
        var display = Gdk.Display.get_default();
        if (display == null) {
            return false;
        }
        display.get_clipboard().set_text(text);
        return true;
    }

    public bool set_secret(string text) {
        var display = Gdk.Display.get_default();
        if (display == null) {
            return false;
        }
        var clipboard = ((!) display).get_clipboard();
        var value = Value(typeof(string));
        value.set_string(text);
        var secret = new Gdk.ContentProvider.union({
            new Gdk.ContentProvider.for_value(value),
            new Gdk.ContentProvider.for_bytes("x-kde-passwordManagerHint", new Bytes("secret".data))
        });
        if (!clipboard.set_content(secret)) return false;
        if (!clears_secrets) return true;
        Timeout.add_seconds(PasswordClipboard.SECONDS, () => {
            if (clipboard.get_content() == secret) clipboard.set_content(null);
            return Source.REMOVE;
        });
        return true;
    }
}
// GCOVR_EXCL_STOP
// LCOV_EXCL_STOP

}
