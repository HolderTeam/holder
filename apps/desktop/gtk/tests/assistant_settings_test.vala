using GLib;

namespace HolderLinuxTests {

private class FakeUriLauncher : Object, HolderLinux.IUriLauncher {
    public int launch_calls = 0;
    public string last_uri = "";
    public bool fail_launch = false;

    public void launch(string uri) throws Error {
        if (fail_launch) {
            throw new IOError.FAILED("launch failed");
        }
        launch_calls++;
        last_uri = uri;
    }
}

private Gee.ArrayList<string> strings(string[] values) {
    var list = new Gee.ArrayList<string>();
    foreach (var value in values) {
        list.add(value);
    }
    return list;
}

private HolderLinux.AiRunnerInfo runner(string id,
                                        string name,
                                        string source,
                                        bool enabled,
                                        string? base_url,
                                        string[] model_names,
                                        string error = "",
                                        Gee.ArrayList<HolderLinux.AiRunnerPullInfo>? pulls = null) {
    return new HolderLinux.AiRunnerInfo(
        id,
        name,
        "ollama",
        base_url,
        source,
        enabled,
        1,
        2,
        new HolderLinux.AiRunnerRuntimeInfo(
            true,
            error.strip().length == 0,
            true,
            3,
            "1.2.3",
            error,
            strings(model_names),
            pulls ?? new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
        )
    );
}

private HolderLinux.AiRuntimeProvider provider(string id,
                                               string display_name,
                                               bool enabled = true,
                                               bool configured = false) {
    return new HolderLinux.AiRuntimeProvider(
        id,
        display_name,
        enabled,
        configured,
        "https://setup.example/%s".printf(id),
        "https://docs.example/%s".printf(id)
    );
}

private class AccessApi : MainControllerFakeApi, HolderLinux.IAiCloudAccessApi {
    public HolderLinux.AiCloudAccess access = new HolderLinux.AiCloudAccess(true);
    public bool fail_access = false;
    public string? last_project = "none yet";

    public async HolderLinux.AiCloudAccess get_ai_cloud_access() throws Error {
        if (fail_access) throw new IOError.FAILED("offline");
        return access;
    }

    public async HolderLinux.AiCloudAccess set_ai_cloud_access(string? project_id, bool? allowed) throws Error {
        if (fail_access) throw new IOError.FAILED("offline");
        last_project = project_id;
        access = new HolderLinux.AiCloudAccess((!) allowed, access.projects);
        return access;
    }
}

private void settle() {
    while (MainContext.default().iteration(false)) {}
}

private Gee.ArrayList<Gtk.Widget> descendants(Gtk.Widget root) {
    var found = new Gee.ArrayList<Gtk.Widget>();
    found.add(root);
    for (var child = root.get_first_child(); child != null; child = ((!) child).get_next_sibling())
        found.add_all(descendants((!) child));
    return found;
}

private Adw.PreferencesRow? row_titled(Gtk.Widget root, string title) {
    foreach (var widget in descendants(root)) {
        var row = widget as Adw.PreferencesRow;
        if (row != null && ((!) row).title == title) return row;
    }
    return null;
}

private Gtk.Button? find_button_with_label(Gtk.Widget root, string label) {
    foreach (var widget in descendants(root)) {
        var button = widget as Gtk.Button;
        if (button != null && ((!) button).label == label) return button;
    }
    return null;
}

private string collect_widget_text(Gtk.Widget root) {
    var text = new StringBuilder();
    foreach (var widget in descendants(root)) {
        if (widget is Gtk.Label) text.append(((Gtk.Label) widget).label + "\n");
    }
    return text.str;
}

// The page in a window, as rows open dialogs over it.
private class Shown : Object {
    public HolderLinux.AssistantSettings view;
    public Adw.Window window;
    public TestScheduler scheduler = new TestScheduler();
    public FakeUriLauncher browser = new FakeUriLauncher();
    public Gee.ArrayList<string> said = new Gee.ArrayList<string>();

    public Shown(HolderLinux.IHolderApi? api) {
        view = new HolderLinux.AssistantSettings(browser, scheduler);
        view.said.connect((message) => { said.add(message); });
        view.load_failed.connect((message) => { said.add(message); });
        window = new Adw.Window() { content = view.page, default_width = 700, default_height = 800 };
        window.present();
        view.set_api_client(api);
        refresh();
    }

    public void refresh() {
        bool done = false;
        view.refresh.begin((obj, res) => {
            view.refresh.end(res);
            done = true;
        });
        assert(wait_for_condition(() => done));
        settle();
    }

    public string text() {
        return collect_widget_text(view.page);
    }

    public Adw.ActionRow row(string title) {
        var found = row_titled(view.page, title) as Adw.ActionRow;
        assert(found != null);
        return (!) found;
    }

