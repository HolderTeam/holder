using GLib;

namespace HolderLinuxTests {

internal class AboutInfoContext : Object, HolderLinux.ILocalInfoFlowContext {
    public HolderLinux.IHolderApi? api = null;

    public HolderLinux.IHolderApi? get_api_client() {
        return api;
    }
}

private class BrokenHealthApi : MainControllerFakeApi {
    public override async HolderLinux.HealthInfo get_health_info() throws Error {
        throw new IOError.FAILED("Connection refused");
    }
}

private class SilentHealthApi : MainControllerFakeApi {
    public SourceFunc? answer = null;

    public override async HolderLinux.HealthInfo get_health_info() throws Error {
        answer = get_health_info.callback;
        yield;
        throw new IOError.TIMED_OUT("Timed out");
    }
}

private class AboutFixture : Object {
    public Adw.Window window = new Adw.Window() { default_width = 1000, default_height = 800 };
    public HolderLinux.DebugLog log = new HolderLinux.DebugLog();
    public SharingClipboard clipboard = new SharingClipboard();
    public HolderLinux.AboutDialog dialog;

    public AboutFixture(HolderLinux.IHolderApi? api, bool answers = true, int lines = 0) {
        var context = new AboutInfoContext() { api = api };
        for (var i = 0; i < lines; i++) log.append("Before it was opened, this happened, and it needs more than a line: %d".printf(i));
        log.append("STATUS: Ready");
        dialog = new HolderLinux.AboutDialog(
            log, new HolderLinux.LocalInfoFlowController(context, new HolderLinux.LocalInfoController()), clipboard);
        window.present();
        dialog.present(window);
        // Nothing is asked of the service until somebody looks.
        av_settle();
        assert(dialog.info_row.subtitle == "Looking…");
        // There is nothing to search here, so Ctrl+F doesn't leave the page.
        dialog.split.show_content = true;
        assert(!HolderLinux.SettingsDialog.start_search(dialog, null) && dialog.split.show_content);
        dialog.show_category(HolderLinux.AboutDialog.TROUBLESHOOTING);
        if (answers) assert(wait_for_condition(() => dialog.info_row.subtitle != "Looking…"));
    }

    public void destroy() {
        dialog.force_close();
        window.destroy();
    }
}

private void test_troubleshooting_has_what_a_helper_needs() {
    var f = new AboutFixture(new MainControllerFakeApi());
    assert(f.dialog.info_row.subtitle == "Its service is running.");
    f.dialog.copy_info_btn.clicked();
    assert(f.clipboard.text.has_prefix("# Holder " + HolderLinux.VERSION));
    assert(f.clipboard.text.contains("- GTK: `4.") && f.clipboard.text.contains("## Health"));
    // The page says that nothing from the cards is in it.
    assert(!f.clipboard.text.contains("Card 1"));

    f.dialog.copy_log_btn.clicked();
    assert(f.clipboard.text.has_suffix("] STATUS: Ready\n"));
    // What happens while it is open shows as well.
    f.log.append("later");
    f.dialog.copy_log_btn.clicked();
    assert(f.clipboard.text.contains("later"));
    // It shows the newest line, until somebody scrolls up.
    var place = f.dialog.log_scroll.vadjustment;
    for (var i = 0; i < 200; i++) f.log.append("line %d".printf(i));
    assert(wait_for_condition(() => place.upper > 2000 && place.value + place.page_size >= place.upper - 1));
    place.value = 0;
    var height = place.upper;
    for (var i = 0; i < 50; i++) f.log.append("more %d".printf(i));
    assert(wait_for_condition(() => place.upper > height + 100));
    assert(place.value == 0);
    f.dialog.clear_log_btn.clicked();
    assert(f.log.text() == "");
    f.destroy();
}

private void test_the_log_opens_at_its_newest_line() {
    // A few lines more than fit, as shortly after a start, and many.
    foreach (var lines in new int[] {15, 25, 40, 400}) {
        var f = new AboutFixture(new MainControllerFakeApi(), true, lines);
        var place = f.dialog.log_scroll.vadjustment;
        // With small letters, the shorter ones fit without scrolling.
        assert(wait_for_condition(() => place.page_size > 100 && (lines < 40 || place.upper > place.page_size)
            && place.value + place.page_size >= place.upper - 1));
        // The view is still being measured after that.
        for (var i = 0; i < 5; i++) av_settle();
        assert(place.value + place.page_size >= place.upper - 1);
        f.log.append("one more");
        assert(wait_for_condition(() => place.value + place.page_size >= place.upper - 1));
        f.destroy();
    }
}

private void test_troubleshooting_works_without_the_service() {
    var f = new AboutFixture(null);
    assert(f.dialog.info_row.subtitle == "It isn't connected to its service.");
    assert(f.dialog.info_text.label.contains("Not connected"));
    f.destroy();

    // One that hangs is when somebody needs to copy this.
    var silent = new SilentHealthApi();
    f = new AboutFixture(silent, false);
    assert(wait_for_condition(() => silent.answer != null));
    f.dialog.copy_info_btn.clicked();
    assert(f.clipboard.text.contains("- System: ") && f.clipboard.text.contains("hasn't answered yet"));
    var answer = (owned) silent.answer;
    answer();
    assert(wait_for_condition(() => f.dialog.info_text.label.contains("Timed out")));
    f.destroy();

    f = new AboutFixture(new BrokenHealthApi());
    assert(f.dialog.info_row.subtitle == "Its service didn't answer.");
    f.dialog.copy_info_btn.clicked();
    assert(f.clipboard.text.contains("Connection refused") && f.clipboard.text.contains(HolderLinux.VERSION));
    f.destroy();
}

private void test_a_macs_version_is_read() {
    assert(HolderLinux.AboutDialog.mac_version("<dict>\n\t<key>ProductName</key>\n\t<string>macOS</string>\n" +
        "\t<key>ProductVersion</key>\n\t<string>27.0.1</string>\n</dict>") == "27.0.1");
    assert(HolderLinux.AboutDialog.mac_version("") == "");
}

internal void register_about_dialog_tests() {
    av_add_test("/app_views/about/troubleshooting", test_troubleshooting_has_what_a_helper_needs);
    av_add_test("/app_views/about/opens_at_newest", test_the_log_opens_at_its_newest_line);
    av_add_test("/app_views/about/mac_version", test_a_macs_version_is_read);
    av_add_test("/app_views/about/without_service", test_troubleshooting_works_without_the_service);
}

}
