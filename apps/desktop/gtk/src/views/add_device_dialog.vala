namespace HolderLinux {

// What Desktop says about adding a phone to the person's Home.
public class AddDeviceText : Object {
    public const string TITLE = "Add Your Phone";
    public const string ROW = "Add your phone";
    public const string ROW_HELP = "Scan a code with your phone, and the projects you sync appear there.";
    public const string STARTING = "Making a code…";
    public const string SCAN =
        "On your phone, open Holder, choose “I already use Holder” and scan this code. It works once, for ten minutes, " +
        "and stops when you close this window.";
    public const string NO_NUMBER = "If your phone isn't showing a number, close this window: another device may have used the code.";
    public const string WRONG_NUMBER = "That isn't the number your phone is showing. Check it and try again.";
    public const string NOT_A_NUMBER = "Type the six digits your phone is showing.";
    public const string SENDING = "Adding it…";
    public const string LOST = "Holder stopped while this was going on. Nothing more was sent. Start again for a new code.";

    // Off until the fixes for the security review have been checked (#1014). The daemon has the same switch.
    public static bool offered() {
        return Environment.get_variable("HOLDER_UNREVIEWED_ADD_DEVICE") == "1";
    }

    public static string name_or_default(string device_name) {
        return device_name != "" ? "“%s”".printf(device_name) : "Your phone";
    }

    public static string asks(string device_name) {
        return "%s asks to join. Type the number it shows.".printf(
            device_name != "" ? name_or_default(device_name) : "A device");
    }

    public const string COMPARE = "Does your phone show the same?";

    // Each name with its value after it, as the phone shows them.
    public static string[] to_compare(HomeToCompare home) {
        string[] facts = {};
        if (home.computer != "") {
            facts += "Computer";
            facts += home.computer;
        }
        facts += home.account != "" ? "GitHub account" : "Server";
        facts += home.account != "" ? home.account : home.server;
        if (home.home_code != "") {
            facts += "Home";
            facts += home.home_code;
        }
        return facts;
    }

    public const string MAY_BE_LEFT = "A project that is only on this computer won't arrive until you sync it.";

    // The projects that no server has, which another device can't get. Empty when there are none.
    public static string left_behind(Gee.List<Project> projects) {
        var names = new Gee.ArrayList<string>();
        foreach (var project in projects) {
            if (project.is_only_here && !project.is_home) names.add("“%s”".printf(project.label));
        }
        if (names.is_empty) return "";
        if (names.size == 1) {
            return "%s is only on this computer, so it won't arrive until you sync it.".printf(names[0]);
        }
        var last = names.remove_at(names.size - 1);
        return "%s and %s are only on this computer, so they won't arrive until you sync them."
            .printf(string.joinv(", ", names.to_array()), last);
    }

    // Some messages have a full stop of their own.
    public static string sentence(string message) {
        return message.has_suffix(".") ? message : message + ".";
    }

    // How it ended; empty while it goes on.
    public static string ended(HomeInvitationState state) {
        switch (state.status) {
        case "sent":
            return ("%s can open your Home now. Keep Holder open on it while your projects arrive.")
                .printf(name_or_default(state.device_name));
        case "cancelled":
            return state.message != "" ? state.message : "This was stopped. Nothing was added.";
        case "expired":
            return "The code ran out, so nothing was added. Start again for a new one.";
        case "wrong_numbers":
            return "Too many wrong numbers, so the code was cancelled and nothing was added.";
        case "two_devices":
            return "Two devices used this code, so neither was added. Somebody else may have seen it. Start again " +
                "where nobody can see your screen.";
        case "failed":
            return "Couldn't add your phone: %s".printf(sentence(state.message));
        default:
            return "";
        }
    }
}

// Shows a code for the person's phone to scan, and takes the number that the phone shows. The daemon
// does the rest. Closing it ends the code.
//
// Nothing may show this yet, except to work on it: the fixes for the security review on #1014 first have
// to be checked.
internal class AddDeviceDialog : Adw.Dialog {
    public const uint POLL_MS = 1000;

    private IHomeInvitationApi api;
    private uint poll_ms;
    // Changes when this starts again or closes, so that late answers are dropped.
    private uint generation = 0;
    private HomeInvitationState? state = null;
    // The daemon has it, and no later answer has said what came of it.
    private bool checking = false;
    // Why the number typed wasn't checked. It stays until the person changes the number.
    private string not_checked = "";

    private Gtk.Label note = new Gtk.Label("") {
        xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
    };
    // Looks like the phone's, so that only the text has to be compared.
    private Gtk.Box compare = new Gtk.Box(Gtk.Orientation.VERTICAL, 12) { visible = false };
    private string compared = "";
    private Gtk.Label left_behind = new Gtk.Label("") {
        xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR, visible = false
    };
    private Gtk.Label trouble = new Gtk.Label("") {
        xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR
    };
    internal QrCode qr = new QrCode("QR code to scan with your phone") { halign = Gtk.Align.CENTER };
    internal Gtk.Entry number = new Gtk.Entry() {
        input_purpose = Gtk.InputPurpose.DIGITS, max_length = 12, halign = Gtk.Align.CENTER
    };
    internal Gtk.ScrolledWindow scroll;
    internal Gtk.Button add_btn = new Gtk.Button.with_label("Add");
    internal Gtk.Button again_btn = new Gtk.Button.with_label("Start Again");
    internal Gtk.Button sync_btn = new Gtk.Button.with_label("Set Up Syncing…") { visible = false };
    internal Gtk.Button done_btn = new Gtk.Button.with_label("Done");

    public string note_text { get { return note.label; } }
    public string compare_text { get { return compare.visible ? compared : ""; } }
    public string left_behind_text { get { return left_behind.visible ? left_behind.label : ""; } }
    public string trouble_text { get { return trouble.visible ? trouble.label : ""; } }

    // The person wants the projects that were left behind on a server too.
    public signal void sync_requested();

    public AddDeviceDialog(IHomeInvitationApi api, uint poll_ms = POLL_MS) {
        Object(title: AddDeviceText.TITLE, follows_content_size: true);
        this.api = api;
        this.poll_ms = poll_ms;

        trouble.add_css_class("dim-label");
        number.update_property(Gtk.AccessibleProperty.LABEL, "The number your phone shows", -1);
        foreach (var button in new Gtk.Button[] { add_btn, again_btn, sync_btn, done_btn }) {
            button.add_css_class("pill");
            button.halign = Gtk.Align.CENTER;
        }
        add_btn.add_css_class("suggested-action");
        add_btn.clicked.connect(() => { send_number.begin(); });
        // The default button would be simpler, but Enter in the entry doesn't reach it here.
        number.activate.connect(() => { send_number.begin(); });
        again_btn.clicked.connect(() => { start.begin(); });
        sync_btn.clicked.connect(() => {
            close();
            sync_requested();
        });
        done_btn.clicked.connect(() => { close(); });
        number.changed.connect(() => {
            if (not_checked == "") return;
            not_checked = "";
            render();
        });
        closed.connect(() => { stop.begin(); });

        // One width for every step, about the QR code's.
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
            width_request = 360,
            margin_top = 12, margin_bottom = 24, margin_start = 24, margin_end = 24
        };
        box.append(note);
        box.append(qr);
        box.append(compare);
        box.append(number);
        box.append(trouble);
        box.append(add_btn);
        box.append(again_btn);
        box.append(left_behind);
        box.append(sync_btn);
        box.append(done_btn);
        // So that it fits a small screen.
        scroll = new Gtk.ScrolledWindow() {
            hscrollbar_policy = Gtk.PolicyType.NEVER, propagate_natural_height = true, child = box
        };
        var view = new Adw.ToolbarView() { content = scroll };
        view.add_top_bar(new Adw.HeaderBar());
        child = view;
        render();
    }

    public async void start() {
        var current = ++generation;
        state = null;
        checking = false;
        number.text = "";
        render();
        try {
            var latest = yield api.start_home_invitation();
            while (current == generation) {
                show_state(latest);
                if (latest.status == "sent") yield name_left_behind(current);
                if (AddDeviceText.ended(latest) != "") return;
                yield wait();
                if (current != generation) return;
                try {
                    latest = yield api.get_home_invitation(latest.invitation_id);
                } catch (ApiError.TRANSPORT e) {
                    continue; // the daemon may only be busy
                }
            }
            // Closed before there was an answer, so nothing else stops it.
            if (state == null) yield api.cancel_home_invitation(latest.invitation_id);
        } catch (Error e) {
            if (current != generation) return;
            var had_code = state != null;
            state = new HomeInvitationState("", "failed");
            render();
            note.label = had_code ? AddDeviceText.LOST : "Couldn't make a code: %s".printf(e.message);
        }
    }

    internal async void send_number() {
        if (state == null || ((!) state).status != "waiting_for_number" || checking) return;
        var digits = number.text.replace(" ", "");
        if (!Regex.match_simple("^[0-9]{6}$", digits)) {
            not_checked = AddDeviceText.NOT_A_NUMBER;
            render();
            return;
        }
        var current = generation;
        checking = true;
        not_checked = "";
        render();
        try {
            var latest = yield api.type_home_invitation_number(((!) state).invitation_id, digits);
            if (current != generation) return;
            checking = false;
            show_state(latest);
        } catch (Error e) {
            if (current != generation) return;
            checking = false;
            not_checked = "Couldn't check the number: %s".printf(e.message);
            render();
        }
    }

    private async void stop() {
        generation++;
        var open = state;
        if (open == null || AddDeviceText.ended((!) open) != "") return;
        try {
            yield api.cancel_home_invitation(((!) open).invitation_id);
        } catch (Error e) {
            // It runs out by itself.
        }
    }

    private async void name_left_behind(uint current) {
        var text = AddDeviceText.MAY_BE_LEFT;
        try {
            var holder = api as IHolderApi;
            if (holder != null) text = AddDeviceText.left_behind(yield ((!) holder).list_projects());
        } catch (Error e) {
            debug("projects: %s", e.message);
        }
        if (current != generation) return;
        left_behind.label = text;
        left_behind.visible = sync_btn.visible = text != "";
    }

    private void show_state(HomeInvitationState latest) {
        // An answer from just before the number was given.
        if (checking && latest.status == "waiting_for_number") return;
        var before = state != null ? ((!) state).status : "";
        state = latest;
        render();
        if (latest.status == "waiting_for_number" && before != latest.status) {
            number.text = "";
            number.grab_focus();
        }
        // So that Enter presses it.
        if (before != latest.status && done_btn.visible) done_btn.grab_focus();
        // Not over a warning: they may still be typing the number, and wouldn't read it.
        else if (before != latest.status && again_btn.visible && latest.status != "two_devices") again_btn.grab_focus();
    }

    private void show_to_compare(string[] facts) {
        var text = string.joinv("\n", facts);
        if (text == compared) return;
        compared = text;
        Gtk.Widget? old;
        while ((old = compare.get_first_child()) != null) compare.remove((!) old);
        compare.append(line(AddDeviceText.COMPARE, "heading"));
        for (var i = 0; i + 1 < facts.length; i += 2) {
            var fact = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
            fact.append(line(facts[i], "caption-heading"));
            fact.append(line(facts[i + 1], "heading"));
            compare.append(fact);
        }
    }

    private static Gtk.Label line(string text, string style) {
        var label = new Gtk.Label(text) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        label.add_css_class(style);
        return label;
    }

    private void say(string text) {
        trouble.label = text;
        trouble.visible = text != "";
    }

    private void render() {
        var status = state != null ? ((!) state).status : "starting";
        var ended = state != null ? AddDeviceText.ended((!) state) : "";
        var asked = status == "waiting_for_number" && !checking;
        qr.show_text(state != null && status == "waiting_for_device" ? ((!) state).code : "");
        qr.visible = status == "waiting_for_device" && qr.has_code;
        var home = state != null ? ((!) state).home : null;
        compare.visible = qr.visible && home != null;
        if (home != null) show_to_compare(AddDeviceText.to_compare((!) home));
        number.visible = asked;
        add_btn.visible = asked;
        again_btn.visible = ended != "" && status != "sent";
        done_btn.visible = status == "sent";

        if (ended != "") {
            note.label = ended;
        } else if (status == "starting") {
            note.label = AddDeviceText.STARTING;
        } else if (status == "waiting_for_device") {
            note.label = AddDeviceText.SCAN;
        } else if (asked) {
            note.label = AddDeviceText.asks(((!) state).device_name);
        } else {
            note.label = AddDeviceText.SENDING;
        }

        var problem = state != null && ended == "" ? ((!) state).message : "";
        if (asked && not_checked != "") {
            say(not_checked);
        } else if (problem != "") {
            say("Still trying: %s".printf(AddDeviceText.sentence(problem)));
        } else if (asked) {
            say(((!) state).wrong_number ? AddDeviceText.WRONG_NUMBER : AddDeviceText.NO_NUMBER);
        } else {
            say("");
        }
    }

    private async void wait() {
        Timeout.add(poll_ms, () => {
            wait.callback();
            return Source.REMOVE;
        });
        yield;
    }
}

}
