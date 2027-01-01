namespace HolderLinux {

internal class CardAppendController : Object {
    public signal void toast_requested(string message);

    // In a block of its own, what a program printed stays as it was: "# done" is no heading there.
    public static string as_code_block(string text) {
        // Longer than any row of backticks in the text, so that none of them ends the block.
        var longest = 2;
        var row = 0;
        for (var i = 0; i < text.length; i++) {
            row = text[i] == '`' ? row + 1 : 0;
            longest = int.max(longest, row);
        }
        var fence = string.nfill(longest + 1, '`');
        return "%s\n%s\n%s\n".printf(fence, text, fence);
    }

    public string? build_append_suffix(string existing_text, string? extra_text) {
        if (extra_text == null || extra_text.length == 0) {
            toast_requested("Nothing to copy.");
            return null;
        }

        var needs_gap = existing_text.length > 0 && !existing_text.has_suffix("\n");
        var prefix = needs_gap ? "\n\n" : "\n";
        toast_requested("Copied terminal output into card.");
        return "%s%s".printf(prefix, extra_text);
    }
}

}
