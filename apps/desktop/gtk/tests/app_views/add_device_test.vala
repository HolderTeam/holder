using GLib;

namespace HolderLinuxTests {

// Answers with whatever [now] is, as the daemon would.
internal class FakeHomeInvitationApi : MainControllerFakeApi, HolderLinux.IHomeInvitationApi {
    public HolderLinux.HomeInvitationState now = new HolderLinux.HomeInvitationState("i1", "starting");
    public HolderLinux.HomeToCompare? home = null;
    public string? failure = null;
    public string? typing_failure = null;
    public int reads = 0;
    public Gee.ArrayList<HolderLinux.Project>? listed = null;
    public bool cannot_list = false;
    public Gee.ArrayList<string> typed = new Gee.ArrayList<string>();
    public Gee.ArrayList<string> cancelled = new Gee.ArrayList<string>();

    public void becomes(string status, string device_name = "", bool wrong_number = false, string message = "") {
        now = new HolderLinux.HomeInvitationState("i1", status, status == "waiting_for_device" ? "HTTPS://CODE" : "",
                                                  device_name, wrong_number, message, home);
    }

    public override async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        if (cannot_list) throw new HolderLinux.ApiError.HTTP("500");
        if (listed != null) return (!) listed;
        return yield base.list_projects();
    }

    private HolderLinux.HomeInvitationState answer() throws Error {
        if (failure != null) throw new HolderLinux.ApiError.HTTP((!) failure);
        return now;
    }

    public async HolderLinux.HomeInvitationState start_home_invitation() throws Error { return answer(); }

    public async HolderLinux.HomeInvitationState get_home_invitation(string invitation_id) throws Error {
        reads++;
        return answer();
    }

    public async HolderLinux.HomeInvitationState type_home_invitation_number(string invitation_id,
                                                                            string number) throws Error {
        if (typing_failure != null) throw new HolderLinux.ApiError.HTTP((!) typing_failure);
        if (failure == null) {
            typed.add(number);
            becomes("sending", now.device_name);
        }
        return answer();
    }

    public async HolderLinux.HomeInvitationState cancel_home_invitation(string invitation_id) throws Error {
        cancelled.add(invitation_id);
        return answer();
    }
}

private class AddDeviceFixture : Object {
    public FakeHomeInvitationApi api = new FakeHomeInvitationApi();
    public HolderLinux.AddDeviceDialog dialog;
    private Adw.Window window = new Adw.Window();

    public void open() {
        dialog = new HolderLinux.AddDeviceDialog(api, 5);
        window.set_default_size(900, 800);
        window.present();
        dialog.present(window);
        dialog.start.begin();
        av_settle();
    }

    // Once the window has heard it.
    public void hears(string status, string device_name = "", bool wrong_number = false, string message = "") {
        api.becomes(status, device_name, wrong_number, message);
        var reads = api.reads;
        assert(wait_for_condition(() => api.reads > reads + 1));
    }

    // Whether the window grew with what it shows, as far as the tests' small screen allows.
    public bool fits() {
        var up = dialog.scroll.vadjustment;
        return up.page_size > 0 && (up.upper <= up.page_size || up.page_size > 300);
    }

    public void close() {
        var closed = false;
        dialog.closed.connect(() => { closed = true; });
        assert(wait_for_condition(() => {
            // libadwaita 1.5 ignores this while the dialog is still opening.
            if (!closed) dialog.force_close();
            return closed;
        }));
        av_settle();
        window.destroy();
        av_settle();
    }
}

