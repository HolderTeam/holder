namespace HolderLinux {

// Asks for the name and the address of a web link. What is known already is filled in.
internal class WebLinkDialog : Adw.AlertDialog {
    internal Adw.EntryRow name_row = new Adw.EntryRow() { title = "Name (optional)" };
    internal Adw.EntryRow address_row = new Adw.EntryRow() { title = "Address", input_purpose = Gtk.InputPurpose.URL };
    private WebLink link;

    public signal void finished(string markdown);

    public WebLinkDialog(WebLink link) {
        Object(heading: link.is_there_already ? "Change Web Link" : "Add Web Link", close_response: "cancel");
        this.link = link;
        name_row.text = link.name;
        address_row.text = link.address;
        name_row.activates_default = address_row.activates_default = true;
        var rows = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE };
        rows.add_css_class("boxed-list");
        rows.append(name_row);
        rows.append(address_row);
        extra_child = rows;
        add_response("cancel", "Cancel");
        add_response("save", link.is_there_already ? "Change" : "Add");
        set_response_appearance("save", Adw.ResponseAppearance.SUGGESTED);
        default_response = "save";
        address_row.changed.connect(check);
        response.connect(on_response);
        check();
        // At what is still missing.
        focus_widget = link.address == "" && link.name != "" ? address_row : name_row;
    }

    private void check() {
        set_response_enabled("save", address_row.text.strip() != "");
    }

    private void on_response(string response) {
        if (response == "save") finished(link.markdown(name_row.text, address_row.text));
    }
}

}
