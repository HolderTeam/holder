using GLib;

namespace HolderLinuxTests {

public class AiRunFakeApi : Object, HolderLinux.IHolderApi, HolderLinux.IAiCardDecisionApi {
    public bool draft_requested = false;
    public string emitted_delta = "hello";
    public bool lose_reply = false;
    public bool locked = false;
    public string? fallback_reply;
    public Gee.ArrayList<string> decisions = new Gee.ArrayList<string>();

    public string? edit_revision;
    public string? connections_revision;
    public string? plan_revision;
    public bool partial_plan = false;
    public bool plan_unavailable = false;
    public Gee.ArrayList<HolderLinux.CardSummary> candidates = new Gee.ArrayList<HolderLinux.CardSummary>();
    public Gee.HashMap<string, HolderLinux.CardDetail> targets = new Gee.HashMap<string, HolderLinux.CardDetail>();
    public string? edit_id;
    public string edit_status = "updated";
    public HolderLinux.CardDetail? latest_card;

    public async Json.Array decide_ai_plan(string run_id, string body) throws Error {
        assert(run_id == emitted_run_id);
        decisions.add(body);
        if (lose_reply) throw new IOError.FAILED("Lost reply");
        var parser = new Json.Parser();
        parser.load_from_data(body);
        var results = new Json.Array();
        var request = parser.get_root().get_object();
        if (plan_unavailable) throw new HolderLinux.ApiError.HTTP("Check the cards it changed.");
        foreach (var change in request.get_array_member("changes").get_elements()) {
            var row = new Json.Object();
            var op = change.get_object();
            var create = op.get_string_member("kind") == "create";
            var edit = op.get_string_member("kind") == "edit";
            var id = op.get_string_member("source");
            row.set_string_member("card_id", id == "source" ? id : "new-" + id);
            var undo = request.get_string_member("action") == "undo";
            var status = locked ? "locked" : undo ? "undone" : create ? "created" : edit ? "updated" : "added";
            if (partial_plan && results.get_length() > 0)
                status = undo ? "not_attempted" : "locked";
            row.set_string_member("status", status);
            results.add_object_element((owned) row);
        }
        return results;
    }

    public async Json.Array decide_ai_connections(string run_id, string body) throws Error {
        assert(run_id == emitted_run_id);
        decisions.add(body);
        if (lose_reply) throw new IOError.FAILED("Connection lost");
        var parser = new Json.Parser();
        parser.load_from_data(body);
        var request = parser.get_root().get_object();
        var results = new Json.Array();
        foreach (var addition in request.get_array_member("additions").get_elements()) {
            var row = new Json.Object();
            row.set_string_member("card_id", request.get_string_member("card_id"));
            row.set_string_member("status", edit_status);
            results.add_object_element((owned) row);
        }
        return results;
    }

    public async Json.Array decide_ai_edit(string run_id, string body) throws Error {
        assert(run_id == emitted_run_id);
        decisions.add(body);
        if (lose_reply) throw new IOError.FAILED("Connection lost");
        var results = new Json.Array();
        var row = new Json.Object();
        row.set_string_member("card_id", (!) edit_id);
        row.set_string_member("status", edit_status);
        results.add_object_element((owned) row);
        return results;
    }

    public async Json.Array decide_ai_cards(string run_id, string body) throws Error {
        assert(run_id == emitted_run_id);
        decisions.add(body);
        if (lose_reply) throw new IOError.FAILED("Connection lost");
        var parser = new Json.Parser();
        parser.load_from_data(body);
        var request = parser.get_root().get_object();
        bool undo = request.get_string_member("action") == "undo";
        var results = new Json.Array();
        foreach (var draft in request.get_array_member("cards").get_elements()) {
            var row = new Json.Object();
            row.set_string_member("card_id", "id-%u".printf(results.get_length()));
            row.set_string_member("status", locked ? "not_created" : undo ? "undone" : "created");
            results.add_object_element((owned) row);
        }
        return results;
    }

