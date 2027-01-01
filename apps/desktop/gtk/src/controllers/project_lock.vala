namespace HolderLinux {

// Why the open project's cards can't be read here, if they can't.
internal enum ProjectLock {
    NONE,
    // The system's password store has the key, but doesn't give it. It may be locked.
    STORE_LOCKED,
    KEY_GONE;

    public static ProjectLock from_error(Error e) {
        if (e is ApiError.KEY_MISSING) return KEY_GONE;
        if (e is ApiError.KEYRING_UNAVAILABLE) return STORE_LOCKED;
        return NONE;
    }
}

// Finds out whether the open project's cards can be read. Their titles are listed either way, so
// without this a project looks fine until somebody opens a card.
internal class ProjectLockWatch : Object {
    public ProjectLock reason { get; private set; default = ProjectLock.NONE; }
    public signal void changed();

    private string? project_id = null;
    private uint asked = 0;
    private bool asking = false;

    // Each time the open project's cards are listed. Asking can make the system ask for a password,
    // so it's done once for each time a project is opened, and again only while its key is gone.
    public void cards_listed(IHolderApi? api, Project? project, string? a_card_id) {
        var id = project != null ? ((!) project).project_id : null;
        var another = id != project_id;
        if (another) {
            project_id = id;
            asked++;
            asking = false;
            found(ProjectLock.NONE);
        }
        if (api == null || project == null || a_card_id == null || ((!) project).privacy_mode != "encrypted_git") {
            // Its cards may still be on their way.
            if (another) project_id = null;
            return;
        }
        // The list is filled card by card.
        if (another || (reason == ProjectLock.KEY_GONE && !asking)) ask.begin((!) api, (!) a_card_id);
    }

    // True when the cards can be read.
    public async bool ask(IHolderApi api, string a_card_id) {
        if (project_id == null) return false;
        var number = ++asked;
        var result = ProjectLock.NONE;
        asking = true;
        Error? problem = null;
        try {
            yield api.get_card((!) project_id, a_card_id);
        } catch (Error e) {
            problem = e;
            result = ProjectLock.from_error(e);
        }
        if (number != asked) return false;
        asking = false;
        // Something else went wrong, which says nothing about the key.
        if (problem != null && result == ProjectLock.NONE) return false;
        found(result);
        return result == ProjectLock.NONE;
    }

    // One opened, whatever was found before.
    public void card_opened(string id) {
        if (project_id != id) return;
        asked++;
        asking = false;
        found(ProjectLock.NONE);
    }

    // Opening a card showed it.
    public void card_refused(string id, ProjectLock why) {
        if (project_id != null && project_id != id) return;
        project_id = id;
        asked++;
        asking = false;
        found(why);
    }

    private void found(ProjectLock now) {
        if (now == reason) return;
        reason = now;
        changed();
    }
}

}