    public Gtk.Widget open(string title) {
        row(title).activated();
        // libadwaita 1.5 keeps a dialog that is closed in the same moment it opens.
        bool opened = false;
        Timeout.add(100, () => {
            opened = true;
            return Source.REMOVE;
        });
        assert(wait_for_condition(() => opened));
        assert(view.details != null);
        return (!) view.details;
    }

    public void press(string label) {
        ((!) find_button_with_label((!) view.details, label)).clicked();
        settle();
    }

    public bool closes() {
        return wait_for_condition(() => view.details == null);
    }

    ~Shown() {
        window.destroy();
    }
}

private HolderLinux.AiCapabilitiesInfo capabilities(string[] recommended, bool available = true) {
    return new HolderLinux.AiCapabilitiesInfo(available, "", 1, "1", "user", strings({}), strings(recommended));
}

private HolderLinux.AiStatusInfo status(string? model = null, string state = "", double percent = 0) {
    var pulls = new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>();
    if (model != null) pulls.add(new HolderLinux.AiRunnerPullInfo("job", "auto-local", (!) model, state, percent, ""));
    return new HolderLinux.AiStatusInfo(1, true, "", 0, pulls.size, 0, pulls);
}

private Gee.ArrayList<HolderLinux.AiRunnerInfo> here(string[] models) {
    var runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    runners.add(runner("auto-local", "Local Ollama", "auto_local", true, null, models));
    return runners;
}

private void test_without_a_service_there_is_nothing_to_choose() {
    var shown = new Shown(null);
    assert(shown.view.model_row.subtitle.contains("Waiting for Holder's service"));
    assert(!shown.view.never_row.sensitive && !shown.view.nobody_online());

    var api = new AccessApi();
    api.ai_runners.add(runner("r1", "Studio", "manual", true, "http://studio:11434", {"llama"}));
    shown.view.set_api_client(api);
    shown.refresh();
    shown.open("Studio");
    shown.view.set_api_client(null);
    settle();
    // What was open belonged to the other service.
    assert(shown.closes());
    assert(row_titled(shown.view.page, "Studio") == null);
}

private void test_a_model_is_downloaded_with_one_button() {
    var shown = new Shown(new AccessApi());
    var view = shown.view;
    var wanted = "";
    view.pull_model_requested.connect((model) => { wanted = model; });
    view.show_local_models(capabilities({"phi4-mini", "qwen3"}), status(), here({}));
    assert(view.model_row.title == "phi4-mini" && view.model_button.label == "Download");
    view.model_button.clicked();
    assert(wanted == "phi4-mini");

    view.show_local_models(capabilities({"phi4-mini"}), status("phi4-mini", "downloading", 42.5), here({}));
    assert(view.model_row.subtitle == "Downloading… 42%" && !view.model_button.visible);
    view.show_local_models(capabilities({"phi4-mini"}), status("phi4-mini", "failed"), here({}));
    assert(view.model_row.subtitle == "The download failed." && view.model_button.label == "Try Again");
    view.show_local_models(capabilities({}), status("phi4-mini", "completed", 100), here({"phi4-mini"}));
    assert(view.model_row.title == "Ready" && view.model_row.subtitle == "phi4-mini answers on this computer.");
    assert(!view.model_button.visible);
    // It can be chosen at once.
    assert(view.reply_row.model.get_n_items() == 2);
    view.show_local_models(capabilities({}), status(), here({"phi4-mini", "qwen3"}));
    assert(view.model_row.subtitle == "2 models on this computer can answer.");
}

private void test_what_a_computer_without_models_needs() {
    var shown = new Shown(new AccessApi());
    var view = shown.view;
    view.show_local_models(capabilities({}, false), status(), here({}));
    assert(view.model_row.title == "Needs Ollama");
    view.model_button.clicked();
    assert(shown.browser.last_uri == "https://ollama.com/download");
    shown.browser.fail_launch = true;
    view.model_button.clicked();
    assert(shown.said.contains("launch failed"));
    view.show_local_models(capabilities({}), status(), here({}));
    assert(view.model_row.title == "No model yet" && !view.model_button.visible);
    view.show_local_models_error("offline");
    assert(view.model_row.title == "Couldn't check this computer" && view.model_row.subtitle == "offline");
}

private void test_another_computer_is_added_changed_and_removed() {
    var api = new AccessApi();
    var shown = new Shown(api);
    var dialog = (HolderLinux.AssistantSettings.ComputerDialog) shown.open("Use Another Computer…");
    shown.press("Add");
    assert(collect_widget_text(dialog).contains("Give it a name and an address."));
    dialog.name_row.text = " Studio ";
    dialog.address_row.text = " http://studio:11434 ";
    api.fail_create_ai_runner = true;
    shown.press("Add");
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("create AI runner failed")));
    api.fail_create_ai_runner = false;
    api.ai_runners.add(runner("r1", "Studio", "manual", true, "http://studio:11434", {"llama"}));
    shown.press("Add");
    assert(shown.closes());
    assert(api.last_ai_runner_name == "Studio" && api.last_ai_runner_base_url == "http://studio:11434");
    assert(wait_for_condition(() => row_titled(shown.view.page, "Studio") != null));
    assert(shown.row("Studio").subtitle == "http://studio:11434" && shown.text().contains("Ready"));

    dialog = (HolderLinux.AssistantSettings.ComputerDialog) shown.open("Studio");
    assert(dialog.name_row.text == "Studio" && !dialog.off_row.active);
    dialog.name_row.text = "Attic";
    dialog.off_row.active = true;
    api.fail_update_ai_runner = true;
    shown.press("Save");
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("update AI runner failed")));
    api.fail_update_ai_runner = false;
    shown.press("Save");
    assert(shown.closes());
    assert(api.last_ai_runner_id == "r1" && api.last_ai_runner_name == "Attic" && !api.last_ai_runner_enabled);

    dialog = (HolderLinux.AssistantSettings.ComputerDialog) shown.open("Studio");
    api.fail_delete_ai_runner = true;
    shown.press("Remove");
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("delete AI runner failed")));
    api.fail_delete_ai_runner = false;
    api.ai_runners.clear();
    shown.press("Remove");
    assert(shown.closes());
    assert(wait_for_condition(() => row_titled(shown.view.page, "Studio") == null));
}

