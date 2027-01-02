namespace HolderLinux {

public class AiRunController : Object {
    private IAiRunContext main_controller;
    private IScheduler scheduler;
    private bool ai_run_in_flight = false;
    // The project whose Git lock is keeping a finished answer from being saved.
    private string locked_answer_project_id = "";
    private bool panel_visible = false;
    private bool settings_visible = false;
    private Gee.HashMap<string, AiCardProposal> proposals = new Gee.HashMap<string, AiCardProposal>();
    private weak IHolderApi? proposal_api;
    internal signal void proposal_changed(AiCardProposal? proposal);
    private uint ai_poll_id = 0;
    private uint transcript_request_serial = 0;
    private string? shown_thread_id = null;
    private const uint AI_POLL_INTERVAL_MS = 2000;
    private string current_run_thread_id = "";
    private string current_run_id = "";
    private string current_run_runner_id = "";
    private string current_run_provider = "";
    private string current_run_model = "";
    private string current_run_router_model = "";
    private int current_run_prompt_chars = 0;
    // What the current run has added to its conversation. The daemon stores a reply only when it is
    // complete, so this is needed to show the conversation again after looking at another one.
    private string current_run_prompt = "";
    private AiTranscript current_run_output = new AiTranscript();
    private string? held_fallback = null;
    private string held_fallback_error = "";
    // A failed run's prompt and output, for a conversation that was still loading when it failed.
    private bool transcript_loading = false;
    private string failed_run_prompt = "";
    private AiTranscript? failed_run_output = null;
    private bool looking_again = false;
    private Gee.ArrayList<AiRunnerInfo> last_rendered_runners = new Gee.ArrayList<AiRunnerInfo>();

    public signal void status_changed(string text);
    public signal void error_reported(string title, string details);
    public signal void toast_requested(string message);
    public signal void activity_requested(string kind,
                                          string message,
                                          string? project_id,
                                          string? card_id,
                                          ActivityDetails? details);
    public signal void render_status_requested(AiCapabilitiesInfo capabilities, AiStatusInfo status);
    public signal void render_status_error_requested(string message);
    public signal void append_output_requested(AiMessageKind kind, string heading, string text);
    public signal void append_output_chunk_requested(string text);
    public signal void replace_output_requested(AiTranscript transcript);
    public signal void clear_prompt_requested();
    public signal void restore_prompt_requested(string prompt);
    public signal void run_locked(string project_id);
    public signal void set_send_enabled_requested(bool enabled);

    public Gee.ArrayList<AiRunnerInfo> get_last_rendered_runners() {
        return last_rendered_runners;
    }

    public AiRunController(IAiRunContext main_controller, IScheduler? scheduler = null) {
        this.main_controller = main_controller;
        this.scheduler = scheduler ?? new MainLoopScheduler();
    }

    public void set_panel_visible(bool visible) {
        panel_visible = visible;
        on_visibility_changed(visible);
    }

    // The Assistant's page in Preferences.
    public void set_settings_visible(bool visible) {
        settings_visible = visible;
        on_visibility_changed(visible);
    }

    private void on_visibility_changed(bool visible) {
        if (visible) look_again.begin();
        else if (!somebody_looks()) stop_ai_polling();
    }

    private bool somebody_looks() {
        return panel_visible || settings_visible;
    }

    // Somebody may have installed or switched on what couldn't be reached before, so it is tried again.
    public async void look_again() {
        yield refresh_status();
        var api = main_controller.get_api_client();
        var retry = api as IAiRunnerRetryApi;
        if (retry == null || looking_again) return;
        looking_again = true;
        var found = false;
        foreach (var runner in last_rendered_runners) {
            if (!runner.enabled || runner.runtime.available) continue;
            try {
                yield ((!) retry).retry_ai_runner(runner.runner_id);
                found = true;
            } catch (Error e) {
                // It stays as it was shown.
                debug("Runner %s could not be tried again: %s", runner.runner_id, e.message);
            }
        }
        looking_again = false;
        if (found && api == main_controller.get_api_client()) yield refresh_status();
    }

    // The window is looked at again, perhaps after installing something.
    public void came_back() {
        if (somebody_looks()) look_again.begin();
    }

    public async void refresh_status() {
        var api = main_controller.get_api_client();
        if (api == null) {
            return;
        }

        try {
            var capabilities = yield api.get_ai_capabilities();
            var status = yield api.get_ai_status();
            last_rendered_runners = yield api.list_ai_runners();
            render_status_requested(capabilities, status);
            update_ai_polling(status.active_pull_jobs > 0);
        } catch (Error e) {
            status_changed("AI status refresh failed");
            error_reported("AI status refresh failed", e.message);
            stop_ai_polling();
        }
    }

    // For selections the app makes itself, which can repeat the thread already shown.
    // Reloading that one could replace a reply that is still arriving.
    public void show_selected_thread() {
        var current_thread = main_controller.get_current_ai_thread();
        if (current_thread != null && current_thread.thread_id == shown_thread_id) {
            return;
        }
        replace_output_requested(new AiTranscript());
        refresh_selected_thread_output.begin();
    }

    public async void refresh_selected_thread_output() {
        var current_thread = main_controller.get_current_ai_thread();
        var request_serial = ++transcript_request_serial;
        shown_thread_id = current_thread != null ? current_thread.thread_id : null;
        proposal_changed(current_proposal());
        if (current_thread == null) {
            transcript_loading = false;
            replace_output_requested(new AiTranscript());
            return;
        }
        transcript_loading = true;
        failed_run_output = null;
        try {
            var messages = yield main_controller.list_ai_messages(
                current_thread.project_id, current_thread.thread_id
            );
            if (request_serial != transcript_request_serial) {
                return;
            }
            transcript_loading = false;
            replace_output_requested(with_run_output(current_thread.thread_id, messages));
        } catch (Error e) {
            if (request_serial != transcript_request_serial) {
                return;
            }
            transcript_loading = false;
            replace_output_requested(with_run_output(current_thread.thread_id, new Gee.ArrayList<AiMessage>()));
            error_reported("Failed to load AI thread", e.message);
        }
    }

    internal async void copy_to_card(AiTranscriptMessage reply) {
        var thread = main_controller.get_current_ai_thread();
        if (thread == null || thread.project_id != main_controller.selected_project_id()) {
            error_reported("Cannot copy to a card", "Open the conversation's project first.");
            return;
        }
        // A reply with a main heading has its own title. Any other is named after its prompt.
        var heading = main_heading(reply.text);
        var title = TextUtils.title_from_content(heading.length > 0 ? heading : reply.prompt);
        var content = heading.length > 0 ? reply.text : "# %s\n\n%s".printf(title, reply.text);
        yield main_controller.create_card_from_reply(title, content, reply.message_id, reply.heading);
    }

    private static string main_heading(string text) {
        var opening = text.strip();
        var end = opening.index_of_char('\n');
        var line = end < 0 ? opening : opening.substring(0, end);
        return line.has_prefix("# ") ? without_emphasis(line.substring(2)).strip() : "";
    }

    // Drops the marks around bold, italic and code, and the backslash before a mark that is meant as
    // text, but not a "*" that means something else.
    private static string without_emphasis(string text) {
        try {
            var marks = new Regex(
                "\\\\([*`_#\\\\])|`([^`]+)`|(\\*{1,3})(\\**[^\\s*](?:.*?[^\\s*])??\\**)(?<!\\\\)\\3"
            );
            return marks.replace_eval(text, -1, 0, 0, (match, result) => {
                var literal = (match.fetch(1) ?? "") + (match.fetch(2) ?? "");
                result.append(literal.length > 0 ? literal : without_emphasis(match.fetch(4) ?? ""));
                return false;
            });
        } catch (RegexError e) {
            return text;
        }
    }

    internal AiCardProposal? current_proposal() {
        var thread = main_controller.get_current_ai_thread();
        var project = main_controller.get_current_project();
        if (thread == null || project == null || thread.project_id != project.project_id
            || project.project_id != main_controller.selected_project_id()
            || proposal_api != main_controller.get_api_client()) return null;
        var proposal = proposals[thread.thread_id];
        return proposal != null && proposal.project_id == thread.project_id ? proposal : null;
    }

    internal void dismiss_proposal(AiCardProposal proposal) {
        if (proposal.busy || current_proposal() != proposal) return;
        proposals.unset(proposal.thread_id);
        proposal_changed(null);
    }

    internal async void decide_cards(AiCardProposal proposal, bool undo) {
        var api = main_controller.get_api_client() as IAiCardDecisionApi;
        if (api == null || current_proposal() != proposal || proposal.busy || proposal.undone) return;
        if (undo) {
            if (!proposal.applied && !proposal.can_undo_partial_plan()) return;
        } else if (proposal.applied) return;
        var edit = proposal.edit;
        if (edit != null && !edit_target_open(edit)) {
            proposal.problem = "Reopen the original card in this project before applying or undoing.";
            proposal_changed(proposal);
            return;
        }
        if ((edit != null || undo) && editor_busy()) {
            proposal.problem = "Wait for your editor changes to save before applying or undoing.";
            proposal_changed(proposal);
            return;
        }
        proposal.problem = "";
        proposal.busy = true;
        try {
            var body = proposal.decision_body(undo);
            // From here even a lost reply must retry undo, never resume saving.
            if (undo && proposal.can_undo_partial_plan()) proposal.applied = true;
            proposal_changed(proposal);
            Json.Array results;
            if (proposal.plan != null) results = yield api.decide_ai_plan(proposal.run_id, body);
            else if (proposal.connections != null) results = yield api.decide_ai_connections(proposal.run_id, body);
            else if (edit != null) results = yield api.decide_ai_edit(proposal.run_id, body);
            else results = yield api.decide_ai_cards(proposal.run_id, body);
            proposal.receive(results, undo);
            if (proposal.plan != null) {
                if (proposal.plan.stale) return;
                var count = undo ? proposal.plan.reversed : proposal.plan.saved;
                if (!proposal.plan.locked) {
                    var summary = undo ? "%d reviewed changes undone".printf(count)
                        : "%d reviewed changes saved".printf(count);
                    activity_requested(undo ? "result.ai.plan.undo" : "result.ai.plan", summary,
                        proposal.project_id, edit.card_id, proposal.plan.run_details);
                }
            } else if (edit != null) {
                var batch = proposal.connections;
                var status = batch == null ? proposal.cards[0].status : "";
                if (status == "stale" || (batch != null && batch.stale)) {
                    try {
                        var latest = yield ((IHolderApi) api).get_card(edit.project_id, edit.card_id);
                        proposal.refresh_comparison(latest);
                    } catch (Error e) {
                        proposal.problem = "Could not refresh the comparison. Retry to check the original card.";
                    }
                    return;
                }
                if (batch != null) {
                    foreach (var item in batch.items) {
                        if (!item.changed_now) continue;
                        var kind = item.link ? "card link" : "tag";
                        activity_requested("result.ai.connection." + item.status,
                            item.outcome() + " · " + kind, proposal.project_id, edit.card_id, null);
                    }
                } else if (status != "updated" && status != "undone") return;
            }
            foreach (var card in proposal.cards) {
                if (!card.included || card.card_id == "") continue;
                activity_requested("result.ai.card." + card.status,
                    "Reviewed draft from %s · %s".printf(proposal.assistant, card.status),
                    proposal.project_id, card.card_id, null);
            }
            if (proposal_api == main_controller.get_api_client()
                && main_controller.selected_project_id() == proposal.project_id)
                yield main_controller.refresh_ai_cards(proposal.project_id, edit != null ? edit.card_id : null);
        } catch (Error e) {
            if (undo && proposal.plan != null && e is ApiError.HTTP)
                proposal.problem = e.message;
            else proposal.problem = "Could not confirm the result. Retry the same selection. " + e.message;
        } finally {
            proposal.busy = false;
            proposal_changed(current_proposal());
        }
    }

    // Read all pages of live titles locally, including nested cards. A partial
    // result must never make two same-titled cards look like one unique match.
    private async void resolve_connections(IHolderApi api, AiCardEdit source, AiConnectionBatch batch) {
        Gee.ArrayList<CardSummary>? cards = null;
        var snapshots = new Gee.HashMap<string, AiCardEdit>();
        foreach (var item in batch.items) {
            if (!item.link) continue;
            var title = item.name.casefold();
            if (cards == null) {
                try {
                    cards = yield api.list_cards(source.project_id, "all");
                } catch (Error e) {
                    cards = new Gee.ArrayList<CardSummary>();
                    batch.incomplete = true;
                }
            }
            bool ambiguous = false;
            foreach (var card in cards) {
                if (card.project_id != source.project_id || card.card_id == source.card_id
                    || card.title.strip().casefold() != title) continue;
                if (item.choices.size > 0) ambiguous = true;
                if (snapshots.has_key(card.card_id)) {
                    item.choices.add(snapshots[card.card_id]);
                    continue;
                }
                try {
                    var detail = yield api.get_card(source.project_id, card.card_id);
                    if (detail.project_id != source.project_id || detail.card_id != card.card_id
                        || detail.title != card.title || detail.revision == "") {
                        ambiguous = true;
                        continue;
                    }
                    var snapshot = new AiCardEdit(detail);
                    snapshots[card.card_id] = snapshot;
                    item.choices.add(snapshot);
                } catch (Error e) {
                    ambiguous = true;
                }
            }
            if (!ambiguous && item.choices.size == 1) item.target = item.choices[0];
            else item.included = false;
            if (item.choices.is_empty) item.status = "missing";
        }
    }

    private bool editor_busy() {
        return main_controller.has_unsaved_editor_changes() || main_controller.is_editor_save_in_flight();
    }

    private bool edit_target_open(AiCardEdit edit) {
        var card = main_controller.get_current_card();
        return card != null && card.card_id == edit.card_id && card.project_id == edit.project_id
            && main_controller.selected_project_id() == edit.project_id;
    }

    public void on_send_clicked(string prompt_text,
                                string? selected_runner_id = null,
                                string? selected_model_name = null,
                                bool draft_cards = false,
                                bool edit_card = false,
                                bool connections = false,
                                bool plan = false) {
        if (ai_run_in_flight) {
            status_changed("AI run already in progress...");
            return;
        }

        if ((draft_cards || edit_card || connections || plan) && current_proposal() != null) {
            status_changed("Review or dismiss the existing drafts first.");
            return;
        }
        var prompt = prompt_text.strip();
        AiCardEdit? edit = null;
        if (edit_card || connections || plan) {
            var card = main_controller.get_current_card();
            if (card == null || card.project_id != main_controller.selected_project_id()
                || card.revision == "" || editor_busy()) {
                error_reported("A saved card is required", "Open a card and let your changes save first.");
                return;
            }
            if (card.content.length > 8192) {
                error_reported("Card too long", "The body exceeds the 8 KiB limit for Assistant proposals.");
                return;
            }
            edit = new AiCardEdit(card, connections, plan);
            if (prompt == "") prompt = plan ? "Organise this card into related cards, tags and links."
                : connections ? "Suggest missing tags and links to related cards."
                                                   : "Rewrite this card for clarity.";
        }
        if (draft_cards && prompt == "") {
            if (main_controller.get_current_ai_thread() == null) {
                error_reported("No conversation selected", "Select a conversation or describe the cards to draft.");
                return;
            }
            prompt = "Turn this conversation into three cards.";
        }
        if (prompt.length == 0) {
            error_reported("Prompt required", "Type a prompt before sending.");
            return;
        }
        if (main_controller.get_current_project() == null) {
            error_reported("No project selected", "Select a project before using the assistant.");
            return;
        }

        var current_thread = main_controller.get_current_ai_thread();
        if (current_thread == null) {
            create_ai_thread_named.begin(
                "Thread %s".printf(main_controller.now_epoch_seconds().to_string()),
                prompt,
                selected_runner_id,
                selected_model_name,
                draft_cards,
                edit
            );
            return;
        }

        send_prompt_to_ai.begin(prompt, current_thread.thread_id, selected_runner_id, selected_model_name, draft_cards, edit);
    }

    public async void create_thread_from_prompt() {
        yield create_ai_thread_named("Thread %s".printf(main_controller.now_epoch_seconds().to_string()), null);
    }

    public async void start_model_pull(string model_tag) {
        var api = main_controller.get_api_client();
        if (api == null) {
            return;
        }

        status_changed("Starting pull for %s...".printf(model_tag));
        try {
            var job_id = yield api.start_ai_runner_pull(model_tag);
            activity_requested(
                "action.ai.model_pull.start",
                "Started model pull: %s".printf(model_tag),
                main_controller.selected_project_id(),
                main_controller.get_current_card() != null ? main_controller.get_current_card().card_id : null,
                null
            );
            toast_requested("Started pull: %s".printf(model_tag));
            if (job_id.length > 0) {
                status_changed("Pull job started: %s".printf(job_id));
            } else {
                status_changed("Pull started: %s".printf(model_tag));
            }
            refresh_status.begin();
        } catch (Error e) {
            activity_requested(
                "result.ai.model_pull_failed",
                "Failed to start model pull %s: %s".printf(model_tag, e.message),
                main_controller.selected_project_id(),
                main_controller.get_current_card() != null ? main_controller.get_current_card().card_id : null,
                null
            );
            error_reported("Failed to start model pull", e.message);
        }
    }

    public void stop() {
        stop_ai_polling();
    }

    private async void create_ai_thread_named(string title,
                                              string? continue_prompt,
                                              string? selected_runner_id = null,
                                              string? selected_model_name = null,
                                              bool draft_cards = false,
                                              AiCardEdit? edit = null) {
        var current_project = main_controller.get_current_project();
        if (current_project == null) {
            error_reported("Cannot create thread", "No project/API context.");
            return;
        }
        try {
            var thread_id = yield main_controller.create_ai_thread(title);
            yield main_controller.reload_ai_threads_for_project(current_project.project_id, thread_id);
            activity_requested(
                "result.ai_thread.create",
                "Created AI thread: %s".printf(title),
                current_project.project_id,
                main_controller.get_current_card() != null ? main_controller.get_current_card().card_id : null,
                null
            );
            toast_requested("Created AI thread");
            if (continue_prompt != null && continue_prompt.strip().length > 0) {
                var selected = main_controller.get_current_project();
                if (selected == null || selected.project_id != current_project.project_id) return;
                send_prompt_to_ai.begin(continue_prompt, thread_id, selected_runner_id, selected_model_name, draft_cards, edit);
            }
        } catch (Error e) {
            activity_requested(
                "result.ai_thread.create_failed",
                "Failed to create AI thread: %s".printf(e.message),
                current_project.project_id,
                main_controller.get_current_card() != null ? main_controller.get_current_card().card_id : null,
                null
            );
            if (e is ApiError.REPOSITORY_LOCKED) status_changed(e.message);
            else error_reported("Failed to create AI thread", e.message);
        }
    }

    private bool active_run_project(IHolderApi api, string project_id) {
        return api == main_controller.get_api_client()
            && main_controller.get_current_project()?.project_id == project_id;
    }

    private async void send_prompt_to_ai(string prompt,
                                         string? preferred_thread_id = null,
                                         string? selected_runner_id = null,
                                         string? selected_model_name = null,
                                         bool draft_cards = false,
                                         AiCardEdit? edit = null) {
        var api = main_controller.get_api_client();
        var current_project = main_controller.get_current_project();
        var current_ai_thread = main_controller.get_current_ai_thread();
        var current_card = main_controller.get_current_card();
        var thread_id = preferred_thread_id;
        if (thread_id == null || thread_id.length == 0) {
            thread_id = current_ai_thread != null ? current_ai_thread.thread_id : null;
        }
        if (api == null || current_project == null || thread_id == null || thread_id.length == 0) {
            error_reported("Cannot run AI", "Missing API, project, or thread context.");
            return;
        }

        if (edit != null && (!edit_target_open(edit) || editor_busy()
            || current_project.project_id != edit.project_id || current_card == null
            || current_card.revision != edit.source_revision)) {
            error_reported("The card changed", "Check the open card before asking for an edit.");
            return;
        }
        bool proposing = draft_cards || edit != null;
        reset_current_run_metadata();
        current_run_thread_id = thread_id;
        current_run_runner_id = selected_runner_id ?? "";
        current_run_model = selected_model_name ?? "";
        current_run_prompt_chars = prompt.length;
        current_run_prompt = prompt;
        ai_run_in_flight = true;
        // A transcript still loading for this thread will include the run. One for another must not appear.
        if (shown_thread_id != thread_id) {
            transcript_request_serial++;
            transcript_loading = false;
        }
        failed_run_output = null;
        shown_thread_id = thread_id;
        append_run_output(AiMessageKind.PROMPT, "", prompt);
        clear_prompt_requested();
        activity_requested(
            "action.ai.run.start",
            "Started AI run",
            current_project.project_id,
            current_card != null ? current_card.card_id : null,
            new AiRunDetails(thread_id,
                             "",
                             selected_runner_id ?? "",
                             selected_model_name ?? "",
                             "",
                             prompt.length,
                             false)
        );

        set_send_enabled_requested(false);
        status_changed("Running AI...");
        // A pre-stream 409 refused the question. Once streaming starts, only
        // the daemon can confirm that the question wasn't saved.
        bool restore_on_lock = true;
        bool lock_offered = false;
        bool received_done = false;
        bool cut_short = false;
        var draft_text = new StringBuilder();
        string? failure_message = null;
        try {
            var context_card_id = current_card != null ? current_card.card_id : null;
            var context_card_title = current_card != null && !proposing ? current_card.title : null;
            var context_card_body = current_card != null && !proposing ? current_card.content : null;
            yield api.run_ai_stream(
                prompt,
                current_project.project_id,
                thread_id,
                context_card_id,
                context_card_title,
                context_card_body,
                (event_name, data) => {
                    restore_on_lock = event_name == "failed" && data.has_member("question_saved")
                        && data.get_member("question_saved").get_value_type() == typeof(bool)
                        && !data.get_boolean_member("question_saved");
                    if (event_name == "progress"
                        && json_string_member_or_empty(data, "error_code") == "repository_locked") {
                        locked_answer_project_id = current_project.project_id;
                        if (!lock_offered && active_run_project(api, current_project.project_id)) {
                            lock_offered = true;
                            run_locked(current_project.project_id);
                        }
                    } else if (event_name == "done" || event_name == "failed") {
                        locked_answer_project_id = "";
                    }
                    if (event_name == "failed") {
                        var message = json_string_member_or_empty(data, "error");
                        failure_message = message.length > 0 ? message : "Run failed.";
                    } else if (event_name == "done") {
                        received_done = true;
                        cut_short = json_string_member_or_empty(data, "cut_short") != "";
                    } else if (proposing && event_name == "fallback") {
                        draft_text.truncate(0);
                    } else if (proposing && event_name == "chunk") {
                        draft_text.append(json_string_member_or_empty(data, "delta"));
                    }
                    handle_ai_run_event(event_name, data);
                },
                selected_runner_id,
                selected_model_name,
                draft_cards,
                edit != null && !edit.suggest_plan && !edit.suggest_connections ? edit.source_revision : null,
                edit != null && edit.suggest_connections ? edit.source_revision : null,
                edit != null && edit.suggest_plan ? edit.source_revision : null
            );
            if (failure_message != null) {
                throw new IOError.FAILED(failure_message);
            }
            if (!received_done) {
                throw new IOError.FAILED("AI run interrupted: the stream closed before the run finished.");
            }
            if (proposing && !cut_short && current_run_id != "" && api == main_controller.get_api_client()) {
                var drafts = new AiCardProposal(current_run_id, current_project, thread_id,
                    reply_heading(current_run_provider, current_run_model), edit);
                if (drafts.read_reply(draft_text.str)) {
                    if (drafts.plan != null) {
                        // A later question in this thread must not change the plan's attribution.
                        drafts.plan.run_details = build_current_run_details(true);
                        yield resolve_connections(api, (!) edit, drafts.plan.destinations);
                    }
                    if (drafts.connections != null)
                        yield resolve_connections(api, (!) edit, drafts.connections);
                    if (api != main_controller.get_api_client()) return;
                    if (proposal_api != api) proposals.clear();
                    proposal_api = api;
                    proposals[thread_id] = drafts;
                    proposal_changed(current_proposal());
                } else {
                    toast_requested(drafts.plan != null ? "No usable plan returned. Try a simpler request."
                        : drafts.connections != null ? "No tag or link suggestions were returned."
                        : edit != null ? "The assistant did not return an edit."
                        : "No drafts found. Ask for up to eight cards with ## headings.");
                }
            }
            activity_requested(
                "result.ai.run_complete",
                "AI run complete",
                current_project.project_id,
                current_card != null ? current_card.card_id : null,
                build_current_run_details(true)
            );
            // Stay where the person is now, which may be another thread or project.
            var project = main_controller.get_current_project();
            if (project != null && project.project_id == current_project.project_id) {
                yield main_controller.reload_ai_threads_for_project(
                    project.project_id, shown_thread_id == thread_id ? thread_id : null
                );
            }
            ai_run_in_flight = false;
            if (shown_thread_id == thread_id) refresh_selected_thread_output.begin();
            status_changed("AI run complete");
        } catch (Error e) {
            status_changed("AI run failed");
            if (held_fallback_error != e.message) show_held_fallback();
            append_run_output(AiMessageKind.NOTE, "", failed_note(e.message));
            if (transcript_loading && shown_thread_id == thread_id) {
                failed_run_prompt = prompt;
                failed_run_output = current_run_output;
            }
            activity_requested(
                "result.ai.run_failed",
                "AI run failed: %s".printf(e.message),
                current_project.project_id,
                current_card != null ? current_card.card_id : null,
                build_current_run_details(false)
            );
            var project = main_controller.get_current_project();
            if (e is ApiError.REPOSITORY_LOCKED) {
                // Never replay a provider request or put its text into a different conversation.
                status_changed(e.message);
                if (active_run_project(api, current_project.project_id)) {
                    if (restore_on_lock && main_controller.get_current_ai_thread()?.thread_id == thread_id)
                        restore_prompt_requested(prompt);
                    if (!lock_offered) run_locked(current_project.project_id);
                }
                return;
            }
            error_reported("AI run failed", e.message);
            // The daemon has named the thread after its prompt.
            if (failure_message != null && project != null && project.project_id == current_project.project_id) {
                yield main_controller.reload_ai_threads_for_project(
                    project.project_id, shown_thread_id == thread_id ? thread_id : null
                );
            }
        } finally {
            ai_run_in_flight = false;
            locked_answer_project_id = "";
            set_send_enabled_requested(true);
            refresh_status.begin();
            reset_current_run_metadata();
        }
    }

    private void update_ai_polling(bool should_poll) {
        if (!somebody_looks()) {
            stop_ai_polling();
            return;
        }
        if (should_poll) {
            start_ai_polling();
            return;
        }
        stop_ai_polling();
    }

    private void start_ai_polling() {
        if (ai_poll_id != 0) {
            return;
        }
        ai_poll_id = scheduler.schedule_repeating(AI_POLL_INTERVAL_MS, () => poll_tick());
    }

    private void stop_ai_polling() {
        if (ai_poll_id == 0) {
            return;
        }
        scheduler.cancel(ai_poll_id);
        ai_poll_id = 0;
    }

    internal bool poll_tick() {
        if (!somebody_looks()) {
            ai_poll_id = 0;
            return Source.REMOVE;
        }
        refresh_status.begin();
        return Source.CONTINUE;
    }

    internal void handle_ai_run_event(string event_name, Json.Object data) {
        update_current_run_metadata(data);
        if (event_name != "failed") show_held_fallback();
        switch (event_name) {
            case "chunk":
                append_run_chunk(json_string_member_or_empty(data, "delta"));
                break;
            case "progress":
                var message = json_string_member_or_empty(data, "message");
                var target = describe_run_target(data);
                if (message.length > 0) {
                    append_run_output(
                        AiMessageKind.NOTE, "",
                        target.length > 0 ? "%s (%s)".printf(message, target) : message
                    );
                }
                break;
            case "fallback":
                var model = describe_run_target(data);
                var error = json_string_member_or_empty(data, "error");
                var detail = model.length > 0 ? "Fallback from %s".printf(model) : "Fallback";
                if (error.length > 0) {
                    detail += ": " + error;
                }
                held_fallback = detail;
                held_fallback_error = error;
                break;
            case "failed":
                break;
            case "done":
                var cut_short = json_string_member_or_empty(data, "cut_short");
                if (cut_short.length > 0) {
                    append_run_output(AiMessageKind.NOTE, "", cut_short_note(cut_short));
                }
                var model_done = describe_run_target(data);
                if (model_done.length > 0) {
                    append_run_output(AiMessageKind.NOTE, "", "Completed with %s".printf(model_done));
                }
                break;
            case "router_result":
                break;
            default:
                break;
        }
    }

    private string json_string_member_or_empty(Json.Object obj, string key) {
        if (!obj.has_member(key)) {
            return "";
        }
        var node = obj.get_member(key);
        if (node == null || node.get_node_type() == Json.NodeType.NULL) {
            return "";
        }
        return obj.get_string_member(key);
    }

    // A model's failure is shown once something follows it. When it ends the run, the run's own
    // failure says the same.
    private void show_held_fallback() {
        if (held_fallback == null) return;
        append_run_output(AiMessageKind.NOTE, "", (!) held_fallback);
        held_fallback = null;
        held_fallback_error = "";
    }

    private static string failed_note(string reason) {
        return "AI run failed: %s".printf(reason);
    }

    // Holder saves such an answer by itself once the lock is gone.
    internal bool answer_waits_for_lock(string project_id) {
        return locked_answer_project_id == project_id;
    }

    private bool is_running_in(string thread_id) {
        return ai_run_in_flight && current_run_thread_id == thread_id;
    }

    private bool shows_current_run() {
        return current_run_thread_id == "" || shown_thread_id == current_run_thread_id;
    }

    private void append_run_output(AiMessageKind kind, string heading, string text) {
        current_run_output.add(kind, heading, text);
        if (shows_current_run()) append_output_requested(kind, heading, text);
    }

    // Notes about the run can come in between, so each stretch of reply gets its own heading.
    private void append_run_chunk(string text) {
        if (text.length == 0) return;
        var last = current_run_output.messages.is_empty ? null : current_run_output.messages.last();
        if (last == null || last.kind != AiMessageKind.REPLY) {
            append_run_output(
                AiMessageKind.REPLY, reply_heading(current_run_provider, current_run_model), text
            );
            return;
        }
        last.text += text;
        if (shows_current_run()) append_output_chunk_requested(text);
    }

    // The stored conversation, then what a run has added to it so far.
    private AiTranscript with_run_output(string thread_id, Gee.List<AiMessage> messages) {
        var prompt = failed_run_prompt;
        var output = failed_run_output;
        if (is_running_in(thread_id)) {
            prompt = current_run_prompt;
            output = current_run_output;
        }
        if (output == null) return stored_transcript(messages);
        // The daemon may have stored the prompt already. An earlier, answered one can have the same text.
        // So can an earlier one that failed, while its retry runs.
        var end = messages.size;
        if (end > 0 && messages[end - 1].role == "user" && messages[end - 1].content == prompt &&
            (messages[end - 1].failed.length == 0 || !is_running_in(thread_id))) {
            end--;
        }
        var result = stored_transcript(messages.slice(0, end));
        result.messages.add_all(((!) output).messages);
        return result;
    }

    private AiTranscript stored_transcript(Gee.List<AiMessage> messages) {
        var result = new AiTranscript();
        var prompt = "";
        foreach (var message in messages) {
            switch (message.role) {
                case "user":
                    prompt = message.content;
                    result.add(AiMessageKind.PROMPT, "", message.content);
                    if (message.failed.length > 0) {
                        result.add(AiMessageKind.NOTE, "", failed_note(message.failed));
                    }
                    break;
                case "assistant":
                    result.add(AiMessageKind.REPLY, reply_heading(message.provider, message.model), message.content,
                               message.message_id, prompt);
                    if (message.cut_short.length > 0) {
                        result.add(AiMessageKind.NOTE, "", cut_short_note(message.cut_short));
                    }
                    break;
                default:
                    result.add(AiMessageKind.NOTE, message.role == "system" ? "" : message.role, message.content);
                    break;
            }
        }
        return result;
    }

    private static string cut_short_note(string reason) {
        switch (reason) {
            case "length":
                return "This reply was cut short: it reached the length limit.";
            case "declined":
                return "The model declined this request.";
            case "filtered":
                return "This reply was cut short: the service's content filter stopped it.";
            default:
                return "This reply was cut short: the service stopped before finishing it.";
        }
    }

    // What wrote the reply, such as "gpt-5.4 · OpenAI".
    private static string reply_heading(string? provider, string? model) {
        var source = provider_label(provider ?? "");
        var name = (model ?? "").strip();
        if (name.length == 0) return source.length > 0 ? source : "Assistant";
        return source.length > 0 ? "%s · %s".printf(name, source) : name;
    }

    private static string provider_label(string provider) {
        switch (provider.strip()) {
            case "chadjeopardy":
                return "ChatGPT";
            case "openai":
                return "OpenAI";
            case "LocalRunner":
                return "Local";
            default:
                return provider.strip();
        }
    }

    private string describe_run_target(Json.Object data) {
        return describe_provider_model(
            json_string_member_or_empty(data, "provider"),
            json_string_member_or_empty(data, "model"),
            json_string_member_or_empty(data, "runner_id")
        );
    }

    private string describe_provider_model(string? provider, string? model, string? runner_id = null) {
        var provider_text = provider != null ? provider.strip() : "";
        var model_text = model != null ? model.strip() : "";
        var runner_text = runner_id != null ? runner_id.strip() : "";
        if (provider_text.length > 0 && model_text.length > 0) {
            return "%s/%s".printf(provider_text, model_text);
        }
        if (runner_text.length > 0 && model_text.length > 0) {
            return "%s/%s".printf(runner_text, model_text);
        }
        if (model_text.length > 0) {
            return model_text;
        }
        if (provider_text.length > 0) {
            return provider_text;
        }
        if (runner_text.length > 0) {
            return runner_text;
        }
        return "";
    }

    private void update_current_run_metadata(Json.Object data) {
        var run_id = json_string_member_or_empty(data, "run_id");
        if (run_id.length > 0) {
            current_run_id = run_id;
        }
        var provider = json_string_member_or_empty(data, "provider");
        if (provider.length > 0) {
            current_run_provider = provider;
        }
        var runner_id = json_string_member_or_empty(data, "runner_id");
        if (runner_id.length > 0) {
            current_run_runner_id = runner_id;
        }
        var model = json_string_member_or_empty(data, "model");
        if (model.length > 0) {
            current_run_model = model;
        }
        var router_model = json_string_member_or_empty(data, "router_model");
        if (router_model.length > 0) {
            current_run_router_model = router_model;
        }
    }

    private AiRunDetails build_current_run_details(bool success) {
        return new AiRunDetails(
            current_run_thread_id,
            current_run_id,
            current_run_provider.length > 0 ? current_run_provider : current_run_runner_id,
            current_run_model,
            current_run_router_model,
            current_run_prompt_chars,
            success
        );
    }

    private void reset_current_run_metadata() {
        current_run_thread_id = "";
        current_run_id = "";
        current_run_runner_id = "";
        current_run_provider = "";
        current_run_model = "";
        current_run_router_model = "";
        current_run_prompt_chars = 0;
        current_run_prompt = "";
        current_run_output = new AiTranscript();
        held_fallback = null;
        held_fallback_error = "";
    }
}

}
