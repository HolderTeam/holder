namespace HolderLinux {

// The daemon keeps assignments on this device independently of conversations.
// Read its index only while the page is open. History loads the Git diffs on demand.
internal class AssignmentList : Gtk.Box {
    private DelegationView live;
    private IAssignmentHistoryApi? client;
    private Gtk.ListBox rows = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
    private Gtk.Label message = new Gtk.Label("") { wrap = true, xalign = 0 };
    private Gtk.Button older = new Gtk.Button.with_label("Load older assignments");
    private Gee.HashSet<string> cursors = new Gee.HashSet<string>();
    private Gee.HashSet<string> listed = new Gee.HashSet<string>();
    private string next_page = "";
    private string? active_id;
    private uint serial;

    public AssignmentList(DelegationView live) {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 8);
        this.live = live;
        var heading = new Gtk.Label("This project on this device") { xalign = 0 };
        heading.add_css_class("dim-label");
        append(heading);
        var content = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        rows.add_css_class("boxed-list");
        content.append(rows);
        content.append(message);
        content.append(older);
        older.clicked.connect(() => {
            if (older.visible && older.sensitive) load.begin(serial);
        });
        append(new Gtk.ScrolledWindow() {
            child = content, vexpand = true, hscrollbar_policy = Gtk.PolicyType.NEVER
        });

        map.connect(refresh);
        unmap.connect(clear);
        live.notify["project-id"].connect(refresh);
        live.changed.connect(update_active);
    }

    private void update_active() {
        // Progress ticks only update the shared controls. When a job ends,
        // replace those controls with its final entry, even if it was stopped.
        if (get_mapped() && active_id != live.active_id_here()) reload();
    }

    public void set_client(IAssignmentHistoryApi? client) {
        this.client = client;
        reload();
    }

    public void refresh() {
        if (!get_mapped()) return;
        reload();
        if (live.project_id != null) live.refresh.begin();
    }

    private void clear() {
        serial++;
        next_page = "";
        cursors.clear();
        listed.clear();
        older.visible = false;
        rows.remove_all();
        message.visible = false;
    }

    public void reload() {
        if (!get_mapped()) return;
        clear();
        active_id = live.active_id_here();
        if (live.project_id == null) {
            show_message("Select a project to see its assignments.");
        } else if (client == null) {
            show_message("Assignment history is unavailable on this device.");
        } else {
            load.begin(serial);
        }
    }

    private void show_message(string text) {
        message.label = text;
        message.visible = true;
    }

    private async void load(uint request) {
        var api = client;
        var project = live.project_id;
        if (project == null || api == null) return;
        older.sensitive = false;
        show_message("Loading assignments…");
        try {
            var page = yield api.list_assignments(project, next_page);
            if (request != serial) return;
            foreach (var entry in page.entries) {
                if (entry.assignment_id == active_id || !listed.add(entry.assignment_id)) continue;
                append_entry(project, entry, request);
            }
            next_page = page.next_cursor;
            older.visible = next_page != "" && cursors.add(next_page);
            message.visible = false;
            if (next_page != "" && !older.visible)
                show_message("Couldn’t load more assignments. Refresh to try again.");
            else if (rows.get_first_child() == null && !older.visible && active_id == null)
                show_message("No assignments recorded yet. Start with Plan changes or Delegate in the Assistant.");
        } catch (Error e) {
            if (request != serial) return;
            show_message(next_page == "" ? "Couldn’t load assignments. Refresh to try again."
                                      : "Couldn’t load older assignments. Try again.");
        }
        older.sensitive = true;
    }

    private static string task(AssistantAssignment entry) {
        if (entry.changes.length == 0) return "Assignment";
        if (entry.delegation_status == "") return "Reviewed plan";
        switch (entry.changes[0].kind) {
            case "tag": return "Add tags";
            case "link": return "Add links";
            case "create": return "Create summaries";
            default: return "Assignment";
        }
    }

    private void append_entry(string project, AssistantAssignment entry, uint request) {
        var title = task(entry);
        if (entry.approved_at > 0) title += " · " + HistoryPresenter.format_when(entry.approved_at);
        var summary = ProjectHistoryPresenter.assignment_summary(entry);
        if (entry.assistant != "") summary = entry.assistant + "\n" + summary;
        var row = new Adw.ActionRow() {
            use_markup = false, title = title, subtitle = summary,
            activatable = true, tooltip_text = "Inspect changes in project History"
        };
        row.add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic"));
        var id = entry.assignment_id;
        row.activated.connect(() => {
            if (request == serial && live.project_id == project) live.inspect_requested(project, id);
        });
        rows.append(row);
    }
}

}
