namespace HolderLinux {

// Save Recovery File: makes a password up, saves the file, then sees to it that the password is
// written down. Nobody remembers a password they didn't choose, and the file is useless without it.
public class RecoveryFileDialog : Adw.Dialog {
    private RecoveryController recovery;
    private Project project;
    private IFilePicker file_picker;
    private ITextClipboard clipboard;
    private Gtk.Stack pages = new Gtk.Stack() { vhomogeneous = false, hhomogeneous = false };
    private bool saving = false;
    // The one that opens the saved file.
    private string password = "";
    private bool leaving = false;

    internal PasswordField password_field { get; private set; }
    private Gtk.Label problem = DialogParts.text_label("");
    internal Gtk.Button save_btn { get; private set; }
    private Gtk.Grid words = new Gtk.Grid() {
        column_spacing = 24, row_spacing = 12, column_homogeneous = true, halign = Gtk.Align.CENTER
    };
    private Gtk.Label own_words = DialogParts.text_label("");
    private Gtk.Label copied = DialogParts.text_label("");
    internal Gtk.Button written_btn { get; private set; }
    internal Adw.EntryRow word_entry { get; private set; }
    private Gtk.Label wrong = DialogParts.text_label("");
    internal Gtk.Button check_btn { get; private set; }
    private Gtk.Button close_btn;
    private Gtk.Button show_folder_btn;
    private bool needs_copy;
    // Counted from 1, as they are shown.
    internal int asked_word { get; private set; default = 0; }
    public bool has_saved { get; private set; default = false; }

    public signal void saved();
    public signal void folder_requested();

    // folder_to_copy says how to copy the cards, for someone who doesn't have them all online. The
    // file has only keys.
    public RecoveryFileDialog(RecoveryController recovery, Project project, string warning = "",
                              IFilePicker? file_picker = null, ITextClipboard? clipboard = null,
                              string folder_to_copy = "") {
        Object(follows_content_size: true, width_request: 340);
        this.recovery = recovery;
        this.project = project;
        this.file_picker = file_picker ?? new GtkFilePicker();
        this.clipboard = clipboard ?? new GtkTextClipboard();
        pages.add_named(build_choose(warning), "choose");
        pages.add_named(build_write(), "write");
        pages.add_named(build_check(), "check");
        needs_copy = folder_to_copy != "";
        pages.add_named(build_done(), "done");
        pages.add_named(build_copy(folder_to_copy), "copy");
        child = DialogParts.view(pages);
        close_attempt.connect(ask_before_leaving);
        show_page("choose", "Save Recovery File", save_btn);
        password_field.make.begin();
    }

    public string shown_page() {
        return pages.visible_child_name;
    }

    private Gtk.Widget build_choose(string warning) {
        password_field = new PasswordField(recovery, clipboard);
        password_field.changed.connect(render_save);
        password_field.activated.connect(save);
        save_btn = DialogParts.main_button("Save File…");
        save_btn.clicked.connect(save);
        problem.visible = false;
        var warned = DialogParts.text_label(warning);
        warned.visible = warning != "";
        return DialogParts.page({
            warned,
            DialogParts.text_label("You need both the file and this password to open your cards. Keep them to " +
                                   "yourself, as they open all your projects."),
            password_field, problem, save_btn
        });
    }

    private Gtk.Widget build_write() {
        own_words.add_css_class("title-2");
        copied.add_css_class("dim-label");
        var copy_btn = new Gtk.Button.with_label("Copy") { halign = Gtk.Align.CENTER };
        copy_btn.add_css_class("pill");
        copy_btn.clicked.connect(() => {
            copied.label = PasswordClipboard.copy(clipboard, password);
            copied.visible = true;
        });
        written_btn = DialogParts.main_button("I've Written It Down");
        written_btn.clicked.connect(written);
        var buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        buttons.append(written_btn);
        buttons.append(copy_btn);
        var where = DialogParts.text_label("On paper or in a password manager, but not beside the file.");
        where.add_css_class("dim-label");
        return DialogParts.page({
            DialogParts.text_label("The file is saved. Without this password, nobody can open it, not even us."),
            words, own_words, where, copied, buttons
        });
    }

    private Gtk.Widget build_check() {
        var group = new Adw.PreferencesGroup();
        word_entry = new Adw.EntryRow() {
            input_hints = Gtk.InputHints.NO_SPELLCHECK | Gtk.InputHints.PRIVATE | Gtk.InputHints.LOWERCASE
        };
        word_entry.entry_activated.connect(check);
        word_entry.changed.connect(() => { check_btn.sensitive = word_entry.text.strip() != ""; });
        group.add(word_entry);
        check_btn = DialogParts.main_button("Check");
        check_btn.sensitive = false;
        check_btn.clicked.connect(check);
        var again_btn = new Gtk.Button.with_label("Show Me Again") { halign = Gtk.Align.CENTER };
        again_btn.add_css_class("pill");
        again_btn.clicked.connect(show_words);
        var buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        buttons.append(check_btn);
        buttons.append(again_btn);
        return DialogParts.page({
            DialogParts.text_label("Look at what you wrote down, not at the screen."), group, wrong, buttons
        });
    }

