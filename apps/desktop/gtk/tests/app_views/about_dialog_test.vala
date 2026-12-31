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

private class AboutFixture : Object {
    public Adw.Window window = new Adw.Window() { default_width = 1000, default_height = 800 };
    public HolderLinux.DebugLog log = new HolderLinux.DebugLog();
    public SharingClipboard clipboard = new SharingClipboard();
    public HolderLinux.AboutDialog dialog;

    public AboutFixture(HolderLinux.IHolderApi? api) {
        var context = new AboutInfoContext() { api = api };
        log.append("STATUS: Ready");
        dialog = new HolderLinux.AboutDialog(
            log, new HolderLinux.LocalInfoFlowController(context, new HolderLinux.LocalInfoController()), clipboard);
        window.present();
        dialog.present(window);
        // Nothing is asked of the service until somebody looks.
        av_settle();
        assert(dialog.info_row.subtitle == "Looking…");
        // There is nothing to search here.
        assert(!((!) dialog.search).grab_focus());
        dialog.show_category(HolderLinux.AboutDialog.TROUBLESHOOTING);
        assert(wait_for_condition(() => dialog.copy_info_btn.sensitive));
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

private void test_troubleshooting_works_without_the_service() {
    var f = new AboutFixture(null);
    assert(f.dialog.info_row.subtitle == "It isn't connected to its service.");
    assert(f.dialog.info_text.label.contains("Not connected"));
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
    av_add_test("/app_views/about/mac_version", test_a_macs_version_is_read);
    av_add_test("/app_views/about/without_service", test_troubleshooting_works_without_the_service);
}

}
