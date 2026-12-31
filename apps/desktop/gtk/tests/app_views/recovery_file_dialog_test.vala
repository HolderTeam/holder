using GLib;

namespace HolderLinuxTests {

private class RecoveryFileContext : Object, HolderLinux.IRecoveryContext {
    public MainControllerFakeApi? api = new MainControllerFakeApi();

    public HolderLinux.IHolderApi? get_api_client() { return api; }
    public async void reload_everything() {}
}

private class RecoveryFileFixture : Object {
    public RecoveryFileContext context = new RecoveryFileContext();
    public SharingFilePicker picker = new SharingFilePicker();
    public SharingClipboard clipboard = new SharingClipboard();
    public Adw.Window window = new Adw.Window();
    public HolderLinux.RecoveryFileDialog dialog;
    public int saved = 0;

    public RecoveryFileFixture() {
        picker.path = Path.build_filename(av_temp_dir(), "Home.holder");
        window.set_default_size(900, 900);
        window.present();
    }

    public MainControllerFakeApi api { get { return (!) context.api; } }

    public void open(string warning = "", string folder_to_copy = "") {
        var home = new HolderLinux.Project("h1", "Home", "encrypted_git", "/tmp/h1", 1, 1) { is_home = true };
        dialog = new HolderLinux.RecoveryFileDialog(new HolderLinux.RecoveryController(context), home, warning,
                                                    picker, clipboard, folder_to_copy);
        dialog.saved.connect(() => { saved++; });
        dialog.present(window);
        // On a Mac, what is inside is shown later than the dialog.
        assert(wait_for_condition(() => dialog.save_btn.get_mapped()));
    }

    // Opens it and saves with the password made up for it.
    public void save() {
        open();
        assert(wait_for_condition(() => dialog.save_btn.sensitive));
        dialog.save_btn.clicked();
        assert(wait_for_condition(() => dialog.shown_page() == "write"));
    }

    public bool says(string text) {
        foreach (var widget in av_descendants(dialog)) {
            var label = widget as Gtk.Label;
            if (label != null && ((!) label).get_mapped() && ((!) label).label.contains(text)) return true;
        }
        return false;
    }

    public void click(string label) {
        foreach (var widget in av_descendants(dialog)) {
            var button = widget as Gtk.Button;
            if (button != null && ((!) button).get_mapped() && ((!) button).label == label) {
                ((!) button).clicked();
                return;
            }
        }
        Test.message("no button: %s", label);
        assert_not_reached();
    }

    // Tries to close it, as Escape does, and answers what it asks.
    public void leave(string answer) {
        dialog.close();
        assert(wait_for_condition(() => alert() != null));
        var asking = (!) alert();
        assert(asking.heading == "Leave Without Writing It Down?");
        av_answer(asking, answer);
        assert(wait_for_condition(() => {
            // libadwaita 1.5 ignores this while the dialog is still opening.
            if (asking.get_mapped()) asking.force_close();
            return alert() == null;
        }));
    }

    private Adw.AlertDialog? alert() {
        var dialogs = window.dialogs;
        for (uint i = 0; i < dialogs.get_n_items(); i++) {
            var open = dialogs.get_item(i) as Adw.AlertDialog;
            if (open != null && ((!) open).get_mapped()) return open;
        }
        return null;
    }

