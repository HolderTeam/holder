namespace HolderLinux {

// Project Settings → Storage: where the files attached to its cards are kept.
public class StorageSettings : Object {
    private IHolderApi api;
    private Project project;
    private StorageLocationsController locations_controller = new StorageLocationsController();
    private IUriLauncher uri_launcher;
    private IScheduler scheduler;
    private IFilePicker file_picker;
    private string? preferred_location_id;
    private uint generation = 0;
    private Adw.PreferencesGroup places;
    private Gee.ArrayList<Gtk.Widget> rows = new Gee.ArrayList<Gtk.Widget>();

    public Adw.PreferencesPage page { get; private set; }

    public signal void said(string message);

    public StorageSettings(IHolderApi api, Project project, IUriLauncher? uri_launcher = null,
                           IScheduler? scheduler = null, IFilePicker? file_picker = null) {
        this.api = api;
        this.project = project;
        this.uri_launcher = uri_launcher ?? new AppInfoUriLauncher();
        this.scheduler = scheduler ?? new MainLoopScheduler();
        this.file_picker = file_picker ?? new GtkFilePicker();
        page = new Adw.PreferencesPage() { name = "storage", title = "Storage", icon_name = "drive-harddisk-symbolic" };
        places = new Adw.PreferencesGroup() {
            title = "Places",
            description = "Files you attach go to the place marked Preferred. Cards aren't kept here."
        };
        page.add(places);
        var add = new Adw.PreferencesGroup() { title = "Add a Place" };
        add.add(add_row("Google Drive", "Sign in with your browser", open_google_drive_connect_flow));
        add.add(add_row("Folder", "Such as one on another disk", () => { open_location_dialog(false); }));
        add.add(add_row("S3-compatible storage", "For people who run their own", () => { open_location_dialog(true); }));
        page.add(add);
    }

    private delegate void Pressed();

    private static Adw.ActionRow add_row(string title, string subtitle, owned Pressed pressed) {
        var button = new Gtk.Button.with_label("Add…") { valign = Gtk.Align.CENTER, tooltip_text = "Add %s".printf(title) };
        button.clicked.connect(() => { pressed(); });
        var row = new Adw.ActionRow() { title = title, subtitle = subtitle };
        row.add_suffix(button);
        return row;
    }

    public async void refresh() {
        var current = ++generation;
        var result = yield locations_controller.refresh_flow(api as IResourceStorageApi, project);
        if (current != generation) return;
        foreach (var row in rows) places.remove(row);
        rows.clear();
        if (result.success) {
            preferred_location_id = result.preferred_location_id;
            foreach (var location in result.locations) show(location_row(location));
        }
        if (result.has_error) {
            var again = new Gtk.Button.with_label("Try Again") { valign = Gtk.Align.CENTER };
            again.clicked.connect(() => { refresh.begin(); });
            var trouble = new Adw.ActionRow() { use_markup = false, title = "Couldn't check", subtitle = result.error_details };
            trouble.add_suffix(again);
            show(trouble);
        } else if (result.empty_visible) {
            show(new Adw.ActionRow() {
                title = "No place yet", subtitle = "Add one below, and the files you attach are kept there."
            });
        }
    }

    private void show(Gtk.Widget row) {
        rows.add(row);
        places.add(row);
    }

    private Gtk.Widget location_row(StorageLocation location) {
        var shown = StorageLocationPresenter.row(location, preferred_location_id);
        var id = location.location_id;
        var row = new Adw.ActionRow() { use_markup = false, title = shown.title, subtitle = shown.summary };
        if (shown.is_preferred) {
            var preferred = new Gtk.Label("Preferred");
            preferred.add_css_class("accent");
            row.add_suffix(preferred);
        } else if (shown.offers_use_by_default) {
            var prefer = new Gtk.Button.with_label("Prefer") { valign = Gtk.Align.CENTER };
            prefer.clicked.connect(() => { prefer_location.begin(project.project_id, id); });
            row.add_suffix(prefer);
        }
        var test = new Gtk.Button.with_label("Test") { valign = Gtk.Align.CENTER, sensitive = shown.test_enabled };
        test.clicked.connect(() => { test_location.begin(id); });
        row.add_suffix(test);
        var remove = new Gtk.Button.from_icon_name("user-trash-symbolic") {
            valign = Gtk.Align.CENTER, tooltip_text = "Remove %s".printf(shown.title)
        };
        remove.add_css_class("flat");
        remove.clicked.connect(() => { delete_location.begin(id); });
        row.add_suffix(remove);
        return row;
    }

    private void open_location_dialog(bool s3_compatible) {
        var storage_api = api as IResourceStorageApi;
        var root_window = page.get_root() as Gtk.Window;
        if (storage_api == null || root_window == null) {
            said("Holder isn't ready yet.");
            return;
        }

        var dialog = new Adw.AlertDialog(
            s3_compatible ? "Add S3-compatible Storage" : "Add Storage Folder",
            s3_compatible
                ? "The endpoint and bucket are shared through Git. Credentials stay in this device's keyring."
                : "The folder path stays private to this device."
        );
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("save", "Add");
        dialog.set_response_appearance("save", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("save");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);

        var content = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        var project_notice = new Gtk.Label("Project: %s".printf(project.name)) { xalign = 0.0f };
        project_notice.add_css_class("heading");
        content.append(project_notice);
        var name = new Gtk.Entry();
        name.set_placeholder_text(s3_compatible ? "Family Assets" : "Assets on this computer");
        content.append(new Gtk.Label("Name") { xalign = 0.0f });
        content.append(name);

        var path = new Gtk.Entry();
        var endpoint = new Gtk.Entry();
        var region = new Gtk.Entry();
        var bucket = new Gtk.Entry();
        var prefix = new Gtk.Entry();
        var access_key = new Gtk.Entry();
        var secret_key = new Gtk.Entry();
        var session_token = new Gtk.Entry();
        access_key.set_visibility(false);
        secret_key.set_visibility(false);
        session_token.set_visibility(false);
        if (!s3_compatible) {
            var path_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
            path.set_hexpand(true);
            path.set_placeholder_text("/path/to/assets");
            path_row.append(path);
            var choose = new Gtk.Button.with_label("Choose…");
            handlers.add(choose, choose.clicked.connect(() => {
                choose_storage_folder.begin(root_window, path);
            }));
            path_row.append(choose);
            content.append(new Gtk.Label("Folder") { xalign = 0.0f });
            content.append(path_row);
        } else {
            endpoint.set_placeholder_text("https://s3.example.com");
            region.set_placeholder_text("us-east-1");
            bucket.set_placeholder_text("holder-family-assets");
            prefix.set_placeholder_text("optional/prefix");
            access_key.set_placeholder_text("Access key ID");
            secret_key.set_placeholder_text("Secret access key");
            session_token.set_placeholder_text("Session token (optional)");
            content.append(new Gtk.Label("Endpoint") { xalign = 0.0f }); content.append(endpoint);
            content.append(new Gtk.Label("Region") { xalign = 0.0f }); content.append(region);
            content.append(new Gtk.Label("Bucket") { xalign = 0.0f }); content.append(bucket);
            content.append(new Gtk.Label("Object prefix (optional)") { xalign = 0.0f }); content.append(prefix);
            content.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
            content.append(new Gtk.Label("Credentials for this device") { xalign = 0.0f });
            content.append(access_key); content.append(secret_key); content.append(session_token);
        }
        dialog.set_extra_child(content);
        dialog.set_response_enabled("save", location_draft_from_entries(
            s3_compatible, name, path, endpoint, region, bucket, prefix,
            access_key, secret_key, session_token
        ).can_save());
        Gtk.Entry[] validation_entries = {
            name, path, endpoint, region, bucket, access_key, secret_key
        };
        foreach (var validation_entry in validation_entries) {
            handlers.add(validation_entry, validation_entry.changed.connect(() => {
                dialog.set_response_enabled("save", location_draft_from_entries(
                    s3_compatible, name, path, endpoint, region, bucket, prefix,
                    access_key, secret_key, session_token
                ).can_save());
            }));
        }
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response != "save") {
                return;
            }
            var draft = location_draft_from_entries(
                s3_compatible, name, path, endpoint, region, bucket, prefix,
                access_key, secret_key, session_token
            );
            var validation_error = draft.validation_error();
            if (validation_error != null) {
                said((!) validation_error);
                return;
            }
            create_and_bind_location.begin(project.project_id, draft.location_name, draft.build_spec());
        }));
        dialog.present(root_window);
    }

    private static StorageLocationDraft location_draft_from_entries(bool s3_compatible,
                                                                    Gtk.Entry name,
                                                                    Gtk.Entry path,
                                                                    Gtk.Entry endpoint,
                                                                    Gtk.Entry region,
                                                                    Gtk.Entry bucket,
                                                                    Gtk.Entry prefix,
                                                                    Gtk.Entry access_key,
                                                                    Gtk.Entry secret_key,
                                                                    Gtk.Entry session_token) {
        return new StorageLocationDraft(
            s3_compatible,
            name.get_text(),
            path.get_text(),
            endpoint.get_text(),
            region.get_text(),
            bucket.get_text(),
            prefix.get_text(),
            access_key.get_text(),
            secret_key.get_text(),
            session_token.get_text()
        );
    }

    private async void create_and_bind_location(string project_id,
                                                string name,
                                                StorageLocationSpec spec) {
        var result = yield locations_controller.create_and_bind_flow(
            api as IResourceStorageApi, project_id, name, spec, () => preferred_location_id
        );
        apply_location_result(result);
    }

    private void apply_location_result(ResourcesMutationResult result) {
        if (result.ignored) {
            return;
        }
        if (!result.success) {
            said("%s: %s".printf(result.error_title, result.error_details));
            return;
        }
        said(result.toast_message);
        if (result.should_refresh) {
            refresh.begin();
        }
    }

    private void open_google_drive_connect_flow() {
        var storage_api = api as IResourceStorageApi;
        var root_window = page.get_root() as Gtk.Window;
        if (storage_api == null || root_window == null) {
            said("Holder isn't ready yet.");
            return;
        }
        connect_google_drive.begin(project.project_id, root_window);
    }

    private async void connect_google_drive(string project_id, Gtk.Window root_window) {
        var storage_api = api as IResourceStorageApi;
        if (storage_api == null) return;

        var spinner = new Gtk.Spinner();
        spinner.start();
        var status_label = new Gtk.Label("Preparing…") { xalign = 0.0f, wrap = true, hexpand = true };
        var status_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
        status_row.append(spinner);
        status_row.append(status_label);

        var dialog = new Adw.AlertDialog(
            "Connect Google Drive",
            "You'll be sent to your browser to sign in and allow access. Come back here " +
                "when you're done."
        );
        dialog.add_response("cancel", "Cancel");
        dialog.set_close_response("cancel");
        dialog.set_extra_child(status_row);
        var handlers = SignalScope.until_closed(dialog);

        var flow = new GoogleDriveConnectFlow(
            storage_api, uri_launcher, scheduler, () => preferred_location_id
        );
        handlers.add(flow, flow.status_changed.connect((text) => { status_label.set_text(text); }));
        handlers.add(dialog, dialog.response.connect(() => { flow.cancel(); }));
        dialog.present(root_window);

        var result = yield flow.run(project_id);
        switch (result.outcome) {
            case GoogleDriveConnectOutcome.CANCELLED:
                return;
            case GoogleDriveConnectOutcome.CONNECTED:
                dialog.close();
                said(result.toast_message);
                refresh.begin();
                return;
            default:
                dialog.close();
                said("%s: %s".printf(result.error_title, result.error_details));
                return;
        }
    }

    private async void prefer_location(string project_id, string location_id) {
        apply_location_result(yield locations_controller.prefer_flow(
            api as IResourceStorageApi, project_id, location_id
        ));
    }

    private async void test_location(string location_id) {
        apply_location_result(yield locations_controller.test_flow(
            api as IResourceStorageApi, location_id
        ));
    }

    private async void delete_location(string location_id) {
        apply_location_result(yield locations_controller.delete_flow(
            api as IResourceStorageApi, location_id
        ));
    }

    private async void choose_storage_folder(Gtk.Window root_window, Gtk.Entry path_entry) {
        try {
            var folder = yield file_picker.pick_folder(root_window, "Choose Storage Folder");
            if (folder != null && ((!) folder).get_path() != null) {
                path_entry.set_text((!) ((!) folder).get_path());
            }
        } catch (Error e) {
            if (!(e is IOError.CANCELLED)) {
                said("%s: %s".printf("Failed to choose folder", e.message));
            }
        }
    }
}

}
