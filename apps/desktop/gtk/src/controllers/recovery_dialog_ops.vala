namespace HolderLinux {

// The recovery dialog only needs these operations from the recovery UI flow.
// Keeping this contract separate lets the adapter remain independently testable.
internal interface IRecoveryDialogOps : Object {
    public abstract bool validate_pin(string pin);
    public abstract string? load_import_payload_from_path(string? path);
    public abstract string import_summary_body(RecoveryTokenImportResult result);
}

// What a project's file says without its password.
namespace ProjectFile {
    private Json.Object? payload_of(string text) {
        try {
            var parser = new Json.Parser();
            parser.load_from_data(text);
            var root = parser.get_root();
            if (root == null || ((!) root).get_node_type() != Json.NodeType.OBJECT) return null;
            var payload = ((!) root).get_object().get_member("payload");
            return payload != null && ((!) payload).get_node_type() == Json.NodeType.OBJECT
                ? ((!) payload).get_object() : null;
        } catch (Error e) {
            return null; // the daemon says what's wrong with it
        }
    }

    // Another kind of file won't open with any password.
    internal bool is_one(string text) {
        try {
            var parser = new Json.Parser();
            parser.load_from_data(text);
            var root = parser.get_root();
            return root != null && ((!) root).get_node_type() == Json.NodeType.OBJECT &&
                ((!) root).get_object().get_string_member_with_default("type", "") == "recovery.key";
        } catch (Error e) {
            return false;
        }
    }

    // An unencrypted project's file holds nothing secret.
    internal bool needs_password(string text) {
        var payload = payload_of(text);
        return payload == null || !((!) payload).has_member("plain_project");
    }

    // Made for someone who was invited, so there is an invitation to accept.
    internal bool names_invitation(string text) {
        var payload = payload_of(text);
        return payload != null && ((!) payload).has_member("github_invitation_id");
    }
}

// Core has the last word on passwords, and reads them the same way however they are typed. This only
// says early what it will say.
namespace RecoveryDialogPin {
    private const int LEAST_CHARACTERS = 12;
    private const string KEEP_SEPARATE = "Keep the password separate from the file.";
    // Say it with these words wherever someone chooses a password, on Android too.
    private const string ADVICE =
        "Longer passwords are harder to guess. A few unrelated words are better than a short number. " +
        KEEP_SEPARATE + " Spaces and capital letters don't matter.";

    // Beside a password for a new file. One that Holder made up needs no advice on choosing it.
    internal string advice(string password, bool own) {
        if (!own) return KEEP_SEPARATE;
        return is_long_enough(password) ? ADVICE : "Use at least %d characters. %s".printf(LEAST_CHARACTERS, ADVICE);
    }

    // Counts as Core does (Password.cpp), which refuses a shorter one.
    internal bool is_long_enough(string password) {
        return visible_characters(visible_characters(password).normalize(-1, NormalizeMode.ALL_COMPOSE))
            .char_count() >= LEAST_CHARACTERS;
    }

    private string visible_characters(string text) {
        var visible = new StringBuilder();
        unichar c;
        for (var i = 0; text.get_next_char(ref i, out c);) {
            if (!c.isspace() && !is_invisible(c)) visible.append_unichar(c);
        }
        return visible.str;
    }

    // Marks that are seen, such as vowel signs in Hindi, count.
    private bool is_invisible(unichar c) {
        return c.type() == UnicodeType.FORMAT || c == 0x34f || c == 0x115f || c == 0x1160 || c == 0x17b4 ||
            c == 0x17b5 || (c >= 0x180b && c <= 0x180f) || c == 0x3164 || (c >= 0xfe00 && c <= 0xfe0f) ||
            c == 0xffa0 || (c >= 0xe0000 && c <= 0xe0fff);
    }

    // To open a file, any password will do.
    internal bool is_submittable(string pin) {
        return pin.strip().length > 0;
    }
}

}