    public void done() {
        window.destroy();
        av_settle();
    }
}

private void test_the_made_up_password_is_written_down() {
    var f = new RecoveryFileFixture();
    f.save();
    assert(f.api.last_exported_project_id == "h1" && f.api.last_export_pin == f.api.made_password);
    assert(f.saved == 1 && f.dialog.has_saved);
    string file;
    try { FileUtils.get_contents((!) f.picker.path, out file); } catch (Error e) { assert_not_reached(); }
    assert(file.contains("fake"));

    var words = f.api.made_password.split(" ");
    foreach (var word in words) assert(f.says(word));
    f.click("Copy");
    assert(f.clipboard.text == f.api.made_password && f.says("Copied. Holder clears it again in a minute."));
    f.clipboard.clears = false;
    f.click("Copy");
    assert(f.says("Copied. Once you've pasted it, copy something else over it.") && !f.says("Holder clears it"));

    f.dialog.written_btn.clicked();
    var n = f.dialog.asked_word;
    assert(n >= 1 && n <= 6 && f.dialog.title == "What Is Word %d?".printf(n));
    // The answer isn't on the screen.
    foreach (var word in words) assert(!f.says(word));
    assert(!f.dialog.check_btn.sensitive);
    f.dialog.word_entry.text = "wrong";
    f.dialog.check_btn.clicked();
    assert(f.dialog.shown_page() == "check" && f.says("That isn't word %d.".printf(n)));
    f.click("Show Me Again");
    assert(f.dialog.shown_page() == "write" && f.says(words[n - 1]));

    f.dialog.written_btn.clicked();
    f.dialog.word_entry.text = " %s ".printf(words[f.dialog.asked_word - 1].up());
    f.dialog.check_btn.clicked();
    assert(f.dialog.title == "All Done");
    f.click("Close");
    assert(wait_for_condition(() => !f.dialog.get_mapped()));
    f.done();
}

private void test_leaving_before_writing_it_down_asks_first() {
    var f = new RecoveryFileFixture();
    f.save();
    f.leave("back");
    assert(f.dialog.get_mapped() && f.dialog.shown_page() == "write");
    f.dialog.written_btn.clicked();
    f.leave("back");
    assert(f.dialog.shown_page() == "check");
    f.leave("leave");
    assert(wait_for_condition(() => !f.dialog.get_mapped()));
    f.done();

    // With nothing saved, there is nothing to lose.
    f = new RecoveryFileFixture();
    f.open();
    assert(f.dialog.can_close);
    f.done();
}

private void test_the_words_shown_are_the_ones_that_open_the_file() {
    var f = new RecoveryFileFixture();
    f.open();
    assert(wait_for_condition(() => f.dialog.save_btn.sensitive));
    var used = f.api.made_password;
    f.api.made_password = "gravel harp igloo jigsaw kettle lemon";
    f.api.make_password_ms = 30;
    f.api.export_ms = 150;
    f.click("Different Words");
    f.dialog.save_btn.clicked();
    // It can't be closed while the file is being made, as the chooser would open all the same.
    f.dialog.close();
    assert(wait_for_condition(() => f.dialog.shown_page() == "write"));
    assert(f.dialog.get_mapped() && f.api.last_export_pin == used);
    foreach (var word in used.split(" ")) assert(f.says(word));
    f.click("Copy");
    assert(f.clipboard.text == used);
    f.dialog.written_btn.clicked();
    f.dialog.word_entry.text = used.split(" ")[f.dialog.asked_word - 1];
    f.dialog.check_btn.clicked();
    assert(f.dialog.title == "All Done");
    f.done();
}

private void test_leaving_still_says_to_copy_the_cards() {
    var f = new RecoveryFileFixture();
    f.open("", "Quit Holder first");
    assert(wait_for_condition(() => f.dialog.save_btn.sensitive));
    f.dialog.save_btn.clicked();
    assert(wait_for_condition(() => f.dialog.shown_page() == "write"));
    f.leave("leave");
    assert(f.dialog.shown_page() == "copy" && f.says("Quit Holder first"));
    f.click("Close");
    assert(wait_for_condition(() => !f.dialog.get_mapped()));
    f.done();
}

private void test_a_password_of_ones_own() {
    var f = new RecoveryFileFixture();
    f.open("Home hasn't been sent yet.");
    assert(wait_for_condition(() => f.says("Home hasn't been sent yet.")));
    var field = f.dialog.password_field;
    assert(wait_for_condition(() => field.text == f.api.made_password));
    assert(f.says("Keep the password separate from the file.") && !f.says("Longer passwords"));

    field.entry.buffer.text = "a b c d e f g h i j k";
    assert(!f.dialog.save_btn.sensitive && f.says("Use at least 12 characters. Longer passwords are harder to guess."));
    field.activated();
    assert(f.api.last_export_pin == null);
    field.entry.buffer.text = "My aunt's\n7 teapots";
    assert(f.dialog.save_btn.sensitive && !f.says("Use at least") && f.says("Spaces and capital letters don't matter."));

    // Making another replaces it, and so does typing.
    f.api.made_password = "gravel harp igloo jigsaw kettle lemon";
    f.click("Make One for Me");
    assert(wait_for_condition(() => field.text == f.api.made_password && !field.own));
    f.api.made_password = "acorn biscuit cabin dolphin ember flute";
    f.click("Different Words");
    assert(wait_for_condition(() => field.text == f.api.made_password));
    field.entry.buffer.text = "My aunt's 7 teapots";
    field.activated();
    assert(wait_for_condition(() => f.dialog.shown_page() == "write"));
    assert(f.api.last_export_pin == "My aunt's 7 teapots" && f.says("My aunt's 7 teapots"));
    // Whoever chose it isn't asked for it.
    f.dialog.written_btn.clicked();
    assert(f.dialog.title == "All Done");
    f.done();
}

private void test_typing_wins_over_a_password_still_being_made() {
    var f = new RecoveryFileFixture();
    f.open();
    var field = f.dialog.password_field;
    field.make.begin();
    field.entry.buffer.text = "typed meanwhile";
    av_settle();
    assert(field.text == "typed meanwhile" && field.own);

    f.api.make_password_failure = "daemon stopped";
    field.make.begin();
    assert(wait_for_condition(() => f.says("choose one yourself. (daemon stopped)")));
    assert(field.text == "typed meanwhile" && f.dialog.save_btn.sensitive);

    // The words that were there are still ones that nobody chose.
    field.fill(f.api.made_password, false);
    f.click("Different Words");
    assert(wait_for_condition(() => f.says("Holder couldn't make other words up. (daemon stopped)")));
    assert(field.text == f.api.made_password && !field.own);
    f.done();
}

private void test_a_file_that_could_not_be_saved() {
    var f = new RecoveryFileFixture();
    f.picker.path = null; // the chooser is dismissed
    f.open();
    assert(wait_for_condition(() => f.dialog.save_btn.sensitive));
    f.dialog.save_btn.clicked();
    assert(wait_for_condition(() => f.picker.suggested != "" && f.dialog.save_btn.sensitive));
    assert(f.dialog.shown_page() == "choose" && !f.says("Couldn't"));

    f.api.export_failure = "the key is missing";
    f.dialog.save_btn.clicked();
    assert(wait_for_condition(() => f.says("Couldn't save the recovery file: the key is missing")));
    // The same password is still there to try again with.
    assert(f.dialog.password_field.text == f.api.made_password && f.dialog.save_btn.sensitive);
    f.api.export_failure = null;
    f.picker.path = "/nowhere/at/all/Home.holder";
    f.dialog.save_btn.clicked();
    assert(wait_for_condition(() => f.says("Couldn't save the recovery file") && f.dialog.save_btn.sensitive));
    assert(f.saved == 0 && f.dialog.can_close);
    f.done();
}

public void register_recovery_file_dialog_tests() {
    var prefix = "/app-views/recovery-file/";
    av_add_test(prefix + "written-down", test_the_made_up_password_is_written_down);
    av_add_test(prefix + "leaving", test_leaving_before_writing_it_down_asks_first);
    av_add_test(prefix + "same-words", test_the_words_shown_are_the_ones_that_open_the_file);
    av_add_test(prefix + "leaving-with-cards-to-copy", test_leaving_still_says_to_copy_the_cards);
    av_add_test(prefix + "own-password", test_a_password_of_ones_own);
    av_add_test(prefix + "typing-wins", test_typing_wins_over_a_password_still_being_made);
    av_add_test(prefix + "not-saved", test_a_file_that_could_not_be_saved);
}

}
