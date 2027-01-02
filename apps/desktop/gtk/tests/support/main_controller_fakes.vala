using GLib;

namespace HolderLinuxTests {

public delegate void ListCardsBeforeCompleteHook(string project_id);
public delegate void HealthBeforeCompleteHook();
public delegate void ListResourcesBeforeCompleteHook(string project_id);
public delegate void GetCardBeforeCompleteHook(string card_id);
public delegate void ListTrashBeforeCompleteHook(string project_id, string type);
public delegate void UpdateCardBeforeCompleteHook(string card_id);

public class FakeClock : Object, HolderLinux.IClock {
    public int64 now_value = 1000;

    public int64 now_epoch_seconds() {
        return now_value;
    }
}

public class StoreSelectionState : Object, HolderLinux.ISelectionState {
    private GLib.ListStore store;
    private uint selected = uint.MAX;

    public StoreSelectionState(GLib.ListStore store) {
        this.store = store;
    }

    public Object? get_selected_item() {
        if (selected == uint.MAX) {
            return null;
        }
        return store.get_item(selected);
    }

    public uint get_selected_index() {
        return selected;
    }

    public void set_selected_index(uint index) {
        selected = index;
    }
}

public class MutableTextProvider : Object, HolderLinux.ITextProvider {
    public string value = "";

    public string get_text() {
        return value;
    }
}

public class FakeEditorRecoveryDraftService : Object, HolderLinux.IEditorRecoveryDraftService {
    public int save_calls = 0;
    public int remove_calls = 0;
    public bool fail_save = false;
    public bool fail_remove = false;
    public bool fail_load = false;
    public HolderLinux.EditorRecoveryDraft? last_saved_draft = null;
    public Gee.HashMap<string, HolderLinux.EditorRecoveryDraft> drafts =
        new Gee.HashMap<string, HolderLinux.EditorRecoveryDraft>();

    public void save_draft(HolderLinux.EditorRecoveryDraft draft) throws Error {
        if (fail_save) {
            throw new IOError.FAILED("save draft failed");
        }
        save_calls++;
        last_saved_draft = draft;
        drafts.set(draft.card_id, draft);
    }

    public HolderLinux.EditorRecoveryDraft? load_draft(string card_id) throws Error {
        if (fail_load) {
            throw new IOError.FAILED("load draft failed");
        }
        return drafts.get(card_id);
    }

    public void remove_draft(string card_id) throws Error {
        if (fail_remove) {
            throw new IOError.FAILED("remove draft failed");
        }
        remove_calls++;
        drafts.unset(card_id);
    }

    public string draft_path_for_card_id(string card_id) {
        return "/tmp/%s.json".printf(card_id);
    }
}

public delegate void ListCardLinksHook(string card_id);
public delegate void AiConfigCallHook();
public delegate string? MergeTextHook(string base_text, string mine, string theirs);

public class MainControllerFakeApi : Object, HolderLinux.IHolderApi, HolderLinux.IMilestoneApi, HolderLinux.ICardReferenceApi {
    public Gee.ArrayList<HolderLinux.CardReferenceCandidate> reference_candidates =
        new Gee.ArrayList<HolderLinux.CardReferenceCandidate>();
    public string? reference_project_id = null;
    public string? last_reference = null;
    public string? reference_failure = null;
    public Gee.ArrayList<int> reference_page_offsets = new Gee.ArrayList<int>();
    public string? reference_page_match_kind = null;
    public int card_metadata_calls = 0;

    public async HolderLinux.CardReferenceResolution resolve_card_reference(
        string project_id, string reference
    ) throws Error {
        reference_project_id = project_id;
        last_reference = reference;
        var candidates = new Gee.ArrayList<HolderLinux.CardReferenceCandidate>();
        for (int i = 0; i < int.min(2, reference_candidates.size); i++) {
            candidates.add(reference_candidates[i]);
        }
        Idle.add(resolve_card_reference.callback);
        yield;
        if (reference_failure != null) {
            throw new IOError.FAILED((!) reference_failure);
        }
        return new HolderLinux.CardReferenceResolution(candidates, candidates.size == 2 ? "exact_title" : null);
    }

    public async HolderLinux.CardReferenceCandidatePage list_card_reference_candidates(
        string project_id, string reference, string match_kind, int offset
    ) throws Error {
        reference_page_match_kind = match_kind;
        reference_page_offsets.add(offset);
        var candidates = new Gee.ArrayList<HolderLinux.CardReferenceCandidate>();
        int end = int.min(offset + 2, reference_candidates.size);
        for (int i = offset; i < end; i++) {
            candidates.add(reference_candidates[i]);
        }
        return new HolderLinux.CardReferenceCandidatePage(
            candidates, end < reference_candidates.size ? end : 0
        );
    }

    public virtual async HolderLinux.CardSummary get_card_metadata(string project_id, string card_id) throws Error {
        card_metadata_calls++;
        return new HolderLinux.CardSummary(card_id, project_id, "Linked card", "link.md", 1024, null, 1, 1);
    }

    public int list_projects_calls = 0;
    public int list_cards_calls = 0;
    public int get_card_calls = 0;
    public int list_project_tags_calls = 0;
    public int list_cards_with_tag_calls = 0;
    public int search_calls = 0;
    public int update_card_calls = 0;
    public int update_card_position_calls = 0;
    public int delete_card_calls = 0;
    public bool last_delete_trash_subtree = false;
    public int create_card_calls = 0;
    public int create_project_calls = 0;
    public int list_threads_calls = 0;
    public int list_ai_messages_calls = 0;
    public int list_ai_runners_calls = 0;
    public int create_ai_runner_calls = 0;
    public int update_ai_runner_calls = 0;
    public int delete_ai_runner_calls = 0;
    public int list_ai_runtime_providers_calls = 0;
    public int get_ai_local_model_config_calls = 0;
    public int set_ai_local_model_config_calls = 0;
    public int list_ai_provider_credentials_calls = 0;
    public int list_ai_provider_settings_calls = 0;
    public int upsert_ai_provider_credential_calls = 0;
    public int delete_ai_provider_credential_calls = 0;
    public int set_ai_provider_enabled_calls = 0;
    public int evaluate_nudge_candidate_calls = 0;
    public int list_ai_nudges_calls = 0;
    public int dismiss_ai_nudge_calls = 0;
    public int factory_create_calls = 0;
    public int list_resources_calls = 0;
    public int create_resource_calls = 0;
    public int update_resource_calls = 0;
    public int delete_resource_calls = 0;
    public int set_project_git_remote_calls = 0;
    public int test_project_git_remote_calls = 0;
    public int push_project_git_calls = 0;
    public int sync_project_git_calls = 0;
    public bool fail_sync_project_git = false;
    public int list_trash_calls = 0;
    public int empty_trash_calls = 0;
    public int restore_trash_calls = 0;
    public int hard_delete_trash_calls = 0;
    public int list_card_links_calls = 0;
    public int list_card_backlinks_calls = 0;
    public int list_card_links_in_flight = 0;
    public int max_list_card_links_in_flight = 0;
    public int create_card_link_calls = 0;
    public int delete_card_link_calls = 0;
    public int get_project_calendar_calls = 0;
    public bool fail_get_project_calendar = false;
    public bool fail_remove_card_milestone = false;
    public bool stall_next_project_calendar = false;
    private SourceFunc? stalled_project_calendar = null;

    public bool has_stalled_project_calendar() {
        return stalled_project_calendar != null;
    }

