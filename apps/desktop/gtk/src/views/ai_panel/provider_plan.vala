namespace HolderLinux {

internal class AiProviderPlanView : Object {
    public const string PROVIDER_ID = "chadjeopardy";
    // The plan has its own on/off setting. The provider's is for its API key.
    public const string SETTING_ID = "chadjeopardy-plan";
    private const string USAGE_URL = "https://chatgpt.com/settings/usage";
    private const uint POLL_INTERVAL_MS = 1000;
    private const string PENDING_MESSAGE = "Finish signing in in your browser.";

    private IAiProviderSessionApi? api = null;
    private IUriLauncher launcher;
    private IScheduler scheduler;
    private uint api_generation = 0;
    private uint poll_id = 0;
    private AiProviderSignIn? attempt = null;
    private bool busy = false;
    private bool recovery_required = false;
    private bool account_retry = false;
    private bool poll_retry = false;
    private bool just_connected = false;

    private Gtk.Box root;
    private Gtk.Label status;
    private Gtk.Box chosen;
    private Gtk.Label chosen_label;
    private Gtk.Box accounts;
    private Gtk.Button sign_in_button;
    private Gtk.Button retry_button;
    private Gtk.Button usage;
    private Gtk.Button recover_button;
    private Gtk.Button browser_button;
    private Gtk.Button check_button;
    private Gtk.Button cancel_button;

    private Adw.SwitchRow off_row;
    private bool showing_enabled = false;

    // A sign-in finished and the active account can use its plan.
    public signal void plan_ready();
    // The active account if its plan can be used, or null.
    public signal void accounts_changed(string? plan_account);
    public signal void enabled_chosen(bool enabled);
    // The person wants the assistant from before signing in.
    public signal void undo_requested();

    public AiProviderPlanView(IUriLauncher launcher, IScheduler scheduler) {
        this.launcher = launcher;
        this.scheduler = scheduler;
        root = new Gtk.Box(Gtk.Orientation.VERTICAL, 12);
        root.append(new Gtk.Label(
            "If you have a ChatGPT subscription, the Assistant can use it. Your browser opens to sign in."
        ) { xalign = 0.0f, wrap = true });
        status = new Gtk.Label("") { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
        status.add_css_class("dim-label");
        root.append(status);
        chosen = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) { visible = false };
        chosen_label = new Gtk.Label("The Assistant now uses ChatGPT.") { xalign = 0.0f, wrap = true, hexpand = true };
        chosen.append(chosen_label);
        var undo = new Gtk.Button.with_label("Undo") {
            valign = Gtk.Align.CENTER, tooltip_text = "Go back to the assistant you used before"
        };
        bind_click(undo, this, (view) => {
            view.chosen.visible = false;
            view.undo_requested();
        });
        chosen.append(undo);
        root.append(chosen);
        accounts = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        root.append(accounts);

        sign_in_button = new Gtk.Button.with_label("Sign in with ChatGPT");
        sign_in_button.add_css_class("suggested-action");
        bind_click(sign_in_button, this, (view) => view.start.begin(null, null));
        recover_button = new Gtk.Button.with_label("Set Aside Sign-in Data");
        bind_click(recover_button, this, (view) => view.start.begin(null, "recover"));
        retry_button = new Gtk.Button.with_label("Refresh Accounts");
        bind_click(retry_button, this, (view) => view.refresh.begin());
        usage = new Gtk.Button.with_label("Manage Usage") { visible = false };
        bind_click(usage, this, (view) => view.open_usage());
        root.append(NarrowLayout.wrapping_row({ sign_in_button, recover_button, retry_button, usage }));

        browser_button = new Gtk.Button.with_label("Open Browser");
        bind_click(browser_button, this, (view) => view.open_browser());
        check_button = new Gtk.Button.with_label("Check Sign-in");
        bind_click(check_button, this, (view) => view.poll.begin());
        cancel_button = new Gtk.Button.with_label("Cancel Sign-in");
        bind_click(cancel_button, this, (view) => view.cancel.begin());
        root.append(NarrowLayout.wrapping_row({ browser_button, check_button, cancel_button }));

        off_row = new Adw.SwitchRow() { title = "Don't use it for now", visible = false };
        off_row.notify["active"].connect(on_off_switched);
        var off = new Gtk.ListBox() { selection_mode = Gtk.SelectionMode.NONE, margin_top = 6 };
        off.add_css_class("boxed-list");
        off_row.bind_property("visible", off, "visible", BindingFlags.SYNC_CREATE);
        off.append(off_row);
        root.append(off);
        update_buttons();
    }

    private delegate void PlanAction(AiProviderPlanView view);

    private static ulong bind_click(Gtk.Button button, AiProviderPlanView owner, owned PlanAction action) {
        var weak_owner = WeakRef(owner);
        return button.clicked.connect(() => {
            var view = weak_owner.get() as AiProviderPlanView;
            if (view != null) action(view);
        });
    }

    ~AiProviderPlanView() {
        cancel_poll();
    }

    // Shows a saved setting, without reporting it as a choice.
    public void show_enabled(bool enabled) {
        showing_enabled = true;
        off_row.active = !enabled;
        showing_enabled = false;
    }

    private void on_off_switched() {
        if (!showing_enabled) enabled_chosen(!off_row.active);
    }

    public void attach(Gtk.Box parent) {
        detach();
        parent.append(root);
    }

    // Only while the view can be seen. Returns false when it can't.
    public bool show_chosen() {
        if (root.get_parent() == null) return false;
        chosen.visible = true;
        chosen_label.announce(chosen_label.label, Gtk.AccessibleAnnouncementPriority.MEDIUM);
        return true;
    }

    public void detach() {
        chosen.visible = false;
        var parent = root.get_parent() as Gtk.Box;
        if (parent != null) parent.remove(root);
    }

    public void set_api(IAiProviderSessionApi? next) {
        if (api == next) return;
        cancel_poll();
        api = next;
        api_generation++;
        attempt = null;
        busy = false;
        recovery_required = false;
        account_retry = false;
        poll_retry = false;
        just_connected = false;
        chosen.visible = false;
        status.set_text("");
        render_accounts(new Gee.ArrayList<AiProviderAccount>());
    }

    public async void refresh(bool keep_status = false) {
        var client = api;
        if (client == null || busy || attempt != null) return;
        var generation = api_generation;
        bool ready = false;
        busy = true;
        if (!keep_status) status.set_text("Loading accounts…");
        update_buttons();
        try {
            var result = yield client.list_provider_accounts(PROVIDER_ID);
            if (generation != api_generation) return;
            if (!keep_status || account_retry || recovery_required) status.set_text("");
            recovery_required = false;
            account_retry = false;
            render_accounts(result);
            ready = just_connected && usable_plan_account(result) != null;
            just_connected = false;
        } catch (Error e) {
            if (generation != api_generation) return;
            recovery_required = e is AiProviderSessionError.RECOVERY_REQUIRED;
            account_retry = !recovery_required;
            if (recovery_required) render_accounts(new Gee.ArrayList<AiProviderAccount>());
            status.set_text(recovery_required
                ? "Saved ChatGPT sign-in data is unreadable. Set it aside to sign in again."
                : e.message);
        } finally {
            if (generation == api_generation) {
                busy = false;
                update_buttons();
            }
        }
        if (ready) plan_ready();
    }

    private static string? usable_plan_account(Gee.ArrayList<AiProviderAccount> accounts) {
        foreach (var account in accounts) {
            if (account.active && account.allows_plan_use && !account.needs_sign_in) return account.id;
        }
        return null;
    }

    // One person can have a connection for each workspace, all with the same address.
    private static string account_name(AiProviderAccount account, Gee.ArrayList<AiProviderAccount> all) {
        if (account.email == "") return account.id;
        foreach (var other in all) {
            if (other.id != account.id && other.email == account.email) {
                var id = account.id;
                return "%s (connection %s)".printf(account.email, id.substring(int.max(0, id.length - 4)));
            }
        }
        return account.email;
    }

    private void render_accounts(Gee.ArrayList<AiProviderAccount> result) {
        while (accounts.get_first_child() != null) accounts.remove(accounts.get_first_child());
        foreach (var account in result) {
            var row = new Gtk.Box(Gtk.Orientation.VERTICAL, 4);
            var handlers = SignalScope.until_removed(row);
            string identity = account_name(account, result);
            string permission = account.needs_sign_in ? "Sign-in required" :
                                account.allows_plan_use ? "Plan access granted" : "Plan access not granted";
            var label = new Gtk.Label("%s • %s%s".printf(
                identity, account.active ? "Active account • " : "", permission
            )) { xalign = 0.0f, wrap = true, wrap_mode = Pango.WrapMode.WORD_CHAR };
            row.append(label);
            Gtk.Widget[] controls = {};
            if (!account.active && account.allows_plan_use && !account.needs_sign_in) {
                var use_button = new Gtk.Button.with_label("Use Account");
                handlers.add(use_button, bind_click(use_button, this, (view) => view.change_account.begin(account.id, false)));
                controls += use_button;
            }
            bool consent = !account.needs_sign_in && !account.allows_plan_use;
            var reconnect = new Gtk.Button.with_label(consent ? "Enable Plan Access" : "Reconnect");
            handlers.add(reconnect, bind_click(reconnect, this, (view) => view.start.begin(account.id, consent ? "consent" : null)));
            controls += reconnect;
            var disconnect = new Gtk.Button.with_label("Disconnect");
            handlers.add(disconnect, bind_click(disconnect, this, (view) => view.change_account.begin(account.id, true)));
            controls += disconnect;
            row.append(NarrowLayout.wrapping_row(controls));
            accounts.append(row);
        }
        if (usable_plan_account(result) == null) chosen.visible = false;
        off_row.visible = !result.is_empty;
        usage.visible = !result.is_empty;
        if (result.is_empty) sign_in_button.add_css_class("suggested-action");
        else sign_in_button.remove_css_class("suggested-action");
        sign_in_button.set_label(result.is_empty ? "Sign in with ChatGPT" : "Add Another Account");
        if (status.get_text() == "") {
            status.set_text(result.is_empty ? "No connected account." : "");
        }
        update_buttons();
        accounts_changed(usable_plan_account(result));
    }

    private void update_buttons() {
        bool idle = api != null && !busy && attempt == null;
        sign_in_button.set_visible(attempt == null && !recovery_required);
        sign_in_button.set_sensitive(idle && !account_retry);
        recover_button.set_visible(attempt == null && recovery_required);
        recover_button.set_sensitive(idle);
        retry_button.set_visible(attempt == null && account_retry);
        retry_button.set_sensitive(idle);
        accounts.set_sensitive(idle && !recovery_required && !account_retry);
        browser_button.set_visible(attempt != null);
        browser_button.set_sensitive(!busy);
        check_button.set_visible(attempt != null && poll_retry);
        check_button.set_sensitive(!busy);
        cancel_button.set_visible(attempt != null);
        cancel_button.set_sensitive(!busy);
    }

    private async void start(string? account, string? mode) {
        var client = api;
        if (client == null || busy || attempt != null) return;
        var generation = api_generation;
        busy = true;
        status.set_text("Starting sign-in…");
        update_buttons();
        try {
            var result = yield client.start_provider_sign_in(PROVIDER_ID, account, mode);
            if (generation != api_generation) return;
            recovery_required = false;
            account_retry = false;
            busy = false;
            accept_progress(result);
        } catch (Error e) {
            if (generation != api_generation) return;
            busy = false;
            recovery_required = recovery_required || e is AiProviderSessionError.RECOVERY_REQUIRED;
            status.set_text(e.message);
            update_buttons();
        }
    }

    private void accept_progress(AiProviderSignIn result) {
        poll_retry = false;
        if (result.status == "pending") {
            string? previous_url = attempt?.authorization_url;
            attempt = result;
            if (previous_url != result.authorization_url) open_browser();
            schedule_poll();
        } else {
            attempt = null;
            just_connected = result.status == "connected";
            status.set_text(result.message != "" ? result.message :
                            result.status == "connected" ? "Account connected." : "Sign-in ended. Try again.");
            refresh.begin(true);
        }
        update_buttons();
    }

    private void schedule_poll() {
        cancel_poll();
        var weak_view = WeakRef(this);
        poll_id = scheduler.schedule_once(POLL_INTERVAL_MS, () => {
            var view = weak_view.get() as AiProviderPlanView;
            if (view != null) {
                view.poll_id = 0;
                view.poll.begin();
            }
            return Source.REMOVE;
        });
    }

    private void cancel_poll() {
        if (poll_id == 0) return;
        scheduler.cancel(poll_id);
        poll_id = 0;
    }

    private async void poll() {
        var client = api;
        var pending = attempt;
        if (client == null || pending == null || busy) return;
        var generation = api_generation;
        bool recovering = poll_retry;
        poll_retry = false;
        update_buttons();
        try {
            var result = yield client.get_provider_sign_in(PROVIDER_ID, pending.id);
            if (generation == api_generation && attempt == pending && !busy) {
                // Replace the error left by the failed check before showing the new progress.
                if (recovering) status.set_text(PENDING_MESSAGE);
                accept_progress(result);
            }
        } catch (Error e) {
            if (generation == api_generation && attempt == pending && !busy) report_attempt_error(e);
        }
    }

    private async void cancel() {
        var client = api;
        var pending = attempt;
        if (client == null || pending == null || busy) return;
        var generation = api_generation;
        cancel_poll();
        busy = true;
        update_buttons();
        try {
            var result = yield client.cancel_provider_sign_in(PROVIDER_ID, pending.id);
            if (generation != api_generation) return;
            busy = false;
            accept_progress(result);
        } catch (Error e) {
            if (generation != api_generation) return;
            busy = false;
            report_attempt_error(e);
        }
    }

    private void report_attempt_error(Error error) {
        status.set_text(error.message);
        if (error is AiProviderSessionError.ATTEMPT_NOT_FOUND) {
            attempt = null;
            refresh.begin(true);
        } else {
            poll_retry = true;
        }
        update_buttons();
    }

    private async void change_account(string account, bool disconnect) {
        var client = api;
        if (client == null || busy || attempt != null) return;
        var generation = api_generation;
        busy = true;
        update_buttons();
        try {
            Gee.ArrayList<AiProviderAccount> result;
            string message = "";
            if (disconnect) {
                var disconnected = yield client.disconnect_provider_account(PROVIDER_ID, account);
                result = disconnected.accounts;
                if (!disconnected.revocation_confirmed) {
                    message = "Disconnected locally. Remove this app’s access in ChatGPT settings to finish signing out.";
                }
            } else {
                result = yield client.select_provider_account(PROVIDER_ID, account);
            }
            if (generation != api_generation) return;
            status.set_text(message);
            render_accounts(result);
        } catch (Error e) {
            if (generation == api_generation) status.set_text(e.message);
        } finally {
            if (generation == api_generation) {
                busy = false;
                update_buttons();
            }
        }
    }

    private void open_browser() {
        if (attempt == null) return;
        try {
            var url = Uri.parse(attempt.authorization_url, UriFlags.NONE);
            if (url.get_scheme() != "https" || url.get_host() != "auth.openai.com" ||
                url.get_userinfo() != null || (url.get_port() != -1 && url.get_port() != 443)) {
                status.set_text("Holder received an invalid sign-in address. Cancel and try again.");
                return;
            }
            launcher.launch(attempt.authorization_url);
            status.set_text(PENDING_MESSAGE);
        } catch (Error e) {
            status.set_text("Holder could not open your browser. Try Open Browser again or cancel sign-in.");
        }
    }

    private void open_usage() {
        try {
            launcher.launch(USAGE_URL);
        } catch (Error e) {
            status.set_text("Holder could not open ChatGPT usage settings in your browser.");
        }
    }
}

}
