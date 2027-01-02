namespace HolderLinux {

// What differs between two versions of some code, line by line.
public class CodeChanges : Object {
    // Comparing takes the product of the two, so much longer ones are shown whole, old and then new.
    private const int MOST_LINES = 2000;

    // Each line starts with "- " if only the old code has it, "+ " if only the new has, or "  ".
    public static string[] between(string before, string after) {
        string[] old_lines = lines_of(before);
        string[] new_lines = lines_of(after);
        string[] changes = {};
        if (old_lines.length > MOST_LINES || new_lines.length > MOST_LINES) {
            foreach (unowned var line in old_lines) changes += "- " + line;
            foreach (unowned var line in new_lines) changes += "+ " + line;
            return changes;
        }
        // The length of what both have in common from each pair of lines on.
        var common = new int[old_lines.length + 1, new_lines.length + 1];
        for (var i = old_lines.length - 1; i >= 0; i--) {
            for (var j = new_lines.length - 1; j >= 0; j--) {
                common[i, j] = old_lines[i] == new_lines[j]
                    ? common[i + 1, j + 1] + 1 : int.max(common[i + 1, j], common[i, j + 1]);
            }
        }
        var at = 0;
        var to = 0;
        while (at < old_lines.length || to < new_lines.length) {
            if (at < old_lines.length && to < new_lines.length && old_lines[at] == new_lines[to]) {
                changes += "  " + old_lines[at];
                at++;
                to++;
            } else if (to >= new_lines.length
                       || (at < old_lines.length && common[at + 1, to] >= common[at, to + 1])) {
                changes += "- " + old_lines[at++];
            } else {
                changes += "+ " + new_lines[to++];
            }
        }
        return changes;
    }

    // Only what changed, with the two lines before and after it. "…" stands for the rest.
    public static string[] shortened(string[] changes) {
        string[] kept = {};
        var left_out = false;
        for (var i = 0; i < changes.length; i++) {
            var near = false;
            for (var j = int.max(0, i - 2); j <= int.min(changes.length - 1, i + 2); j++)
                near = near || !changes[j].has_prefix("  ");
            if (near) kept += changes[i];
            else if (!left_out) kept += "…";
            left_out = !near;
        }
        return kept;
    }

    private static string[] lines_of(string code) {
        var text = code.has_suffix("\n") ? code.substring(0, code.length - 1) : code;
        return text == "" ? new string[0] : text.split("\n");
    }
}

}