    public void release_stalled_project_calendar() {
        if (stalled_project_calendar != null) {
            var resume = (owned) stalled_project_calendar;
            stalled_project_calendar = null;
            resume();
        }
    }
    public int add_card_milestone_calls = 0;
    public int update_card_milestone_calls = 0;
    public int remove_card_milestone_calls = 0;
    public string last_calendar_project_id = "";
    public int64 last_calendar_from = 0;
    public int64 last_calendar_to = 0;
    public string last_milestone_card_id = "";
    public string last_milestone_id = "";
    public int64 last_milestone_start_at = 0;
    public int64? last_milestone_end_at = null;
    public bool last_milestone_all_day = false;
    public string? last_milestone_kind = null;
    public string? last_milestone_description = null;
    public Gee.ArrayList<HolderLinux.Milestone> milestones = new Gee.ArrayList<HolderLinux.Milestone>();
    public Gee.ArrayList<HolderLinux.CalendarCardActivity> calendar_created_cards =
        new Gee.ArrayList<HolderLinux.CalendarCardActivity>();
    public Gee.ArrayList<HolderLinux.CalendarCardActivity> calendar_updated_cards =
        new Gee.ArrayList<HolderLinux.CalendarCardActivity>();
    public string last_updated_card_id = "";
    public string last_requested_tag = "";
    public Gee.ArrayList<HolderLinux.TagCount> project_tags = new Gee.ArrayList<HolderLinux.TagCount>();
    public Gee.ArrayList<HolderLinux.CardSummary> tagged_cards = new Gee.ArrayList<HolderLinux.CardSummary>();
    public string[] current_card_tags = {};
    public string[] removable_card_tags = {};
    public HolderLinux.CardTagOccurrence[] current_tag_occurrences = {};
    public string last_created_project_id = "";
    public string last_created_project_name = "";
    public string last_created_title = "";
    public string last_created_content = "";
    public bool last_created_by_ai = false;
    public string? last_created_parent_card_id = null;
    public string last_updated_title = "";
    public string last_updated_content = "";
    public int64 last_updated_at = 0;
    public string last_nudge_kind = "";
    public string last_nudge_project_id = "";
    public string? last_nudge_card_id = null;
    public int64 last_nudge_created_at = 0;
    public Json.Object? last_nudge_facts = null;
    public string? last_nudge_basis_fingerprint = null;
    public string? last_nudge_basis_commit = null;
    public string last_dismissed_nudge_id = "";
    public string last_ai_runner_id = "";
    public string last_ai_runner_name = "";
    public string? last_ai_runner_base_url = null;
    public bool last_ai_runner_enabled = false;
    public string? last_fast_model = null;
    public string? last_strong_model = null;
    public string? last_deep_model = null;
    public string last_provider_id = "";
    public string last_provider_api_key = "";
    public bool last_provider_enabled = false;
    public string last_move_card_id = "";
    public string last_card_project_id = "";
    public string? last_move_parent_card_id = null;
    public double last_move_sort_key = 0.0;
    public int64 last_move_updated_at = 0;
    public string last_move_intent = "";
    public string? last_move_target_card_id = null;
    public bool fail_health = false;
    public int health_failures_remaining = 0;
    public bool fail_create_card = false;
    public bool fail_create_project = false;
    public bool fail_list_threads = false;
    public bool fail_list_ai_runners = false;
    public bool fail_create_ai_runner = false;
    public bool fail_update_ai_runner = false;
    public bool fail_delete_ai_runner = false;
    public bool fail_list_ai_runtime_providers = false;
    public bool fail_get_ai_local_model_config = false;
    public bool fail_set_ai_local_model_config = false;
    public bool fail_list_ai_provider_credentials = false;
    public bool fail_list_ai_provider_settings = false;
    public bool fail_upsert_ai_provider_credential = false;
    public bool fail_delete_ai_provider_credential = false;
    public bool fail_set_ai_provider_enabled = false;
    public bool fail_evaluate_nudge_candidate = false;
    public bool fail_list_ai_nudges = false;
    public bool fail_dismiss_ai_nudge = false;
    public bool fail_ai_capabilities = false;
    public bool fail_list_resources = false;
    public bool fail_create_resource = false;
    public bool fail_update_resource = false;
    public bool fail_delete_resource = false;
    public uint list_card_links_delay_ms = 0;
    public bool include_card2 = false;
    public bool search_returns_card2 = false;
    public bool list_projects_empty = false;
    public bool include_home_project = false;
    public bool hold_list_threads = false;
    public SourceFunc? release_list_threads = null;
    public bool import_project_created = false;
    public bool import_names_server = false;
    public bool list_projects_empty_first = false;
    public bool fail_list_projects = false;
    public bool fail_list_projects_once = false;
    public bool blank_project_sync_status = false;
    public bool omit_project_sync_retry_times = false;
    public bool list_cards_empty = false;
    public bool slow_create_card = false;
    public bool list_threads_empty = false;
    public bool include_created_card = false;
    public bool fail_update_card = false;
    public bool fail_update_card_after_hook = false;
    public bool reflect_update_in_get_card = false;
    public bool fail_update_card_position = false;
    // Holds the next move until a test lets it finish.
    public bool hold_next_move = false;
    public SourceFunc? finish_held_move = null;
    public string saved_changes = "";
    public bool fail_delete_card = false;
    public bool fail_search = false;
    public bool fail_get_card = false;
    // As when this device has no key for the cards, or can't get at it.
    public Error? key_problem = null;
    public Error? import_problem = null;
    public bool fail_get_card_once = false;
    public bool slow_get_card = false;
    public bool slow_health_once = false;
    public bool fail_list_cards = false;
    public bool fail_list_cards_first = false;
    public bool slow_list_cards_first = false;
    public bool fail_list_cards_once = false;
    public bool slow_list_cards_once = false;
    public bool slow_list_resources_once = false;
    public string fail_list_cards_for_project_id = "";
    public string health_failure_message = "health failed";
    public string list_projects_failure_message = "list projects failed";
    public string list_cards_failure_message = "list cards failed";
    public string get_card_failure_message = "get card failed";
    public string list_resources_failure_message = "list resources failed";
    public bool fail_set_project_git_remote = false;
    public bool fail_test_project_git_remote = false;
    public bool fail_push_project_git = false;
    public bool fail_list_trash = false;
    public bool fail_list_trash_once = false;
    public bool fail_empty_trash = false;
    public bool fail_restore_trash = false;
    public bool fail_hard_delete_trash = false;
    public bool fail_list_card_links = false;
    public bool fail_list_card_backlinks = false;
    public bool fail_create_card_link = false;
    public bool fail_delete_card_link = false;
    public string test_project_git_remote_status = "reachable";
    public string test_project_git_remote_error = "";
    public bool test_project_git_remote_has_head = false;
    public bool test_project_git_remote_trusted_elsewhere = false;
    public string test_project_git_remote_server_key = "";
    public Gee.ArrayList<string> ai_capability_models = new Gee.ArrayList<string>();
    private int list_projects_index = 0;
    private int list_cards_index = 0;
    public string last_resource_project_id = "";
    public string last_resource_kind = "";
    public string last_resource_uri = "";
    public string last_resource_label = "";
    public string? last_resource_desc = null;
    public Gee.HashMap<string, Gee.ArrayList<string>>? last_resource_extra_metadata = null;
    public string last_resource_id = "";
    public int64? last_resource_updated_at = null;
    public string last_git_project_id = "";
    public string? last_git_remote_url = null;
    public string? project_git_remote_url = "https://example.com/p1.git";
    public string last_git_branch = "";
    public bool last_git_set_upstream = false;
    public string last_trash_project_id = "";
    public string last_trash_type = "";
    public string last_restore_item_type = "";
    public string last_restore_project_id = "";
    public string last_restore_item_id = "";
    public string last_hard_delete_item_type = "";
    public string last_hard_delete_item_id = "";
    public string last_link_from_card_id = "";
    public string last_link_to_card_id = "";
    public string last_link_kind = "";
    public string? last_link_label = null;
    public string last_link_to_type = "";
    public Gee.ArrayList<HolderLinux.CardLink> card_links = new Gee.ArrayList<HolderLinux.CardLink>();
    public Gee.ArrayList<HolderLinux.CardLink> card_backlinks = new Gee.ArrayList<HolderLinux.CardLink>();
    // Optional per-card override for list_card_links (falls back to card_links).
    public Gee.HashMap<string, Gee.ArrayList<HolderLinux.CardLink>>? card_links_by_source = null;
    // Runs inside list_card_links (while the call is in flight) so a test can change state mid-load.
    public ListCardLinksHook? list_card_links_hook = null;
    // Run inside the call, so a test can change the view's API while a request is in flight.
    public AiConfigCallHook? list_ai_runners_hook = null;
    public AiConfigCallHook? set_ai_local_model_config_hook = null;
    public AiConfigCallHook? list_ai_nudges_hook = null;
    public Gee.ArrayList<HolderLinux.ProjectResource> resources = new Gee.ArrayList<HolderLinux.ProjectResource>();
    public Gee.ArrayList<HolderLinux.TrashItem> trash_items = new Gee.ArrayList<HolderLinux.TrashItem>();
    public Gee.ArrayList<HolderLinux.AiRunnerInfo> ai_runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();
    public Gee.ArrayList<HolderLinux.AiRuntimeProvider> ai_runtime_providers = new Gee.ArrayList<HolderLinux.AiRuntimeProvider>();
    public Gee.ArrayList<HolderLinux.AiProviderCredentialState> ai_provider_credentials =
        new Gee.ArrayList<HolderLinux.AiProviderCredentialState>();
    public Gee.ArrayList<HolderLinux.AiProviderSettingState> ai_provider_settings =
        new Gee.ArrayList<HolderLinux.AiProviderSettingState>();
    public HolderLinux.AiLocalModelConfigInfo ai_local_model_config =
        new HolderLinux.AiLocalModelConfigInfo(null, null, null, 0);
    public Gee.ArrayList<HolderLinux.AiNudge> ai_nudges = new Gee.ArrayList<HolderLinux.AiNudge>();
    public HolderLinux.NudgeEvaluationResult? next_nudge_result = null;
    public ListCardsBeforeCompleteHook? list_cards_before_complete_hook = null;
    public HealthBeforeCompleteHook? health_before_complete_hook = null;
    public ListResourcesBeforeCompleteHook? list_resources_before_complete_hook = null;
    public GetCardBeforeCompleteHook? get_card_before_complete_hook = null;
    public ListTrashBeforeCompleteHook? list_trash_before_complete_hook = null;
    public UpdateCardBeforeCompleteHook? update_card_before_complete_hook = null;
    public Gee.ArrayList<string?> health_check_sequence = new Gee.ArrayList<string?>();

