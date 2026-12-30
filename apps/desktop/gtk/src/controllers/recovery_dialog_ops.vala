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

    internal bool is_long_enough(string password) {
        var count = 0;
        unichar c;
        for (var i = 0; password.get_next_char(ref i, out c);) {
            if (!c.isspace() && !c.iszerowidth()) count++;
        }
        return count >= LEAST_CHARACTERS;
    }

    // To open a file, any password will do.
    internal bool is_submittable(string pin) {
        return pin.strip().length > 0;
    }
}

}
