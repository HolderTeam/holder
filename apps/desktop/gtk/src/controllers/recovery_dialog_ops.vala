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

namespace RecoveryDialogPin {
    // Advice, not a rule: the person chooses how strong a password their project needs. Say it with
    // these words wherever a password is chosen, on Android too.
    public const string ADVICE =
        "Longer passwords are harder to guess. A few unrelated words are better than a short number. " +
        "Keep the password separate from the file.";

    internal string normalize(string pin) {
        return pin.strip();
    }

    internal bool is_submittable(string pin) {
        return normalize(pin).length > 0;
    }
}

}