    public async void health_check() throws Error {
        if (slow_health_once) {
            slow_health_once = false;
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        }
        if (health_before_complete_hook != null) {
            ((!) health_before_complete_hook)();
        }
        if (health_check_sequence.size > 0) {
            var outcome = health_check_sequence[0];
            health_check_sequence.remove_at(0);
            if (outcome != null) {
                throw new IOError.FAILED((!) outcome);
            }
        }
        if (health_failures_remaining > 0) {
            health_failures_remaining--;
            throw new IOError.FAILED(health_failure_message);
        }
        if (fail_health) {
            throw new IOError.FAILED(health_failure_message);
        }
    }

    public virtual async HolderLinux.HealthInfo get_health_info() throws Error {
        if (fail_health) {
            throw new IOError.FAILED("health failed");
        }
        return new HolderLinux.HealthInfo(true, 1234, "0.1", "dev", 42);
    }

    public virtual async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        if (fail_list_projects_once) {
            fail_list_projects_once = false;
            throw new IOError.FAILED(list_projects_failure_message);
        }
        if (fail_list_projects) {
            throw new IOError.FAILED(list_projects_failure_message);
        }
        list_projects_calls++;
        list_projects_index++;
        var projects = new Gee.ArrayList<HolderLinux.Project>();
        if (list_projects_empty_first && list_projects_index == 1) {
            return projects;
        }
        if (list_projects_empty) {
            return projects;
        }
        if (home_project != null) projects.add((!) home_project);
        if (include_home_project) {
            projects.add(new HolderLinux.Project("p-home", "Home", "encrypted_git", "/tmp/home", 11, 11));
        }
        if (create_project_calls > 0) {
            var created_name = last_created_project_name.length > 0 ? last_created_project_name : "Created Project";
            projects.add(new HolderLinux.Project("p-created", created_name, "encrypted_git", "/tmp/p-created", 12, 12));
        }
        projects.add(new HolderLinux.Project(
            "p1",
            "Project 1",
            "encrypted_git",
            "/tmp/p1",
            10,
            10,
            project_git_remote_url,
            new HolderLinux.ProjectSyncState(
                0,
                1710000000,
                1710000100,
                2,
                3,
                blank_project_sync_status ? "   " : "pushed",
                "pulled",
                "last sync failed",
                null,
                4,
                omit_project_sync_retry_times ? (int64?) null : (int64?) 1710000200,
                5,
                omit_project_sync_retry_times ? (int64?) null : (int64?) 1710000300
            )
        ));
        return projects;
    }

    public async string create_project(string name, string privacy_mode = "encrypted_git") throws Error {
        if (fail_create_project) {
            throw new IOError.FAILED("create project failed");
        }
        create_project_calls++;
        last_created_project_name = name;
        return "p-created";
    }

    public HolderLinux.Project? home_project = null;
    public string? last_export_pin = null;
    public string? last_exported_project_id = null;
    public string? last_import_pin = null;
    public string import_pull_status = "not_attempted";
    public string? export_failure = null;

    public string made_password = "acorn biscuit cabin dolphin ember flute";
    public string? make_password_failure = null;
    // How long each takes, for what can happen meanwhile.
    public uint make_password_ms = 0;
    public uint export_ms = 0;

    private async void take(uint ms) {
        if (ms == 0) return;
        Timeout.add(ms, take.callback);
        yield;
    }

    public async string generate_password() throws Error {
        if (make_password_failure != null) throw new IOError.FAILED((!) make_password_failure);
        var made = made_password;
        yield take(make_password_ms);
        return made;
    }

    public async HolderLinux.ProjectRecoveryTokenExport export_project_recovery_token(
        string project_id,
        string pin,
        string purpose
    ) throws Error {
        last_export_pin = pin;
        last_exported_project_id = project_id;
        yield take(export_ms);
        if (export_failure != null) throw new IOError.FAILED((!) export_failure);
        return new HolderLinux.ProjectRecoveryTokenExport(project_id, "key-1", "{\"token\":\"fake\"}");
    }

    public async void import_project_recovery_token(
        string project_id,
        string pin,
        string recovery_token
    ) throws Error {}

    public async HolderLinux.RecoveryTokenImportResult import_recovery_token(
        string pin,
        string recovery_token
    ) throws Error {
        last_import_pin = pin;
        if (import_problem != null) throw ((!) import_problem).copy();
        return new HolderLinux.RecoveryTokenImportResult(
            "p1",
            import_project_created,
            import_names_server,
            false,
            "",
            import_pull_status,
            ""
        );
    }

