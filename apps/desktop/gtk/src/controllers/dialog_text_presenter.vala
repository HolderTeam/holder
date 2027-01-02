namespace HolderLinux {

internal class DialogTextPresenter : Object { // LCOV_EXCL_LINE: declaration-only coverage artifact
    public static string update_prompt_body(string message, string version, string current_version) {
        return "%s\n\nHolder %s is available. You are running %s.".printf(
            message,
            version,
            current_version
        );
    }

    public const string REPOSITORY_LOCKED_TITLE = "Project Locked by Git";
    public const string REPOSITORY_LOCKED_BODY =
        "Holder can’t change this project. Another program, such as a Git client, may be using it. "
        + "If so, let it finish, then try again.\n\n"
        + "If nothing else is using it, a program probably stopped before it finished and left a lock "
        + "behind. You can remove the lock. Your cards and history stay as they are.";

    public static string move_to_trash_body(string card_title) {
        return "Move \"%s\" to Trash?\n\nYou can restore it from the Trash tool.".printf(card_title);
    }

    public static string move_to_trash_with_children_body(string card_title, int child_count) {
        var children = child_count == 1 ? "The card or chat inside it" : "The %d cards and chats inside it".printf(child_count);
        return ("Move \"%s\" to Trash?\n\n%s can move up a level to take its place, or go to Trash "
                + "with it, together with anything inside them.\n\nYou can restore cards from the "
                + "Trash tool, one at a time.").printf(card_title, children);
    }

    public static string move_to_project_body(string card_title, int child_count, bool may_be_shared) {
        var text = child_count == 0
            ? "Where should \"%s\" go?".printf(card_title)
            : "Where should \"%s\" and the cards inside it go?".printf(card_title);
        if (may_be_shared) {
            text += "\n\nAnyone who shares this project can still find it in the project’s history.";
        }
        return text;
    }

    public static string create_linked_card_body(string target) {
        return "No card matches [[%s]] in this project.".printf(target);
    }
}

}
