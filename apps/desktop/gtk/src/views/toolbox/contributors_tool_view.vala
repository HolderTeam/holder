namespace HolderLinux {

// Contributors: who can work on a GitHub project, and which devices ask to, for its owner to manage.
public class ContributorsToolView : Object, IToolShellAdapter {
    // A row's button and what it acts on, so that one handler serves every row and no closure
    // holds the view.
    private class RowButton : Gtk.Button {
        public Object item { get; construct; }

        public RowButton(string label, Object item) {
            Object(label: label, item: item, valign: Gtk.Align.CENTER);
        }
    }

    private delegate void Confirmed();

    private IGitHubSharingApi? github;
    private Gtk.SingleSelection? project_selection;
    private ulong project_notify_id = 0;
    private Project? project;
    private bool tool_visible = false;
    private bool loading = false;
    private bool working = false;
    private bool setting_switch = false;
    private uint generation = 0;
    private GitHubProjectSharing? sharing;
    private GitHubContributorList? people;
    private GitHubDeviceRequests? requests;
    private GitHubDeviceList? devices;

    internal GitHubAccountBox account_box;
    internal Adw.AlertDialog? confirming;
    internal SentRequestSection sent_request;
    private Gtk.Label explanation;
    private Gtk.Label result_label;
    private Gtk.Box manage_box;
    private Gtk.ListBox people_list;
    private Gtk.Label people_note;
    private Gtk.ListBox requests_list;
    private Gtk.Label requests_note;
    private Gtk.Box leftover_box;
    private Gtk.ListBox leftover_list;
    private Gtk.ListBox devices_list;
    private Gtk.Label devices_note;
    private Gtk.Label removed_note;
    private Gtk.Switch automatic_switch;
    private Gtk.Box actions_bar;
    private Gtk.Button refresh_btn;

    public Gtk.Widget widget { get; private set; }
    public string tool_id {
        owned get { return "contributors"; }
    }
    public string tool_label {
        owned get { return "Contributors"; }
    }

    public signal void share_project_requested();
    public signal void requests_read(GitHubDeviceRequests found, string project_id);
    public signal void toast_requested(string message);

    public ContributorsToolView(GitHubAccountBox? account_box = null, IFilePicker? file_picker = null) {
        sent_request = new SentRequestSection(file_picker);
        sent_request.add_requested.connect((request, account_id) => { add_sent.begin(request, account_id); });
        this.account_box = account_box ?? new GitHubAccountBox();
        this.account_box.account_changed.connect(() => {
            forget();
            refresh.begin();
        });
        widget = build_ui();
        render();
    }

    public Gtk.Widget get_content_widget() {
        return widget;
    }

    public Gtk.Widget? get_actions_widget() {
        return actions_bar;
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

    public void set_api_client(IHolderApi? api) {
        github = api as IGitHubSharingApi;
        account_box.set_api_client(github);
        forget();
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
        var selected = project_selection != null
            ? ((!) project_selection).get_selected_item() as Project : null;
        // A reload gives the same project again, with its sync state read anew.
        var same = project != null && selected != null &&
            ((!) project).project_id == ((!) selected).project_id && remote_of(project) == remote_of(selected);
        project = selected;
        if (same) {
            return;
        }
        forget();
        refresh_if_visible();
    }

    private void refresh_if_visible() {
        if (tool_visible) {
            refresh.begin();
        }
    }

    // Leaves what was read for another project or account behind.
    private void forget() {
        generation++;
        loading = false;
        working = false;
        sharing = null;
        people = null;
        requests = null;
        devices = null;
        sent_request.set_project(github, project != null ? ((!) project).project_id : "");
        result_label.set_text("");
        if (confirming != null) {
            ((!) confirming).force_close();
            confirming = null;
        }
        render();
    }

    public async void refresh() {
        if (loading || project == null || github == null || remote_of(project) == "") {
            render();
            return;
        }
        var current = generation;
        var client = (!) github;
        var project_id = ((!) project).project_id;
        loading = true;
        render();
        yield account_box.refresh();
        if (current != generation) return;
        var problem = "";
        try {
            var read = yield client.get_github_sharing(project_id);
            if (current != generation) return;
            sharing = read;
        } catch (Error e) {
            if (current != generation) return;
            sharing = null;
            problem = "Couldn't check your access to this repository on GitHub: %s".printf(e.message);
        }
        if (sharing != null && ((!) sharing).can_manage) {
            try {
                var list = yield client.list_github_contributors(project_id);
                if (current != generation) return;
                people = list;
            } catch (Error e) {
                if (current != generation) return;
                problem = "Couldn't get the contributors from GitHub: %s".printf(e.message);
            }
            try {
                var given = yield client.list_github_devices(project_id);
                if (current != generation) return;
                devices = given;
            } catch (Error e) {
                if (current != generation) return;
                if (problem == "") problem = "Couldn't get the devices from GitHub: %s".printf(e.message);
            }
            // Read whether or not the people were, so that a request can always be dealt with.
            render();
            try {
                var found = yield client.check_github_device_requests();
                if (current != generation) return;
                requests = found;
                requests_read(found, project_id);
            } catch (Error e) {
                if (current != generation) return;
                if (problem == "") problem = "Couldn't check for device requests: %s".printf(e.message);
            }
        }
        loading = false;
        if (problem != "") {
            result_label.set_text(problem);
        }
        render();
    }

    // Runs one change at a time, then reads everything again: what GitHub has now is what counts.
    private bool begin_work() {
        if (working || project == null || github == null) {
            return false;
        }
        working = true;
        result_label.set_text("");
        render();
        return true;
    }

    // Said even when they have moved to another project: GitHub has changed.
    private async void finish_work(uint started, Project target, string message) {
        if (started != generation) {
            toast_requested("%s: %s".printf(target.name, message));
            return;
        }
        working = false;
        loading = false;
        result_label.set_text(message);
        yield refresh();
    }

    internal async void remove_contributor(GitHubContributor contributor) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var result = yield ((!) github).remove_github_contributor(target.project_id, contributor.account_id);
            message = GitHubSharingText.removed(contributor.login, result);
        } catch (Error e) {
            message = "Couldn't remove %s: %s".printf(contributor.login, e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void cancel_invitation(GitHubInvitation invitation) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var outcome = yield ((!) github).cancel_github_invitation(target.project_id, invitation);
            message = GitHubSharingText.cancelled(invitation.login, outcome);
        } catch (Error e) {
            message = "Couldn't cancel %s's invitation: %s".printf(invitation.login, e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void remove_leftover(GitHubLeftoverDevice device) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var outcome = yield ((!) github).remove_github_leftover_device(target.project_id, device.deploy_key_id);
            message = GitHubSharingText.device_removed(device.device_name, outcome);
        } catch (Error e) {
            message = "Couldn't remove %s: %s".printf(
                device.device_name != "" ? device.device_name : "the device", e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void remove_device(GitHubDevice device) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        var name = GitHubSharingText.device_title(device);
        string message;
        try {
            var outcome = yield ((!) github).remove_github_device(target.project_id, device.deploy_key_id);
            message = GitHubSharingText.device_removed(name, outcome);
        } catch (Error e) {
            message = "Couldn't remove %s: %s".printf(name, e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void approve(GitHubDeviceRequest request) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var result = yield ((!) github).approve_github_device_request(request);
            message = GitHubSharingText.approved(request, result);
        } catch (Error e) {
            message = "Couldn't add %s: %s".printf(GitHubSharingText.device_label(request.device_name), e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void add_sent(GitHubSentRequest request, int64 account_id) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var result = yield ((!) github).add_github_sent_device(target.project_id, request, account_id);
            message = GitHubSharingText.sent_added(request.device_name, result);
            if (started == generation && result.outcome == "added") {
                sent_request.clear();
            }
        } catch (Error e) {
            message = "Couldn't add %s: %s".printf(GitHubSharingText.device_label(request.device_name), e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void decline(GitHubDeviceRequest request) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            var outcome = yield ((!) github).decline_github_device_request(request);
            message = GitHubSharingText.declined(request, outcome);
        } catch (Error e) {
            message = "Couldn't decline: %s".printf(e.message);
        }
        yield finish_work(started, target, message);
    }

    internal async void set_automatic(bool enabled) {
        if (!begin_work()) return;
        var started = generation;
        var target = (!) project;
        string message;
        try {
            yield ((!) github).set_github_automatic_approval(target.project_id, enabled);
            message = enabled
                ? "Contributors' devices are now added automatically." : "You'll be asked before a device is added.";
        } catch (Error e) {
            message = "Couldn't change that: %s".printf(e.message);
        }
        yield finish_work(started, target, message);
    }

    private void confirm(string title, string body, string action, string keep, owned Confirmed confirmed) {
        var dialog = new Adw.AlertDialog(title, body);
        dialog.add_response("keep", keep);
        dialog.add_response("confirm", action);
        dialog.set_response_appearance("confirm", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("keep");
        dialog.set_close_response("keep");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            confirming = null;
            if (response == "confirm") {
                confirmed();
            }
        }));
        confirming = dialog;
        dialog.present(widget);
    }

    private void on_remove_contributor(Gtk.Button button) {
        var contributor = (GitHubContributor) ((RowButton) button).item;
        confirm(
            "Remove %s?".printf(contributor.login),
            ("%s will no longer be able to sync this project. Any data already downloaded will remain on %s's devices.")
                .printf(contributor.login, contributor.login),
            "Remove", "Cancel",
            () => { remove_contributor.begin(contributor); }
        );
    }

    private void on_cancel_invitation(Gtk.Button button) {
        var invitation = (GitHubInvitation) ((RowButton) button).item;
        confirm(
            "Cancel %s's invitation?".printf(invitation.login),
            "%s won't be able to accept it. You can invite them again later.".printf(invitation.login),
            "Cancel invitation", "Keep",
            () => { cancel_invitation.begin(invitation); }
        );
    }

    private void on_remove_leftover(Gtk.Button button) {
        var device = (GitHubLeftoverDevice) ((RowButton) button).item;
        confirm(
            "Remove %s?".printf(device.device_name != "" ? device.device_name : "this device"),
            "It will no longer be able to sync this project. Any data already downloaded will remain on it.",
            "Remove", "Cancel",
            () => { remove_leftover.begin(device); }
        );
    }

    private void on_remove_device(Gtk.Button button) {
        var device = (GitHubDevice) ((RowButton) button).item;
        confirm(
            "Remove %s?".printf(GitHubSharingText.device_title(device)),
            GitHubSharingText.remove_device_question(device),
            "Remove", "Cancel",
            () => { remove_device.begin(device); }
        );
    }

    private void on_approve(Gtk.Button button) {
        approve.begin((GitHubDeviceRequest) ((RowButton) button).item);
    }

    private void on_decline(Gtk.Button button) {
        decline.begin((GitHubDeviceRequest) ((RowButton) button).item);
    }

    private static string remote_of(Project? project) {
        return project != null ? (((!) project).git_remote_url ?? "").strip() : "";
    }

    private static Gtk.Label heading(string text) {
        var label = new Gtk.Label(text) { xalign = 0.0f };
        label.add_css_class("heading");
        return label;
    }

    private static Gtk.Label dim_note(string text) {
        var label = new Gtk.Label(text) { xalign = 0.0f, wrap = true };
        label.add_css_class("dim-label");
        return label;
    }

    private static Gtk.ListBox row_list(string name) {
        var list = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
        list.add_css_class("boxed-list");
        list.update_property(Gtk.AccessibleProperty.LABEL, name, -1);
        return list;
    }

    // Other people's names are shown as text, never read as markup.
    private static Adw.ActionRow row(string title, string subtitle) {
        var result = new Adw.ActionRow() { use_markup = false };
        result.set_title(title);
        result.set_subtitle(subtitle);
        return result;
    }

    private Gtk.Widget build_ui() {
        var root = new Gtk.Box(Gtk.Orientation.VERTICAL, 10);
        root.append(account_box.widget);
        explanation = dim_note("");
        root.append(explanation);
        result_label = new Gtk.Label("") { xalign = 0.0f, wrap = true, selectable = true };
        root.append(result_label);

        manage_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        manage_box.append(heading("People"));
        people_note = dim_note("");
        manage_box.append(people_note);
        people_list = row_list("People");
        manage_box.append(people_list);

        manage_box.append(heading("Device requests"));
        requests_note = dim_note("");
        manage_box.append(requests_note);
        requests_list = row_list("Device requests");
        manage_box.append(requests_list);
        manage_box.append(sent_request.widget);

        leftover_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        leftover_box.append(heading("Devices that can still sync"));
        leftover_list = row_list("Devices that can still sync");
        leftover_box.append(leftover_list);
        manage_box.append(leftover_box);

        manage_box.append(heading("Devices given access"));
        devices_note = dim_note("");
        manage_box.append(devices_note);
        devices_list = row_list("Devices given access");
        manage_box.append(devices_list);
        removed_note = dim_note("");
        manage_box.append(removed_note);

        var automatic = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
        automatic.add_css_class("boxed-list");
        var automatic_row = row(
            "Add contributors' devices automatically",
            "When a contributor asks from their Holder, this computer adds their device without asking you."
        );
        automatic_switch = new Gtk.Switch() { valign = Gtk.Align.CENTER };
        automatic_switch.notify["active"].connect(() => {
            if (!setting_switch) {
                set_automatic.begin(automatic_switch.get_active());
            }
        });
        automatic_row.add_suffix(automatic_switch);
        automatic_row.set_activatable_widget(automatic_switch);
        automatic.append(automatic_row);
        manage_box.append(automatic);
        root.append(manage_box);

        actions_bar = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var share_btn = new Gtk.Button.with_label("Share project");
        share_btn.clicked.connect(() => { share_project_requested(); });
        actions_bar.append(share_btn);
        refresh_btn = new Gtk.Button.with_label("Refresh");
        refresh_btn.clicked.connect(() => {
            result_label.set_text("");
            refresh.begin();
        });
        actions_bar.append(refresh_btn);
        return root;
    }

    private void render() {
        var has_remote = remote_of(project) != "";
        var manages = sharing != null && ((!) sharing).can_manage;
        var on_github = sharing == null || ((!) sharing).repository != "";
        account_box.widget.set_visible(has_remote && github != null && on_github);
        if (project == null) {
            explanation.set_text("Select a project to see its contributors.");
        } else if (!has_remote) {
            explanation.set_text(GitHubSharingText.NO_REMOTE);
        } else if (sharing != null) {
            explanation.set_text(GitHubSharingText.contributors_explanation((!) sharing));
        } else {
            explanation.set_text(loading ? "Checking…" : "");
        }
        explanation.set_visible(explanation.get_text() != "");
        result_label.set_visible(result_label.get_text() != "");
        refresh_btn.set_sensitive(has_remote && github != null && !loading && !working);
        manage_box.set_visible(manages);
        if (!manages) {
            return;
        }
        render_people();
        render_requests();
        sent_request.set_busy(working);
        sent_request.set_people((people ?? new GitHubContributorList()).members);
        render_devices();
        setting_switch = true;
        automatic_switch.set_active(((!) sharing).automatic_approval);
        setting_switch = false;
        automatic_switch.set_sensitive(!working && !loading);
    }

    private void render_people() {
        people_list.remove_all();
        leftover_list.remove_all();
        var list = people ?? new GitHubContributorList();
        foreach (var member in list.members) {
            var item = row(member.login, member.owner ? "Owner" : "Contributor");
            if (!member.owner) {
                var button = new RowButton("Remove", member) { sensitive = !working };
                button.clicked.connect(on_remove_contributor);
                item.add_suffix(button);
            }
            people_list.append(item);
        }
        foreach (var invitation in list.invitations) {
            var item = row(invitation.login, invitation.expired
                ? "Invitation expired. Invite them again from Share project." : "Invited, hasn't accepted yet");
            var button = new RowButton("Cancel", invitation) { sensitive = !working };
            button.clicked.connect(on_cancel_invitation);
            item.add_suffix(button);
            people_list.append(item);
        }
        foreach (var device in list.leftover) {
            var item = row(device.device_name != "" ? device.device_name : "A device",
                           "%s · no longer a contributor".printf(device.login != "" ? device.login : "Someone"));
            var button = new RowButton("Remove", device) { sensitive = !working };
            button.clicked.connect(on_remove_leftover);
            item.add_suffix(button);
            leftover_list.append(item);
        }
        people_list.set_visible(list.members.size + list.invitations.size > 0);
        leftover_box.set_visible(list.leftover.size > 0);
        var alone = people != null && list.invitations.size == 0 && list.members.size <= 1;
        people_note.set_text(people == null
            ? (loading ? "Checking…" : "")
            : alone ? "Only you so far. Invite someone from Share project." : "");
        people_note.set_visible(people_note.get_text() != "");
    }

    private void render_devices() {
        devices_list.remove_all();
        var shown = 0;
        foreach (var device in (devices ?? new GitHubDeviceList()).devices) {
            if (is_leftover(device)) continue;
            shown++;
            var item = row(GitHubSharingText.device_title(device), GitHubSharingText.device_details(device));
            var button = new RowButton("Remove", device) { sensitive = !working };
            button.clicked.connect(on_remove_device);
            item.add_suffix(button);
            devices_list.append(item);
        }
        devices_list.set_visible(shown > 0);
        var text = "";
        if (devices == null) {
            text = loading ? "Checking…" : "";
        } else if (((!) devices).records_unread) {
            text = "This project's own list of devices couldn't be read, so one may be missing.";
        } else if (shown == 0) {
            text = "Holder hasn't added any devices.";
        }
        devices_note.set_text(text);
        devices_note.set_visible(text != "");
    }

    // Shown in a list of its own already, whose removal checks that its person still can't push.
    private bool is_leftover(GitHubDevice device) {
        if (people == null) return false;
        foreach (var leftover in ((!) people).leftover) {
            if (leftover.deploy_key_id == device.deploy_key_id) return true;
        }
        return false;
    }

    private void render_requests() {
        requests_list.remove_all();
        var shown = 0;
        if (requests != null) {
            foreach (var request in ((!) requests).pending) {
                if (project == null || request.project_id != ((!) project).project_id) continue;
                shown++;
                var item = row(
                    GitHubSharingText.asks(request),
                    request.has_access
                        ? "It can already sync. Add it to finish." : request.key_fingerprint
                );
                if (!request.has_access) {
                    var decline_btn = new RowButton("Decline", request) { sensitive = !working };
                    decline_btn.clicked.connect(on_decline);
                    item.add_suffix(decline_btn);
                }
                if (request.request != null) {
                    var add_btn = new RowButton("Add", request) { sensitive = !working };
                    add_btn.add_css_class("suggested-action");
                    add_btn.clicked.connect(on_approve);
                    item.add_suffix(add_btn);
                }
                requests_list.append(item);
            }
        }
        requests_list.set_visible(shown > 0);
        var lost = new Gee.ArrayList<string>();
        if (requests != null && project != null) {
            foreach (var device in ((!) requests).removed) {
                if (device.project_id == ((!) project).project_id) {
                    lost.add(GitHubSharingText.lost_access(device, ((!) project).name));
                }
            }
        }
        removed_note.set_text(string.joinv("\n", lost.to_array()));
        removed_note.set_visible(lost.size > 0);
        string text;
        if (requests == null) {
            text = loading ? "Checking…" : "Not checked yet.";
        } else if (((!) requests).problem != "") {
            text = "This list may be out of date. " + GitHubSharingText.problem(((!) requests).problem);
        } else if (project != null && ((!) requests).hidden_projects.contains(((!) project).project_id)) {
            text = "GitHub doesn't show this repository's requests. Install Holder's GitHub App on it.";
        } else {
            text = shown == 0 ? "No devices are waiting." : "Compare the code below each name with the one on their device.";
        }
        requests_note.set_text(text);
    }
}

}