    public async Gee.ArrayList<HolderLinux.CardSummary> list_cards(string project_id,
                                                                    string view = "tree",
                                                                    string? parent_card_id = null,
                                                                    int limit = 0) throws Error {
        list_cards_calls++;
        list_cards_index++;
        if (slow_list_cards_once) {
            slow_list_cards_once = false;
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        } else if (slow_list_cards_first && list_cards_index == 1) {
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        }
        if (list_cards_before_complete_hook != null) {
            ((!) list_cards_before_complete_hook)(project_id);
        }
        if (fail_list_cards_for_project_id != ""
            && project_id == fail_list_cards_for_project_id) {
            throw new IOError.FAILED(list_cards_failure_message);
        }
        if (fail_list_cards_once) {
            fail_list_cards_once = false;
            throw new IOError.FAILED(list_cards_failure_message);
        }
        if (fail_list_cards_first && list_cards_index == 1) {
            throw new IOError.FAILED(list_cards_failure_message);
        }
        if (fail_list_cards) {
            throw new IOError.FAILED(list_cards_failure_message);
        }
        var cards = new Gee.ArrayList<HolderLinux.CardSummary>();
        if (list_cards_empty) {
            return cards;
        }
        if (view == "tree" && parent_card_id != null && parent_card_id.strip().length > 0) {
            return cards;
        }
        if (create_card_calls > 0 && project_id == "p-created") {
            var created_title = last_created_title.length > 0 ? last_created_title : "Untitled";
            cards.add(new HolderLinux.CardSummary("c-created", project_id, created_title, "c-created.md", 1000.0, null, 22, 22));
            return cards;
        }
        cards.add(new HolderLinux.CardSummary("c1", project_id, "Card 1", "c1.md", 1024.0, null, 20, 20));
        if (include_card2) {
            cards.add(new HolderLinux.CardSummary("c2", project_id, "Card 2", "c2.md", 2048.0, null, 21, 21));
        }
        if (include_created_card) {
            cards.add(new HolderLinux.CardSummary("c-created", project_id, "Untitled", "c-created.md", 3072.0, null, 22, 22));
        }
        return cards;
    }

    public string[] board_card_ids = {};

    public async HolderLinux.CardContextData get_card_context(string project_id,
                                                              string? parent_card_id = null) throws Error {
        var project = new HolderLinux.CardContextProject(project_id, "Project 1");
        var cards = new Gee.ArrayList<HolderLinux.CardContextCard>();
        foreach (var id in board_card_ids) {
            cards.add(new HolderLinux.CardContextCard(id, project_id, id, id + ".md", 1024.0, null, 20, 20, 0));
        }
        return new HolderLinux.CardContextData(
            project,
            parent_card_id,
            new Gee.ArrayList<HolderLinux.CardContextBreadcrumb>(),
            cards
        );
    }

    public virtual async HolderLinux.CardDetail get_card(string project_id, string card_id) throws Error {
        if (slow_get_card) {
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        }
        get_card_calls++;
        if (key_problem != null) {
            // As the real one, it doesn't answer at once.
            Idle.add(get_card.callback);
            yield;
            if (key_problem != null) throw ((!) key_problem).copy();
        }
        if (fail_get_card_once) {
            fail_get_card_once = false;
            throw new IOError.FAILED(get_card_failure_message);
        }
        if (fail_get_card) {
            throw new IOError.FAILED(get_card_failure_message);
        }
        if (get_card_before_complete_hook != null) {
            ((!) get_card_before_complete_hook)(card_id);
        }
        var card = new HolderLinux.CardDetail(
            card_id,
            "p1",
            reflect_update_in_get_card && update_card_calls > 0 ? last_updated_title : "Card 1",
            reflect_update_in_get_card && update_card_calls > 0 ? last_updated_content : (content_elsewhere ?? "# Card 1\n\nBody"),
            20,
            current_card_tags,
            current_tag_occurrences,
            removable_card_tags
        );
        card.revision = "read-%d".printf(get_card_calls);
        card.written_by_ai = written_by_ai;
        return card;
    }

    public virtual async Gee.ArrayList<HolderLinux.TagCount> list_project_tags(string project_id) throws Error {
        list_project_tags_calls++;
        return project_tags;
    }

    public virtual async Gee.ArrayList<HolderLinux.CardSummary> list_cards_with_tag(string project_id,
                                                                            string tag) throws Error {
        list_cards_with_tag_calls++;
        last_requested_tag = tag;
        return tagged_cards;
    }

    public async Gee.ArrayList<HolderLinux.CardLink> list_card_links(string project_id, string card_id) throws Error {
        if (fail_list_card_links) {
            throw new IOError.FAILED("list card links failed");
        }
        list_card_links_in_flight++;
        if (list_card_links_in_flight > max_list_card_links_in_flight) {
            max_list_card_links_in_flight = list_card_links_in_flight;
        }
        if (list_card_links_hook != null) {
            ((!) list_card_links_hook)(card_id);
        }
        if (list_card_links_delay_ms > 0) {
            var loop = new MainLoop(null, false);
            Timeout.add(list_card_links_delay_ms, () => {
                loop.quit();
                return Source.REMOVE;
            });
            loop.run();
        }
        list_card_links_calls++;
        list_card_links_in_flight--;
        if (card_links_by_source != null) {
            var per_card = ((!) card_links_by_source).get(card_id);
            if (per_card != null) {
                return (!) per_card;
            }
        }
        return card_links;
    }

    public async Gee.ArrayList<HolderLinux.LinkKindLabels> list_link_kinds() throws Error {
        var kinds = new Gee.ArrayList<HolderLinux.LinkKindLabels>();
        // Five of core's catalog entries, with its labels.
        kinds.add(new HolderLinux.LinkKindLabels("ref", "References", "Referenced by"));
        kinds.add(new HolderLinux.LinkKindLabels("depends_on", "Depends on", "Required by"));
        kinds.add(new HolderLinux.LinkKindLabels("example_of", "Example of", "Has example"));
        kinds.add(new HolderLinux.LinkKindLabels("blocks", "Blocks", "Blocked by"));
        kinds.add(new HolderLinux.LinkKindLabels("related_to", "Related to", "Related to"));
        return kinds;
    }

    public async Gee.ArrayList<HolderLinux.CardLink> list_card_backlinks(string project_id, string card_id) throws Error {
        if (fail_list_card_backlinks) {
            throw new IOError.FAILED("list card backlinks failed");
        }
        list_card_backlinks_calls++;
        return card_backlinks;
    }

    public async Gee.ArrayList<HolderLinux.ProjectResource> list_resources(string project_id) throws Error {
        if (slow_list_resources_once) {
            slow_list_resources_once = false;
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        }
        if (list_resources_before_complete_hook != null) {
            ((!) list_resources_before_complete_hook)(project_id);
        }
        if (fail_list_resources) {
            throw new IOError.FAILED(list_resources_failure_message);
        }
        list_resources_calls++;
        last_resource_project_id = project_id;
        return resources;
    }

    public virtual async Gee.ArrayList<HolderLinux.TrashItem> list_trash_items(string project_id,
                                                                        string type = "all") throws Error {
        if (list_trash_before_complete_hook != null) {
            ((!) list_trash_before_complete_hook)(project_id, type);
        }
        if (fail_list_trash_once) {
            fail_list_trash_once = false;
            throw new IOError.FAILED("list trash failed");
        }
        if (fail_list_trash) {
            throw new IOError.FAILED("list trash failed");
        }
        list_trash_calls++;
        last_trash_project_id = project_id;
        last_trash_type = type;
        return trash_items;
    }