    public int run_calls = 0;
    public string? last_thread_id = null;
    public string? last_run_runner_id = null;
    public string? last_run_model = null;
    public int start_pull_calls = 0;
    public string last_pull_model = "";
    public string? last_capabilities_runner_id = "unset";
    public bool fail_capabilities = false;
    public bool fail_status = false;
    public bool fail_pull = false;
    public bool fail_stream = false;
    public bool stream_locked = false;
    public bool emit_lock_progress = false;
    public Json.Object? lock_failure = null;
    public bool slow_stream = false;
    public SourceFunc? between_chunks = null;
    public bool emit_progress = false;
    public bool emit_progress_empty = false;
    public bool emit_fallback = false;
    public bool emit_fallback_empty = false;
    public string failed_error = "bad prompt";
    public bool omit_terminal = false;
    public bool emit_failed = false;
    public bool emit_failed_empty = false;
    public bool done_without_model = false;
    public bool emit_chunk_missing_delta = false;
    public bool emit_router_result = false;
    public string emitted_run_id = "run-1";
    public string emitted_provider = "";
    public string emitted_model = "phi4";
    public string emitted_router_model = "";
    public bool pull_returns_empty_job_id = false;
    public int64 status_active_pull_jobs = 0;
    public bool fail_export_recovery_token = false;
    public string export_recovery_token_payload = "{\"token\":\"fake\"}";
    public Gee.ArrayList<HolderLinux.AiRunnerInfo> runners = new Gee.ArrayList<HolderLinux.AiRunnerInfo>();

    public async void health_check() throws Error {}
    public async HolderLinux.HealthInfo get_health_info() throws Error {
        return new HolderLinux.HealthInfo(true, 1000, "0.1", "test", 1);
    }
    public async Gee.ArrayList<HolderLinux.Project> list_projects() throws Error {
        return new Gee.ArrayList<HolderLinux.Project>();
    }
    public async string create_project(string name, string privacy_mode = "encrypted_git") throws Error {
        return "p1";
    }
    public async string generate_password() throws Error {
        return "six words";
    }
    public async HolderLinux.ProjectRecoveryTokenExport export_project_recovery_token(
        string project_id,
        string pin,
        string purpose
    ) throws Error {
        if (fail_export_recovery_token) {
            throw new IOError.FAILED("export failed");
        }
        return new HolderLinux.ProjectRecoveryTokenExport(project_id, "key-1", export_recovery_token_payload);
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
        return new HolderLinux.RecoveryTokenImportResult(
            "p1",
            false,
            false,
            false,
            "",
            "not_attempted",
            ""
        );
    }
    public async Gee.ArrayList<HolderLinux.CardSummary> list_cards(string project_id,
                                                                    string view = "tree",
                                                                    string? parent_card_id = null,
                                                                    int limit = 0) throws Error {
        return candidates;
    }
    public async HolderLinux.CardContextData get_card_context(string project_id,
                                                              string? parent_card_id = null) throws Error {
        return new HolderLinux.CardContextData(
            new HolderLinux.CardContextProject(project_id, "Project"),
            parent_card_id,
            new Gee.ArrayList<HolderLinux.CardContextBreadcrumb>(),
            new Gee.ArrayList<HolderLinux.CardContextCard>()
        );
    }
    public async HolderLinux.CardDetail get_card(string project_id, string card_id) throws Error {
        if (targets.has_key(card_id)) return targets[card_id];
        if (latest_card != null) return (!) latest_card;
        return new HolderLinux.CardDetail(card_id, "p1", "T", "C", 1);
    }
    public async Gee.ArrayList<HolderLinux.TagCount> list_project_tags(string project_id) throws Error {
        return new Gee.ArrayList<HolderLinux.TagCount>();
    }
    public async Gee.ArrayList<HolderLinux.CardSummary> list_cards_with_tag(string project_id,
                                                                            string tag) throws Error {
        return new Gee.ArrayList<HolderLinux.CardSummary>();
    }
    public async Gee.ArrayList<HolderLinux.CardLink> list_card_links(string project_id, string card_id) throws Error {
        return new Gee.ArrayList<HolderLinux.CardLink>();
    }
    public async Gee.ArrayList<HolderLinux.LinkKindLabels> list_link_kinds() throws Error {
        var kinds = new Gee.ArrayList<HolderLinux.LinkKindLabels>();
        kinds.add(new HolderLinux.LinkKindLabels("ref", "References", "Referenced by"));
        kinds.add(new HolderLinux.LinkKindLabels("depends_on", "Depends on", "Required by"));
        return kinds;
    }

