namespace HolderLinux {

// What Desktop says about the devices that use the person's Home.
public class DevicesText : Object {
    public static string called(HomeDevice device) {
        return device.name.strip() != "" ? device.name : "A device without a name";
    }

    public static string about(HomeDevice device) {
        if (device.this_device) return "This device";
        if (!device.has_joined) return "Didn't finish joining, but may be able to open your Home";
        return "Added %s".printf(new DateTime.from_unix_local(device.added_at).format("%e %B %Y").strip());
    }

    // Taking it off the list does none of this, so it comes first. Which servers have something of
    // the person's comes from the projects that sync.
    public static string how_to_remove(HomeDevice device, Gee.List<Project> projects) {
        var steps = "";
        var said = new Gee.HashSet<string>();
        foreach (var project in projects) {
            if (project.is_only_here) continue;
            var place = SyncOverview.place_of(project);
            if (!said.add(place)) continue;
            steps += place == GITHUB
                ? "\n\n• On GitHub, take away Holder's access. That signs out Holder on your other devices too."
                : "\n\n• On %s, delete %s from your account.".printf(
                    place, device.ssh_key != "" ? "its key (below)" : "the key it uses");
        }
        var keeps = "It keeps the cards it already has, and removing it here doesn't lock it out.";
        return steps == "" ? keeps : keeps + " If you've lost it, also stop it from getting new cards:" + steps;
    }

    public const string GITHUB = "GitHub";
    public const string GITHUB_ACCESS = "https://github.com/settings/apps/authorizations";
}

// Preferences, under Sync: where else someone uses Holder. Hidden while there's only this device
// and no way to add another.
public class DevicesGroup : Adw.PreferencesGroup {
    private class DeviceRow : Adw.ActionRow {
        public HomeDevice device { get; private set; }
        public signal void remove_requested();

        public DeviceRow(HomeDevice device) {
            this.device = device;
            use_markup = false;
            title = DevicesText.called(device);
            subtitle = DevicesText.about(device);
            if (device.this_device) return;
            var remove_btn = new Gtk.Button.with_label("Remove…") { valign = Gtk.Align.CENTER };
            remove_btn.clicked.connect(() => { remove_requested(); });
            add_suffix(remove_btn);
        }
    }

    private IHomeDevicesApi? api;
    private SyncOverview overview;
    private Adw.ActionRow? add_row = null;
    private Gee.ArrayList<DeviceRow> rows = new Gee.ArrayList<DeviceRow>();
    private bool reading = false;
    private uint changes = 0;

    public signal void add_phone_requested();
    public signal void said(Adw.Toast toast);

    public DevicesGroup(IHomeDevicesApi? api, SyncOverview overview, bool can_add) {
        Object(title: "Devices", visible: can_add);
        this.api = api;
        this.overview = overview;
        if (can_add) {
            var row = new Adw.ActionRow() { title = AddDeviceText.ROW, subtitle = AddDeviceText.ROW_HELP };
            var add_btn = new Gtk.Button.with_label("Add…") { valign = Gtk.Align.CENTER };
            add_btn.clicked.connect(() => { add_phone_requested(); });
            row.add_suffix(add_btn);
            add_row = row;
            add(row);
        }
        // Devices come and go with Home's syncs.
        overview.changed.connect(look_again);
        look_again();
    }

    private void look_again() {
        refresh.begin();
    }

    internal async void refresh() {
        if (api == null || reading) return;
        reading = true;
        var before = changes;
        try {
            var devices = yield ((!) api).list_home_devices();
            // Otherwise it may be from before the change.
            if (before == changes) show_devices(devices);
        } catch (Error e) {
            // Home may be locked, or not ready yet. What is shown stays.
            debug("devices: %s", e.message);
        }
        reading = false;
    }

    private void show_devices(Gee.List<HomeDevice> devices) {
        var same = devices.size == rows.size;
        for (var i = 0; same && i < rows.size; i++) same = rows[i].device.same_as(devices[i]);
        if (same) return;
        foreach (var row in rows) remove(row);
        rows.clear();
        if (add_row != null) remove((!) add_row);
        foreach (var device in devices) {
            var row = new DeviceRow(device);
            row.remove_requested.connect(ask_to_remove);
            rows.add(row);
            add(row);
        }
        if (add_row != null) add((!) add_row);
        visible = add_row != null || rows.size > 1;
    }

    private void ask_to_remove(DeviceRow row) {
        var device = row.device;
        var dialog = new Adw.AlertDialog(
            "Remove “%s”?".printf(DevicesText.called(device)),
            DevicesText.how_to_remove(device, overview.projects())
        );
        dialog.extra_child = help_with(device);
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("remove", "Remove from List");
        dialog.set_response_appearance("remove", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("cancel");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response == "remove") take_off.begin(device);
        }));
        dialog.present(this);
    }

    private Gtk.Widget? help_with(HomeDevice device) {
        var on_github = false;
        var elsewhere = false;
        foreach (var project in overview.projects()) {
            if (project.is_only_here) continue;
            if (SyncOverview.place_of(project) == DevicesText.GITHUB) on_github = true;
            else elsewhere = true;
        }
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        if (elsewhere && device.ssh_key != "") {
            // To compare with the server's list, so nothing may be added where it wraps.
            var attributes = new Pango.AttrList();
            attributes.insert(Pango.attr_insert_hyphens_new(false));
            var key = new Gtk.Label(device.ssh_key) {
                selectable = true, wrap = true, wrap_mode = Pango.WrapMode.CHAR, attributes = attributes
            };
            key.add_css_class("monospace");
            box.append(key);
        }
        if (on_github) {
            box.append(new Gtk.LinkButton.with_label(DevicesText.GITHUB_ACCESS, "Holder's Access on GitHub"));
        }
        return box.get_first_child() != null ? box : null;
    }

    private async void take_off(HomeDevice device) {
        try {
            var left = yield ((!) api).remove_home_device(device.device_id);
            changes++;
            show_devices(left);
        } catch (Error e) {
            said(new Adw.Toast("Couldn't remove it: %s".printf(e.message)) { use_markup = false });
            return;
        }
        var toast = new Adw.Toast("“%s” is off the list.".printf(DevicesText.called(device))) {
            use_markup = false, button_label = "Undo"
        };
        toast.button_clicked.connect(() => { put_back.begin(device); });
        said(toast);
        tell_other_devices();
    }

    private async void put_back(HomeDevice device) {
        try {
            var all = yield ((!) api).restore_home_device(device.device_id);
            changes++;
            show_devices(all);
            tell_other_devices();
        } catch (Error e) {
            said(new Adw.Toast("Couldn't put it back: %s".printf(e.message)) { use_markup = false });
        }
    }

    private void tell_other_devices() {
        var home = overview.home();
        if (home != null) overview.sync_now.begin((!) home);
    }
}

}