    public async void empty_trash(string project_id, string type = "all") throws Error {
        if (fail_empty_trash) {
            throw new IOError.FAILED("empty trash failed");
        }
        empty_trash_calls++;
        last_trash_project_id = project_id;
        last_trash_type = type;
    }

    public async void restore_trash_item(string project_id, string item_type, string item_id) throws Error {
        if (fail_restore_trash) {
            throw new IOError.FAILED("restore trash failed");
        }
        restore_trash_calls++;
        last_restore_project_id = project_id;
        last_restore_item_type = item_type;
        last_restore_item_id = item_id;
    }

    public async void hard_delete_trash_item(string item_type, string item_id) throws Error {
        if (fail_hard_delete_trash) {
            throw new IOError.FAILED("hard delete trash failed");
        }
        hard_delete_trash_calls++;
        last_hard_delete_item_type = item_type;
        last_hard_delete_item_id = item_id;
    }

    public async string create_resource(string project_id,
                                        string kind,
                                        string uri,
                                        string label,
                                        string? desc = null,
                                        Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        if (fail_create_resource) {
            throw new IOError.FAILED("create resource failed");
        }
        create_resource_calls++;
        last_resource_project_id = project_id;
        last_resource_kind = kind;
        last_resource_uri = uri;
        last_resource_label = label;
        last_resource_desc = desc;
        last_resource_extra_metadata = extra_metadata;
        return "r1";
    }

    public async void update_resource(string project_id,
                                      string resource_id,
                                      string? kind,
                                      string? uri,
                                      string? label,
                                      string? desc,
                                      int64? updated_at,
                                      Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        if (fail_update_resource) {
            throw new IOError.FAILED("update resource failed");
        }
        update_resource_calls++;
        last_resource_project_id = project_id;
        last_resource_id = resource_id;
        last_resource_kind = kind ?? "";
        last_resource_uri = uri ?? "";
        last_resource_label = label ?? "";
        last_resource_desc = desc;
        last_resource_extra_metadata = extra_metadata;
        last_resource_updated_at = updated_at;
    }

    public async void delete_resource(string project_id, string resource_id) throws Error {
        if (fail_delete_resource) {
            throw new IOError.FAILED("delete resource failed");
        }
        delete_resource_calls++;
        last_resource_id = resource_id;
    }

    public async HolderLinux.CardLink create_card_link(string project_id,
                                                       string from_card_id,
                                                       string to_card_id,
                                                       string kind = "ref",
                                                       string? label = null,
                                                       string to_type = "card") throws Error {
        if (fail_create_card_link) {
            throw new IOError.FAILED("create card link failed");
        }
        create_card_link_calls++;
        last_link_from_card_id = from_card_id;
        last_link_to_card_id = to_card_id;
        last_link_kind = kind;
        last_link_label = label;
        last_link_to_type = to_type;
        return new HolderLinux.CardLink(from_card_id, to_card_id, to_type, kind, label, 0);
    }

    public async void delete_card_link(string project_id,
                                       string from_card_id,
                                       string to_card_id,
                                       string kind,
                                       string to_type = "card",
                                       string? target_project_id = null) throws Error {
        if (fail_delete_card_link) {
            throw new IOError.FAILED("delete card link failed");
        }
        delete_card_link_calls++;
        last_link_from_card_id = from_card_id;
        last_link_to_card_id = to_card_id;
        last_link_kind = kind;
        last_link_to_type = to_type;
    }

    public virtual async Gee.ArrayList<HolderLinux.SearchCardResult> search_cards(string project_id,
                                                                           string query_text,
                                                                           int limit = 30) throws Error {
        if (fail_search) {
            throw new IOError.FAILED("search failed");
        }
        search_calls++;
        var results = new Gee.ArrayList<HolderLinux.SearchCardResult>();
        if (search_returns_card2) {
            results.add(new HolderLinux.SearchCardResult("c2", "Card 2", 21, 21, "snippet", 1.0));
        }
        return results;
    }

    public async HolderLinux.AiCapabilitiesInfo get_ai_capabilities(string? runner_id = null) throws Error {
        if (fail_ai_capabilities) {
            throw new IOError.FAILED("ai capabilities failed");
        }
        return new HolderLinux.AiCapabilitiesInfo(
            true, "", 1, "1.0", "user", ai_capability_models, new Gee.ArrayList<string>()
        );
    }

    public async HolderLinux.AiStatusInfo get_ai_status() throws Error {
        return new HolderLinux.AiStatusInfo(
            1,
            true,
            "",
            0,
            0,
            0,
            new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
        );
    }

    public async string start_ai_runner_pull(string model_tag, string? runner_id = null) throws Error {
        return "job-1";
    }

    public async Gee.ArrayList<HolderLinux.AiRunnerInfo> list_ai_runners() throws Error {
        if (list_ai_runners_hook != null) {
            ((!) list_ai_runners_hook)();
        }
        if (fail_list_ai_runners) {
            throw new IOError.FAILED("list AI runners failed");
        }
        list_ai_runners_calls++;
        return ai_runners;
    }

    public async HolderLinux.AiRunnerInfo create_ai_runner(string name,
                                                           string base_url,
                                                           bool enabled = true) throws Error {
        if (fail_create_ai_runner) {
            throw new IOError.FAILED("create AI runner failed");
        }
        create_ai_runner_calls++;
        last_ai_runner_name = name;
        last_ai_runner_base_url = base_url;
        last_ai_runner_enabled = enabled;
        return new HolderLinux.AiRunnerInfo(
            "manual-created",
            name,
            "ollama",
            base_url,
            "manual",
            enabled,
            0,
            0,
            new HolderLinux.AiRunnerRuntimeInfo(false, false, false, 0, "", "", new Gee.ArrayList<string>(), new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>())
        );
    }

    public async HolderLinux.AiRunnerInfo update_ai_runner(string runner_id,
                                                           string? name = null,
                                                           string? base_url = null,
                                                           bool? enabled = null) throws Error {
        if (fail_update_ai_runner) {
            throw new IOError.FAILED("update AI runner failed");
        }
        update_ai_runner_calls++;
        last_ai_runner_id = runner_id;
        last_ai_runner_name = name ?? "";
        last_ai_runner_base_url = base_url;
        last_ai_runner_enabled = enabled ?? false;
        return new HolderLinux.AiRunnerInfo(
            runner_id,
            name ?? "Runner",
            "ollama",
            base_url,
            "manual",
            enabled ?? true,
            0,
            0,
            new HolderLinux.AiRunnerRuntimeInfo(false, false, false, 0, "", "", new Gee.ArrayList<string>(), new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>())
        );
    }

    public async void delete_ai_runner(string runner_id) throws Error {
        if (fail_delete_ai_runner) {
            throw new IOError.FAILED("delete AI runner failed");
        }
        delete_ai_runner_calls++;
        last_ai_runner_id = runner_id;
    }

    public virtual async Gee.ArrayList<HolderLinux.AiThreadSummary> list_ai_threads(string project_id) throws Error {
        if (fail_list_threads) {
            throw new IOError.FAILED("list threads failed");
        }
        list_threads_calls++;
        if (hold_list_threads) {
            release_list_threads = list_ai_threads.callback;
            yield;
        }
        var threads = new Gee.ArrayList<HolderLinux.AiThreadSummary>();
        if (list_threads_empty) {
            return threads;
        }
        threads.add(new HolderLinux.AiThreadSummary("t1", project_id, "Thread 1", 30, 30));
        return threads;
    }

    public virtual async Gee.ArrayList<HolderLinux.AiMessage> list_ai_messages(string project_id, string thread_id) throws Error {
        list_ai_messages_calls++;
        return new Gee.ArrayList<HolderLinux.AiMessage>();
    }