    private Gtk.Widget build_done() {
        close_btn = DialogParts.main_button("Close");
        close_btn.clicked.connect(() => { close(); });
        return DialogParts.page({
            DialogParts.text_label("Your recovery file is ready for the day you need it."), close_btn
        });
    }

    private Gtk.Widget build_copy(string folder_to_copy) {
        show_folder_btn = DialogParts.main_button("Show Folder");
        show_folder_btn.clicked.connect(() => { folder_requested(); });
        var finish_btn = new Gtk.Button.with_label("Close") { halign = Gtk.Align.CENTER };
        finish_btn.add_css_class("pill");
        finish_btn.clicked.connect(() => { close(); });
        var buttons = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        buttons.append(show_folder_btn);
        buttons.append(finish_btn);
        var how = DialogParts.text_label(folder_to_copy);
        return DialogParts.page({
            DialogParts.text_label("The recovery file has your keys, but not your cards. They aren't all online, so " +
                                   "copy your Holder folder too, such as to a USB stick."),
            how, buttons
        });
    }

    private void render_save() {
        // Built before the button, and tells of its first text.
        if (save_btn != null) save_btn.sensitive = !saving && RecoveryDialogPin.is_long_enough(password_field.text);
    }

    private void save() {
        if (save_btn.sensitive) save_file.begin();
    }

    internal async void save_file() {
        var window = get_root() as Gtk.Window;
        if (window == null) return;
        saving = true;
        can_close = false;
        password_field.keep();
        password_field.sensitive = false;
        password = password_field.text;
        render_save();
        problem.visible = false;
        try {
            var file = yield recovery.export_recovery_token(project.project_id, password);
            var chosen = yield file_picker.save_file((!) window, "Save Recovery File",
                                                     recovery.build_default_filename(project.name));
            if (chosen != null) {
                var path = ((!) chosen).get_path();
                if (path == null) throw new IOError.NOT_SUPPORTED("Choose a folder on this computer.");
                recovery.save_payload_to_path((!) path, file);
                has_saved = true;
            }
        } catch (Gtk.DialogError.DISMISSED e) {
            // They changed their mind.
        } catch (IOError.CANCELLED e) {
            // They changed their mind.
        } catch (Error e) {
            problem.label = "Couldn't save the recovery file: %s".printf(e.message);
            problem.visible = true;
        }
        saving = false;
        password_field.sensitive = true;
        render_save();
        can_close = !has_saved;
        if (!has_saved) return;
        saved();
        fill_words();
        show_words();
    }

    private void fill_words() {
        own_words.label = password;
        own_words.visible = password_field.own;
        words.visible = !password_field.own;
        if (password_field.own) return;
        var i = 0;
        foreach (var word in password.split(" ")) {
            var place = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 8);
            var number = new Gtk.Label((i + 1).to_string());
            number.add_css_class("dim-label");
            var shown = new Gtk.Label(word) { xalign = 0.0f };
            shown.add_css_class("title-2");
            place.append(number);
            place.append(shown);
            words.attach(place, i % 2, i / 2);
            i++;
        }
    }

    private void show_words() {
        copied.visible = false;
        show_page("write", "Now Write Down the Password", written_btn);
    }

    private void written() {
        // Someone who chose the password knows it.
        if (password_field.own) {
            finish();
            return;
        }
        asked_word = Random.int_range(0, password.split(" ").length) + 1;
        word_entry.title = "Word %d".printf(asked_word);
        word_entry.text = "";
        wrong.visible = false;
        show_page("check", "What Is Word %d?".printf(asked_word), word_entry);
    }

    private void check() {
        var typed = word_entry.text.strip().down();
        if (typed == "") return;
        if (typed == password.split(" ")[asked_word - 1]) {
            finish();
            return;
        }
        wrong.label = "That isn't word %d. Look again at what you wrote down.".printf(asked_word);
        wrong.visible = true;
        word_entry.grab_focus();
    }

    private void finish() {
        can_close = true;
        if (needs_copy) show_page("copy", "One More Thing: Copy Your Cards", show_folder_btn);
        else show_page("done", "All Done", close_btn);
    }

    private void ask_before_leaving() {
        if (leaving || saving) return;
        leaving = true;
        var asking = new Adw.AlertDialog(
            "Leave Without Writing It Down?",
            "Holder doesn't keep this password. If you lose it, the file is useless and you would have to save a new one."
        );
        asking.add_response("leave", "Leave Anyway");
        asking.add_response("back", "Go Back");
        asking.set_response_appearance("leave", Adw.ResponseAppearance.DESTRUCTIVE);
        asking.set_default_response("back");
        asking.set_close_response("back");
        var handlers = SignalScope.until_closed(asking);
        handlers.add(asking, asking.response.connect((response) => {
            leaving = false;
            if (response != "leave") return;
            // They still need to hear that the file has no cards in it.
            if (needs_copy) finish();
            else force_close();
        }));
        asking.present(this);
    }

    private void show_page(string name, string page_title, Gtk.Widget focus) {
        title = page_title;
        pages.visible_child_name = name;
        focus_widget = focus;
    }
}

}
