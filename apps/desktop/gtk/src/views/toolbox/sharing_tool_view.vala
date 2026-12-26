namespace HolderLinux {

public class SharingToolView : Object, IToolShellAdapter {
    private Gtk.Button email_btn; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    public Gtk.Widget widget { get; private set; }
    public string tool_id {
        owned get { return "sharing"; }
    }
    public string tool_label {
        owned get { return "Sharing"; }
    }

    // Read only once shown, since that asks GitHub.
    private bool tool_visible = false;
    private Gtk.SingleSelection? project_selection;
    private ulong project_notify_id = 0;
    internal ShareProjectSection share_project;

    public signal void send_card_as_email_requested();
    public signal void contributors_requested();
    public signal void toast_requested(string message);

    public SharingToolView(ShareProjectSection? share_project = null) {
        this.share_project = share_project ?? new ShareProjectSection();
        this.share_project.contributors_requested.connect(() => { contributors_requested(); });
        this.share_project.toast_requested.connect((message) => { toast_requested(message); });
        widget = build_ui();
    }

    public void set_api_client(IHolderApi? api) {
        share_project.set_api_client(api);
        refresh_if_visible();
    }

    public void set_project_selection(Gtk.SingleSelection? selection) {
        if (project_selection != null && project_notify_id != 0) {
            ((!) project_selection).disconnect(project_notify_id);
            project_notify_id = 0;
        }
        project_selection = selection;
        if (selection != null) {
            project_notify_id = ((!) selection).notify["selected-item"].connect(() => { follow_project(); });
        }
        follow_project();
    }

    public void set_tool_visible(bool visible) {
        var shown = visible && !tool_visible;
        tool_visible = visible;
        if (shown) {
            refresh_if_visible();
        }
    }

    private void follow_project() {
        var project = project_selection != null
            ? ((!) project_selection).get_selected_item() as Project : null;
        if (share_project.set_project(project)) {
            refresh_if_visible();
        }
    }

    private void refresh_if_visible() {
        if (tool_visible) {
            share_project.refresh.begin();
        }
    }

    public Gtk.Widget get_content_widget() {
        return widget;
    }

    public Gtk.Widget? get_actions_widget() {
        return null;
    }

    public ToolScopeSnapshot get_scope_snapshot(Project? selected_project, CardSummary? selected_card) {
        return ToolScopePresenter.snapshot(tool_id, tool_label, selected_project, selected_card);
    }

    public async bool navigate_to_projects_root(string? selected_project_id) {
        return true;
    }

    public async bool navigate_to_project_root(string project_id) {
        return true;
    }

    public async bool navigate_to_card(string card_id) {
        return true;
    }

    public void set_has_selected_card(bool has_selected_card) {
        if (email_btn != null) {
            email_btn.set_sensitive(has_selected_card);
        }
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);

        root.append(share_project.widget);
        root.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));

        var card_heading = new Gtk.Label("Share card") { xalign = 0.0f };
        card_heading.add_css_class("heading");
        root.append(card_heading);

        var info = new Gtk.Label(
            "Share the currently selected card using desktop integrations."
        ) { xalign = 0.0f };
        info.set_wrap(true);
        info.add_css_class("dim-label");
        root.append(info);

        email_btn = new Gtk.Button.with_label("Send card as email");
        email_btn.set_halign(Gtk.Align.START);
        email_btn.clicked.connect(() => {
            send_card_as_email_requested();
        });
        root.append(email_btn);

        return root;
    }
}

}