private void test_computers_say_how_they_are() {
    var api = new AccessApi();
    api.ai_runners.add(runner("r1", "Off one", "manual", false, "http://a", {"llama"}));
    api.ai_runners.add(runner("r2", "Far one", "manual", true, "http://b", {}, "refused"));
    api.ai_runners.add(runner("r3", "Empty one", "manual", true, "http://c", {}));
    var shown = new Shown(api);
    string[,] expected = { { "Off one", "Off" }, { "Far one", "Can't be reached" }, { "Empty one", "No models" } };
    for (int i = 0; i < 3; i++) assert(collect_widget_text(shown.row(expected[i, 0])).contains(expected[i, 1]));
}

private AccessApi api_with_key(bool saved) {
    var api = new AccessApi();
    api.ai_runtime_providers.add(provider("mechatropic", "Mechatropic", true, saved));
    if (saved) {
        api.ai_provider_credentials.add(new HolderLinux.AiProviderCredentialState("mechatropic", true, "sk-…1234", 1));
        api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("mechatropic", true, 1));
    }
    return api;
}

private void test_a_key_is_saved_and_removed() {
    var api = api_with_key(false);
    var shown = new Shown(api);
    int offered = -1;
    shown.view.usable_keys_changed.connect((providers) => { offered = providers.size; });
    assert(shown.view.nobody_online());
    var dialog = (HolderLinux.AssistantSettings.KeyDialog) shown.open("Mechatropic");
    shown.press("Get a Key from Mechatropic");
    assert(shown.browser.last_uri == "https://setup.example/mechatropic");
    shown.browser.fail_launch = true;
    shown.press("Get a Key from Mechatropic");
    assert(collect_widget_text(dialog).contains("launch failed"));
    shown.press("Save Key");
    assert(collect_widget_text(dialog).contains("Paste the key first."));
    dialog.key_row.text = " sk-live ";
    api.fail_upsert_ai_provider_credential = true;
    shown.press("Save Key");
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("save provider credential failed")));
    api.fail_upsert_ai_provider_credential = false;
    api.ai_provider_credentials.add(new HolderLinux.AiProviderCredentialState("mechatropic", true, "sk-…1234", 1));
    shown.press("Save Key");
    assert(shown.closes());
    assert(api.last_provider_id == "mechatropic" && api.last_provider_api_key == "sk-live");
    assert(wait_for_condition(() => offered == 1) && !shown.view.nobody_online());
    assert(shown.text().contains("Key saved"));

    dialog = (HolderLinux.AssistantSettings.KeyDialog) shown.open("Mechatropic");
    assert(collect_widget_text(dialog).contains("Your key is saved: sk-…1234."));
    api.fail_delete_ai_provider_credential = true;
    shown.press("Remove Key");
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("delete provider credential failed")));
    assert(offered == 1);
    api.fail_delete_ai_provider_credential = false;
    // Gone at once, even when nothing else can be loaded.
    api.fail_list_ai_runners = true;
    shown.press("Remove Key");
    assert(wait_for_condition(() => offered == 0));
}

private void test_a_key_can_rest() {
    var api = api_with_key(true);
    var shown = new Shown(api);
    int offered = -1;
    shown.view.usable_keys_changed.connect((providers) => { offered = providers.size; });
    var dialog = (HolderLinux.AssistantSettings.KeyDialog) shown.open("Mechatropic");
    api.fail_set_ai_provider_enabled = true;
    dialog.off_row.active = true;
    // It goes back to what is saved, as the key can still be used.
    assert(wait_for_condition(() => !dialog.off_row.active));
    assert(collect_widget_text(dialog).contains("set provider enabled failed"));
    api.fail_set_ai_provider_enabled = false;
    api.fail_list_ai_runners = true;
    dialog.off_row.active = true;
    assert(wait_for_condition(() => offered == 0));
    assert(api.last_provider_id == "mechatropic" && !api.last_provider_enabled);
}

