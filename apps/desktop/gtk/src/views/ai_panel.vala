namespace HolderLinux {

public class AiPanel : Object {
    private class AiPanelRenderState : Object {
        public string thread_title = "Thread: none selected";
        public bool send_enabled = true;
    }

    private IHolderApi? api_client;
    private AiConversationView conversation = new AiConversationView();
    private Gtk.TextView ai_prompt_view;
    private Gtk.Label ai_assistant_thread_label;
    private Gtk.DropDown ai_runner_dropdown;
    private Gtk.DropDown ai_model_dropdown;
    private Gtk.StringList ai_runner_options;
    private Gtk.StringList ai_model_options;
    private Gtk.Box ai_nudges_section;
    private Gtk.Box ai_nudges_box;
    private Gtk.Box modes = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 0);
    private Gtk.ToggleButton ask = new Gtk.ToggleButton.with_label("Ask");
    private Gtk.ToggleButton plan = new Gtk.ToggleButton.with_label("Plan");
    private Gtk.ToggleButton delegate_task = new Gtk.ToggleButton.with_label("Delegate");
    private Gtk.Label prompt_hint = new Gtk.Label("Ask something…");
    private Gtk.Widget prompt;
    private Gtk.MenuButton more = new Gtk.MenuButton() { label = "More" };
    private Gtk.Label task_hint = new Gtk.Label("") { wrap = true, xalign = 0 };
    private Gtk.Button send_btn;
    private Gtk.Button draft_btn;
    private Gtk.Button edit_btn;
    private Gtk.Button connections_btn;
    private Gtk.Button plan_btn;
    private Gtk.Button delegate_btn;
    private Gtk.Button delegate_links_btn;
    private Gtk.Button summaries_btn;
    internal DelegationView assignments = new DelegationView();
    private AssignmentList assignment_list;
    private Gtk.Box assignment_bar = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
    private Gtk.ToggleButton review_btn;
    private Gtk.Stack transcript_stack;
    private AiCardReview? review;
    private AiCardProposal? proposal;
    private Gtk.Label cloud_notice;
    public bool cloud_notice_seen { get; set; default = false; }
    private string? access_project;
    private uint access_serial;
    private bool cloud_allowed = true;
    private Gtk.Widget set_up;
    private Gtk.Box run_target_box;
    private Gtk.Box composer;
    internal AssistantSettings settings { get; private set; }
    private Gtk.Stack page_stack;
    private AiPanelRenderState render_state;
    private string? nudges_project_id;
    private string? nudges_card_id;
    private uint nudges_request_serial = 0;
    // What is on screen, so a refresh that changes nothing leaves the buttons and focus alone.
    private string nudges_shown = "";
    // Null until the runners are known, so that a plan is never the default just by loading first.
    private Gee.ArrayList<AiRunnerInfo>? local_runners = null;
    private AiRunnerInfo? plan_target = null;
    private Gee.ArrayList<AiRunnerInfo> key_targets = new Gee.ArrayList<AiRunnerInfo>();
    // The runner and model someone chose. They can be missing for a while, as a plan loads later and
    // a computer can be off, so they are kept apart from what the lists show now.
    private string wanted_runner_id = "";
    private string runner_before_plan = "";
    private string model_before_plan = "";
    private string wanted_model_name = "";
    private bool filling_run_targets = false;
    private Gee.ArrayList<AiRunnerInfo?> run_target_runners = new Gee.ArrayList<AiRunnerInfo?>();

    public Gtk.Widget widget { get; private set; }

    public signal void send_requested();
    internal signal void draft_requested();
    internal signal void edit_requested();
    internal signal void connections_requested();
    internal signal void plan_requested();
    internal signal void card_decision_requested(AiCardProposal proposal, bool undo);
    internal signal void drafts_dismissed(AiCardProposal proposal);
    internal signal void card_requested(string reference);
    internal signal void copy_to_card_requested(AiTranscriptMessage reply);
    public signal void new_thread_requested();
    public signal void status_refresh_requested();
    public signal void run_target_chosen(string runner_id, string model_name);
    public signal void pull_model_requested(string model_tag);
    internal signal void settings_requested();
    internal signal void settings_shown(bool shown);
    // For a person looking at the settings, or at the window when they aren't open.
    internal signal void said(string message);
    public signal void error_reported(string title, string details);
    public signal void debug_log_requested(string line);
    public signal void title_suggestion_apply_requested(string nudge_id, string card_id, string title);

    public AiPanel() {
        render_state = new AiPanelRenderState();
        settings = new AssistantSettings();
        settings.show_permissions(assignments.permissions());
        settings.said.connect((message) => said(message));
        settings.load_failed.connect((message) => {
            if (settings.page.get_mapped()) said(message);
            else say_if_open(message);
        });
        settings.page.map.connect(() => settings_shown(true));
        settings.page.unmap.connect(() => settings_shown(false));
        settings.debug_log_requested.connect((line) => debug_log_requested(line));
        settings.pull_model_requested.connect((model_tag) => pull_model_requested(model_tag));
        settings.plan_models_changed.connect(update_plan_target);
        settings.plan_signed_in.connect(choose_new_plan);
        settings.plan_choice_undone.connect(() => choose_run_target(runner_before_plan, model_before_plan));
        settings.usable_keys_changed.connect(update_key_targets);
        settings.services_checked.connect(apply_render_state);
        settings.cloud_access_changed.connect(check_access);
        widget = build_ui();
        assignments.failed.connect((message) => error_reported("Assistant assignment", message));
        assignments.cloud_confirmed.connect(() => { cloud_notice_seen = true; });
        assignments.changed.connect(apply_render_state);
        conversation.widget.card_requested.connect((reference) => card_requested(reference));
        conversation.copy_to_card_requested.connect((reply) => copy_to_card_requested(reply));
        notify["cloud-notice-seen"].connect(apply_render_state);
        apply_render_state();
    }

    public void set_api_client(IHolderApi? api) {
        var changed = api != api_client;
        api_client = api;
        if (changed) {
            // Nudges (and their Dismiss buttons) came from the previous API, and a nudge load still
            // running for it must not render into the new one.
            nudges_request_serial++;
            render_nudges(new Gee.ArrayList<AiNudge>());
        }
        settings.set_api_client(api);
        if (changed) {
            set_access_project(null);
            assignment_list.set_client(api as IAssignmentHistoryApi);
            assignments.set_client(api);
            local_runners = null;
            key_targets.clear();
            check_access();
        }
    }

    public void set_access_project(string? project_id) {
        if (project_id == access_project) return;
        ask.active = true;
        access_project = project_id;
        assignments.project_id = project_id;
        if (proposal != null && proposal.project_id != project_id) show_proposal(null);
        check_access();
    }

    // In the project's settings, so the page in Preferences doesn't know yet.
    internal void project_access_changed() {
        check_access();
        settings.refresh_access.begin();
    }

    // Until it's known, nothing is sent to an online service.
    internal void check_access() {
        access_serial++;
        cloud_allowed = !(api_client is IAiCloudAccessApi);
        if (!cloud_allowed) load_access.begin((IAiCloudAccessApi) api_client, access_serial);
        apply_render_state();
    }

    // Opening the panel checks and loads again, so nothing is missed by staying quiet until then.
    private void say_if_open(string message) {
        debug_log_requested(message);
        if (widget.get_mapped()) said(message);
    }

    private async void load_access(IAiCloudAccessApi api, uint serial) {
        try {
            var access = yield api.get_ai_cloud_access();
            if (serial != access_serial) return;
            cloud_allowed = access.allows(access_project);
        } catch (Error e) {
            if (serial != access_serial) return;
            say_if_open("Couldn't check whether online services may be used: %s Reopen Intelligence to check again.".printf(e.message));
        }
        apply_render_state();
    }

    public void refresh_settings(string? project_id = null) {
        if (project_id != access_project) set_access_project(project_id);
        else check_access();
        settings.refresh.begin();
    }

    internal void show_assistant() {
        page_stack.set_visible_child_name("assistant");
    }

    internal void assignment_undone(string project_id) {
        if (project_id == access_project) assignment_list.reload();
    }

    public void restore_run_target(string runner_id, string model_name) {
        wanted_runner_id = runner_id;
        wanted_model_name = model_name;
        if (local_runners != null) update_run_target_controls();
        apply_render_state();
    }

    public void refresh_nudges(string? project_id = null, string? card_id = null) {
        nudges_project_id = project_id;
        nudges_card_id = card_id;
        var request_serial = ++nudges_request_serial;
        // Arguments may alias the stored IDs (for example after dismissal). The assignments
        // above replace those strings, so start the request from the newly owned copies.
        refresh_nudges_async.begin(request_serial, nudges_project_id, nudges_card_id);
    }

    public void set_thread_title(string? title) {
        if (title == null || title.strip().length == 0) {
            render_state.thread_title = "Thread: none selected";
            apply_render_state();
            return;
        }
        render_state.thread_title = "Thread: %s".printf(title);
        apply_render_state();
    }

    public string get_prompt_text() {
        var buffer = ai_prompt_view.get_buffer();
        Gtk.TextIter start;
        Gtk.TextIter end;
        buffer.get_bounds(out start, out end);
        return buffer.get_text(start, end, false);
    }

    public string? get_selected_runner_id() {
        var runner = selected_run_target_runner();
        return runner == null ? null : runner.runner_id;
    }

    public string? get_selected_model_name() {
        var selected = ai_model_dropdown.get_selected();
        if (selected == Gtk.INVALID_LIST_POSITION || selected == 0 || selected >= ai_model_options.get_n_items()) {
            return null;
        }
        return ai_model_options.get_string(selected);
    }

    public void set_prompt_text(string text) {
        ai_prompt_view.get_buffer().set_text(text, -1);
    }

    public void clear_prompt() {
        set_prompt_text("");
    }

    internal void show_proposal(AiCardProposal? next) {
        if (next != null && next.project_id != access_project) next = null;
        // A decision can complete inside the button's clicked signal. Keep
        // the sender alive until GTK finishes dispatching the click.
        if (proposal != null && proposal == next) {
            if (review != null) review.sensitive = false;
            Idle.add(() => {
                if (proposal == next) render_proposal(next, true);
                return Source.REMOVE;
            });
            return;
        }
        render_proposal(next, false);
    }

    private void render_proposal(AiCardProposal? next, bool same) {
        proposal = next;
        if (review != null) {
            transcript_stack.remove((!) review);
            review = null;
        }
        if (next != null) {
            var view = new AiCardReview(next);
            view.decision_requested.connect((item, undo) => card_decision_requested(item, undo));
            view.dismissed.connect((item) => drafts_dismissed(item));
            delegate_btn.bind_property("sensitive", view.tasks, "sensitive", BindingFlags.SYNC_CREATE);
            task_hint.bind_property("label", view.tasks, "tooltip-text", BindingFlags.SYNC_CREATE);
            view.review_assignment.connect((item, task) => {
                if (proposal != item || item.project_id != access_project || item.busy ||
                    item.undone || item.plan == null || !item.plan.assignments.contains(task)) return;
                select_assignment(task.kind, task);
            });
            view.open_card.connect((source, id) => {
                if (proposal == source && access_project == source.project_id) card_requested(id);
            });
            review = view;
            transcript_stack.add_named(view, "review");
        }
        review_btn.visible = next != null;
        if (!same) review_btn.active = next != null && !next.applied;
        switch_review();
        apply_render_state();
    }

    private void switch_review() {
        bool reviewing = review_btn.active && proposal != null;
        transcript_stack.visible_child_name = reviewing ? "review" : "conversation";
        if (proposal == null) return;
        if (reviewing) review_btn.label = "Back to conversation";
        else if (proposal.applied) review_btn.label = "View card results";
        else if (proposal.plan != null) review_btn.label = "Review plan";
        else if (proposal.connections != null) review_btn.label = "Review tags and links";
        else if (proposal.edit != null) review_btn.label = "Review edit";
        else review_btn.label = "Review drafts (%d)".printf(proposal.cards.size);
    }

    public void set_send_enabled(bool enabled) {
        render_state.send_enabled = enabled;
        apply_render_state();
    }

    public void append_output(AiMessageKind kind, string heading, string text) {
        conversation.append(kind, heading, text);
    }

    public void append_output_chunk(string text) {
        conversation.append_to_reply(text);
    }

    public void show_transcript(AiTranscript transcript) {
        conversation.show(transcript);
    }

    internal void follow_scheme_of(GtkSource.Buffer cards) {
        conversation.follow_scheme_of(cards);
    }

    public void render_status(AiCapabilitiesInfo capabilities,
                              AiStatusInfo status,
                              Gee.ArrayList<AiRunnerInfo> runners) {
        settings.show_local_models(capabilities, status, runners);
        local_runners = runners;
        update_run_target_controls();
    }

    public void render_status_error(string message) {
        settings.show_local_models_error(message);
    }

    private Gtk.Widget build_ui() {
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_start(8);
        box.set_margin_end(8);

        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var title = new Gtk.Label("Intelligence");
        title.add_css_class("title-4");
        title.set_halign(Gtk.Align.START);
        title.set_hexpand(true);
        var refresh = new Gtk.Button.from_icon_name("view-refresh-symbolic");
        refresh.set_tooltip_text("Refresh Intelligence status");
        refresh.clicked.connect(() => {
            if (page_stack.visible_child == assignment_list) assignment_list.refresh();
            else status_refresh_requested();
        });
        header.append(title);
        header.append(refresh);
        var open_settings = new Gtk.Button.from_icon_name("view-more-symbolic") { tooltip_text = "Assistant settings" };
        open_settings.clicked.connect(() => settings_requested());
        header.append(open_settings);
        box.append(header);

        var stack = new Gtk.Stack();
        page_stack = stack;
        stack.set_vexpand(true);
        stack.set_hexpand(true);
        var switcher = new Gtk.StackSwitcher();
        switcher.set_stack(stack);
        switcher.set_halign(Gtk.Align.START);
        NarrowLayout.narrow_tabs(switcher);
        box.append(switcher);

        var assistant = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        ai_assistant_thread_label = new Gtk.Label("Thread: none selected") {
            xalign = 0.0f, ellipsize = Pango.EllipsizeMode.END, hexpand = true
        };
        ai_assistant_thread_label.add_css_class("dim-label");
        var thread_row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        thread_row.append(ai_assistant_thread_label);
        var new_thread_btn = new Gtk.Button.with_label("New Thread");
        new_thread_btn.add_css_class("flat");
        new_thread_btn.clicked.connect(() => new_thread_requested());
        thread_row.append(new_thread_btn);
        assistant.append(thread_row);

        run_target_box = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        ai_runner_options = new Gtk.StringList(null);
        ai_runner_dropdown = new Gtk.DropDown(ai_runner_options, null);
        ai_runner_dropdown.set_hexpand(true);
        NarrowLayout.shorten_choice(ai_runner_dropdown);
        ai_runner_dropdown.notify["selected"].connect(() => {
            if (filling_run_targets) return;
            wanted_runner_id = get_selected_runner_id() ?? "";
            wanted_model_name = "";
            refresh_model_dropdown_for_selected_runner();
            run_target_chosen(wanted_runner_id, wanted_model_name);
        });
        ai_model_options = new Gtk.StringList(null);
        ai_model_dropdown = new Gtk.DropDown(ai_model_options, null);
        ai_model_dropdown.set_hexpand(true);
        NarrowLayout.shorten_choice(ai_model_dropdown);
        ai_model_dropdown.notify["selected"].connect(() => {
            if (filling_run_targets) return;
            // Choosing a model also settles on the runner it belongs to.
            wanted_runner_id = get_selected_runner_id() ?? "";
            wanted_model_name = get_selected_model_name() ?? "";
            // A subscription can delegate only while a named model is selected.
            apply_render_state();
            run_target_chosen(wanted_runner_id, wanted_model_name);
        });
        run_target_box.append(ai_runner_dropdown);
        run_target_box.append(ai_model_dropdown);
        assistant.append(run_target_box);
        set_up = build_set_up();
        assistant.append(set_up);

        ai_nudges_section = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        ai_nudges_box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        ai_nudges_section.append(ai_nudges_box);
        ai_nudges_section.set_visible(false);
        assistant.append(ai_nudges_section);

        var output_scroll = new Gtk.ScrolledWindow();
        output_scroll.set_vexpand(true);
        output_scroll.set_child(conversation.widget);
        review_btn = new Gtk.ToggleButton() { visible = false };
        review_btn.toggled.connect(switch_review);
        assistant.append(review_btn);
        transcript_stack = new Gtk.Stack() { vexpand = true };
        transcript_stack.add_named(with_hint(output_scroll, conversation.widget, new Gtk.Label("Replies appear here")),
                                   "conversation");
        assistant.append(transcript_stack);
        // Room for a bubble around the first and last lines.
        conversation.widget.set_top_margin(12);
        conversation.widget.set_bottom_margin(12);

        composer = new Gtk.Box(Gtk.Orientation.VERTICAL, 8);
        append_composer(composer);
        assistant.append(composer);

        assignment_list = new AssignmentList(assignments);
        stack.add_titled(assistant, "assistant", "Assistant");
        stack.add_titled(assignment_list, "assignments", "Assignments");
        stack.set_visible_child_name("assistant");
        stack.notify["visible-child"].connect(update_assignment_bar);

        var scroll = new Gtk.ScrolledWindow();
        scroll.set_vexpand(true);
        scroll.set_child(stack);
        box.append(scroll);
        // Share the live controls. There's only one permission and one progress poll.
        assignment_bar.append(new Gtk.Separator(Gtk.Orientation.HORIZONTAL));
        assignment_bar.append(assignments);
        box.append(assignment_bar);
        return box;
    }

    private Gtk.Widget build_set_up() {
        var page = new Adw.StatusPage() {
            title = "Who Should Answer?", vexpand = true, visible = false,
            description = "The Assistant needs a model on this computer, or an online service."
        };
        page.add_css_class("compact");
        var button = new Gtk.Button.with_label("Set Up the Assistant…") { halign = Gtk.Align.CENTER };
        button.add_css_class("pill");
        button.add_css_class("suggested-action");
        button.clicked.connect(() => settings_requested());
        page.child = button;
        return page;
    }

    // Nobody can answer, and that isn't just something that hasn't been looked up yet.
    private bool needs_set_up() {
        if (local_runners == null || !settings.nobody_online()) return false;
        foreach (var runner in (!) local_runners) {
            // One that is off or out of reach was set up, and the lists say what is wrong with it.
            if (runner.runner_id != AiRunTarget.AUTO_LOCAL || !runner.runtime.models.is_empty) return false;
        }
        return true;
    }

    private void show_set_up() {
        var needed = needs_set_up();
        set_up.visible = needed;
        run_target_box.visible = !needed;
        composer.visible = !needed;
        // Earlier conversations can still be read.
        transcript_stack.visible = !needed || proposal != null || conversation.widget.buffer.get_char_count() > 0;
    }

    private void update_assignment_bar() {
        assignment_bar.visible = assignments.visible && (page_stack.visible_child_name == "assistant" ||
            (page_stack.visible_child == assignment_list && assignments.active_id_here() != null));
    }

    private void append_composer(Gtk.Box assistant) {
        modes.add_css_class("linked");
        modes.halign = Gtk.Align.START;
        ask.active = true;
        plan.set_group(ask);
        delegate_task.set_group(ask);
        ask.tooltip_text = "Ask a question without changing cards.";
        plan.tooltip_text = "Review the assistant’s suggestions before saving.";
        delegate_task.tooltip_text = "Choose a task and review its limits before starting.";
        foreach (var mode in new Gtk.ToggleButton[] { ask, plan, delegate_task }) {
            mode.toggled.connect((button) => {
                if (button.active) show_mode();
            });
            modes.append(mode);
        }
        assistant.append(modes);

        ai_prompt_view = new Gtk.TextView();
        ai_prompt_view.set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        ai_prompt_view.set_vexpand(false);
        ai_prompt_view.set_size_request(-1, 96);

        var prompt_scroll = new Gtk.ScrolledWindow();
        prompt_scroll.set_vexpand(false);
        prompt_scroll.set_has_frame(true);
        prompt_scroll.set_child(ai_prompt_view);
        prompt = with_hint(prompt_scroll, ai_prompt_view, prompt_hint);
        assistant.append(prompt);
        assistant.append(task_hint);

        cloud_notice = new Gtk.Label("") { wrap = true, xalign = 0.0f };
        cloud_notice.add_css_class("dim-label");
        assistant.append(cloud_notice);

        send_btn = new Gtk.Button.with_label("Send");
        send_btn.add_css_class("suggested-action");
        send_btn.clicked.connect(() => {
            if (!ask.active || !render_state.send_enabled || !run_target_ready()) return;
            if (AiRunTarget.is_cloud(wanted_runner_id) && get_prompt_text().strip() != "")
                cloud_notice_seen = true;
            send_requested();
        });
        draft_btn = new Gtk.Button.with_label("Draft cards");
        edit_btn = new Gtk.Button.with_label("Suggest edit");
        connections_btn = new Gtk.Button.with_label("Suggest tags and links");
        plan_btn = new Gtk.Button.with_label("Plan changes");
        plan_btn.add_css_class("suggested-action");
        var choices = new Gtk.Box(Gtk.Orientation.VERTICAL, 2);
        foreach (var action in new Gtk.Button[] { draft_btn, edit_btn, connections_btn }) {
            action.add_css_class("flat");
            action.clicked.connect(request_proposal);
            choices.append(action);
        }
        more.tooltip_text = "More ways to propose changes";
        more.popover = new Gtk.Popover() { child = choices };
        plan_btn.clicked.connect(request_proposal);
        var actions = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6) { halign = Gtk.Align.END };
        prompt.bind_property("visible", actions, "visible", BindingFlags.SYNC_CREATE);
        actions.append(more);
        actions.append(plan_btn);
        actions.append(send_btn);
        assistant.append(actions);

        delegate_btn = new Gtk.Button.with_label("Add tags…");
        delegate_links_btn = new Gtk.Button.with_label("Add links…");
        summaries_btn = new Gtk.Button.with_label("Create summaries…");
        delegate_btn.clicked.connect(() => { select_assignment(AssignmentKind.TAGS); });
        delegate_links_btn.clicked.connect(() => { select_assignment(AssignmentKind.LINKS); });
        summaries_btn.clicked.connect(() => { select_assignment(AssignmentKind.SUMMARIES); });
        var tasks = NarrowLayout.wrapping_row({ delegate_btn, delegate_links_btn, summaries_btn });
        task_hint.bind_property("visible", tasks, "visible", BindingFlags.SYNC_CREATE);
        assistant.append(tasks);
    }

    private void request_proposal(Gtk.Button action) {
        more.popdown();
        if (!plan.active || !plan.visible || !render_state.send_enabled || !run_target_ready()) return;
        if (AiRunTarget.is_cloud(wanted_runner_id)) cloud_notice_seen = true;
        if (action == draft_btn) draft_requested();
        else if (action == edit_btn) edit_requested();
        else if (action == connections_btn) connections_requested();
        else if (action == plan_btn) plan_requested();
    }

    // GtkTextView has no placeholder of its own: show the hint over the view until it holds text.
    // Static so that the handler below does not keep the panel alive.
    private static Gtk.Widget with_hint(Gtk.ScrolledWindow scroll, Gtk.TextView view, Gtk.Label hint) {
        const int INSET = 8;
        view.set_left_margin(INSET);
        view.set_right_margin(INSET);
        view.set_top_margin(INSET);
        view.set_bottom_margin(INSET);
        view.update_property(Gtk.AccessibleProperty.LABEL, hint.label, -1);

        hint.add_css_class("dim-label");
        hint.set_halign(Gtk.Align.START);
        hint.set_valign(Gtk.Align.START);
        hint.set_margin_start(INSET);
        hint.set_margin_top(INSET);
        hint.set_can_target(false); // Clicks go to the text view underneath.
        view.get_buffer().changed.connect((buffer) => {
            hint.set_visible(buffer.get_char_count() == 0);
        });

        var overlay = new Gtk.Overlay();
        overlay.set_child(scroll);
        overlay.add_overlay(hint);
        return overlay;
    }

    private void select_assignment(AssignmentKind kind, AiPlanAssignment? suggestion = null) {
        if (suggestion == null && (!delegate_task.active || !delegate_task.visible)) return;
        if (!delegate_btn.sensitive || !(api_client is IDelegationApi)) return;
        var runner = get_selected_runner_id();
        if (api_client != null && runner != null && access_project != null && run_target_ready())
            assignments.select_notes.begin((!) api_client, (!) access_project, (!) runner,
                                           get_selected_model_name() ?? "", kind, suggestion);
    }

    // Switching modes never submits a request. Delegate uses the selected notes,
    // so keep any draft in the shared Ask/Plan editor out of the assignment.
    private void show_mode() {
        bool planning = plan.active && plan.visible;
        bool delegating = delegate_task.active && delegate_task.visible;
        prompt.visible = !delegating;
        var hint = planning ? "Describe the changes you’d like…" : "Ask something…";
        if (prompt_hint.label != hint) {
            prompt_hint.label = hint;
            ai_prompt_view.update_property(Gtk.AccessibleProperty.LABEL, hint, -1);
        }
        send_btn.visible = ask.active;
        if (!planning && more.popover.visible) more.popdown();
        more.visible = plan_btn.visible = planning;
        draft_btn.visible = edit_btn.visible = connections_btn.visible = planning;
        task_hint.visible = delegating;
        delegate_btn.visible = delegate_links_btn.visible = summaries_btn.visible = delegating;
    }

    private void apply_render_state() {
        show_set_up();
        update_assignment_bar();
        ai_assistant_thread_label.set_text(render_state.thread_title);
        ai_assistant_thread_label.set_tooltip_text(render_state.thread_title);
        var selected = selected_run_target_runner();
        var cloud = selected != null && AiRunTarget.is_cloud(selected.runner_id);
        cloud_notice.visible = cloud && (!cloud_allowed || !cloud_notice_seen);
        if (cloud_notice.visible && selected != null) {
            cloud_notice.label = !cloud_allowed
                ? "Online services are turned off for this project. Change that in its settings or in Preferences, or choose a model on this computer."
                : ("You’re using %s. When you send, the provider receives your prompt and the open card’s ID. "
                   + "The assistant may search this project and send the provider relevant card contents, names, "
                   + "meetings, promises, milestones and attachment names. This can include the dates and types of changes to a card. "
                   + "When you choose Draft cards, the provider also receives up to eight recent messages in this thread. "
                   + "Suggest edit sends the open card’s saved title and body to this provider. "
                   + "Suggest tags and links and Plan changes share the saved card and relevant tag names and card titles. "
                   + "Plan changes can also look up related cards in this project. "
                   + "Delegating tags or links sends each chosen source note with the allowed tags or destination title. "
                   + "Create summaries sends each selected note’s saved title and body. "
                   + "Lookups can use extra requests. You can turn off online services in the Assistant’s settings.").printf(selected.name);
        }
        var ready = run_target_ready();
        var choosing = access_project != null && proposal == null;
        plan.visible = choosing && api_client is IAiCardDecisionApi;
        delegate_task.visible = choosing && api_client is IDelegationApi;
        modes.visible = plan.visible || delegate_task.visible;
        if ((plan.active && !plan.visible) || (delegate_task.active && !delegate_task.visible)) ask.active = true;
        show_mode();
        more.sensitive = draft_btn.sensitive = render_state.send_enabled && ready;
        var supported = selected != null && (selected.runner_id == AiRunTarget.AUTO_LOCAL || cloud) &&
            (selected.runner_id != AiRunTarget.CHATGPT_PLAN || get_selected_model_name() != null);
        delegate_btn.sensitive = ready && supported && render_state.send_enabled && !assignments.busy()
            && api_client is IDelegationApi && (proposal == null || !proposal.busy);
        delegate_btn.tooltip_text = supported ? "Allow one assignment to add existing tags to selected notes."
            : "Choose an on-device model, an API key or a named ChatGPT subscription model.";
        task_hint.label = assignments.busy() ? "Finish or stop the current assignment before starting another."
            : !supported ? delegate_btn.tooltip_text
            : "Choose a task, then select notes and review the limits before starting.";
        delegate_links_btn.sensitive = delegate_btn.sensitive;
        delegate_links_btn.tooltip_text = supported ? "Allow matching notes to link to one destination you choose."
            : delegate_btn.tooltip_text;
        summaries_btn.sensitive = delegate_btn.sensitive;
        summaries_btn.tooltip_text = supported ? "Create up to eight short summary cards under one parent you choose."
            : delegate_btn.tooltip_text;
        plan_btn.sensitive = draft_btn.sensitive;
        plan_btn.tooltip_text = ready
            ? "Share the saved card and look up relevant project notes. Review changes and optional assignments before starting."
            : unavailable_reason();
        connections_btn.sensitive = draft_btn.sensitive;
        connections_btn.tooltip_text = ready
            ? "Share this saved card and matching titles and tags with the assistant. Review additions before saving."
            : unavailable_reason();
        edit_btn.sensitive = draft_btn.sensitive;
        edit_btn.tooltip_text = ready
            ? "Send this card’s saved text to the assistant for review. Leave the prompt empty for a clarity edit."
            : unavailable_reason();
        draft_btn.tooltip_text = ready
            ? "Send your request and up to eight recent messages to this assistant. With an empty prompt, draft three cards."
            : unavailable_reason();
        send_btn.set_sensitive(render_state.send_enabled && ready);
        send_btn.set_tooltip_text(ready ? null : unavailable_reason());
    }

    // Cloud targets are paid for separately and see the prompt, so one is only used when it was
    // chosen, and nothing else takes over from it by itself.
    private bool run_target_ready() {
        var selected = selected_run_target_runner();
        if (AiRunTarget.is_cloud(wanted_runner_id)) {
            return cloud_allowed && selected != null && selected.runner_id == wanted_runner_id && selected.runtime.available;
        }
        if (selected == null) return run_target_runners.is_empty;
        return !AiRunTarget.is_cloud(selected.runner_id);
    }

    private string unavailable_reason() {
        if (selected_run_target_runner() == null) return "Choose an assistant before sending.";
        if (!cloud_allowed) return "Online services are turned off for this project.";
        if (wanted_runner_id == AiRunTarget.CHATGPT_PLAN) {
            return "Your ChatGPT subscription is not available. Check it in the Assistant’s settings, or choose something else.";
        }
        return "This API key is not available. Check it in the Assistant’s settings, or choose something else.";
    }

    private static AiRunnerInfo cloud_target(string id, string name, bool available,
                                             Gee.ArrayList<string>? models = null) {
        var runtime = new AiRunnerRuntimeInfo(available, available, false, 0, "", "",
                                              models ?? new Gee.ArrayList<string>(),
                                              new Gee.ArrayList<AiRunnerPullInfo>());
        return new AiRunnerInfo(id, name, "cloud", null, "cloud", true, 0, 0, runtime);
    }

    private void update_key_targets(Gee.ArrayList<AiRuntimeProvider> providers) {
        key_targets.clear();
        foreach (var provider in providers) {
            var name = AssistantSettings.service_name(provider);
            key_targets.add(cloud_target(AiRunTarget.for_api_key(provider.id), "%s API key".printf(name), true));
        }
        if (local_runners != null) update_run_target_controls();
        apply_render_state();
    }

    private void update_plan_target(Gee.ArrayList<string>? models) {
        plan_target = models != null
            ? cloud_target(AiRunTarget.CHATGPT_PLAN, "ChatGPT subscription", true, models) : null;
        if (local_runners != null) update_run_target_controls();
        apply_render_state();
    }

    // Signing in is a choice to use the plan. Staying with another service would be the surprise.
    private void choose_new_plan() {
        if (wanted_runner_id == AiRunTarget.CHATGPT_PLAN || !cloud_allowed) return;
        runner_before_plan = wanted_runner_id;
        model_before_plan = wanted_model_name;
        choose_run_target(AiRunTarget.CHATGPT_PLAN, "");
        settings.say_plan_chosen();
    }

    private void choose_run_target(string runner_id, string model_name) {
        restore_run_target(runner_id, model_name);
        run_target_chosen(runner_id, model_name);
    }

    private void update_run_target_controls() {
        var runners = new Gee.ArrayList<AiRunnerInfo>();
        runners.add_all(local_runners);
        if (plan_target != null) runners.add(plan_target);
        runners.add_all(key_targets);
        var wanted_is_listed = false;
        foreach (var runner in runners) {
            if (runner.runner_id == wanted_runner_id) wanted_is_listed = true;
        }
        if (AiRunTarget.is_cloud(wanted_runner_id) && !wanted_is_listed) {
            var name = wanted_runner_id == AiRunTarget.CHATGPT_PLAN ? "ChatGPT" : "API key";
            runners.add(cloud_target(wanted_runner_id, "%s (unavailable)".printf(name), false));
        }

        filling_run_targets = true;
        run_target_runners.clear();
        while (ai_runner_options.get_n_items() > 0) {
            ai_runner_options.remove(ai_runner_options.get_n_items() - 1);
        }

        // Gtk.DropDown automatically selects its first item, even when there is just one.
        if (runners.size > 0 && AiRunTarget.is_cloud(runners[0].runner_id)) {
            run_target_runners.add(null);
            ai_runner_options.append("Choose an assistant…");
        }
        foreach (var runner in runners) {
            run_target_runners.add(runner);
            var label = runner.name;
            if (runner.runtime.available && !AiRunTarget.is_cloud(runner.runner_id)) {
                label += " (available)";
            }
            ai_runner_options.append(label);
        }

        uint selected_runner_index = 0;
        for (int i = 0; i < run_target_runners.size; i++) {
            if (run_target_runners[i] != null && run_target_runners[i].runner_id == wanted_runner_id) {
                selected_runner_index = (uint) i;
                break;
            }
        }

        ai_runner_dropdown.set_selected(selected_runner_index);
        ai_runner_dropdown.set_sensitive(run_target_runners.size > 0);
        filling_run_targets = false;
        refresh_model_dropdown_for_selected_runner();
    }

    private void refresh_model_dropdown_for_selected_runner() {
        filling_run_targets = true;
        while (ai_model_options.get_n_items() > 0) {
            ai_model_options.remove(ai_model_options.get_n_items() - 1);
        }
        ai_model_options.append("(auto)");

        var runner = selected_run_target_runner();
        // Another runner standing in for the wanted one may not have its model.
        var preferred_model_name = runner != null && runner.runner_id == wanted_runner_id ? wanted_model_name : "";
        uint selected_model_index = 0;
        if (runner != null) {
            for (int i = 0; i < runner.runtime.models.size; i++) {
                var model_name = runner.runtime.models[i];
                ai_model_options.append(model_name);
                if (preferred_model_name == model_name) {
                    selected_model_index = (uint) i + 1;
                }
            }
        }

        ai_model_dropdown.set_selected(selected_model_index);
        ai_model_dropdown.set_sensitive(runner != null && runner.runtime.models.size > 0);
        filling_run_targets = false;
        apply_render_state();
    }

    private AiRunnerInfo? selected_run_target_runner() {
        if (run_target_runners.size == 0) {
            return null;
        }
        var selected = ai_runner_dropdown.get_selected();
        if (selected == Gtk.INVALID_LIST_POSITION || selected >= run_target_runners.size) {
            return null;
        }
        return run_target_runners[(int) selected];
    }

    private async void refresh_nudges_async(uint request_serial,
                                            string? project_id,
                                            string? card_id) {
        if (api_client == null || project_id == null || project_id.strip().length == 0) {
            if (request_serial == nudges_request_serial) {
                render_nudges(new Gee.ArrayList<AiNudge>());
            }
            return;
        }
        try {
            var nudges = yield api_client.list_ai_nudges(project_id, card_id);
            if (request_serial != nudges_request_serial) {
                return;
            }
            render_nudges(nudges);
        } catch (Error e) {
            if (request_serial != nudges_request_serial) {
                return;
            }
            render_nudges(new Gee.ArrayList<AiNudge>());
            debug_log_requested("NUDGE_LIST_ERROR %s".printf(e.message));
        }
    }

    private static string nudges_text(Gee.List<AiNudge> nudges) {
        var text = new StringBuilder();
        foreach (var nudge in nudges) {
            text.append("%s\n%s\n%s\n".printf(nudge.nudge_id, nudge.title, nudge.body));
            foreach (var suggestion in nudge.suggestions) {
                text.append("- %s\n".printf(suggestion));
            }
        }
        return text.str;
    }

    private void render_nudges(Gee.List<AiNudge> nudges) {
        var text = nudges_text(nudges);
        if (text == nudges_shown) {
            return;
        }
        nudges_shown = text;
        Gtk.Widget? child = ai_nudges_box.get_first_child();
        while (child != null) {
            var next = child.get_next_sibling();
            ai_nudges_box.remove(child);
            child = next;
        }

        if (nudges.size == 0) {
            ai_nudges_section.set_visible(false);
            return;
        }

        ai_nudges_section.set_visible(true);
        foreach (var nudge in nudges) {
            ai_nudges_box.append(build_nudge_widget(nudge));
        }
    }

    private Gtk.Widget build_nudge_widget(AiNudge nudge) {
        var frame = new Gtk.Frame(null);
        var box = new Gtk.Box(Gtk.Orientation.VERTICAL, 6);
        box.set_margin_top(8);
        box.set_margin_bottom(8);
        box.set_margin_start(8);
        box.set_margin_end(8);

        var header = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
        var title = new Gtk.Label(nudge.title) { xalign = 0.0f };
        title.add_css_class("heading");
        title.set_hexpand(true);
        title.set_wrap(true);
        title.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
        var dismiss_btn = new Gtk.Button.with_label("Dismiss");
        // The handler takes the button from the signal: capturing it, the button would keep itself.
        dismiss_btn.clicked.connect((clicked) => {
            // One request per click: the button comes back only if the dismissal fails.
            var button = (Gtk.Button) clicked;
            button.set_sensitive(false);
            dismiss_nudge.begin(nudge.nudge_id, button);
        });
        header.append(title);
        header.append(dismiss_btn);

        box.append(header);
        if (nudge.kind == "card.title_suggestion" && nudge.suggestions.size > 0) {
            foreach (var suggestion in nudge.suggestions) {
                var row = new Gtk.Box(Gtk.Orientation.HORIZONTAL, 6);
                var suggestion_label = new Gtk.Label(suggestion) { xalign = 0.0f };
                suggestion_label.set_wrap(true);
                suggestion_label.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
                suggestion_label.set_hexpand(true);
                var apply_btn = new Gtk.Button.with_label("Apply");
                apply_btn.clicked.connect(() => {
                    title_suggestion_apply_requested(nudge.nudge_id, nudge.card_id, suggestion);
                });
                row.append(suggestion_label);
                row.append(apply_btn);
                box.append(row);
            }
        } else {
            var body = new Gtk.Label(nudge.body) { xalign = 0.0f };
            body.set_wrap(true);
            body.set_wrap_mode(Pango.WrapMode.WORD_CHAR);
            box.append(body);
        }
        frame.set_child(box);
        return frame;
    }

    private async void dismiss_nudge(string nudge_id, Gtk.Button dismiss_btn) {
        if (api_client == null) {
            return;
        }
        try {
            yield api_client.dismiss_ai_nudge(nudge_id);
            refresh_nudges(nudges_project_id, nudges_card_id);
        } catch (Error e) {
            dismiss_btn.set_sensitive(true);
            debug_log_requested("NUDGE_DISMISS_ERROR %s".printf(e.message));
            error_reported("Dismiss nudge failed", e.message);
        }
    }
}

}