    public virtual async string create_ai_thread(string project_id, string title) throws Error {
        return "t-created";
    }

    public async Gee.ArrayList<HolderLinux.AiCatalogProvider> list_ai_provider_catalog() throws Error {
        return new Gee.ArrayList<HolderLinux.AiCatalogProvider>();
    }

    public bool slow_list_ai_runtime_providers_once = false;

    public async Gee.ArrayList<HolderLinux.AiRuntimeProvider> list_ai_runtime_providers() throws Error {
        if (slow_list_ai_runtime_providers_once) {
            slow_list_ai_runtime_providers_once = false;
            var end = GLib.get_monotonic_time() + 50 * 1000;
            while (GLib.get_monotonic_time() < end) {
                while (MainContext.default().iteration(false)) {}
                Thread.usleep(1000);
            }
        }
        if (fail_list_ai_runtime_providers) {
            throw new IOError.FAILED("list AI runtime providers failed");
        }
        list_ai_runtime_providers_calls++;
        return ai_runtime_providers;
    }

    public async HolderLinux.AiLocalModelConfigInfo get_ai_local_model_config() throws Error {
        if (fail_get_ai_local_model_config) {
            throw new IOError.FAILED("get local model config failed");
        }
        get_ai_local_model_config_calls++;
        return ai_local_model_config;
    }

    public async HolderLinux.AiLocalModelConfigInfo set_ai_local_model_config(string? fast_model,
                                                                              string? strong_model,
                                                                              string? deep_model) throws Error {
        if (fail_set_ai_local_model_config) {
            throw new IOError.FAILED("set local model config failed");
        }
        set_ai_local_model_config_calls++;
        last_fast_model = fast_model;
        last_strong_model = strong_model;
        last_deep_model = deep_model;
        ai_local_model_config = new HolderLinux.AiLocalModelConfigInfo(fast_model, strong_model, deep_model, 0);
        if (set_ai_local_model_config_hook != null) {
            ((!) set_ai_local_model_config_hook)();
        }
        return ai_local_model_config;
    }

    public async Gee.ArrayList<HolderLinux.AiProviderCredentialState> list_ai_provider_credentials() throws Error {
        if (fail_list_ai_provider_credentials) {
            throw new IOError.FAILED("list provider credentials failed");
        }
        list_ai_provider_credentials_calls++;
        return ai_provider_credentials;
    }

    public async Gee.ArrayList<HolderLinux.AiProviderSettingState> list_ai_provider_settings() throws Error {
        if (fail_list_ai_provider_settings) {
            throw new IOError.FAILED("list provider settings failed");
        }
        list_ai_provider_settings_calls++;
        return ai_provider_settings;
    }

    public async void upsert_ai_provider_credential(string provider, string api_key) throws Error {
        if (fail_upsert_ai_provider_credential) {
            throw new IOError.FAILED("save provider credential failed");
        }
        upsert_ai_provider_credential_calls++;
        last_provider_id = provider;
        last_provider_api_key = api_key;
    }

    public async void delete_ai_provider_credential(string provider) throws Error {
        if (fail_delete_ai_provider_credential) {
            throw new IOError.FAILED("delete provider credential failed");
        }
        delete_ai_provider_credential_calls++;
        last_provider_id = provider;
    }

    public async void set_ai_provider_enabled(string provider, bool enabled) throws Error {
        if (fail_set_ai_provider_enabled) {
            throw new IOError.FAILED("set provider enabled failed");
        }
        set_ai_provider_enabled_calls++;
        last_provider_id = provider;
        last_provider_enabled = enabled;
    }

    public async Gee.ArrayList<HolderLinux.AiNudge> list_ai_nudges(string project_id,
                                                                   string? card_id = null) throws Error {
        var answer = ai_nudges;
        if (list_ai_nudges_hook != null) {
            ((!) list_ai_nudges_hook)();
        }
        if (fail_list_ai_nudges) {
            throw new IOError.FAILED("list nudges failed");
        }
        list_ai_nudges_calls++;
        last_nudge_project_id = project_id;
        last_nudge_card_id = card_id;
        return answer;
    }

    public async void dismiss_ai_nudge(string nudge_id) throws Error {
        if (fail_dismiss_ai_nudge) {
            throw new IOError.FAILED("dismiss nudge failed");
        }
        dismiss_ai_nudge_calls++;
        last_dismissed_nudge_id = nudge_id;
    }

    public async HolderLinux.NudgeEvaluationResult evaluate_nudge_candidate(string kind,
                                                                            string project_id,
                                                                            string? card_id,
                                                                            int64 created_at,
                                                                            Json.Object facts,
                                                                            string? basis_fingerprint = null,
                                                                            string? basis_commit = null) throws Error {
        if (fail_evaluate_nudge_candidate) {
            throw new IOError.FAILED("evaluate nudge failed");
        }
        evaluate_nudge_candidate_calls++;
        last_nudge_kind = kind;
        last_nudge_project_id = project_id;
        last_nudge_card_id = card_id;
        last_nudge_created_at = created_at;
        last_nudge_facts = facts;
        last_nudge_basis_fingerprint = basis_fingerprint;
        last_nudge_basis_commit = basis_commit;
        if (next_nudge_result != null) {
            return (!) next_nudge_result;
        }
        return new HolderLinux.NudgeEvaluationResult(kind, false, false, "fake_not_implemented");
    }

    public virtual async void set_project_git_remote(string project_id,
                                             string? git_remote_url) throws Error {
        if (fail_set_project_git_remote) {
            throw new IOError.FAILED("set project git remote failed");
        }
        set_project_git_remote_calls++;
        last_git_project_id = project_id;
        last_git_remote_url = git_remote_url;
        project_git_remote_url = git_remote_url;
    }

    public virtual async HolderLinux.GitTestRemoteResult test_project_git_remote(string project_id,
                                                                         string? remote_url = null) throws Error {
        if (fail_test_project_git_remote) {
            throw new IOError.FAILED("test project git remote failed");
        }
        test_project_git_remote_calls++;
        last_git_project_id = project_id;
        last_git_remote_url = remote_url;
        return new HolderLinux.GitTestRemoteResult(project_id,
                                                   remote_url ?? "",
                                                   test_project_git_remote_status,
                                                   test_project_git_remote_has_head,
                                                   test_project_git_remote_error,
                                                   test_project_git_remote_trusted_elsewhere,
                                                   test_project_git_remote_server_key);
    }

    public virtual async HolderLinux.GitSyncResult sync_project_git(string project_id,
                                                        string branch = "") throws Error {
        sync_project_git_calls++;
        last_git_project_id = project_id;
        last_git_branch = branch;
        if (fail_sync_project_git) {
            throw new IOError.FAILED("sync project git failed");
        }
        return new HolderLinux.GitSyncResult(
            new HolderLinux.GitPullPhase(true, "succeeded", 0, 0, ""), true,
            new HolderLinux.GitPushResult(project_id, "", "", "pushed", 0, 0, "", "", "")
        );
    }

    public virtual async HolderLinux.GitPushResult push_project_git(string project_id,
                                                            string branch = "",
                                                            bool set_upstream = true) throws Error {
        if (fail_push_project_git) {
            throw new IOError.FAILED("push project git failed");
        }
        push_project_git_calls++;
        last_git_project_id = project_id;
        last_git_branch = branch;
        last_git_set_upstream = set_upstream;
        return new HolderLinux.GitPushResult(project_id,
                                             "",
                                             branch,
                                             "pushed",
                                             0,
                                             0,
                                             "",
                                             "",
                                             "");
    }