private void test_a_service_without_a_name_or_link() {
    var api = new AccessApi();
    api.ai_runtime_providers.add(new HolderLinux.AiRuntimeProvider("acorn", "", true, false, "", "", "Know this <first>"));
    var shown = new Shown(api);
    var dialog = shown.open("acorn");
    assert(collect_widget_text(dialog).contains("Know this &lt;first&gt;") || collect_widget_text(dialog).contains("Know this <first>"));
    assert(find_button_with_label(dialog, "Get a Key from acorn") == null);
}

private void test_never_covers_every_project_but_those_that_differ() {
    var api = api_with_key(true);
    var shown = new Shown(api);
    var view = shown.view;
    int changes = 0;
    view.cloud_access_changed.connect(() => { changes++; });
    HolderLinux.Project[] projects = { new HolderLinux.Project("a", "Fish & Chips", "private", "/tmp/a", 0, 0) };
    view.show_projects(projects);
    assert(view.never_row.sensitive && !view.never_row.active);
    view.never_row.active = true;
    settle();
    assert(!api.access.allowed && api.last_project == null && changes == 1);
    assert(!shown.row("Mechatropic").get_mapped());

    // One project may use them, so there is something to set up.
    var own = new Gee.HashMap<string, bool>();
    own["a"] = true;
    api.access = new HolderLinux.AiCloudAccess(false, own);
    shown.refresh();
    assert(shown.row("Mechatropic").get_mapped());
    var asked = "";
    view.overrides_requested.connect((project_id) => { asked = project_id; });
    shown.row("Fish & Chips: Off").activated();
    assert(asked == "a");

    // One that can't be saved goes back, and says so.
    api.fail_access = true;
    view.never_row.active = false;
    settle();
    assert(view.never_row.active && shown.said.size == 1);
    // Unknown is neither on nor off.
    shown.refresh();
    assert(!view.never_row.sensitive && shown.said.size == 2);
}

private void test_models_are_chosen_by_who_wants_to() {
    var api = new AccessApi();
    api.ai_runners = here({"llama", "qwen"});
    api.ai_local_model_config = new HolderLinux.AiLocalModelConfigInfo(null, null, "auto-local::llama", 0);
    var shown = new Shown(api);
    var view = shown.view;
    const int DELAY = HolderLinux.AiConfigPresenter.LOCAL_MODEL_SAVE_DELAY_MS;
    assert(!view.choose_row.active && !view.reply_row.visible);
    view.choose_row.active = true;
    assert(view.reply_row.visible && view.small_row.visible);
    view.reply_row.selected = 1;
    view.small_row.selected = 2;
    // Both at once, and what isn't offered here stays as it was.
    assert(scheduler_saves(shown) == 1 && api.set_ai_local_model_config_calls == 1);
    assert(api.last_strong_model == "auto-local::llama" && api.last_fast_model == "auto-local::qwen");
    assert(api.last_deep_model == "auto-local::llama");

    api.fail_set_ai_local_model_config = true;
    view.reply_row.selected = 2;
    assert(scheduler_saves(shown) == 1);
    assert(shown.said.size == 1 && view.reply_row.selected == 1);
    api.fail_set_ai_local_model_config = false;

    // Off is Holder's choice again.
    view.choose_row.active = false;
    assert(scheduler_saves(shown) == 1);
    assert(api.last_strong_model == null && api.last_fast_model == null && api.last_deep_model == "auto-local::llama");

    // A choice that waits is dropped with the service it was for.
    view.reply_row.selected = 1;
    view.set_api_client(new AccessApi());
    assert(shown.scheduler.pending_with_delay(DELAY) == 0);
}

private int scheduler_saves(Shown shown) {
    var due = (int) shown.scheduler.run_due(HolderLinux.AiConfigPresenter.LOCAL_MODEL_SAVE_DELAY_MS);
    settle();
    return due;
}

private void test_a_saved_choice_shows_even_when_its_model_is_gone() {
    var api = new AccessApi();
    api.ai_local_model_config = new HolderLinux.AiLocalModelConfigInfo(null, "auto-local::gone", null, 0);
    var shown = new Shown(api);
    assert(shown.view.choose_row.active && shown.view.reply_row.selected == 1);
    assert(((Gtk.StringList) shown.view.reply_row.model).get_string(1).contains("Missing"));
    assert(!shown.view.small_row.sensitive);
}

