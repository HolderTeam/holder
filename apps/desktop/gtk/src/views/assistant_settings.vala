namespace HolderLinux {

// Preferences → Assistant: who answers, and what it may do. It outlives the dialog, as the
// Intelligence panel offers the services and models that are set up here.
public class AssistantSettings : Object {
    private const string OLLAMA_URL = "https://ollama.com/download";
    private const string SWITCH_OFF = "Don't use it for now";

    // Asks for the usual width of a small dialog, and takes less in a narrow window. Adw.Dialog only
    // grows with its contents, such as an account after signing in, when they also decide its width.
    private class DetailsColumn : Adw.Bin {
        private const int WIDTH = 440;

        public DetailsColumn(Gtk.Widget contents) {
            layout_manager = null; // Or Adw.Bin measures without asking this class.
            child = contents;
        }

        public override void measure(Gtk.Orientation orientation, int for_size,
                                     out int minimum, out int natural,
                                     out int minimum_baseline, out int natural_baseline) {
            ((!) child).measure(orientation, for_size, out minimum, out natural,
                                out minimum_baseline, out natural_baseline);
            if (orientation == Gtk.Orientation.HORIZONTAL) natural = int.max(minimum, WIDTH);
        }

        public override Gtk.SizeRequestMode get_request_mode() {
            return Gtk.SizeRequestMode.HEIGHT_FOR_WIDTH;
        }

        public override void size_allocate(int width, int height, int baseline) {
            ((!) child).allocate(width, height, baseline, null);
        }
    }

    // A small dialog behind a row. What goes wrong is said in it, as a toast would be behind it.
    internal class DetailsDialog : Adw.Dialog {
        internal Adw.PreferencesGroup group = new Adw.PreferencesGroup();
        private Gtk.Label problem = new Gtk.Label("") { wrap = true, xalign = 0, visible = false };
        private Gtk.Box buttons = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 12) { homogeneous = true, visible = false };
        public signal void confirmed();
        public signal void remove_requested();

        public DetailsDialog(string name, string description) {
            Object(title: name, follows_content_size: true, width_request: 340);
            if (description != "") group.description = Markup.escape_text(description);
            problem.add_css_class("error");
            var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 18) {
                margin_top = 12, margin_bottom = 24, margin_start = 18, margin_end = 18
            };
            box.append(group);
            box.append(problem);
            box.append(buttons);
            // Where the window is too low for it, or an error makes it longer, it scrolls.
            var scroller = new Gtk.ScrolledWindow() {
                child = new DetailsColumn(box),
                hscrollbar_policy = Gtk.PolicyType.NEVER, propagate_natural_width = true,
                propagate_natural_height = true
            };
            var view = new Adw.ToolbarView() { content = scroller };
            view.add_top_bar(new Adw.HeaderBar());
            child = view;
        }

        protected void add_confirm(string label) {
            var button = new Gtk.Button.with_label(label);
            button.add_css_class("suggested-action");
            button.clicked.connect(confirm);
            buttons.append(button);
            buttons.visible = true;
        }

        protected void add_remove(string label) {
            var button = new Gtk.Button.with_label(label);
            button.add_css_class("destructive-action");
            button.clicked.connect(ask_to_remove);
            buttons.append(button);
            buttons.visible = true;
        }

        // Also by pressing Enter in a field.
        protected void confirm() {
            if (group.sensitive) confirmed();
        }

        private void ask_to_remove() {
            remove_requested();
        }

        public void wait(bool waiting) {
            group.sensitive = !waiting;
            buttons.sensitive = !waiting;
            if (waiting) problem.visible = false;
        }

        public void fail(string message) {
            problem.label = message;
            problem.visible = true;
            problem.announce(message, Gtk.AccessibleAnnouncementPriority.MEDIUM);
        }
    }

    internal class ComputerDialog : DetailsDialog {
        public string? runner_id { get; private set; }
        internal Adw.EntryRow name_row = new Adw.EntryRow() { title = "Name" };
        internal Adw.EntryRow address_row = new Adw.EntryRow() { title = "Address, such as http://studio.local:11434" };
        internal Adw.SwitchRow off_row = new Adw.SwitchRow() { title = SWITCH_OFF };

        public ComputerDialog(AiRunnerInfo? runner) {
            base(runner == null ? "Use Another Computer" : ((!) runner).name,
                 "It needs Ollama, and has to be reachable from here. Your question, and the cards the Assistant " +
                 "reads to answer it, go to that computer.");
            group.add(name_row);
            group.add(address_row);
            name_row.entry_activated.connect(confirm);
            address_row.entry_activated.connect(confirm);
            if (runner == null) {
                add_confirm("Add");
                return;
            }
            runner_id = ((!) runner).runner_id;
            name_row.text = ((!) runner).name;
            address_row.text = ((!) runner).base_url ?? "";
            off_row.active = !((!) runner).enabled;
            group.add(off_row);
            add_remove("Remove");
            add_confirm("Save");
        }
    }

    internal class KeyDialog : DetailsDialog {
        public string provider_id { get; private set; }
        internal Adw.PasswordEntryRow key_row = new Adw.PasswordEntryRow() { title = "API key" };
        internal Adw.SwitchRow off_row = new Adw.SwitchRow() { title = SWITCH_OFF };

        public KeyDialog(AiRuntimeProvider provider, string name, string? saved_key, bool enabled) {
            var about = saved_key != null
                ? "Your key is saved%s.".printf(saved_key == "" ? "" : ": " + (!) saved_key)
                : "Paste an API key from your %s account. Any costs are on that account.".printf(name);
            base(name, provider.api_key_hint == "" ? about : about + "\n\n" + provider.api_key_hint);
            provider_id = provider.id;
            if (saved_key != null) {
                off_row.active = !enabled;
                group.add(off_row);
                add_remove("Remove Key");
                return;
            }
            group.add(key_row);
            key_row.entry_activated.connect(confirm);
            add_confirm("Save Key");
        }

        public void add_link(Gtk.Widget link) {
            link.halign = Gtk.Align.START;
            link.margin_top = 12;
            group.add(link);
        }
    }

    private class DoorRow : Adw.ActionRow {
        public string id { get; private set; }
        private Gtk.Label state = new Gtk.Label("");

        public DoorRow(string id) {
            Object(use_markup: false, activatable: true);
            this.id = id;
            state.add_css_class("dim-label");
            add_suffix(state);
            add_suffix(new Gtk.Image.from_icon_name("go-next-symbolic") {
                accessible_role = Gtk.AccessibleRole.PRESENTATION
            });
        }

        public void show_details(string name, string details, string state_text) {
            title = name;
            subtitle = details;
            state.label = state_text;
        }
    }

    private class DownloadRow : Adw.ActionRow {
        public string model { get; private set; }

        public DownloadRow(string model) {
            Object(use_markup: false);
            this.model = model;
            title = model;
        }
    }

    private const string CHATGPT = "chatgpt";

    private IHolderApi? api_client = null;
    private IUriLauncher uri_launcher;
    private IScheduler scheduler;
    private AiProviderPlanView plan_view;
    private bool plan_enabled = false;
    private bool plan_usable = false;
    private bool plan_checked = false;
    private bool plan_models_asked = false;
    private uint plan_models_serial = 0;
    private string? plan_account = null;
    private Gee.ArrayList<string> plan_models = new Gee.ArrayList<string>();
    private Gee.ArrayList<AiRuntimeProvider> usable_keys = new Gee.ArrayList<AiRuntimeProvider>();

    private bool config_loaded = false;
    private uint refresh_serial = 0;
    private Gee.ArrayList<AiRuntimeProvider> providers_cache = new Gee.ArrayList<AiRuntimeProvider>();
    private Gee.ArrayList<AiRunnerInfo> runners_cache = new Gee.ArrayList<AiRunnerInfo>();
    private HashTable<string, AiProviderCredentialState> credential_by_provider =
        new HashTable<string, AiProviderCredentialState>(str_hash, str_equal);
    private HashTable<string, AiProviderSettingState> setting_by_provider =
        new HashTable<string, AiProviderSettingState>(str_hash, str_equal);
    private AiCapabilitiesInfo? capabilities = null;
    private Gee.ArrayList<AiRunnerPullInfo> pulls = new Gee.ArrayList<AiRunnerPullInfo>();
    private AiCloudAccess? access = null;
    private bool showing_access = false;
    private bool showing_switch = false;
    private Project[] projects = {};

    private AiModelOptions small_choices = new AiModelOptions();
    private AiModelOptions reply_choices = new AiModelOptions();
    private AiLocalModelConfigInfo local_model_config = new AiLocalModelConfigInfo(null, null, null, 0);
    private bool showing_models = false;
    private uint model_save_id = 0;
    private bool model_save_in_flight = false;
    private string? pending_small = null;
    private string? pending_reply = null;

    private Adw.PreferencesGroup here = new Adw.PreferencesGroup() {
        title = "On This Computer", description = "What you ask stays here."
    };
    internal Adw.ActionRow model_row { get; private set; }
    internal Gtk.Button model_button { get; private set; }
    private string wanted_model = "";
    private DoorRow add_computer = new DoorRow("");
    private DoorRow[] computer_rows = {};
    private Adw.PreferencesGroup online = new Adw.PreferencesGroup() {
        title = "Online Services",
        description = "Your question, and the cards the Assistant reads to answer it, go to the company you choose."
    };
    internal Adw.SwitchRow never_row { get; private set; }
    private ProjectOverrideRow[] own_rows = {};
    private Adw.PreferencesGroup services = new Adw.PreferencesGroup();
    private DoorRow[] service_rows = {};
    private bool services_wanted = true;
    private Adw.PreferencesGroup models = new Adw.PreferencesGroup() { title = "Models", visible = false };
    internal Adw.SwitchRow choose_row { get; private set; }
    internal Adw.ComboRow reply_row { get; private set; }
    internal Adw.ComboRow small_row { get; private set; }
    private DownloadRow[] download_rows = {};

    // The one that is open, if any.
    internal DetailsDialog? details { get; private set; }

    // Lent to the Preferences dialog while that is open.
    public Adw.PreferencesPage page { get; private set; }

    // The models a connected ChatGPT plan can run, or null when no plan can be used. An empty list
    // means the plan is usable but its models could not be listed.
    // Somebody just signed in, and the plan can be used.
    internal signal void plan_signed_in();
    internal signal void plan_choice_undone();
    internal signal void plan_models_changed(Gee.ArrayList<string>? models);
    // The providers with a saved API key that is switched on.
    internal signal void usable_keys_changed(Gee.ArrayList<AiRuntimeProvider> providers);
    // Which online services can be used is known, also when there are none.
    internal signal void services_checked();
    internal signal void cloud_access_changed();
    // To see what a project has differently.
    internal signal void overrides_requested(string project_id);
    // For a person looking at the page, or at the window when it isn't open.
    public signal void said(string message);
    // Loading also happens when nobody has asked for it, such as when Holder connects.
    internal signal void load_failed(string message);
    public signal void debug_log_requested(string line);
    public signal void pull_model_requested(string model_tag);
    // There are other rows than before, so a search has to look again.
    internal signal void rows_changed();

    public AssistantSettings(IUriLauncher? uri_launcher = null, IScheduler? scheduler = null) {
        this.uri_launcher = uri_launcher ?? new AppInfoUriLauncher();
        this.scheduler = scheduler ?? new MainLoopScheduler();
        plan_view = new AiProviderPlanView(this.uri_launcher, this.scheduler);
        plan_view.plan_ready.connect(on_plan_ready);
        plan_view.enabled_chosen.connect(on_plan_switched);
        plan_view.accounts_changed.connect(on_accounts_changed);
        plan_view.undo_requested.connect(() => plan_choice_undone());
        build_page();
        show_computer();
    }

    private void build_page() {
        page = new Adw.PreferencesPage() {
            name = "assistant", title = "Assistant", icon_name = "holder-intelligence-symbolic"
        };

        model_row = new Adw.ActionRow() { use_markup = false };
        model_button = new Gtk.Button() { valign = Gtk.Align.CENTER };
        model_button.clicked.connect(on_model_button);
        model_row.add_suffix(model_button);
        here.add(model_row);
        add_computer.show_details(
            "Use Another Computer…", "A stronger one in your home or office that runs the models.", ""
        );
        add_computer.activated.connect(on_computer_row);
        here.add(add_computer);
        page.add(here);

        never_row = new Adw.SwitchRow() {
            title = "Never use online services", subtitle = "The Assistant then only uses your own computers.", sensitive = false
        };
        never_row.notify["active"].connect(on_never_switched);
        online.add(never_row);
        page.add(online);
        page.add(services);

        choose_row = new Adw.SwitchRow() {
            title = "Choose models yourself", subtitle = "Otherwise Holder picks one that fits."
        };
        choose_row.notify["active"].connect(on_choose_switched);
        models.add(choose_row);
        reply_row = build_model_row("For replies", "");
        small_row = build_model_row("For small jobs", "Such as finding the title of a PDF.");
        page.add(models);
    }

    private Adw.ComboRow build_model_row(string title, string subtitle) {
        var row = new Adw.ComboRow() { title = title, subtitle = subtitle };
        row.notify["selected"].connect(schedule_model_save);
        choose_row.bind_property("active", row, "visible", BindingFlags.SYNC_CREATE);
        models.add(row);
        return row;
    }

    // What the Assistant may do comes before the models, which most people never need.
    internal void show_permissions(Adw.PreferencesGroup permissions) {
        page.remove(models);
        page.add(permissions);
        page.add(models);
    }

    public void set_api_client(IHolderApi? api) {
        api_client = api;
        plan_view.set_api(api as IAiProviderSessionApi);
        // A load still running for the previous API must not render into this one, and a model choice
        // waiting to be saved was made against the previous API's models.
        refresh_serial++;
        cancel_model_save();
        forget();
    }

    private void forget() {
        config_loaded = false;
        plan_usable = false;
        plan_checked = false;
        capabilities = null;
        access = null;
        pulls = new Gee.ArrayList<AiRunnerPullInfo>();
        usable_keys = new Gee.ArrayList<AiRuntimeProvider>();
        providers_cache = new Gee.ArrayList<AiRuntimeProvider>();
        runners_cache = new Gee.ArrayList<AiRunnerInfo>();
        credential_by_provider.remove_all();
        setting_by_provider.remove_all();
        local_model_config = new AiLocalModelConfigInfo(null, null, null, 0);
        // It is about something the other service may not have.
        if (details != null) ((!) details).force_close();
        show_computer();
        show_access();
        show_services();
    }

    // Nothing is emptied meanwhile, so that the page can be used and keeps the focus.
    public async void refresh() {
        var api = api_client;
        if (api == null) return;
        // The API can be swapped out or removed between the awaits below, so keep the one this load
        // started with and let only the newest load render.
        var serial = ++refresh_serial;
        try {
            var providers = yield ((!) api).list_ai_runtime_providers();
            var runners = yield ((!) api).list_ai_runners();
            var credentials = yield ((!) api).list_ai_provider_credentials();
            var settings = yield ((!) api).list_ai_provider_settings();
            var local_models = yield ((!) api).get_ai_local_model_config();
            if (serial != refresh_serial) return;
            runners_cache = runners;
            providers_cache = providers;
            local_model_config = local_models;
            credential_by_provider.remove_all();
            setting_by_provider.remove_all();
            foreach (var credential in credentials) credential_by_provider.insert(credential.provider, credential);
            foreach (var setting in settings) setting_by_provider.insert(setting.provider, setting);
            config_loaded = true;
            show_computer();
            show_plan();
            show_services();
            find_usable_keys();
            if (services_known()) services_checked();
        } catch (Error e) {
            if (serial != refresh_serial) return;
            load_failed("Couldn't load the Assistant's settings: %s".printf(e.message));
        }
        if (serial == refresh_serial) yield load_access((!) api, serial);
    }

    // ---- This computer, and others ----

    public void show_local_models(AiCapabilitiesInfo capabilities, AiStatusInfo status,
                                  Gee.ArrayList<AiRunnerInfo>? runners = null) {
        this.capabilities = capabilities;
        pulls = status.pulls;
        // This runs every few seconds during a download, so leave choices alone that somebody may be making.
        var others = runners != null && config_loaded && models_differ(runners_cache, (!) runners);
        if (others) runners_cache = (!) runners;
        show_here();
        if (others) {
            show_computer_rows();
            show_models();
        }
        show_downloads();
    }

    public void show_local_models_error(string message) {
        capabilities = null;
        pulls = new Gee.ArrayList<AiRunnerPullInfo>();
        show_here();
        model_row.title = "Couldn't check this computer";
        model_row.subtitle = message;
        show_downloads();
    }

    private static bool models_differ(Gee.ArrayList<AiRunnerInfo> before, Gee.ArrayList<AiRunnerInfo> after) {
        if (before.size != after.size) return true;
        for (int i = 0; i < before.size; i++) {
            var old_models = before[i].runtime.models;
            var new_models = after[i].runtime.models;
            if (before[i].runner_id != after[i].runner_id || old_models.size != new_models.size ||
                !old_models.contains_all(new_models)) {
                return true;
            }
        }
        return false;
    }

    private void show_computer() {
        show_here();
        show_computer_rows();
        show_models();
        show_downloads();
    }

    private Gee.ArrayList<string> models_here() {
        foreach (var runner in runners_cache) {
            if (runner.runner_id == AiRunTarget.AUTO_LOCAL) return runner.runtime.models;
        }
        return capabilities == null ? new Gee.ArrayList<string>() : ((!) capabilities).models;
    }

    private AiRunnerPullInfo? pull_here(string? model, bool failed) {
        foreach (var pull in pulls) {
            if (pull.runner_id != "" && pull.runner_id != AiRunTarget.AUTO_LOCAL) continue;
            if (model != null && pull.model != (!) model) continue;
            if (failed ? pull.status == "failed" : pull.status != "failed" && pull.status != "completed") return pull;
        }
        return null;
    }

    private static string progress_text(AiRunnerPullInfo pull) {
        return pull.percent > 0 ? "Downloading… %d%%".printf((int) pull.percent) : "Downloading…";
    }

    private void show_here() {
        var installed = models_here();
        var downloading = pull_here(null, false);
        wanted_model = "";
        model_button.visible = false;
        model_button.remove_css_class("suggested-action");
        if (capabilities == null && installed.is_empty) {
            model_row.title = "This computer";
            model_row.subtitle = api_client == null ? "Waiting for Holder's service…" : "Looking for models…";
        } else if (downloading != null) {
            model_row.title = ((!) downloading).model;
            model_row.subtitle = progress_text((!) downloading);
        } else if (!installed.is_empty) {
            model_row.title = "Ready";
            model_row.subtitle = installed.size == 1
                ? "%s answers on this computer.".printf(installed[0])
                : "%d models on this computer can answer.".printf(installed.size);
        } else if (!((!) capabilities).runner_available) {
            model_row.title = "Needs Ollama";
            model_row.subtitle = "A free program that runs models on this computer. Install it first.";
            model_button.label = "Get Ollama";
            model_button.visible = true;
        } else if (((!) capabilities).recommended_install.is_empty) {
            model_row.title = "No model yet";
            model_row.subtitle = "Holder has none to suggest for this computer. You can add one with Ollama.";
        } else {
            wanted_model = ((!) capabilities).recommended_install[0];
            var failed = pull_here(wanted_model, true) != null;
            model_row.title = wanted_model;
            model_row.subtitle = failed ? "The download failed." : "A good fit for this computer.";
            model_button.label = failed ? "Try Again" : "Download";
            model_button.add_css_class("suggested-action");
            model_button.visible = true;
        }
    }

    private void on_model_button() {
        if (wanted_model == "") open_link(OLLAMA_URL);
        else pull_model_requested(wanted_model);
    }

    private static string state_of(AiRunnerInfo runner) {
        if (!runner.enabled) return "Off";
        if (!runner.runtime.available) return "Can't be reached";
        return runner.runtime.models.is_empty ? "No models" : "Ready";
    }

    private void show_computer_rows() {
        var others = new Gee.ArrayList<AiRunnerInfo>();
        string[] ids = {};
        foreach (var runner in runners_cache) {
            if (runner.runner_id == AiRunTarget.AUTO_LOCAL) continue;
            others.add(runner);
            ids += runner.runner_id;
        }
        if (!same_rows(computer_rows, ids)) {
            foreach (var row in computer_rows) here.remove(row);
            here.remove(add_computer);
            computer_rows = add_rows(here, ids);
            foreach (var row in computer_rows) row.activated.connect(on_computer_row);
            here.add(add_computer);
            rows_changed();
        }
        for (int i = 0; i < computer_rows.length; i++) {
            computer_rows[i].show_details(others[i].name, others[i].base_url ?? "", state_of(others[i]));
        }
    }

    private static bool same_rows(DoorRow[] rows, string[] ids) {
        if (rows.length != ids.length) return false;
        for (int i = 0; i < ids.length; i++) {
            if (rows[i].id != ids[i]) return false;
        }
        return true;
    }

    private static DoorRow[] add_rows(Adw.PreferencesGroup group, string[] ids) {
        DoorRow[] rows = {};
        foreach (var id in ids) {
            var row = new DoorRow(id);
            group.add(row);
            rows += row;
        }
        return rows;
    }

    private void on_computer_row(Adw.ActionRow row) {
        var id = ((DoorRow) row).id;
        AiRunnerInfo? runner = null;
        foreach (var known in runners_cache) {
            if (known.runner_id == id) runner = known;
        }
        var dialog = new ComputerDialog(runner);
        dialog.confirmed.connect(on_computer_confirmed);
        dialog.remove_requested.connect(on_computer_removed);
        open_details(dialog);
    }

    private void open_details(DetailsDialog dialog) {
        details = dialog;
        dialog.closed.connect(on_details_closed);
        dialog.present(page);
    }

    private void on_details_closed(Adw.Dialog dialog) {
        plan_view.detach();
        if (details == dialog) details = null;
    }

    private void on_computer_confirmed(DetailsDialog dialog) {
        save_computer.begin((ComputerDialog) dialog);
    }

    private void on_computer_removed(DetailsDialog dialog) {
        remove_computer.begin((ComputerDialog) dialog);
    }

    private async void save_computer(ComputerDialog dialog) {
        var api = api_client;
        if (api == null) return;
        var draft = new AiRunnerDraft(dialog.name_row.text, dialog.address_row.text);
        if (!draft.valid) {
            dialog.fail((!) draft.error_message);
            return;
        }
        dialog.wait(true);
        try {
            if (dialog.runner_id == null) {
                yield ((!) api).create_ai_runner(draft.name, draft.base_url, true);
            } else {
                yield ((!) api).update_ai_runner((!) dialog.runner_id, draft.name, draft.base_url, !dialog.off_row.active);
            }
            dialog.close();
            yield refresh();
        } catch (Error e) {
            dialog.wait(false);
            dialog.fail(e.message);
            debug_log_requested("Save computer failed: %s".printf(e.message));
        }
    }

    private async void remove_computer(ComputerDialog dialog) {
        var api = api_client;
        if (api == null || dialog.runner_id == null) return;
        dialog.wait(true);
        try {
            yield ((!) api).delete_ai_runner((!) dialog.runner_id);
            dialog.close();
            yield refresh();
        } catch (Error e) {
            dialog.wait(false);
            dialog.fail(e.message);
            debug_log_requested("Remove computer failed: %s".printf(e.message));
        }
    }

    // ---- Online services ----

    internal async void refresh_access() {
        if (api_client != null) yield load_access((!) api_client, refresh_serial);
    }

    // Whether any project may use online services. Until that is known, none may.
    private bool may_go_online() {
        if (!(api_client is IAiCloudAccessApi)) return true;
        if (access == null) return false;
        return ((!) access).allowed || ((!) access).projects.values.contains(true);
    }

    private async void load_access(IHolderApi api, uint serial) {
        var service = api as IAiCloudAccessApi;
        if (service == null) return;
        try {
            var answer = yield ((!) service).get_ai_cloud_access();
            if (serial == refresh_serial) access = answer;
        } catch (Error e) {
            if (serial != refresh_serial) return;
            // Showing it as off could promise that something is sent, or that nothing is.
            access = null;
            load_failed("Couldn't check whether online services may be used: %s".printf(e.message));
        }
        if (serial == refresh_serial) show_access();
    }

    private void show_access() {
        showing_access = true;
        never_row.sensitive = access != null;
        never_row.active = access != null && !((!) access).allowed;
        showing_access = false;
        show_own_choices();
        if (!plan_models_asked && plan_usable && plan_enabled && may_go_online()) load_plan_models.begin(plan_account);
    }

    internal void show_projects(Project[] projects) {
        this.projects = projects;
        show_own_choices();
    }

    private void show_own_choices() {
        foreach (var row in own_rows) online.remove(row);
        own_rows = {};
        var one_allows = false;
        if (access != null) {
            foreach (var project in projects) {
                if (!((!) access).projects.has_key(project.project_id)) continue;
                var allowed = ((!) access).allows(project.project_id);
                one_allows = one_allows || allowed;
                var row = new ProjectOverrideRow(project, allowed ? "Off" : "On");
                row.activated.connect(on_own_choice);
                online.add(row);
                own_rows += row;
            }
        }
        // Nothing to set up when nothing may be used.
        services_wanted = access == null || ((!) access).allowed || one_allows;
        services.visible = services_wanted && service_rows.length > 0;
        rows_changed();
    }

    private void on_own_choice(Adw.ActionRow row) {
        overrides_requested(((ProjectOverrideRow) row).project_id);
    }

    private void on_never_switched() {
        if (!showing_access) save_access.begin(!never_row.active);
    }

    private async void save_access(bool allowed) {
        var api = api_client;
        var service = api as IAiCloudAccessApi;
        if (service == null) return;
        never_row.sensitive = false;
        try {
            var saved = yield ((!) service).set_ai_cloud_access(null, allowed);
            if (api != api_client) return;
            access = saved;
        } catch (Error e) {
            if (api != api_client) return;
            said("Couldn't change whether online services may be used: %s".printf(e.message));
        }
        show_access();
        cloud_access_changed();
    }

    // Where the ChatGPT subscription is also offered, this is about the key.
    internal static string service_name(AiRuntimeProvider provider) {
        if (provider.id == AiProviderPlanView.PROVIDER_ID) return "OpenAI";
        return provider.display_name.strip() == "" ? provider.id : provider.display_name;
    }

    private bool has_plan() {
        if (!(api_client is IAiProviderSessionApi)) return false;
        foreach (var provider in providers_cache) {
            if (provider.id == AiProviderPlanView.PROVIDER_ID) return true;
        }
        return false;
    }

    private void show_services() {
        string[] ids = {};
        if (has_plan()) ids += CHATGPT;
        foreach (var provider in providers_cache) ids += provider.id;
        if (!same_rows(service_rows, ids)) {
            foreach (var row in service_rows) services.remove(row);
            service_rows = add_rows(services, ids);
            foreach (var row in service_rows) row.activated.connect(on_service_row);
            services.visible = services_wanted && ids.length > 0;
            rows_changed();
        }
        foreach (var row in service_rows) {
            if (row.id == CHATGPT) {
                row.show_details("ChatGPT", "With the subscription you have",
                                 !plan_usable ? "" : plan_enabled ? "Signed in" : "Off");
                continue;
            }
            foreach (var provider in providers_cache) {
                if (provider.id != row.id) continue;
                var state = !has_key(provider) ? "" : key_enabled(provider) ? "Key saved" : "Off";
                row.show_details(service_name(provider), "With an API key", state);
            }
        }
    }

    private bool has_key(AiRuntimeProvider provider) {
        var credential = credential_by_provider.lookup(provider.id);
        return credential != null && ((!) credential).configured;
    }

    private bool key_enabled(AiRuntimeProvider provider) {
        var setting = setting_by_provider.lookup(provider.id);
        return setting != null ? ((!) setting).enabled : provider.enabled;
    }

    private void on_service_row(Adw.ActionRow row) {
        var id = ((DoorRow) row).id;
        if (id == CHATGPT) {
            var dialog = new DetailsDialog("ChatGPT", "");
            var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 0);
            plan_view.attach(box);
            dialog.group.add(box);
            open_details(dialog);
            plan_view.refresh.begin();
            return;
        }
        foreach (var provider in providers_cache) {
            if (provider.id == id) open_key(provider);
        }
    }

    private void open_key(AiRuntimeProvider provider) {
        var name = service_name(provider);
        string? saved_key = null;
        if (has_key(provider)) saved_key = ((!) credential_by_provider.lookup(provider.id)).api_key_preview.strip();
        var dialog = new KeyDialog(provider, name, saved_key, key_enabled(provider));
        var link = provider.setup_url.strip() != "" ? provider.setup_url : provider.docs_url;
        if (saved_key == null && link.strip() != "") {
            var button = new Gtk.Button.with_label("Get a Key from %s".printf(name)) { name = link };
            button.clicked.connect(on_link_button);
            dialog.add_link(button);
        }
        dialog.confirmed.connect(on_key_confirmed);
        dialog.remove_requested.connect(on_key_removed);
        dialog.off_row.notify["active"].connect(on_key_switched);
        dialog.off_row.name = provider.id;
        open_details(dialog);
    }

    private void on_link_button(Gtk.Button button) {
        open_link(button.name);
    }

    private void open_link(string link) {
        try {
            uri_launcher.launch(link);
        } catch (Error e) {
            if (details != null) ((!) details).fail(e.message);
            else said(e.message);
        }
    }

    private void on_key_confirmed(DetailsDialog dialog) {
        save_key.begin((KeyDialog) dialog);
    }

    private void on_key_removed(DetailsDialog dialog) {
        remove_key.begin((KeyDialog) dialog);
    }

    private void on_key_switched(Object row, ParamSpec pspec) {
        if (showing_switch) return;
        var off_row = (Adw.SwitchRow) row;
        set_service_enabled.begin(off_row.name, !off_row.active);
    }

    private async void save_key(KeyDialog dialog) {
        var api = api_client;
        if (api == null) return;
        var draft = new AiProviderKeyDraft(dialog.key_row.text);
        if (!draft.valid) {
            dialog.fail((!) draft.error_message);
            return;
        }
        dialog.wait(true);
        try {
            yield ((!) api).upsert_ai_provider_credential(dialog.provider_id, draft.key);
            dialog.close();
            yield refresh();
        } catch (Error e) {
            dialog.wait(false);
            dialog.fail(e.message);
            debug_log_requested("Save key failed (%s): %s".printf(dialog.provider_id, e.message));
        }
    }

    private async void remove_key(KeyDialog dialog) {
        var api = api_client;
        if (api == null) return;
        dialog.wait(true);
        try {
            yield ((!) api).delete_ai_provider_credential(dialog.provider_id);
            if (api == api_client) stop_offering_key(dialog.provider_id);
            dialog.close();
            yield refresh();
        } catch (Error e) {
            dialog.wait(false);
            dialog.fail(e.message);
            debug_log_requested("Remove key failed (%s): %s".printf(dialog.provider_id, e.message));
        }
    }

    private void find_usable_keys() {
        usable_keys = new Gee.ArrayList<AiRuntimeProvider>();
        foreach (var provider in providers_cache) {
            if (has_key(provider) && key_enabled(provider)) usable_keys.add(provider);
        }
        usable_keys_changed(usable_keys);
    }

    // A key that was just removed or switched off must not wait for a reload, which can fail.
    private void stop_offering_key(string provider_id) {
        var kept = new Gee.ArrayList<AiRuntimeProvider>();
        foreach (var provider in usable_keys) {
            if (provider.id != provider_id) kept.add(provider);
        }
        usable_keys = kept;
        usable_keys_changed(usable_keys);
    }

    private async void set_service_enabled(string setting_id, bool enabled) {
        var api = api_client;
        if (api == null) return;
        try {
            yield ((!) api).set_ai_provider_enabled(setting_id, enabled);
            if (api == api_client && setting_id == AiProviderPlanView.SETTING_ID && !enabled) {
                plan_enabled = false;
                load_plan_models.begin(null);
            }
            if (api == api_client && !enabled) stop_offering_key(setting_id);
        } catch (Error e) {
            if (details != null) ((!) details).fail(e.message);
            else said(e.message);
            debug_log_requested("Set enabled failed (%s): %s".printf(setting_id, e.message));
        }
        // After a failure too, so that the switch shows what the daemon has saved.
        if (api == api_client) {
            yield refresh();
            show_saved_switch(setting_id);
        }
    }

    private void show_saved_switch(string provider_id) {
        var dialog = details as KeyDialog;
        if (dialog == null || ((!) dialog).provider_id != provider_id) return;
        showing_switch = true;
        foreach (var provider in providers_cache) {
            if (provider.id == provider_id) ((!) dialog).off_row.active = !key_enabled(provider);
        }
        showing_switch = false;
    }

    // ---- The ChatGPT subscription ----

    // Whether it's known that no online service can be used.
    internal bool nobody_online() {
        return services_known() && usable_keys.is_empty && !(plan_usable && plan_enabled);
    }

    private bool services_known() {
        return config_loaded && (!has_plan() || !plan_enabled || plan_checked);
    }

    private void show_plan() {
        if (!has_plan()) return;
        var setting = setting_by_provider.lookup(AiProviderPlanView.SETTING_ID);
        plan_enabled = setting == null || ((!) setting).enabled;
        plan_view.show_enabled(plan_enabled);
        // The accounts may fail to load, and must not be needed to stop offering the plan.
        if (!plan_enabled) load_plan_models.begin(null);
        check_plan.begin();
    }

    private async void check_plan() {
        var api = api_client;
        yield plan_view.refresh();
        if (api != api_client) return;
        plan_checked = true;
        if (services_known()) services_checked();
    }

    private void on_accounts_changed(string? account) {
        plan_usable = account != null;
        show_services();
        load_plan_models.begin(account);
    }

    private void on_plan_switched(bool enabled) {
        set_service_enabled.begin(AiProviderPlanView.SETTING_ID, enabled);
    }

    // Signing in is a request to use the plan, so do not leave it switched off. An API key is paid for
    // separately, so its own switch stays as it is.
    private void on_plan_ready() {
        use_new_plan.begin();
    }

    private async void use_new_plan() {
        var api = api_client;
        yield set_service_enabled(AiProviderPlanView.SETTING_ID, true);
        if (api == api_client && plan_enabled) plan_signed_in();
    }

    internal void say_plan_chosen() {
        if (!plan_view.show_chosen()) said("The Assistant now uses ChatGPT.");
    }

    private async void load_plan_models(string? account) {
        var serial = ++plan_models_serial;
        var api = api_client as IAiProviderSessionApi;
        var usable = api != null && account != null && plan_enabled;
        if (!usable || account != plan_account) {
            // Another account may not have the same models.
            var had_models = !plan_models.is_empty;
            plan_account = usable ? account : null;
            plan_models = new Gee.ArrayList<string>();
            if (!usable) {
                plan_models_changed(null);
                return;
            }
            if (had_models) plan_models_changed(plan_models);
        }
        // Asking for the list contacts the company.
        plan_models_asked = may_go_online();
        if (!plan_models_asked) {
            plan_models_changed(plan_models);
            return;
        }
        try {
            var listed = yield ((!) api).list_provider_plan_models(AiProviderPlanView.PROVIDER_ID);
            if (serial != plan_models_serial) return;
            plan_models = listed;
        } catch (Error e) {
            debug_log_requested("Plan models failed: %s".printf(e.message));
        }
        // After a failed listing, these are still the same account's models from before.
        if (serial == plan_models_serial) plan_models_changed(plan_models);
    }

    // ---- Models ----

    private void show_models() {
        cancel_model_save();
        showing_models = true;
        small_choices = fill_model_row(small_row, local_model_config.fast_model);
        reply_choices = fill_model_row(reply_row, local_model_config.strong_model);
        if (local_model_config.fast_model != null || local_model_config.strong_model != null) choose_row.active = true;
        models.visible = small_choices.has_choices || reply_choices.has_choices;
        showing_models = false;
    }

    private AiModelOptions fill_model_row(Adw.ComboRow row, string? selected_model) {
        var choices = AiConfigPresenter.build_model_options(runners_cache, selected_model);
        // One by one, as GTK needs a null at the end and to_array() has none.
        var names = new Gtk.StringList(null);
        foreach (var label in choices.labels) names.append(label);
        row.model = names;
        row.selected = choices.selected_index;
        row.sensitive = choices.has_choices;
        return choices;
    }

    private void on_choose_switched() {
        show_downloads();
        if (choose_row.active || showing_models) return;
        // Holder picks again.
        small_row.selected = 0;
        reply_row.selected = 0;
    }

    // Other models that fit this computer, for somebody who chooses.
    private void show_downloads() {
        foreach (var row in download_rows) models.remove(row);
        download_rows = {};
        if (!choose_row.active || capabilities == null || !((!) capabilities).runner_available) return;
        var installed = models_here();
        foreach (var model in ((!) capabilities).recommended_install) {
            if (installed.contains(model) || model == wanted_model) continue;
            var row = new DownloadRow(model);
            var pull = pull_here(model, false);
            if (pull != null) {
                row.subtitle = progress_text((!) pull);
            } else {
                row.subtitle = pull_here(model, true) != null ? "The download failed." : "Also fits this computer.";
                var download = new Gtk.Button.with_label("Download") { name = model, valign = Gtk.Align.CENTER };
                download.update_property(Gtk.AccessibleProperty.LABEL, "Download " + model, -1);
                download.clicked.connect(on_download);
                row.add_suffix(download);
            }
            models.add(row);
            download_rows += row;
        }
    }

    private void on_download(Gtk.Button button) {
        pull_model_requested(button.name);
    }

    private void cancel_model_save() {
        if (model_save_id == 0) return;
        scheduler.cancel(model_save_id);
        model_save_id = 0;
    }

    private void schedule_model_save() {
        if (showing_models) return;
        var small = small_choices.value_at(small_row.selected);
        var reply = reply_choices.value_at(reply_row.selected);
        cancel_model_save();
        if (!AiConfigPresenter.local_model_save_needed(
                local_model_config, small, reply, local_model_config.deep_model,
                model_save_in_flight, pending_small, pending_reply, local_model_config.deep_model)) {
            return;
        }
        model_save_id = scheduler.schedule_once(AiConfigPresenter.LOCAL_MODEL_SAVE_DELAY_MS, () => {
            model_save_id = 0;
            save_models.begin();
            return Source.REMOVE;
        });
    }

    private async void save_models() {
        var api = api_client;
        if (api == null) return; // LCOV_EXCL_LINE: unreachable, as set_api_client cancels the pending save
        var small = small_choices.value_at(small_row.selected);
        var reply = reply_choices.value_at(reply_row.selected);
        try {
            model_save_in_flight = true;
            pending_small = small;
            pending_reply = reply;
            var saved = yield ((!) api).set_ai_local_model_config(small, reply, local_model_config.deep_model);
            // The API was swapped out while saving: the answer belongs to models this page no longer shows.
            if (api != api_client) return;
            local_model_config = saved;
            debug_log_requested("Saved the chosen models.");
        } catch (Error e) {
            if (api != api_client) return;
            said("Couldn't save the chosen models: %s".printf(e.message));
            debug_log_requested("Save models failed: %s".printf(e.message));
            show_models();
        } finally {
            model_save_in_flight = false;
            pending_small = null;
            pending_reply = null;
        }
    }
}

}
