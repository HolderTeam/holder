namespace HolderLinux {

// A project on the left and, while it is the open one, its places under it.
internal class ProjectRow : Gtk.Box {
    private Gtk.Box line;
    private Gtk.Label name_label;
    private Gtk.Label note;
    private Gtk.MenuButton more;
    private Gtk.Box places;

    public signal void project_clicked();
    public signal void place_requested(string place_id);

    public ProjectRow() {
        Object(orientation: Gtk.Orientation.VERTICAL, spacing: 0);
    }

    construct {
        line = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
        line.add_css_class("project-line");
        var text = new Gtk.Box(Gtk.Orientation.VERTICAL, 0) { hexpand = true, valign = Gtk.Align.CENTER };
        name_label = new Gtk.Label("") { xalign = 0.0f, ellipsize = Pango.EllipsizeMode.END };
        name_label.add_css_class("title-4");
        text.append(name_label);
        // A quiet note, not a warning: keeping a project here only is fine.
        note = new Gtk.Label("Only on this device") { xalign = 0.0f };
        note.add_css_class("caption");
        note.add_css_class("dim-label");
        text.append(note);
        line.append(text);
        more = new Gtk.MenuButton() { icon_name = "view-more-symbolic", valign = Gtk.Align.CENTER };
        more.add_css_class("flat");
        line.append(more);
        append(line);

        var click = new Gtk.GestureClick() { button = Gdk.BUTTON_PRIMARY };
        click.released.connect(() => { project_clicked(); });
        text.add_controller(click);

        places = new Gtk.Box(Gtk.Orientation.VERTICAL, 0) { visible = false };
        places.add_css_class("project-places");
        foreach (var place in ProjectPlace.all()) {
            places.append(new PlaceButton(place));
        }
        for (var child = places.get_first_child(); child != null; child = child.get_next_sibling()) {
            ((PlaceButton) child).asked.connect((button) => { place_requested(button.place_id); });
        }
        append(places);
    }

    public void set_project(string label, bool only_here, GLib.MenuModel? menu) {
        name_label.set_text(label);
        more.menu_model = menu;
        more.update_property(Gtk.AccessibleProperty.LABEL, "More for %s".printf(label), -1);
        set_only_here(only_here);
    }

    public void set_only_here(bool only_here) {
        note.set_visible(only_here);
    }

    public void set_open(bool open) {
        places.set_visible(open);
        if (open) {
            line.add_css_class("open");
        } else {
            line.remove_css_class("open");
        }
    }

    public void set_open_place(string? place_id) {
        if (place_id != null) {
            line.add_css_class("at-place");
        } else {
            line.remove_css_class("at-place");
        }
        for (var child = places.get_first_child(); child != null; child = child.get_next_sibling()) {
            var button = (PlaceButton) child;
            button.set_active(button.place_id == place_id);
        }
    }
}

private class PlaceButton : Gtk.ToggleButton {
    public string place_id { get; construct; }

    public signal void asked();

    public PlaceButton(ProjectPlace place) {
        Object(place_id: place.id);
        var content = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 10);
        content.append(new Gtk.Image.from_icon_name(place.icon_name));
        content.append(new Gtk.Label(place.title) { xalign = 0.0f, ellipsize = Pango.EllipsizeMode.END });
        set_child(content);
        add_css_class("flat");
        update_property(Gtk.AccessibleProperty.LABEL, place.title, -1);
    }

    // It is down while its place is on show, not because it was clicked.
    public override void clicked() {
        asked();
    }
}

}