    public virtual async void run_ai_stream(string prompt,
                                            string? project_id,
                                            string? thread_id,
                                            string? context_card_id,
                                            string? context_card_title,
                                            string? context_card_body,
                                            HolderLinux.AiRunEventHandler on_event,
                                            string? runner_id = null,
                                            string? model = null,
                                            bool draft_cards = false,
                                            string? edit_revision = null,
                                            string? connections_revision = null,
                                            string? plan_revision = null) throws Error {}

    public async string create_card(string project_id,
                                    string title,
                                    string content,
                                    string? parent_card_id = null,
                                    bool written_by_ai = false) throws Error {
        if (fail_create_card) {
            throw new IOError.FAILED("create card failed");
        }
        create_card_calls++;
        last_created_project_id = project_id;
        last_created_title = title;
        last_created_content = content;
        last_created_by_ai = written_by_ai;
        last_created_parent_card_id = parent_card_id;
        if (slow_create_card) {
            var loop = new MainLoop();
            Timeout.add(200, () => {
                loop.quit();
                return Source.REMOVE;
            });
            loop.run();
        }
        if (hold_create_card) {
            release_create_card = create_card.callback;
            yield;
        }
        return "c-created";
    }
    public bool hold_create_card = false;
    public SourceFunc? release_create_card = null;

    // What update_card answers with instead of the text it was sent, as after a merge.
    public string? returned_content = null;
    public string last_base_revision = "";
    // The title of a card saved without one.
    public string kept_title = "Card 1";
    public bool last_title_was_sent = false;
    // The text get_card returns, when another app changed it.
    public string? content_elsewhere = null;
    public bool written_by_ai = false;
    public bool clash_next_update = false;
    public int keep_both_calls = 0;
    public int keep_both_clashes = 0;
    public bool fail_keep_both = false;
    public string last_replaced_revision = "";
    public string last_kept_content = "";
    public int merge_text_calls = 0;
    // Answers merge_text; without it, every merge clashes.
    public MergeTextHook? merge_hook = null;

    private HolderLinux.CardDetail saved_card(string project_id, string card_id, string? title, string content,
                                              int64 updated_at, string revision) {
        var card = new HolderLinux.CardDetail(card_id, project_id, title ?? kept_title, content, updated_at);
        card.revision = revision;
        return card;
    }

    public async HolderLinux.KeptCardVersions keep_both_card_versions(string project_id,
                                                                      string card_id,
                                                                      string replaced_revision,
                                                                      string? title,
                                                                      string content) throws Error {
        keep_both_calls++;
        last_replaced_revision = replaced_revision;
        if (fail_keep_both) {
            throw new IOError.FAILED("keep both failed");
        }
        if (keep_both_clashes > 0) {
            keep_both_clashes--;
            throw new HolderLinux.ApiError.CONFLICT("changed again");
        }
        last_kept_content = content;
        last_title_was_sent = title != null;
        return new HolderLinux.KeptCardVersions(
            saved_card(project_id, card_id, title, content, 30, "kept-%d".printf(keep_both_calls)), "c-copy");
    }

    public string last_moved_to = "";
    public int people_left_behind = 0;
    public string? move_to_project_problem = null;

    public async HolderLinux.CardsMoved move_card_to_project(string project_id,
                                                             string card_id,
                                                             string target_project_id) throws Error {
        if (move_to_project_problem != null) throw new HolderLinux.ApiError.CONFLICT((!) move_to_project_problem);
        saved_changes += "to_project ";
        last_moved_to = "%s/%s to %s".printf(project_id, card_id, target_project_id);
        return new HolderLinux.CardsMoved("moved-" + card_id, 1, people_left_behind, 0);
    }

    public async string? merge_text(string base_text, string mine, string theirs) throws Error {
        merge_text_calls++;
        return merge_hook == null ? null : ((!) merge_hook)(base_text, mine, theirs);
    }

    public async HolderLinux.CardDetail update_card(string project_id,
                                                    string card_id,
                                                    string? title,
                                                    string content,
                                                    int64 updated_at,
                                                    string base_revision) throws Error {
        if (fail_update_card) {
            throw new IOError.FAILED("update failed");
        }
        update_card_calls++;
        last_updated_card_id = card_id;
        last_title_was_sent = title != null;
        last_updated_title = title ?? kept_title;
        last_updated_content = content;
        last_updated_at = updated_at;
        last_base_revision = base_revision;
        if (update_card_before_complete_hook != null) {
            ((!) update_card_before_complete_hook)(card_id);
            Idle.add(() => {
                update_card.callback();
                return Source.REMOVE;
            });
            yield;
            if (fail_update_card_after_hook) {
                throw new IOError.FAILED("update failed");
            }
        }
        if (clash_next_update) {
            clash_next_update = false;
            throw new HolderLinux.ApiError.CONFLICT("changed elsewhere");
        }
        var saved = returned_content ?? content;
        returned_content = null;
        return saved_card(project_id, card_id, title, saved, updated_at,
                          "saved-%d".printf(update_card_calls));
    }

    public async void update_card_position(string project_id,
                                           string card_id,
                                           string? parent_card_id,
                                           double sort_key,
                                           int64 updated_at) throws Error {
        if (fail_update_card_position) {
            throw new IOError.FAILED("update position failed");
        }
        update_card_position_calls++;
        last_move_card_id = card_id;
        last_move_parent_card_id = parent_card_id;
        last_move_sort_key = sort_key;
        last_move_updated_at = updated_at;
    }

    public int card_children = 0;
    public bool fail_count_children = false;

    public async int count_card_children(string project_id, string card_id) throws Error {
        if (fail_count_children) throw new IOError.FAILED("count failed");
        last_card_project_id = project_id;
        last_updated_card_id = card_id;
        return card_children;
    }

    public async void delete_card(string project_id, string card_id, bool trash_subtree = false) throws Error {
        if (fail_delete_card) {
            throw new IOError.FAILED("delete card failed");
        }
        delete_card_calls++;
        saved_changes += "trash ";
        last_card_project_id = project_id;
        last_updated_card_id = card_id;
        last_delete_trash_subtree = trash_subtree;
    }

    public async HolderLinux.CardMoveResult move_card(string project_id,
                                                       string card_id,
                                                       string intent,
                                                       string? target_card_id = null,
                                                       string? parent_card_id = null) throws Error {
        if (hold_next_move) {
            hold_next_move = false;
            finish_held_move = move_card.callback;
            yield;
            finish_held_move = null;
        }
        if (fail_update_card_position) {
            throw new IOError.FAILED("move by intent failed");
        }
        update_card_position_calls++;
        last_card_project_id = project_id;
        saved_changes += intent + " ";
        last_move_intent = intent;
        last_move_target_card_id = target_card_id;
        last_move_card_id = card_id;
        last_move_parent_card_id = parent_card_id;
        return new HolderLinux.CardMoveResult(card_id, parent_card_id, 0.0);
    }

    public async HolderLinux.ProjectCalendar get_project_calendar(string project_id,
                                                                  int64 from_epoch,
                                                                  int64 to_epoch) throws Error {
        get_project_calendar_calls++;
        last_calendar_project_id = project_id;
        last_calendar_from = from_epoch;
        last_calendar_to = to_epoch;
        if (stall_next_project_calendar) {
            stall_next_project_calendar = false;
            stalled_project_calendar = get_project_calendar.callback;
            yield;
        }
        if (fail_get_project_calendar) {
            throw new IOError.FAILED("calendar down");
        }
        return new HolderLinux.ProjectCalendar(
            project_id,
            from_epoch,
            to_epoch,
            milestones.to_array(),
            calendar_created_cards.to_array(),
            calendar_updated_cards.to_array()
        );
    }