private void test_more_models_can_be_downloaded_by_who_chooses() {
    var shown = new Shown(new AccessApi());
    var view = shown.view;
    var wanted = "";
    view.pull_model_requested.connect((model) => { wanted = model; });
    view.show_local_models(capabilities({"qwen", "gemma"}), status(), here({"llama"}));
    assert(row_titled(view.page, "gemma") == null);
    view.choose_row.active = true;
    ((!) find_button_with_label(shown.row("gemma"), "Download")).clicked();
    assert(wanted == "gemma");
    view.show_local_models(capabilities({"qwen", "gemma"}), status("gemma", "downloading", 10), here({"llama"}));
    var found = 0;
    foreach (var widget in descendants(view.page)) {
        var row = widget as Adw.ActionRow;
        if (row != null && ((!) row).title == "gemma" && ((!) row).subtitle == "Downloading… 10%") found++;
    }
    assert(found == 2);
}

private void test_a_failed_load_says_so_and_keeps_the_page() {
    var api = api_with_key(true);
    var shown = new Shown(api);
    api.fail_list_ai_runtime_providers = true;
    shown.refresh();
    assert(shown.said.size == 1 && shown.said[0].contains("list AI runtime providers failed"));
    assert(shown.row("Mechatropic") != null);
}

private void test_an_answer_for_another_service_is_ignored() {
    var old_api = new AccessApi();
    old_api.ai_runners.add(runner("r1", "Old", "manual", true, "http://old", {"llama"}));
    var new_api = new AccessApi();
    new_api.ai_runners.add(runner("r2", "New", "manual", true, "http://new", {"llama"}));
    var shown = new Shown(new AccessApi());
    shown.view.set_api_client(old_api);
    old_api.list_ai_runners_hook = () => { shown.view.set_api_client(new_api); };
    shown.refresh();
    assert(row_titled(shown.view.page, "Old") == null);
    shown.refresh();
    assert(row_titled(shown.view.page, "New") != null);
}

private class FakePlanApi : AccessApi, HolderLinux.IAiProviderSessionApi {
    public string? account_requested = null;
    public string? mode_requested = null;
    public string sign_in_url = "https://auth.openai.com/api/accounts/authorize?state=example";
    public int cancellations = 0;
    public bool complete = false;
    public bool fail_next_check = false;
    public bool recovery_required = false;
    public bool connected = false;
    public bool allows_plan_use = false;
    public bool fail_models = false;
    public bool fail_accounts = false;
    public string account_id = ACCOUNT;
    public string? second_account_id = null;
    private const string ACCOUNT = "issued-client";
    private const string ATTEMPT = "pending-attempt";

    public async Gee.ArrayList<HolderLinux.AiProviderAccount> list_provider_accounts(string provider) throws Error {
        assert(provider == "chadjeopardy");
        if (recovery_required) throw new HolderLinux.AiProviderSessionError.RECOVERY_REQUIRED("Missing key.");
        if (fail_accounts) throw new IOError.FAILED("Accounts are unavailable.");
        var result = new Gee.ArrayList<HolderLinux.AiProviderAccount>();
        if (connected) {
            result.add(new HolderLinux.AiProviderAccount(
                account_id, "person@example.test", true, allows_plan_use, false
            ));
            if (second_account_id != null) result.add(new HolderLinux.AiProviderAccount(
                (!) second_account_id, "person@example.test", false, allows_plan_use, false
            ));
        }
        return result;
    }

    public async HolderLinux.AiProviderSignIn start_provider_sign_in(string provider, string? account,
                                                                     string? mode) throws Error {
        assert(provider == "chadjeopardy");
        account_requested = account;
        mode_requested = mode;
        recovery_required = false;
        return new HolderLinux.AiProviderSignIn(ATTEMPT, "pending", sign_in_url, "");
    }

    public async HolderLinux.AiProviderSignIn get_provider_sign_in(string provider,
                                                                   string attempt) throws Error {
        assert(provider == "chadjeopardy" && attempt == ATTEMPT);
        if (fail_next_check) {
            fail_next_check = false;
            throw new IOError.FAILED("Daemon is busy.");
        }
        if (!complete) return new HolderLinux.AiProviderSignIn(ATTEMPT, "pending", sign_in_url, "");
        connected = true;
        return new HolderLinux.AiProviderSignIn(ATTEMPT, "connected", "", "");
    }

    public async HolderLinux.AiProviderSignIn cancel_provider_sign_in(string provider,
                                                                      string attempt) throws Error {
        assert(provider == "chadjeopardy" && attempt == ATTEMPT);
        cancellations++;
        return new HolderLinux.AiProviderSignIn(ATTEMPT, "cancelled", "", "Sign-in was cancelled.");
    }

    public async Gee.ArrayList<HolderLinux.AiProviderAccount> select_provider_account(string provider,
                                                                                     string account) throws Error {
        assert(account == ACCOUNT);
        return yield list_provider_accounts(provider);
    }

    public async HolderLinux.AiProviderDisconnect disconnect_provider_account(string provider,
                                                                              string account) throws Error {
        assert(account == ACCOUNT);
        connected = false;
        return new HolderLinux.AiProviderDisconnect(yield list_provider_accounts(provider), false);
    }

