namespace HolderLinux {

public enum ProjectHistoryItemKind {
    CARD,
    RESOURCE,
    AI_THREAD,
    TEXT
}

// One affected path. Card, resource and AI-thread paths carry the id to open.
public class ProjectHistoryItem : Object {
    public string text { get; construct; }
    public ProjectHistoryItemKind item_kind { get; construct; }
    public string? target_id { get; construct; }
    public bool dimmed { get; construct; }

    public ProjectHistoryItem(string text,
                              ProjectHistoryItemKind item_kind,
                              string? target_id,
                              bool dimmed) {
        Object(text: text, item_kind: item_kind, target_id: target_id, dimmed: dimmed);
    }
}

public class ProjectHistoryPresentation : Object {
    public string title { get; construct; }
    public string meta { get; construct; }
    // "Other Git changes (N)" line, or null when nothing unrecognised changed.
    public string? unknown_text { get; construct; }
    // Expander label, or null when the activity lists no affected paths.
    public string? affected_label { get; construct; }
    public ProjectHistoryItem[] items;

    public ProjectHistoryPresentation(string title,
                                      string meta,
                                      string? unknown_text,
                                      string? affected_label,
                                      ProjectHistoryItem[] items) {
        Object(title: title, meta: meta, unknown_text: unknown_text, affected_label: affected_label);
        this.items = items;
    }
}

public class ProjectHistoryPresenter { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public const string EMPTY_TEXT = "No project activity yet";

    public static string assignment_summary(AssistantAssignment entry) {
        if (entry.changes.length == 0) return "Assignment record unavailable";
        var cards = new Gee.HashSet<string>();
        int saved = 0;
        int reversed = 0;
        int existing = 0;
        bool attention = false;
        foreach (var change in entry.changes) {
            if (change.saved()) {
                saved++;
                cards.add(change.card_id);
                if (change.commit_oid == "") attention = true;
            } else if (change.status == "existing" || change.status == "duplicate") {
                existing++;
            } else if (entry.delegation_status == "" || change.status == "uncertain") {
                attention = true;
            }
            if (change.undo_status == "undone") {
                reversed++;
                if (change.undo_oid == "") attention = true;
            } else if (change.undo_status != "") attention = true;
        }
        string count = cards.size == 1 ? "1 card" : "%d cards".printf(cards.size);
        string result = "%d of %d saved".printf(saved, entry.changes.length);
        if (reversed > 0) result += " · %d undone".printf(reversed);
        if (entry.delegation_status != "") {
            bool links = entry.changes[0].kind == "link";
            bool summaries = entry.changes[0].kind == "create";
            var kind = links ? AssignmentKind.LINKS : AssignmentKind.TAGS;
            if (summaries) kind = AssignmentKind.SUMMARIES;
            if (links && entry.delegation_status != "running") result = "Links · " + result;
            if (summaries && entry.delegation_status != "running") result = "Summary cards · " + result;
            if (existing > 0) {
                if (summaries) result += " · %d skipped due to matching titles".printf(existing);
                else result += links ? " · %d already linked".printf(existing)
                                     : " · %d already tagged".printf(existing);
            }
            int remaining = entry.changes.length - saved - existing;
            if (remaining > 0 && entry.delegation_status != "running" && entry.delegation_status != "locked")
                result += " · %d left for review".printf(remaining);
            if (attention) result += " · Needs attention";
            return AssignmentPermission.outcome(entry.delegation_status, kind) + " · " + result;
        }
        if (attention) result += " · Needs attention";
        return count + " · " + result;
    }

    public static string assignment_operation(string kind) {
        switch (kind) {
            case "create": return "Create card";
            case "edit": return "Edit card";
            case "link": return "Add link";
            case "tag": return "Add tag";
            default: return "Change";
        }
    }

    public static string assignment_outcome(string status) {
        switch (status) {
            case "added":
            case "created":
            case "updated": return "Saved";
            case "undone": return "Undone";
            case "existing":
            case "duplicate": return "Already present";
            case "locked": return "Blocked by Git";
            case "uncertain": return "Save unconfirmed — check history";
            case "awaiting_model": return "Waiting for the assistant";
            case "discarded": return "Stopped before saving";
            case "review": return "Left for review";
            case "not_attempted": return "Not attempted";
            case "undo_pending": return "Undo pending";
            case "dependent": return "Undo the related tags and links first";
            case "unavailable": return "Original save unavailable";
            case "history_limit": return "Too many later saves to verify this change safely";
            case "outside_history": return "Original save is outside the current project history";
            case "not_selected": return "Kept by choice";
            case "stale": return "History changed. Preview again.";
            case "kept": return "Kept to protect later work";
            case "target_changed": return "Skipped because the destination changed";
            case "changed": return "Skipped because the card changed";
            case "missing": return "Card unavailable";
            default: return "Not saved";
        }
    }