    public async Gee.ArrayList<HolderLinux.Milestone> list_card_milestones(string project_id,
                                                                           string card_id) throws Error {
        return new Gee.ArrayList<HolderLinux.Milestone>.wrap(milestones.to_array());
    }

    public async HolderLinux.Milestone add_card_milestone(string project_id,
                                                          string card_id,
                                                          int64 start_at,
                                                          int64? end_at,
                                                          bool all_day,
                                                          string? kind,
                                                          string? description) throws Error {
        add_card_milestone_calls++;
        var milestone = new HolderLinux.Milestone(
            "m-created", card_id, start_at, end_at, all_day, kind, description, 1, 1, "Card"
        );
        milestones.add(milestone);
        return milestone;
    }

    public async HolderLinux.Milestone update_card_milestone(HolderLinux.Milestone milestone,
                                                             int64 start_at,
                                                             int64? end_at,
                                                             bool all_day,
                                                             string? kind,
                                                             string? description) throws Error {
        var card_id = milestone.card_id;
        var milestone_id = milestone.milestone_id;
        update_card_milestone_calls++;
        last_milestone_card_id = card_id;
        last_milestone_id = milestone_id;
        last_milestone_start_at = start_at;
        last_milestone_end_at = end_at;
        last_milestone_all_day = all_day;
        last_milestone_kind = kind;
        last_milestone_description = description;
        for (var i = 0; i < milestones.size; i++) {
            var existing = milestones[i];
            if (existing.card_id != card_id || existing.milestone_id != milestone_id) continue;
            var updated = new HolderLinux.Milestone(
                milestone_id,
                card_id,
                start_at,
                end_at,
                all_day,
                kind,
                description,
                existing.created_at,
                existing.updated_at + 1,
                existing.card_title
            );
            milestones[i] = updated;
            return updated;
        }
        throw new IOError.NOT_FOUND("milestone not found");
    }

    public async void remove_card_milestone(string project_id,
                                            string card_id,
                                            string milestone_id) throws Error {
        remove_card_milestone_calls++;
        if (fail_remove_card_milestone) {
            throw new IOError.FAILED("remove down");
        }
        for (var i = 0; i < milestones.size; i++) {
            if (milestones[i].card_id == card_id && milestones[i].milestone_id == milestone_id) {
                milestones.remove_at(i);
                return;
            }
        }
    }
}

// MainControllerFakeApi with suggestions: what suggest_card_connections answers, and the calls
// that accept them.
public class SuggestionFakeApi : MainControllerFakeApi, HolderLinux.ICardSuggestionApi, HolderLinux.ICardTagApi {
    public HolderLinux.CardSuggestions suggestions = new HolderLinux.CardSuggestions();
    public Gee.HashMap<string, Gee.ArrayList<string>> paths = new Gee.HashMap<string, Gee.ArrayList<string>>();
    public bool fail_suggestions = false;
    public bool fail_link = false;
    public int suggest_calls = 0;
    public string? last_language = null;
    public Gee.ArrayList<string> linked = new Gee.ArrayList<string>();
    // How many answers stop early, with nothing found, before a complete one.
    public int incomplete_answers = 0;

    construct {
        suggestions.complete = true;
    }

    public async HolderLinux.CardSuggestions suggest_card_connections(string project_id,
                                                                     string card_id,
                                                                     string? language,
                                                                     int limit = 10) throws Error {
        suggest_calls++;
        last_language = language;
        if (fail_suggestions) {
            throw new IOError.FAILED("suggestions failed");
        }
        if (incomplete_answers > 0) {
            incomplete_answers--;
            return new HolderLinux.CardSuggestions();
        }
        var given = new HolderLinux.CardSuggestions();
        given.complete = suggestions.complete;
        given.tags.add_all(suggestions.tags.slice(0, int.min(limit, suggestions.tags.size)));
        given.links.add_all(suggestions.links.slice(0, int.min(limit, suggestions.links.size)));
        return given;
    }

    public async void link_card_if_absent(string project_id, string from_card_id, string to_card_id) throws Error {
        if (fail_link) {
            throw new IOError.FAILED("link failed");
        }
        linked.add("%s>%s".printf(from_card_id, to_card_id));
        // As core does: a card already linked to is no longer suggested.
        var kept = new Gee.ArrayList<HolderLinux.SuggestedLink>();
        foreach (var link in suggestions.links) {
            if (link.card.card_id != to_card_id) {
                kept.add(link);
            }
        }
        suggestions.links = kept;
    }

    // As core does: tags it adds are the ones it can remove.
    public Gee.ArrayList<string> tag_changes = new Gee.ArrayList<string>();
    public bool fail_tags = false;

    public async HolderLinux.CardDetail add_card_tag(string project_id, string card_id, string tag) throws Error {
        yield change_tag("+", project_id, card_id, tag);
        current_card_tags = with_tag(current_card_tags, tag);
        removable_card_tags = with_tag(removable_card_tags, tag);
        return yield get_card(project_id, card_id);
    }

    public async HolderLinux.CardDetail remove_card_tag(string project_id, string card_id, string tag) throws Error {
        yield change_tag("-", project_id, card_id, tag);
        current_card_tags = without(current_card_tags, tag);
        removable_card_tags = without(removable_card_tags, tag);
        return yield get_card(project_id, card_id);
    }

    private async void change_tag(string change, string project_id, string card_id, string tag) throws Error {
        Idle.add(change_tag.callback);
        yield;
        if (fail_tags) {
            throw new IOError.FAILED("tags failed");
        }
        tag_changes.add("%s%s/%s/%s".printf(change, project_id, card_id, tag));
    }

    private static string[] with_tag(string[] tags, string tag) {
        var more = tags;
        more += tag;
        return more;
    }

    private static string[] without(string[] tags, string tag) {
        string[] kept = {};
        foreach (var each in tags) {
            if (each != tag) {
                kept += each;
            }
        }
        return kept;
    }

    // Cards gone since they were suggested, as if trashed.
    public Gee.HashSet<string> missing = new Gee.HashSet<string>();

    public async Gee.ArrayList<string> card_path_titles(string project_id, string card_id) throws Error {
        if (missing.contains(card_id)) {
            throw new IOError.NOT_FOUND("card not found");
        }
        return paths.has_key(card_id) ? paths[card_id] : new Gee.ArrayList<string>();
    }
}

public class MainControllerFakeApiFactory : Object, HolderLinux.IApiFactory {
    private HolderLinux.IHolderApi api;
    private MainControllerFakeApi? fake_api;

    public MainControllerFakeApiFactory(HolderLinux.IHolderApi api, MainControllerFakeApi? fake_api = null) {
        this.api = api;
        this.fake_api = fake_api;
    }

    public HolderLinux.IHolderApi create(string base_url, string auth_token) {
        if (fake_api != null) {
            fake_api.factory_create_calls++;
        }
        return api;
    }
}

public class FakeServerDiscovery : Object, HolderLinux.IServerDiscovery {
    public HolderLinux.ServerInfo info;
    public bool should_fail = false;
    public string fail_message = "discovery failed";

    public FakeServerDiscovery() {
        info = new HolderLinux.ServerInfo(1, "127.0.0.1", 8080, 1, "0.1", "0.1", "token");
    }

    public HolderLinux.ServerInfo discover_server() throws Error {
        if (should_fail) {
            throw new IOError.FAILED(fail_message);
        }
        return info;
    }

    public string holder_info_path() {
        return "/tmp/holder.json";
    }
}

}