    public int model_listings = 0;

    public async Gee.ArrayList<string> list_provider_plan_models(string provider) throws Error {
        model_listings++;
        if (fail_models) throw new IOError.FAILED("Models are unavailable.");
        var models = new Gee.ArrayList<string>();
        models.add("gpt-example");
        return models;
    }
}

private FakePlanApi connected_plan() {
    var api = new FakePlanApi();
    api.connected = true;
    api.allows_plan_use = true;
    api.ai_runtime_providers.add(provider("chadjeopardy", "ChadJeopardy"));
    return api;
}

private Adw.SwitchRow plan_switch(Shown shown) {
    return (Adw.SwitchRow) row_titled((!) shown.view.details, "Don't use it for now");
}

private void test_the_plan_and_the_key_rest_separately() {
    var api = connected_plan();
    api.ai_provider_settings.add(new HolderLinux.AiProviderSettingState("chadjeopardy", false, 1));
    Gee.ArrayList<string>? offered = null;
    var shown = new Shown(null);
    shown.view.plan_models_changed.connect((models) => { offered = models; });
    shown.view.set_api_client(api);
    shown.refresh();
    // The plan is on until someone switches it off.
    assert(wait_for_condition(() => offered != null && ((!) offered).size == 1));
    assert(!shown.view.nobody_online() && shown.text().contains("Signed in"));
    assert(row_titled(shown.view.page, "OpenAI") != null);
    shown.open("ChatGPT");
    assert(!plan_switch(shown).active && api.set_ai_provider_enabled_calls == 0);

    // One that can't be saved goes back.
    api.fail_set_ai_provider_enabled = true;
    plan_switch(shown).active = true;
    assert(wait_for_condition(() => !plan_switch(shown).active));
    assert(offered != null);
    api.fail_set_ai_provider_enabled = false;
    // No longer offered, whatever else fails to load.
    api.fail_accounts = true;
    api.fail_list_ai_runners = true;
    plan_switch(shown).active = true;
    assert(wait_for_condition(() => offered == null));
    assert(api.last_provider_id == "chadjeopardy-plan" && !api.last_provider_enabled);
}

private void test_never_means_the_company_is_not_even_asked_for_its_models() {
    var api = connected_plan();
    api.access = new HolderLinux.AiCloudAccess(false);
    Gee.ArrayList<string>? offered = null;
    var shown = new Shown(null);
    shown.view.plan_models_changed.connect((models) => { offered = models; });
    shown.view.set_api_client(api);
    shown.refresh();
    shown.refresh();
    assert(offered != null && ((!) offered).is_empty && api.model_listings == 0);

    // One project may use it, chosen in that project's settings.
    var own = new Gee.HashMap<string, bool>();
    own["a"] = true;
    api.access = new HolderLinux.AiCloudAccess(false, own);
    shown.view.refresh_access.begin();
    assert(wait_for_condition(() => ((!) offered).size == 1));
    assert(api.model_listings == 1);
}

private void test_plan_models_belong_to_the_active_account() {
    var api = connected_plan();
    int changes = 0;
    Gee.ArrayList<string>? offered = null;
    var shown = new Shown(null);
    shown.view.plan_models_changed.connect((models) => { changes++; offered = models; });
    shown.view.set_api_client(api);
    shown.refresh();
    assert(wait_for_condition(() => offered != null && ((!) offered).size == 1));
    // A failed listing keeps the same account's models.
    api.fail_models = true;
    changes = 0;
    shown.refresh();
    assert(wait_for_condition(() => changes > 0));
    assert(((!) offered).size == 1);
    // Another account may not have them.
    api.account_id = "other-account";
    shown.refresh();
    assert(wait_for_condition(() => offered != null && ((!) offered).is_empty));
}