    public async Gee.ArrayList<HolderLinux.CardLink> list_card_backlinks(string project_id, string card_id) throws Error {
        return new Gee.ArrayList<HolderLinux.CardLink>();
    }
    public async Gee.ArrayList<HolderLinux.ProjectResource> list_resources(string project_id) throws Error {
        return new Gee.ArrayList<HolderLinux.ProjectResource>();
    }
    public async Gee.ArrayList<HolderLinux.TrashItem> list_trash_items(string project_id,
                                                                        string type = "all") throws Error {
        return new Gee.ArrayList<HolderLinux.TrashItem>();
    }
    public async void empty_trash(string project_id, string type = "all") throws Error {}
    public async void restore_trash_item(string project_id, string item_type, string item_id) throws Error {}
    public async void hard_delete_trash_item(string item_type, string item_id) throws Error {}
    public async string create_resource(string project_id,
                                        string kind,
                                        string uri,
                                        string label,
                                        string? desc = null,
                                        Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        return "r1";
    }
    public async void update_resource(string project_id,
                                      string resource_id,
                                      string? kind,
                                      string? uri,
                                      string? label,
                                      string? desc,
                                      int64? updated_at,
                                      Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {}
    public async void delete_resource(string project_id, string resource_id) throws Error {}
    public async HolderLinux.CardLink create_card_link(string project_id,
                                                       string from_card_id,
                                                       string to_card_id,
                                                       string kind = "ref",
                                                       string? label = null,
                                                       string to_type = "card") throws Error {
        return new HolderLinux.CardLink(from_card_id, to_card_id, to_type, kind, label, 0);
    }
    public async void delete_card_link(string project_id,
                                       string from_card_id,
                                       string to_card_id,
                                       string kind,
                                       string to_type = "card",
                                       string? target_project_id = null) throws Error {}
    public async Gee.ArrayList<HolderLinux.SearchCardResult> search_cards(string project_id,
                                                                           string query_text,
                                                                           int limit = 30) throws Error {
        return new Gee.ArrayList<HolderLinux.SearchCardResult>();
    }
    public async HolderLinux.AiCapabilitiesInfo get_ai_capabilities(string? runner_id = null) throws Error {
        last_capabilities_runner_id = runner_id;
        if (fail_capabilities) {
            throw new IOError.FAILED("capabilities failed");
        }
        return new HolderLinux.AiCapabilitiesInfo(
            true, "", 1, "1.0", "user", new Gee.ArrayList<string>(), new Gee.ArrayList<string>()
        );
    }
    public async HolderLinux.AiStatusInfo get_ai_status() throws Error {
        if (fail_status) {
            throw new IOError.FAILED("status failed");
        }
        return new HolderLinux.AiStatusInfo(
            1,
            true,
            "",
            0,
            status_active_pull_jobs,
            0,
            new Gee.ArrayList<HolderLinux.AiRunnerPullInfo>()
        );
    }
    public async string start_ai_runner_pull(string model_tag, string? runner_id = null) throws Error {
        if (fail_pull) {
            throw new IOError.FAILED("pull failed");
        }
        start_pull_calls++;
        last_pull_model = model_tag;
        if (pull_returns_empty_job_id) {
            return "";
        }
        return "job-1";
    }
    public async Gee.ArrayList<HolderLinux.AiRunnerInfo> list_ai_runners() throws Error {
        return runners;
    }
    public async HolderLinux.AiRunnerInfo create_ai_runner(string name,
                                                           string base_url,
                                                           bool enabled = true) throws Error {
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
    public async void delete_ai_runner(string runner_id) throws Error {}
    public async Gee.ArrayList<HolderLinux.AiThreadSummary> list_ai_threads(string project_id) throws Error {
        return new Gee.ArrayList<HolderLinux.AiThreadSummary>();
    }
    public async Gee.ArrayList<HolderLinux.AiMessage> list_ai_messages(string thread_id) throws Error {
        return new Gee.ArrayList<HolderLinux.AiMessage>();
    }
    public async string create_ai_thread(string project_id, string title) throws Error {
        return "t-created";
    }
    public async Gee.ArrayList<HolderLinux.AiCatalogProvider> list_ai_provider_catalog() throws Error {
        return new Gee.ArrayList<HolderLinux.AiCatalogProvider>();
    }
    public async Gee.ArrayList<HolderLinux.AiRuntimeProvider> list_ai_runtime_providers() throws Error {
        return new Gee.ArrayList<HolderLinux.AiRuntimeProvider>();
    }
    public async HolderLinux.AiLocalModelConfigInfo get_ai_local_model_config() throws Error {
        return new HolderLinux.AiLocalModelConfigInfo(null, null, null, 0);
    }

    public async HolderLinux.AiLocalModelConfigInfo set_ai_local_model_config(string? fast_model,
                                                                              string? strong_model,
                                                                              string? deep_model) throws Error {
        return new HolderLinux.AiLocalModelConfigInfo(fast_model, strong_model, deep_model, 0);
    }
    public async Gee.ArrayList<HolderLinux.AiProviderCredentialState> list_ai_provider_credentials() throws Error {
        return new Gee.ArrayList<HolderLinux.AiProviderCredentialState>();
    }
    public async Gee.ArrayList<HolderLinux.AiProviderSettingState> list_ai_provider_settings() throws Error {
        return new Gee.ArrayList<HolderLinux.AiProviderSettingState>();
    }
    public async void upsert_ai_provider_credential(string provider, string api_key) throws Error {}
    public async void delete_ai_provider_credential(string provider) throws Error {}
    public async void set_ai_provider_enabled(string provider, bool enabled) throws Error {}
    public async Gee.ArrayList<HolderLinux.AiNudge> list_ai_nudges(string project_id,
                                                                   string? card_id = null) throws Error {
        return new Gee.ArrayList<HolderLinux.AiNudge>();
    }
    public async void dismiss_ai_nudge(string nudge_id) throws Error {}
    public async HolderLinux.NudgeEvaluationResult evaluate_nudge_candidate(string kind,
                                                                            string project_id,
                                                                            string? card_id,
                                                                            int64 created_at,
                                                                            Json.Object facts,
                                                                            string? basis_fingerprint = null,
                                                                            string? basis_commit = null) throws Error {
        return new HolderLinux.NudgeEvaluationResult(kind, false, false, "fake_not_implemented");
    }
    public async Gee.ArrayList<HolderLinux.GitProviderCatalogEntry> list_git_provider_catalog() throws Error {
        return new Gee.ArrayList<HolderLinux.GitProviderCatalogEntry>();
    }
    public async void set_project_git_remote(string project_id,
                                             string? git_remote_url) throws Error {}
    public async HolderLinux.GitTestRemoteResult test_project_git_remote(string project_id,
                                                                         string? remote_url = null) throws Error {
        return new HolderLinux.GitTestRemoteResult(project_id,
                                                   remote_url ?? "",
                                                   "reachable",
                                                   true,
                                                   "");
    }
    public async HolderLinux.GitSyncResult sync_project_git(string project_id,
                                                        string branch = "") throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }

    public async HolderLinux.GitPushResult push_project_git(string project_id,
                                                            string branch = "",
                                                            bool set_upstream = true) throws Error {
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
    public async void run_ai_stream(string prompt,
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
                                    string? plan_revision = null) throws Error {
        if (fail_stream) {
            throw new IOError.FAILED("stream failed");
        }
        run_calls++;
        draft_requested = draft_cards;
        this.edit_revision = edit_revision;
        this.connections_revision = connections_revision;
        this.plan_revision = plan_revision;
        edit_id = context_card_id;
        last_thread_id = thread_id;
        last_run_runner_id = runner_id;
        last_run_model = model;

        if (slow_stream) {
            var loop = new MainLoop();
            Timeout.add(80, () => {
                loop.quit();
                return Source.REMOVE;
            });
            loop.run();
        }

        if (stream_locked) throw new HolderLinux.ApiError.REPOSITORY_LOCKED("Git has locked this project.");
        if (emit_lock_progress) {
            var waiting = new Json.Object();
            waiting.set_string_member("error_code", "repository_locked");
            waiting.set_boolean_member("question_saved", true);
            on_event("progress", waiting);
        }
        if (lock_failure != null) {
            on_event("failed", (!) lock_failure);
            throw new HolderLinux.ApiError.REPOSITORY_LOCKED("Git has locked this project.");
        }
        var chunk_obj = new Json.Object();
        chunk_obj.set_string_member("run_id", emitted_run_id);
        if (emitted_provider.length > 0) {
            chunk_obj.set_string_member("provider", emitted_provider);
        }
        if (emitted_model.length > 0) {
            chunk_obj.set_string_member("model", emitted_model);
        }
        if (emitted_provider.length == 0 && runner_id != null && runner_id.length > 0) {
            chunk_obj.set_string_member("runner_id", runner_id);
        }
        if (!emit_chunk_missing_delta) {
            chunk_obj.set_string_member("delta", emitted_delta);
        }
        on_event("chunk", chunk_obj);

        if (between_chunks != null) {
            between_chunks();
            on_event("chunk", chunk_obj);
        }

        if (emit_progress) {
            var progress_obj = new Json.Object();
            progress_obj.set_string_member("run_id", emitted_run_id);
            progress_obj.set_string_member("message", "working");
            if (emitted_provider.length > 0) {
                progress_obj.set_string_member("provider", emitted_provider);
            }
            if (emitted_model.length > 0) {
                progress_obj.set_string_member("model", emitted_model);
            }
            on_event("progress", progress_obj);
        }
        if (emit_progress_empty) {
            on_event("progress", new Json.Object());
        }
        if (emit_router_result) {
            var router_obj = new Json.Object();
            router_obj.set_string_member("run_id", emitted_run_id);
            if (emitted_router_model.length > 0) {
                router_obj.set_string_member("router_model", emitted_router_model);
            }
            on_event("router_result", router_obj);
        }
        if (emit_fallback) {
            var fallback_obj = new Json.Object();
            fallback_obj.set_string_member("run_id", emitted_run_id);
            if (emitted_provider.length > 0) {
                fallback_obj.set_string_member("provider", emitted_provider);
            }
            if (emitted_model.length > 0) {
                fallback_obj.set_string_member("model", emitted_model);
            }
            fallback_obj.set_string_member("error", "rate limit");
            on_event("fallback", fallback_obj);
            if (fallback_reply != null) {
                chunk_obj.set_string_member("delta", (!) fallback_reply);
                on_event("chunk", chunk_obj);
            }
        }
        if (emit_fallback_empty) {
            on_event("fallback", new Json.Object());
        }
        if (emit_failed) {
            var failed_obj = new Json.Object();
            failed_obj.set_string_member("error", failed_error);
            on_event("failed", failed_obj);
        }
        if (emit_failed_empty) {
            on_event("failed", new Json.Object());
        }

        if (omit_terminal || emit_failed || emit_failed_empty) {
            return;
        }

        var done_obj = new Json.Object();
        done_obj.set_string_member("run_id", emitted_run_id);
        if (emitted_provider.length > 0) {
            done_obj.set_string_member("provider", emitted_provider);
        }
        if (!done_without_model && emitted_model.length > 0) {
            done_obj.set_string_member("model", emitted_model);
        }
        on_event("done", done_obj);
    }
    public async string create_card(string project_id,
                                    string title,
                                    string content,
                                    string? parent_card_id = null) throws Error {
        return "c1";
    }
    public async HolderLinux.CardDetail update_card(string project_id,
                                                    string card_id,
                                                    string? title,
                                                    string content,
                                                    int64 updated_at,
                                                    string base_revision) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
    public async HolderLinux.KeptCardVersions keep_both_card_versions(string project_id,
                                                                      string card_id,
                                                                      string replaced_revision,
                                                                      string? title,
                                                                      string content) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
    public async HolderLinux.CardsMoved move_card_to_project(string project_id,
                                                             string card_id,
                                                             string target_project_id) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
    public async string? merge_text(string base_text, string mine, string theirs) throws Error {
        throw new IOError.NOT_SUPPORTED("unused");
    }
    public async void update_card_position(string project_id,
                                           string card_id,
                                           string? parent_card_id,
                                           double sort_key,
                                           int64 updated_at) throws Error {}
    public async int count_card_children(string project_id, string card_id) throws Error { return 0; }
    public async void delete_card(string project_id, string card_id, bool trash_subtree = false) throws Error {}
    public async HolderLinux.CardMoveResult move_card(string project_id,
                                                       string card_id,
                                                       string intent,
                                                       string? target_card_id = null,
                                                       string? parent_card_id = null) throws Error {
        return new HolderLinux.CardMoveResult(card_id, parent_card_id, 0.0);
    }
}

public class AiRunFakeContext : Object, HolderLinux.IAiRunContext {
    public bool unsaved = false;
    public bool has_unsaved_editor_changes() { return unsaved; }
    public bool is_editor_save_in_flight() { return false; }
    public async void refresh_ai_cards(string project_id, string? edited_id = null) {}
    public Gee.ArrayList<string> copied = new Gee.ArrayList<string>();
    public async void create_card_from_reply(string title, string content, string message_id, string source) {
        copied.add("%s|%s|%s|%s".printf(title, content, message_id, source));
    }
    public HolderLinux.IHolderApi? api;
    public HolderLinux.Project? project;
    public HolderLinux.CardDetail? card;
    public HolderLinux.AiThreadSummary? thread;
    public int create_thread_calls = 0;
    public int reload_threads_calls = 0;
    public string? selected_thread_id = null;
    public bool fail_create_thread = false;
    public bool thread_locked = false;
    public string create_thread_id = "t-created";
    public Gee.ArrayList<HolderLinux.AiMessage> transcript_messages = new Gee.ArrayList<HolderLinux.AiMessage>();
    public bool fail_list_ai_messages = false;
    public int fail_list_ai_messages_calls_remaining = 0;
    public uint list_ai_messages_delay_ms = 0;
    public int delayed_list_ai_messages_calls_remaining = 0;

    public HolderLinux.IHolderApi? get_api_client() {
        return api;
    }

    public string? selected_project_id() {
        return project != null ? project.project_id : null;
    }

    public HolderLinux.Project? get_current_project() {
        return project;
    }

    public HolderLinux.CardDetail? get_current_card() {
        return card;
    }

    public HolderLinux.AiThreadSummary? get_current_ai_thread() {
        return thread;
    }

    public async Gee.ArrayList<HolderLinux.AiMessage> list_ai_messages(string thread_id) throws Error {
        bool delay_this_call = list_ai_messages_delay_ms > 0
            && delayed_list_ai_messages_calls_remaining > 0;
        if (delay_this_call) {
            delayed_list_ai_messages_calls_remaining--;
            var loop = new MainLoop();
            Timeout.add((uint) list_ai_messages_delay_ms, () => {
                loop.quit();
                return Source.REMOVE;
            });
            loop.run();
        }

        if (fail_list_ai_messages || fail_list_ai_messages_calls_remaining > 0) {
            if (fail_list_ai_messages_calls_remaining > 0) {
                fail_list_ai_messages_calls_remaining--;
            }
            throw new IOError.FAILED("list ai messages failed");
        }
        return transcript_messages;
    }

    public int64 now_epoch_seconds() {
        return 1234;
    }

    public async string create_ai_thread(string title) throws Error {
        if (thread_locked) throw new HolderLinux.ApiError.REPOSITORY_LOCKED("Git has locked this project.");
        if (fail_create_thread) {
            throw new IOError.FAILED("create thread failed");
        }
        create_thread_calls++;
        return create_thread_id;
    }

    public async void reload_ai_threads_for_project(string project_id,
                                                    string? preferred_thread_id = null) {
        reload_threads_calls++;
        if (preferred_thread_id != null && preferred_thread_id.length > 0) {
            select_ai_thread_by_id(preferred_thread_id);
        }
    }

    public bool select_ai_thread_by_id(string thread_id) {
        selected_thread_id = thread_id;
        thread = new HolderLinux.AiThreadSummary(thread_id, "p1", "New thread", 1, 1);
        return true;
    }
}

}