    public static string undo_description(AssistantAssignment entry, AssignmentChange change,
                                          AssignmentUndoChange result) {
        var title = result.title == "" ? change.card_id : result.title;
        var label = title + " · ";
        if (entry.delegation_status != "" && change.kind == "link" && result.title != "")
            label += change.card_id + " · ";
        if (result.status == "ready") {
            switch (change.kind) {
                case "tag": return label + "Remove #" + result.value;
                case "link":
                    if (result.target_title.strip() == "") return label + "Remove link to " + result.value;
                    return label + "Remove link to “%s” · %s".printf(result.target_title, result.value);
                default: return label + "Restore the previous text";
            }
        }
        if (result.status == "trash") return "Move “%s” to Trash".printf(title);
        if (result.status == "dependent") {
            var text = label + assignment_outcome(result.status);
            foreach (var other in entry.changes) {
                if (!other.saved() || other.undo_status == "undone" || other.kind == "create") continue;
                if (other.card_id == change.card_id || other.target_id == change.card_id)
                    text += "\n" + assignment_operation(other.kind) + " · " + HistoryPresenter.short_oid(other.commit_oid);
            }
            return text;
        }
        return label + assignment_operation(change.kind) + " · " + assignment_outcome(result.status);
    }

    public static string assignment_diff(CardHistoryComparison comparison) {
        var text = new StringBuilder();
        var title = comparison.to_version.exists ? comparison.to_version.title : comparison.from_version.title;
        text.append(title);
        foreach (var line in HistoryPresenter.shown_lines(comparison)) {
            text.append_printf("\n%s %s", line.origin, line.text);
        }
        if (comparison.truncated) text.append("\nDiff shortened");
        return text.str;
    }

    public static ProjectHistoryPresentation present(ProjectHistoryActivity activity) {
        var kinds = "";
        int unknown_paths = 0;
        foreach (var object in activity.affected_objects) {
            if (object.kind == "unknown") {
                unknown_paths += object.items.length;
                continue;
            }
            var label = object.kind.replace("_", " ");
            if (kinds.length > 0) kinds += " · ";
            kinds += "%s (%d)".printf(label, object.items.length);
        }
        var merge_context = activity.is_merge
            ? "Merged from %d parent%s".printf(
                activity.parent_oids.length, activity.parent_oids.length == 1 ? "" : "s"
            )
            : "";
        var meta = "%s · %s".printf(
            HistoryPresenter.format_when(activity.committed_at), activity.author_label
        );
        if (merge_context != "") meta += " · " + merge_context;
        if (kinds != "") meta += " · " + kinds;

        int affected_count = 0;
        foreach (var object in activity.affected_objects) affected_count += object.items.length;

        ProjectHistoryItem[] items = {};
        foreach (var object in activity.affected_objects) {
            foreach (var path in object.items) {
                items += present_path(object.kind, path);
            }
        }

        return new ProjectHistoryPresentation(
            activity.is_merge ? "Merged: " + activity.message : activity.message,
            meta,
            unknown_paths > 0 ? "Other Git changes (%d)".printf(unknown_paths) : null,
            affected_count > 0
                ? "Show %d affected item%s".printf(affected_count, affected_count == 1 ? "" : "s")
                : null,
            items
        );
    }

    public static ProjectHistoryItem present_path(string object_kind, ProjectHistoryAffectedPath path) {
        var kind = object_kind == "unknown" ? "Other Git change" : object_kind.replace("_", " ");
        var describes_object = object_kind == "card" || object_kind == "resource"
            || object_kind == "ai_data" || object_kind == "project_settings";
        var text = "%s: %s".printf(kind, path.path);
        if (describes_object && path.title != null && path.title != "") {
            text = "%s: %s — %s".printf(kind, path.title, path.path);
        }
        if (describes_object && path.detail != null && path.detail != "") {
            text += " · " + path.detail;
        }
        var card_id = path_id(object_kind, path.path, "cards/", ".md");
        if (card_id != null) {
            return new ProjectHistoryItem(text, ProjectHistoryItemKind.CARD, card_id, false);
        }
        var resource_id = path_id(object_kind, path.path, "resources/", ".json");
        if (resource_id != null) {
            return new ProjectHistoryItem(text, ProjectHistoryItemKind.RESOURCE, resource_id, false);
        }
        var thread_id = path_id(object_kind, path.path, "ai_threads/", ".json");
        if (thread_id != null) {
            return new ProjectHistoryItem(text, ProjectHistoryItemKind.AI_THREAD, thread_id, false);
        }
        return new ProjectHistoryItem(text, ProjectHistoryItemKind.TEXT, null, object_kind == "unknown");
    }

    // The object id embedded in a repository path, only for the object kind that owns the
    // folder ("cards/<id>.md" for cards, and so on).
    public static string? path_id(string kind, string path, string prefix, string suffix) {
        if ((kind != "card" && prefix == "cards/") ||
            (kind != "resource" && prefix == "resources/") ||
            (kind != "ai_data" && prefix == "ai_threads/")) return null;
        if (!path.has_prefix(prefix) || !path.has_suffix(suffix)) return null;
        var filename = Path.get_basename(path);
        return filename.substring(0, filename.length - suffix.length);
    }
}

}