private void test_provider_plan_sign_in_and_account_actions() {
    var api = new FakePlanApi();
    api.ai_runtime_providers.add(provider("chadjeopardy", "ChadJeopardy"));

    var shown = new Shown(api);
    var scheduler = shown.scheduler;
    var browser = shown.browser;
    var view = shown.view;
    shown.open("ChatGPT");
    var dialog = (!) view.details;
    assert(collect_widget_text(dialog).contains("If you have a ChatGPT subscription"));
    var connect = (!) find_button_with_label(dialog, "Sign in with ChatGPT");
    assert(wait_for_condition(() => connect.get_sensitive()));
    connect.clicked();
    assert(wait_for_condition(() => browser.last_uri == api.sign_in_url));
    assert(scheduler.pending_with_delay(1000) == 1);

    // A daemon retry may replace the authorization URL during the same attempt.
    api.sign_in_url += "-replacement";
    assert(scheduler.run_due(1000) == 1);
    assert(wait_for_condition(() => browser.launch_calls == 2 && browser.last_uri == api.sign_in_url));

    // A failed check waits for the user, and its error goes away once a check succeeds.
    api.fail_next_check = true;
    assert(scheduler.run_due(1000) == 1);
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("Daemon is busy.")));
    assert(scheduler.pending_with_delay(1000) == 0);
    ((!) find_button_with_label(dialog, "Check Sign-in")).clicked();
    assert(wait_for_condition(() => scheduler.pending_with_delay(1000) == 1));
    assert(!collect_widget_text(dialog).contains("Daemon is busy."));
    assert(collect_widget_text(dialog).contains("Finish signing in in your browser."));
    assert(browser.launch_calls == 2);

    api.complete = true;
    assert(scheduler.run_due(1000) == 1);
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("person@example.test")));
    assert(collect_widget_text(dialog).contains("Plan access not granted"));

    ((!) find_button_with_label(dialog, "Enable Plan Access")).clicked();
    assert(wait_for_condition(() => api.account_requested == "issued-client" && api.mode_requested == "consent"
        && scheduler.pending_with_delay(1000) == 1));
    ((!) find_button_with_label(dialog, "Cancel Sign-in")).clicked();
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("Sign-in was cancelled.")));
    assert(api.cancellations == 1 && scheduler.pending_with_delay(1000) == 0);
    assert(wait_for_condition(() => ((!) find_button_with_label(dialog, "Disconnect")).is_sensitive()));

    ((!) find_button_with_label(dialog, "Disconnect")).clicked();
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("Disconnected locally.")));
    ((!) find_button_with_label(dialog, "Manage Usage")).clicked();
    assert(browser.last_uri == "https://chatgpt.com/settings/usage");

    // A subsequent panel refresh picks up an account created by another client.
    api.connected = true;
    api.allows_plan_use = true;
    shown.refresh();
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("Active account • Plan access granted")));
    assert(!collect_widget_text(dialog).contains("(connection"));

    // Two connections with one address are told apart.
    api.second_account_id = "oaiapp_9876";
    shown.refresh();
    assert(wait_for_condition(() => collect_widget_text(dialog).contains(
        "person@example.test (connection 9876) • Plan access granted")));
    assert(collect_widget_text(dialog).contains("person@example.test (connection ient) • Active account"));
}

private Gtk.ScrolledWindow? scroller_in(Gtk.Widget widget) {
    if (widget is Gtk.ScrolledWindow) return (Gtk.ScrolledWindow) widget;
    for (var child = widget.get_first_child(); child != null; child = child.get_next_sibling()) {
        var found = scroller_in((!) child);
        if (found != null) return found;
    }
    return null;
}

private bool fits(Gtk.Widget dialog) {
    return wait_for_condition(() => {
        var scroller = (!) scroller_in(dialog);
        var room = scroller.vadjustment;
        return scroller.get_width() == 440 && room.upper > 1 && room.upper <= room.page_size;
    });
}

// It kept the height from when it opened, so the account was cut off after signing in.
private void test_the_chatgpt_dialog_fits_its_contents() {
    var api = new FakePlanApi();
    api.ai_runtime_providers.add(provider("chadjeopardy", "ChadJeopardy"));
    var shown = new Shown(api);
    shown.open("ChatGPT");
    var dialog = (!) shown.view.details;
    assert(fits(dialog));
    api.allows_plan_use = true;
    ((!) find_button_with_label(dialog, "Sign in with ChatGPT")).clicked();
    assert(wait_for_condition(() => shown.scheduler.pending_with_delay(1000) == 1));
    assert(fits(dialog));
    api.complete = true;
    shown.scheduler.run_due(1000);
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("person@example.test")));
    assert(fits(dialog));
    ((Adw.Dialog) dialog).close();
    assert(shown.closes());
    shown.open("ChatGPT");
    assert(fits((!) shown.view.details));
}