private void test_a_phone_is_added_by_its_number() {
    var f = new AddDeviceFixture();
    f.open();
    assert(f.dialog.note_text == HolderLinux.AddDeviceText.STARTING);
    assert(!f.dialog.qr.visible && !f.dialog.number.visible);

    f.hears("waiting_for_device");
    assert(f.dialog.note_text == HolderLinux.AddDeviceText.SCAN);
    assert(f.dialog.qr.visible && f.dialog.qr.has_code);
    assert(f.dialog.compare_text == "");
    f.api.home = new HolderLinux.HomeToCompare("github.com", "alice", "Alice's <laptop>", "73de d337 47e5");
    f.hears("waiting_for_device");
    assert(f.dialog.compare_text == "Computer\nAlice's <laptop>\nGitHub account\nalice\nHome\n73de d337 47e5");
    f.api.home = new HolderLinux.HomeToCompare("git.example.com:8443", "", "", "");
    f.hears("waiting_for_device");
    assert(f.dialog.compare_text == "Server\ngit.example.com:8443");
    assert(wait_for_condition(() => f.fits()));
    f.hears("waiting_for_device", "", false, "no network");
    assert(f.dialog.trouble_text == "Still trying: no network.");
    f.hears("waiting_for_device", "", false, "Try again.");
    assert(f.dialog.trouble_text == "Still trying: Try again.");

    // Names are shown as they are, not as markup.
    f.hears("waiting_for_number", "Pixel <3");
    assert(f.dialog.note_text == "“Pixel <3” asks to join. Type the number it shows.");
    assert(f.dialog.trouble_text == HolderLinux.AddDeviceText.NO_NUMBER);
    assert(!f.dialog.qr.visible && !f.dialog.qr.has_code && f.dialog.number.visible);
    assert(f.dialog.compare_text == "");

    f.dialog.number.text = "12";
    f.dialog.add_btn.clicked();
    assert(f.dialog.trouble_text == HolderLinux.AddDeviceText.NOT_A_NUMBER);
    assert(f.api.typed.is_empty);
    // Until the number changes.
    f.hears("waiting_for_number", "Pixel <3");
    assert(f.dialog.trouble_text == HolderLinux.AddDeviceText.NOT_A_NUMBER);
    assert(f.dialog.number.text == "12");
    f.dialog.number.text = "482 9";
    assert(f.dialog.trouble_text == HolderLinux.AddDeviceText.NO_NUMBER);
    assert(wait_for_condition(() => f.fits()));

    f.api.typing_failure = "Git is busy";
    f.dialog.number.text = "482 913";
    f.dialog.add_btn.clicked();
    assert(wait_for_condition(() => f.dialog.trouble_text == "Couldn't check the number: Git is busy"));
    f.hears("waiting_for_number", "Pixel <3");
    assert(f.dialog.trouble_text == "Couldn't check the number: Git is busy");
    assert(f.dialog.number.text == "482 913");
    f.api.typing_failure = null;

    f.dialog.number.text = "482 913";
    f.dialog.add_btn.clicked();
    assert(wait_for_condition(() => f.dialog.note_text == HolderLinux.AddDeviceText.SENDING));
    assert(f.api.typed.size == 1 && f.api.typed[0] == "482913");
    f.hears("waiting_for_number", "Pixel <3", true);
    assert(f.dialog.trouble_text == HolderLinux.AddDeviceText.WRONG_NUMBER);
    assert(f.dialog.number.text == "");

    f.dialog.number.text = "482914";
    f.dialog.number.activate(); // Enter
    assert(wait_for_condition(() => f.api.typed.size == 2));
    f.api.becomes("sent", "Pixel <3");
    assert(wait_for_condition(() => f.dialog.done_btn.visible));
    assert(wait_for_condition(() => f.dialog.done_btn.is_focus())); // So Enter presses it.
    assert(f.dialog.note_text.has_prefix("“Pixel <3” can open your Home now."));
    assert(!f.dialog.again_btn.visible && !f.dialog.number.visible);
    f.close();
    assert(f.api.cancelled.is_empty);
}

private void test_closing_the_window_ends_the_code() {
    var f = new AddDeviceFixture();
    f.open();
    f.hears("waiting_for_device");
    f.close();
    assert(f.api.cancelled.size == 1 && f.api.cancelled[0] == "i1");
    var reads = f.api.reads;
    av_settle();
    assert(f.api.reads <= reads + 1);
}

private void test_why_a_phone_was_not_added_is_said() {
    var f = new AddDeviceFixture();
    f.open();
    foreach (var status in new string[] { "expired", "wrong_numbers", "two_devices", "cancelled", "failed" }) {
        f.api.becomes(status, "", false, "Home is locked");
        assert(wait_for_condition(() => f.dialog.again_btn.visible));
        if (status == "two_devices") {
            // An Enter meant for the number would hide the warning.
            av_settle();
            assert(!f.dialog.again_btn.is_focus());
        } else {
            assert(wait_for_condition(() => f.dialog.again_btn.is_focus()));
        }
        assert(f.dialog.note_text == HolderLinux.AddDeviceText.ended(f.api.now));
        assert(!f.dialog.qr.visible && !f.dialog.number.visible && !f.dialog.done_btn.visible);
        f.api.becomes("waiting_for_device");
        f.dialog.again_btn.clicked();
        assert(wait_for_condition(() => f.dialog.qr.visible));
    }
    assert(HolderLinux.AddDeviceText.ended(new HolderLinux.HomeInvitationState("i1", "cancelled")) ==
           "This was stopped. Nothing was added.");
    // As when the daemon started again, and knows nothing of this one.
    f.api.failure = "404";
    assert(wait_for_condition(() => f.dialog.note_text == HolderLinux.AddDeviceText.LOST));
    f.dialog.again_btn.clicked();
    assert(wait_for_condition(() => f.dialog.note_text == "Couldn't make a code: 404"));
    f.close();
}