private void test_provider_plan_sign_in_enables_the_provider() {
    var api = new FakePlanApi();
    api.ai_runtime_providers.add(provider("chadjeopardy", "ChadJeopardy"));
    var shown = new Shown(api);
    var scheduler = shown.scheduler;
    int signed_in = 0;
    int undone = 0;
    shown.view.plan_signed_in.connect(() => {
        signed_in++;
        shown.view.say_plan_chosen();
    });
    shown.view.plan_choice_undone.connect(() => { undone++; });
    shown.open("ChatGPT");
    var dialog = (!) shown.view.details;
    var connect = (!) find_button_with_label(dialog, "Sign in with ChatGPT");
    assert(wait_for_condition(() => connect.is_sensitive()));

    // Without plan access nothing is switched on.
    api.complete = true;
    connect.clicked();
    assert(wait_for_condition(() => scheduler.pending_with_delay(1000) == 1));
    assert(scheduler.run_due(1000) == 1);
    assert(wait_for_condition(() => connect.is_sensitive() && connect.get_label() == "Add Another Account"));
    assert(api.set_ai_provider_enabled_calls == 0 && signed_in == 0);

    api.allows_plan_use = true;
    ((!) find_button_with_label(dialog, "Enable Plan Access")).clicked();
    assert(wait_for_condition(() => scheduler.pending_with_delay(1000) == 1));
    assert(scheduler.run_due(1000) == 1);
    assert(wait_for_condition(() => api.set_ai_provider_enabled_calls == 1));
    assert(api.last_provider_id == "chadjeopardy-plan" && api.last_provider_enabled);

    // Said in the dialog, as a toast would be behind it.
    var undo = (!) find_button_with_label(dialog, "Undo");
    assert(wait_for_condition(() => signed_in == 1 && undo.get_mapped()));
    assert(shown.said.is_empty);
    undo.clicked();
    assert(undone == 1 && !undo.get_mapped());
    shown.view.say_plan_chosen();
    assert(undo.get_mapped());

    // Listing accounts again must not override a later choice to switch the provider off.
    shown.refresh();
    assert(wait_for_condition(() => connect.is_sensitive()));
    assert(api.set_ai_provider_enabled_calls == 1);

    ((!) find_button_with_label(dialog, "Disconnect")).clicked();
    assert(wait_for_condition(() => connect.get_label() == "Sign in with ChatGPT"));
    assert(!undo.get_mapped() && signed_in == 1);

    ((Adw.Dialog) dialog).close();
    assert(shown.closes());
    shown.view.say_plan_chosen();
    assert(shown.said.contains("The Assistant now uses ChatGPT."));
}

private void test_provider_plan_recovery_and_unsafe_browser_url() {
    var api = new FakePlanApi();
    api.recovery_required = true;
    api.sign_in_url = "https://auth.openai.com@other.example/authorize";
    api.ai_runtime_providers.add(provider("chadjeopardy", "ChadJeopardy"));

    var shown = new Shown(api);
    var scheduler = shown.scheduler;
    var browser = shown.browser;
    var view = shown.view;
    shown.open("ChatGPT");
    var dialog = (!) view.details;
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("sign-in data is unreadable")));
    ((!) find_button_with_label(dialog, "Set Aside Sign-in Data")).clicked();
    assert(api.mode_requested == "recover");
    assert(browser.launch_calls == 0);
    assert(wait_for_condition(() => collect_widget_text(dialog).contains("invalid sign-in address")));
    assert(scheduler.pending_with_delay(1000) == 1);
    view.set_api_client(null);
    assert(scheduler.pending_with_delay(1000) == 0);
}

public static int main(string[] args) {
    Test.init(ref args);
    fail_on_warnings();
    if (!Gtk.init_check()) {
        stdout.printf("Skipping Assistant settings tests: GTK display is unavailable.\n");
        return 0;
    }
    Adw.init();

    Test.add_func("/holder/assistant-settings/chatgpt-fits", test_the_chatgpt_dialog_fits_its_contents);
    Test.add_func("/assistant_settings/without-a-service", test_without_a_service_there_is_nothing_to_choose);
    Test.add_func("/assistant_settings/download", test_a_model_is_downloaded_with_one_button);
    Test.add_func("/assistant_settings/needs", test_what_a_computer_without_models_needs);
    Test.add_func("/assistant_settings/another-computer", test_another_computer_is_added_changed_and_removed);
    Test.add_func("/assistant_settings/computer-states", test_computers_say_how_they_are);
    Test.add_func("/assistant_settings/key", test_a_key_is_saved_and_removed);
    Test.add_func("/assistant_settings/resting-key", test_a_key_can_rest);
    Test.add_func("/assistant_settings/nameless-service", test_a_service_without_a_name_or_link);
    Test.add_func("/assistant_settings/never", test_never_covers_every_project_but_those_that_differ);
    Test.add_func("/assistant_settings/choose-models", test_models_are_chosen_by_who_wants_to);
    Test.add_func("/assistant_settings/missing-model", test_a_saved_choice_shows_even_when_its_model_is_gone);
    Test.add_func("/assistant_settings/more-models", test_more_models_can_be_downloaded_by_who_chooses);
    Test.add_func("/assistant_settings/failed-load", test_a_failed_load_says_so_and_keeps_the_page);
    Test.add_func("/assistant_settings/replaced-service", test_an_answer_for_another_service_is_ignored);
    Test.add_func("/assistant_settings/plan-rests", test_the_plan_and_the_key_rest_separately);
    Test.add_func("/assistant_settings/plan-never", test_never_means_the_company_is_not_even_asked_for_its_models);
    Test.add_func("/assistant_settings/plan-models", test_plan_models_belong_to_the_active_account);
    Test.add_func("/assistant_settings/plan-accounts", test_provider_plan_sign_in_and_account_actions);
    Test.add_func("/assistant_settings/plan-sign-in", test_provider_plan_sign_in_enables_the_provider);
    Test.add_func("/assistant_settings/plan-recovery", test_provider_plan_recovery_and_unsafe_browser_url);
    return Test.run();
}

}