private Gee.ArrayList<HolderLinux.Project> projects_here(string[] only_here) {
    var listed = new Gee.ArrayList<HolderLinux.Project>();
    listed.add(new HolderLinux.Project("h", "Home", "encrypted_git", "/tmp/h", 1, 1) { is_home = true });
    listed.add(new HolderLinux.Project("s", "Synced", "encrypted_git", "/tmp/s", 1, 1, "git@git.example.com:a/s.git"));
    foreach (var name in only_here) listed.add(new HolderLinux.Project(name, name, "encrypted_git", "/tmp/" + name, 1, 1));
    return listed;
}

private void test_projects_that_will_not_arrive_are_named() {
    assert(HolderLinux.AddDeviceText.left_behind(projects_here({})) == "");
    assert(HolderLinux.AddDeviceText.left_behind(projects_here({ "Garden" })) ==
           "“Garden” is only on this computer, so it won't arrive until you sync it.");
    assert(HolderLinux.AddDeviceText.left_behind(projects_here({ "Garden", "Recipes", "Letters" })) ==
           "“Garden”, “Recipes” and “Letters” are only on this computer, so they won't arrive until you sync them.");

    var f = new AddDeviceFixture();
    f.api.listed = projects_here({ "Garden" });
    var asked = 0;
    f.open();
    f.dialog.sync_requested.connect(() => { asked++; });
    f.hears("waiting_for_device");
    assert(f.dialog.left_behind_text == "" && !f.dialog.sync_btn.visible);
    f.api.becomes("sent", "Pixel");
    assert(wait_for_condition(() => f.dialog.sync_btn.visible));
    assert(f.dialog.left_behind_text.has_prefix("“Garden” is only on this computer"));
    assert(f.dialog.done_btn.visible);
    f.dialog.sync_btn.clicked();
    assert(wait_for_condition(() => asked == 1 && !f.dialog.get_mapped()));

    // Nothing is said when they all arrive. When that isn't known, they are told what to look for.
    f = new AddDeviceFixture();
    f.api.listed = projects_here({});
    f.open();
    f.api.becomes("sent", "Pixel");
    assert(wait_for_condition(() => f.dialog.done_btn.visible));
    av_settle();
    assert(f.dialog.left_behind_text == "" && !f.dialog.sync_btn.visible);
    f.close();
    f = new AddDeviceFixture();
    f.api.cannot_list = true;
    f.open();
    f.api.becomes("sent", "Pixel");
    assert(wait_for_condition(() => f.dialog.left_behind_text == HolderLinux.AddDeviceText.MAY_BE_LEFT));
    f.close();
}

// The squares that every QR code has in three of its corners, and the empty border.
private void test_a_qr_code_is_drawn() {
    var qr = new HolderLinux.QrCode("code");
    qr.show_text("HTTPS://EXAMPLE.COM"); // 21 squares a side, and the border
    var surface = new Cairo.ImageSurface(Cairo.Format.ARGB32, 290, 290);
    qr.render(new Cairo.Context(surface), 290, 290);
    surface.flush();
    unowned uint8[] pixels = surface.get_data();
    var stride = surface.get_stride();
    var row = "";
    for (var x = 0; x < 29; x++) row += pixels[45 * stride + (x * 10 + 5) * 4] == 0 ? "#" : ".";
    assert(row.has_prefix("....#######.") && row.has_suffix(".#######...."));
    for (var x = 0; x < 290; x++) assert(pixels[39 * stride + x * 4] == 255);

    qr.show_text(string.nfill(8000, 'a'));
    assert(!qr.has_code);
    qr.show_text("");
    assert(!qr.has_code);
}

internal void register_add_device_tests() {
    av_add_test("/app_views/add_device/number", test_a_phone_is_added_by_its_number);
    av_add_test("/app_views/add_device/close", test_closing_the_window_ends_the_code);
    av_add_test("/app_views/add_device/ended", test_why_a_phone_was_not_added_is_said);
    av_add_test("/app_views/add_device/left_behind", test_projects_that_will_not_arrive_are_named);
    av_add_test("/app_views/add_device/qr", test_a_qr_code_is_drawn);
}

}
