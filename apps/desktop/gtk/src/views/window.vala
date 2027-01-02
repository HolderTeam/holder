namespace HolderLinux {

public class MainWindow : Adw.ApplicationWindow {
    private delegate void StateApplyFunc();

    private enum PdfDownloadState {
        IDLE,
        DOWNLOADING,
        RETRY_QUEUED,
        FAILED
    }

    private class PendingOcrReview : Object {
        public IPdfOcrApi api;
        public string project_id;
        public PdfOcrPreview preview;

        public PendingOcrReview(IPdfOcrApi api, string project_id, PdfOcrPreview preview) {
            this.api = api;
            this.project_id = project_id;
            this.preview = preview;
        }

        public async void discard() {
            try {
                yield api.discard_pdf_ocr(project_id, preview.preview_id);
            } catch (Error e) {
                debug("Could not discard OCR preview: %s", e.message);
            }
        }
    }

    internal GuidedSetup guided_setup = new GuidedSetup();
    private bool guided_setup_was_running = false;
    internal SyncOverview sync_overview;
    private NewProjectSync new_project_sync;
    private GitHubAccountBox guided_setup_account = new GitHubAccountBox();
    private Adw.ToastOverlay toast_overlay; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    private GLib.ListStore project_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection project_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GLib.ListStore card_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection card_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GLib.ListStore ai_thread_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection ai_thread_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GLib.ListStore search_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer

    private WorkspacePane workspace; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GtkSource.Buffer editor_buffer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private GtkSource.View editor_view; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private EditorFontStyle editor_font_style; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SearchEntry search_entry; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Label search_summary_label; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.SingleSelection search_selection; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.ListView search_list; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SidebarPane sidebar; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Gtk.Paned root_paned; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AiPanel ai_panel; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AssetPreviewPane asset_preview; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AttachmentLoadTicket? preview_load_ticket;
    private SearchPdfResult? preview_pdf_match;
    private string? saved_pdf_extraction_id;
    private string? saved_pdf_translation_id;
    private SavedPdfTranslation? preferred_pdf_translation;
    private uint pdf_translation_lookup_generation;
    private uint pdf_poll_fast_window_ms;
    private uint pdf_poll_slow_delay_ms;
    private PendingOcrReview? pending_ocr_review;
    private int preview_initial_page = 1;
    private PdfDownloadState pdf_download_state;
    private ToolboxPane toolbox; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private PlaceVisit place_visit = new PlaceVisit();
    // Help or local info is in the editor, where a card or the project's overview would be.
    private bool page_shown = false;
    private Gee.ArrayList<string> copied_texts = new Gee.ArrayList<string>();
    private bool placing_copied_texts = false;
    private ProjectLockWatch project_lock_watch = new ProjectLockWatch();
    private ShellKeys shell_keys; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private const int COPY_WAIT_MS = 30;
    private MainController controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ProjectCreateController project_create_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ExplorerSelectionController explorer_selection_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SidebarDataRenderer sidebar_data_renderer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SidebarSelectionRenderer sidebar_selection_renderer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SearchSelectionController search_selection_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SelectionRequestController selection_request_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SelectionIntentController selection_intent_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SelectionIntentOrchestrator selection_intent_orchestrator; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SelectionController selection_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private SelectionTransitionController selection_transition_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ToolboxBreadcrumbController toolbox_breadcrumb_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ToolboxEventOrchestrator toolbox_event_orchestrator; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowFeedbackOrchestrator window_feedback_orchestrator; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowActionBinder window_action_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowSidebarEventBinder window_sidebar_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowWorkspaceEventBinder window_workspace_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowSelectionEditorEventBinder window_selection_editor_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowFlowboardEventBinder window_flowboard_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowLifecycleEventBinder window_lifecycle_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowStateEventBinder window_state_event_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ShareController share_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private CardAppendController card_append_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private RecoveryController recovery_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private RecoveryUiController recovery_ui_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private RecoveryDialogAdapter recovery_dialog_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowInternalLinkNavigator internal_link_navigator; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private LocalInfoController local_info_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private LocalInfoFlowController local_info_flow_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowEditorRenderer editor_renderer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowActivityFeedback activity_feedback; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowActionsAdapter window_actions_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private UpdateCheckService update_check_service; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IUriLauncher uri_launcher; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IFilePicker file_picker; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private UpdateDialogAdapter update_dialog_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private RepositoryLockDialogAdapter repository_lock_dialog_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private CardActionDialogAdapter card_action_dialog_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ProjectCreateDialogAdapter project_create_dialog_adapter; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private PrintService print_service; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private PrintAdapter print_ui_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AiRunController ai_run_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AiNudgeController ai_nudge_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AssetPreviewController asset_preview_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AssetCache asset_cache; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private MarkdownResourceImageController markdown_resource_image_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private InlineResourceImageRenderer inline_resource_image_renderer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private InlineImageRefresh inline_image_refresh; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AttachmentSelection attachment_selection = new AttachmentSelection();
    private Gee.HashSet<string> missing_project_ids = new Gee.HashSet<string>();
    private bool settings_lead_back = false;
    private signal void missing_projects_listed(Gee.ArrayList<MissingProject> missing);
    private AssetImportFlow asset_import_flow; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AiPanelEventOrchestrator ai_panel_event_orchestrator; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private FindReplaceController find_replace_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private FlowboardController flowboard_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private FlowboardContextController flowboard_context_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ToolHelpController tool_help_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AppStateStore app_state_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ActivityLogStore activity_log_store; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private ActivityLogController activity_log_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private IActivityReducer activity_reducer; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private AppTransitionController app_transition_controller; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private MainControllerSignalBinder main_controller_signal_binder; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private Settings? settings; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint flowboard_refresh_idle_id = 0; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool sidebar_visible = true; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private int last_sidebar_position = WindowGeometry.DEFAULT_SIDEBAR_WIDTH; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private WindowCloseGuard close_guard; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private bool script_close_failed = false;

    private uint applying_state_depth = 0; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint rendered_sidebar_data_version = uint.MAX; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: field released only by the generated finalizer
    private uint git_refresh_serial = 0;
    private uint search_open_serial = 0;
    private string? pdf_preview_project_id;
    // Pull reports are announced once each; only pulls finished after the window opened are news.
    private GitPullReportTracker pull_reports = new GitPullReportTracker(new DateTime.now_utc().to_unix());
    // Background pulls that may have brought cards this window does not show yet.
    private GitPullWatch pull_watch = new GitPullWatch(new DateTime.now_utc().to_unix());
    // Each project's current commit, as the daemon's change events last reported it.
    private Gee.HashMap<string, string> project_revisions = new Gee.HashMap<string, string>();
    private bool pull_report_check_running = false;
    private bool pull_report_recheck = false;
    private ApiClient? diagnostic_client; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: declaration maps to generated finalizer cleanup
    private ulong request_failed_handler = 0;
    private ulong repository_locked_handler = 0;

    public MainWindow(Adw.Application app,
                      int startup_width = 0,
                      int startup_height = 0,
                      MainWindowServices? window_services = null) {
        var services = window_services ?? new MainWindowServices();
        var boot_settings = services.settings;
        var startup_geometry = resolve_startup_window_state(
            boot_settings,
            startup_width,
            startup_height
        );
        Object(
            application: app,
            default_width: startup_geometry.width,
            default_height: startup_geometry.height,
            title: "Holder"
        );
        var icon_name = app.get_application_id();
        if (icon_name == null || icon_name == "") {
            icon_name = "team.holder.Holder";
        }
        set_icon_name(icon_name);

        project_store = new GLib.ListStore(typeof(Project));
        project_selection = new Gtk.SingleSelection(project_store);

        card_store = new GLib.ListStore(typeof(CardSummary));
        card_selection = new Gtk.SingleSelection(card_store);
        // A save refills the list: the first card isn't chosen in the moment before the open one is.
        card_selection.set_autoselect(false);
        ai_thread_store = new GLib.ListStore(typeof(AiThreadSummary));
        ai_thread_selection = new Gtk.SingleSelection(ai_thread_store);
        search_store = new GLib.ListStore(typeof(SearchCardResult));

        toast_overlay = new Adw.ToastOverlay();
        root_paned = new Gtk.Paned(Gtk.Orientation.HORIZONTAL);
        root_paned.set_wide_handle(true);
        root_paned.set_position(last_sidebar_position);
        toast_overlay.set_child(root_paned);
        set_content(toast_overlay);

        workspace = new WorkspacePane(search_store);
        editor_buffer = workspace.editor_buffer;
        editor_view = workspace.editor_view;
        inline_resource_image_renderer = workspace.inline_resource_images;
        asset_cache = new AssetCache();
        markdown_resource_image_controller = new MarkdownResourceImageController();
        inline_image_refresh = new InlineImageRefresh(
            new MainLoopScheduler(),
            asset_cache,
            new RendererInlineImageSink(inline_resource_image_renderer),
            markdown_resource_image_controller
        );
        inline_image_refresh.refresh_due.connect(() => {
            refresh_inline_resource_images.begin();
        });
        editor_font_style = new EditorFontStyle(editor_view);
        settings = boot_settings;
        if (settings != null) {
            last_sidebar_position = WindowGeometry.clamp_sidebar_width(
                settings.get_int(AppSettings.KEY_SIDEBAR_WIDTH)
            );
            workspace.set_ai_panel_width(settings.get_int(AppSettings.KEY_AI_PANEL_WIDTH));
            workspace.set_asset_preview_width(settings.get_int(AppSettings.KEY_ASSET_PREVIEW_WIDTH));
            workspace.set_card_details_width(settings.get_int(AppSettings.KEY_CARD_DETAILS_WIDTH));
            workspace.place_share = settings.get_double(AppSettings.KEY_PLACE_SHARE);
            settings.bind(AppSettings.KEY_PLACE_PINNED, workspace, "place-pinned", SettingsBindFlags.DEFAULT);
        }
        apply_persisted_preferences();
#if HOLDER_WINDOWS
        ((Gtk.Widget) this).realize.connect(watch_screen);
#endif
        if (settings != null) settings.changed.connect(on_setting_changed);
        apply_editor_scheme();
        Adw.StyleManager.get_default().notify["dark"].connect(apply_editor_scheme);
        search_entry = workspace.search_entry;
        search_summary_label = workspace.search_summary_label;
        search_selection = workspace.search_selection;
        search_list = workspace.search_list;
        ai_panel = workspace.ai_panel;
        if (settings != null) {
            var saved = (!) settings;
            saved.bind(AppSettings.KEY_CLOUD_AI_NOTICE_SEEN, ai_panel, "cloud-notice-seen", SettingsBindFlags.DEFAULT);
            ai_panel.restore_run_target(saved.get_string(AppSettings.KEY_AI_RUNNER),
                                        saved.get_string(AppSettings.KEY_AI_MODEL));
            ai_panel.run_target_chosen.connect((runner_id, model_name) => {
                saved.set_string(AppSettings.KEY_AI_RUNNER, runner_id);
                saved.set_string(AppSettings.KEY_AI_MODEL, model_name);
            });
        }
        asset_preview = workspace.asset_preview;
        toolbox = workspace.toolbox;
        editor_renderer = new WindowEditorRenderer(this, workspace, search_summary_label, ai_panel);
        editor_renderer.content_rendered.connect(() => {
            refresh_connections_internal_links_from_editor();
            queue_inline_resource_images_refresh();
        });
        editor_renderer.apply();
        local_info_controller = new LocalInfoController(new WindowLocalInfoLogger(toolbox));
        app_state_store = new AppStateStore();
        activity_log_store = new ActivityLogStore();
        activity_reducer = new SessionActivityReducer();
        app_transition_controller = new AppTransitionController(app_state_store);
        selection_transition_controller = new SelectionTransitionController(app_transition_controller);
        var controller_project_store = new GLib.ListStore(typeof(Project));
        var controller_card_store = new GLib.ListStore(typeof(CardSummary));
        var controller_ai_thread_store = new GLib.ListStore(typeof(AiThreadSummary));
        controller = new MainController(
            controller_project_store,
            new GtkSingleSelectionState(project_selection),
            controller_card_store,
            new GtkSingleSelectionState(card_selection),
            controller_ai_thread_store,
            new GtkSingleSelectionState(ai_thread_selection),
            search_store,
            new SearchEntryTextProvider(search_entry),
            new SourceBufferTextProvider(editor_buffer),
            services.api_factory,
            services.server_discovery,
            null,
            null,
            null,
            app_state_store,
            null,
            settings
        );
        activity_log_controller = new ActivityLogController(activity_log_store, controller);
        activity_feedback = new WindowActivityFeedback(
            workspace,
            toolbox,
            toast_overlay,
            activity_log_controller,
            controller
        );
        pdf_poll_fast_window_ms = services.pdf_poll_fast_window_ms;
        pdf_poll_slow_delay_ms = services.pdf_poll_slow_delay_ms;
        update_check_service = services.update_check;
        uri_launcher = services.uri_launcher;
        file_picker = services.file_picker;
        project_create_controller = new ProjectCreateController();
        explorer_selection_controller = new ExplorerSelectionController(
            project_store,
            card_store,
            ai_thread_store
        );
        sidebar_data_renderer = new SidebarDataRenderer(
            project_store,
            card_store,
            ai_thread_store
        );
        sidebar_selection_renderer = new SidebarSelectionRenderer(
            project_selection,
            card_selection,
            ai_thread_selection,
            explorer_selection_controller
        );
        search_selection_controller = new SearchSelectionController(search_store);
        selection_request_controller = new SelectionRequestController(
            explorer_selection_controller
        );
        selection_intent_controller = new SelectionIntentController();
        selection_controller = new SelectionController(controller);
        share_controller = new ShareController(uri_launcher);
        card_append_controller = new CardAppendController();
        local_info_flow_controller = new LocalInfoFlowController(
            new WindowLocalInfoFlowContext(controller),
            local_info_controller
        );
        window_actions_adapter = new WindowActionsAdapter(this);
        update_dialog_adapter = new UpdateDialogAdapter(this);
        repository_lock_dialog_adapter = new RepositoryLockDialogAdapter(this);
        card_action_dialog_adapter = new CardActionDialogAdapter(this);
        project_create_dialog_adapter = new ProjectCreateDialogAdapter(this);
        print_service = new PrintService();
        print_ui_controller = new PrintAdapter(print_service);
        recovery_controller = new RecoveryController(
            new WindowRecoveryContext(controller),
            services.recovery_service
        );
        recovery_ui_controller = new RecoveryUiController(recovery_controller);
        recovery_dialog_adapter = new RecoveryDialogAdapter(this, recovery_ui_controller, file_picker);
        ai_run_controller = new AiRunController(controller);
        ai_run_controller.run_locked.connect(offer_lock_removal);
        ai_nudge_controller = new AiNudgeController(controller);
        asset_preview_controller = new AssetPreviewController();
        find_replace_controller = new FindReplaceController(
            new WindowFindReplaceOps(editor_buffer, editor_view)
        );
        flowboard_controller = new FlowboardController(project_selection, card_store);
        flowboard_context_controller = new FlowboardContextController();
        controller.card_change_started.connect(flowboard_controller.show_change);
        controller.card_change_finished.connect(flowboard_controller.finish_change);
        selection_intent_orchestrator = new SelectionIntentOrchestrator(
            selection_intent_controller,
            selection_transition_controller,
            selection_controller,
            controller,
            flowboard_controller,
            project_selection,
            card_selection,
            ai_thread_selection,
            search_selection,
            card_store,
            search_selection_controller,
            (kind, message, project_id, card_id) => {
                log_activity(kind, message, project_id, card_id, null);
            }
        );
        internal_link_navigator = new WindowInternalLinkNavigator(
            new InternalLinkController(),
            new TagNavigationController(),
            editor_buffer,
            editor_view,
            controller,
            selection_intent_orchestrator,
            card_action_dialog_adapter,
            toolbox,
            workspace,
            toast_overlay,
            null,
            markdown_resource_image_controller,
            uri_launcher
        );
        internal_link_navigator.resource_preview_requested.connect((resource_id) => {
            preview_inline_resource(resource_id);
        });
        toolbox_breadcrumb_controller = new ToolboxBreadcrumbController(
            selection_intent_orchestrator
        );
        ai_panel_event_orchestrator = new AiPanelEventOrchestrator(
            ai_panel,
            ai_run_controller,
            new WindowAiPanelEventSink(this)
        );
        tool_help_controller = new ToolHelpController();
        toolbox_event_orchestrator = new ToolboxEventOrchestrator(
            new WindowToolboxEventSource(toolbox),
            toolbox_breadcrumb_controller,
            selection_intent_orchestrator,
            controller,
            new WindowToolboxEventSink(this)
        );
        window_feedback_orchestrator = new WindowFeedbackOrchestrator(
            find_replace_controller,
            share_controller,
            card_append_controller,
            recovery_ui_controller,
            recovery_dialog_adapter,
            print_ui_controller,
            new WindowFeedbackSink(this)
        );
        window_action_binder = new WindowActionBinder(this, new WindowActionSink(this));

        sidebar = new SidebarPane(project_selection, card_selection, ai_thread_selection);
        sidebar.ai_thread_opened.connect(workspace.show_ai_assistant);
        sidebar.place_requested.connect((place_id) => { workspace.show_place(place_id); });
        sidebar.project_clicked.connect(back_to_project);
        sidebar.card_clicked.connect(back_to_card);
        workspace.place_changed.connect(() => {
            sidebar.set_open_place(workspace.open_place, workspace.card_in_view);
            show_open_card_on_flowboard();
            if (workspace.open_place != null) {
                place_visit.begin(controller.selected_project_id(), controller.selected_card_id());
            }
        });
        toolbox.place_help_requested.connect(show_tool_help_page);
        toolbox.flowboard_card_open_requested.connect(() => { place_visit.choose_card(); });
        toolbox.connections_card_open_requested.connect(() => { place_visit.choose_card(); });
        toolbox.resources_card_open_requested.connect(() => { place_visit.choose_card(); });
        toolbox.milestones_card_open_requested.connect(() => { place_visit.choose_card(); });
        toolbox.history_card_open_requested.connect(() => { place_visit.choose_card(); });
        toolbox.python_requested.connect(() => {
            show_preferences_dialog().show_category(workspace.scripts.page.name);
            workspace.scripts.install();
        });
        sidebar.project_settings_requested.connect((project_id) => { show_project_settings(project_id); });
        sidebar.card_print_requested.connect((card_id) => { print_card.begin(card_id); });
        sidebar.card_email_requested.connect((card_id) => { send_card_as_email.begin(card_id); });
        sidebar.card_move_to_project_requested.connect(choose_project_for_card);
        toolbox.flowboard_card_move_to_project_requested.connect(choose_project_for_card);
        window_sidebar_event_binder = new WindowSidebarEventBinder(
            new WindowSidebarEventSource(sidebar),
            new WindowSidebarEventSink(this)
        );
        window_workspace_event_binder = new WindowWorkspaceEventBinder(
            new WindowWorkspaceEventSource(workspace),
            new WindowWorkspaceEventSink(this)
        );
        window_selection_editor_event_binder = new WindowSelectionEditorEventBinder(
            project_selection,
            card_selection,
            ai_thread_selection,
            editor_buffer,
            editor_view,
            new WindowSelectionEditorEventSink(this)
        );
        window_flowboard_event_binder = new WindowFlowboardEventBinder(
            card_store,
            flowboard_controller,
            new WindowFlowboardEventSink(this)
        );
        window_lifecycle_event_binder = new WindowLifecycleEventBinder(
            project_create_controller,
            new GtkWindowCloseRequestSource(this),
            new WindowLifecycleEventSink(this)
        );
        window_state_event_binder = new WindowStateEventBinder(
            new GtkPanedPositionSource(root_paned),
            app_state_store,
            new WindowStateEventSink(this)
        );
        shell_keys = new ShellKeys(app);
        notify["focus-widget"].connect(() => {
            shell_keys.set_shell_has_cursor(toolbox.terminal_tool.is_shell(get_focus()));
        });
        root_paned.set_start_child(sidebar.widget);
        root_paned.set_end_child(workspace.widget);
        root_paned.set_resize_start_child(true);
        root_paned.set_shrink_start_child(false);
        root_paned.set_position(last_sidebar_position);

        main_controller_signal_binder = new MainControllerSignalBinder(
            new WindowMainControllerSignalSource(controller),
            new WindowMainControllerSignalSink(this)
        );
        main_controller_signal_binder.bind();
        controller.recovery_draft_available.connect((draft) => {
            show_recovery_draft(draft);
        });
        controller.editor_text_merged.connect((text) => {
            editor_renderer.merge_editor_text(text);
        });
        controller.card_versions_kept.connect((project_id, card_id, copy_id) => {
            show_card_versions_kept(project_id, card_id, copy_id);
        });
        close_guard = new WindowCloseGuard(new MainControllerCloseHost(controller), new MainLoopScheduler());
        close_guard.close_ready.connect(() => {
            close();
        });
        close_guard.unsafe_close_detected.connect((details) => {
            show_unsafe_close_dialog(details);
        });
        close_guard.hide_requested.connect(() => {
            set_visible(false);
        });
        close_guard.show_requested.connect(() => {
            present();
        });
        close_guard.changes_late.connect(() => {
            show_error(WindowCloseGuard.CHANGES_LATE_TITLE, WindowCloseGuard.CHANGES_LATE_DETAILS);
        });
        notify["visible"].connect(() => {
            if (get_visible()) close_guard.on_window_shown();
        });
        controller.card_changes_settled.connect((saved) => {
            if (!saved) {
                // Before the error, so that the window is there to show it.
                close_guard.on_card_changes_settled(false);
                return;
            }
            Idle.add(() => {
                close_guard.on_card_changes_settled(true);
                return Source.REMOVE;
            });
        });
        asset_import_flow = new AssetImportFlow(
            new MainLoopScheduler(),
            (out project_id, out card_id) => {
                var current_project = controller.get_current_project();
                var current_card = controller.get_current_card();
                project_id = current_project != null ? current_project.project_id : null;
                card_id = current_card != null ? current_card.card_id : null;
            }
        );
        asset_import_flow.status_changed.connect((text) => {
            set_status(text);
        });
        controller.editor_save_settled.connect((saved) => {
            close_guard.on_editor_save_settled(saved);
        });
        ai_panel_event_orchestrator.bind();
        ai_nudge_controller.debug_log_requested.connect((message) => {
            log_debug_line(message);
        });
        ai_nudge_controller.nudges_refresh_requested.connect((project_id, card_id) => {
            ai_panel.refresh_nudges(project_id, card_id);
        });
        ai_panel.title_suggestion_apply_requested.connect((nudge_id, card_id, title_text) => {
            ai_nudge_controller.apply_title_suggestion.begin(nudge_id, card_id, title_text);
        });
        toolbox_event_orchestrator.bind();
        window_feedback_orchestrator.bind();
        window_action_binder.bind();
        if (PLATFORM == "darwin") {
            notify["visible-dialog"].connect(update_menu_bar);
            workspace.card_bar.notify["visible"].connect(update_menu_bar);
            notify["focus-widget"].connect(update_menu_bar);
            card_selection.notify["selected-item"].connect(update_menu_bar);
            workspace.editor_view.notify["editable"].connect(update_menu_bar);
            workspace.panel_menu.availability_changed.connect(update_menu_bar);
            update_menu_bar();
            var view_menu = application?.get_menu_by_id("mac-view-menu") as GLib.Menu;
            if (view_menu != null) ((!) view_menu).insert_section(0, null, workspace.panel_menu.model);
        }
        window_sidebar_event_binder.bind();
        window_workspace_event_binder.bind();
        window_selection_editor_event_binder.bind();

        toolbox.set_settings(settings);
        toolbox.set_activity_log_store(activity_log_store);
        toolbox.bind_connections_context(project_selection, card_store, card_selection);
        toolbox.bind_flowboard_controller(flowboard_controller);
        guided_setup.project_connected.connect((project_id) => {
            refresh_servers.begin();
        });
        ai_panel.assignments.saved.connect((project_id) => {
            controller.refresh_ai_cards.begin(project_id);
        });
        toolbox.project_history_tool.assignment_undone.connect((project_id) => {
            ai_panel.assignment_undone(project_id);
            controller.refresh_ai_cards.begin(project_id);
        });
        toolbox.storage_requested.connect((project_id) => { show_project_settings(project_id, "storage"); });
        workspace.asset_preview_toggled.connect((visible) => {
            workspace.set_asset_preview_visible(visible);
            if (!visible) {
                asset_preview.close_ocr_review();
                asset_preview.close_translation();
                var was_pdf_search_preview = pdf_preview_project_id != null;
                clear_pdf_search_preview();
                attachment_selection.dismiss_preview();
                if (was_pdf_search_preview) refresh_current_card_attachments();
            } else if (pdf_preview_project_id == null && attachment_selection.selected_index >= 0) {
                load_attachment.begin(attachment_selection.selected_index);
            }
        });
        toolbox.asset_preview_requested.connect((resource, asset) => {
            preview_resource(resource, asset);
        });
        toolbox.project_resources_loaded.connect((project_id, resources) => {
            apply_inline_project_resources(project_id, resources);
        });
        asset_preview.attachment_selected.connect((index) => {
            clear_pdf_search_preview();
            load_attachment.begin((int) index);
        });
        asset_preview.saved_text_requested.connect((use_current) => load_saved_pdf_text.begin(use_current));
        asset_preview.ocr_review_opened.connect(() => check_german_ocr.begin());
        asset_preview.ocr_review_closed.connect(discard_pending_ocr);
        asset_preview.widget.unrealize.connect(asset_preview.close_ocr_review);
        asset_preview.widget.unrealize.connect(asset_preview.close_translation);
        asset_preview.ocr_preview_requested.connect((language) => preview_pdf_ocr.begin(language));
        asset_preview.ocr_save_requested.connect((preview) => save_pdf_ocr.begin(preview));
        asset_preview.translation_catalog_requested.connect(() => load_translation_catalog.begin());
        asset_preview.translate_requested.connect((language) => translate_pdf.begin(language));
        asset_preview.saved_translation_requested.connect(choice => reopen_pdf_translation.begin(choice));
        asset_preview.translation_save_requested.connect((preview) => save_pdf_translation.begin(preview));
        asset_preview.translation_languages_requested.connect(show_language_preferences);
        ai_panel.settings.overrides_requested.connect((project_id) => { leave_preferences_for_project(project_id, "overrides"); });
        ai_panel.settings_requested.connect(() => { show_preferences_dialog().show_category(ai_panel.settings.page.name); });
        ai_panel.said.connect(say_in_front);
        workspace.languages.overrides_requested.connect((project_id) => { leave_preferences_for_project(project_id, "overrides"); });
        workspace.said.connect(add_toast);
        workspace.automatic_translation_settings_changed.connect(() => {
            var ticket = preview_load_ticket;
            var extraction_id = saved_pdf_extraction_id;
            var api = controller.get_api_client() as IPdfTranslationApi;
            if (ticket != null && extraction_id != null && api != null)
                find_pdf_translation.begin(ticket, api, extraction_id, ++pdf_translation_lookup_generation, true);
        });
        asset_preview.attach_requested.connect(() => pick_attachment.begin());
        asset_preview.linked_cards_requested.connect((resource) => controller.show_resource_references(resource));
        asset_preview.open_external_requested.connect(() => {
            open_selected_asset_externally.begin();
        });
        asset_preview.export_requested.connect(() => {
            export_selected_asset.begin();
        });
        asset_preview_controller.attachments_loaded.connect((attachments) => {
            apply_card_attachments(attachments);
        });
        asset_preview_controller.project_resources_loaded.connect((project_id, resources) => {
            apply_inline_project_resources(project_id, resources);
        });
        inline_resource_image_renderer.preview_requested.connect((resource, asset) => {
            preview_resource(resource, asset);
        });
        asset_preview_controller.load_failed.connect((message) => {
            if (workspace.is_asset_preview_visible() && pdf_preview_project_id == null) {
                asset_preview.show_error(null, "Could not load this Card's attachments: " + message);
            }
        });
        activity_log_store.entry_added.connect((entry) => {
            foreach (var candidate in activity_reducer.reduce(activity_log_store.snapshot())) {
                ai_nudge_controller.evaluate_candidate.begin(candidate);
            }
            if (workspace.is_ai_panel_visible() && entry.kind == "result.card.autosave") {
                ai_nudge_controller.evaluate_title_suggestion_for_current_card.begin();
            }
        });
        window_flowboard_event_binder.bind();
        window_lifecycle_event_binder.bind();
        window_state_event_binder.bind();

        if (startup_geometry.start_maximized) {
            maximize();
        }

        // The app asks holderctl to start the daemon (so it stops itself when the app goes
        // away) and holds an event stream open so the daemon knows it is in use. Where a launcher
        // still starts the backend first (macOS today), ensure simply finds it running.
        controller.debug_log_requested.connect((line) => {
            log_debug_line(line);
        });
        if (services.backend_starter != null) {
            controller.backend_starter = services.backend_starter;
        } else if (!services.find_backend_starter) {
            log_debug_line("BACKEND_ENSURE skipped: not asked to start one");
        } else if (PLATFORM == "linux" || PLATFORM == "windows" || PLATFORM == "darwin") {
            var holderctl = BackendEnsure.locate_holderctl_for_this_program();
            if (holderctl != null) {
                log_debug_line("BACKEND_ENSURE using %s".printf((string) holderctl));
                controller.backend_starter = new BackendEnsure((!) holderctl);
            } else {
                // Not an error: a daemon started by hand, as when running from a build directory,
                // still works.
                var override_path = Environment.get_variable("HOLDER_CTL");
                log_debug_line("BACKEND_ENSURE skipped: holderctl not found beside %s or on PATH%s".printf(
                    BackendEnsure.program_directory() ?? "(unknown program directory)",
                    override_path != null
                        ? ", and HOLDER_CTL=%s is not an executable".printf((!) override_path)
                        : " (HOLDER_CTL can name one)"));
            }
        } else {
            log_debug_line("BACKEND_ENSURE skipped: not done on %s yet".printf(PLATFORM)); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the app builds only for Linux, Windows and macOS
        }
        if (services.presence != null) {
            controller.presence = services.presence;
        } else {
            // The app's own presence stream; the window tests pass a recorded one so they never
            // contact a daemon, and PresenceStream has tests of its own.
            // LCOV_EXCL_START
            // GCOVR_EXCL_START
            var presence_stream = new PresenceStream(
                new SoupApiHttpTransport(),
                new FileServerDiscovery(),
                new MainLoopScheduler()
            );
            presence_stream.debug_log_requested.connect((line) => {
                log_debug_line(line);
            });
            controller.presence = presence_stream;
            // GCOVR_EXCL_STOP
            // LCOV_EXCL_STOP
        }
        ((!) controller.presence).project_changed.connect((project_id, git_revision) => {
            if (git_revision != null) {
                project_revisions.set(project_id, (!) git_revision);
            } else {
                project_revisions.unset(project_id);
            }
            var is_new = project_id != "" && !controller.has_project_summary(project_id);
            if (is_new) refresh_project_list.begin();
            // Home says which projects there are, and a project that was waited for may have come.
            if (is_new || is_home_project(project_id) || (project_id in missing_project_ids)) {
                refresh_missing_projects.begin();
            }
            if (controller.selected_project_id() == project_id) {
                check_pull_report.begin(project_id, true);
                // A nudge is saved at once, and a local model may improve its wording later.
                ai_panel.refresh_nudges(project_id, controller.selected_card_id());
            }
        });
        ((!) controller.presence).project_removed.connect((project_id) => {
            project_revisions.unset(project_id);
            if (controller.selected_project_id() == project_id) leave_removed_project.begin();
            else if (controller.has_project_summary(project_id)) refresh_project_list.begin();
        });
        sync_overview = new SyncOverview(project_store, settings);
        new_project_sync = new NewProjectSync(settings);
        new_project_sync.ended.connect(new_project_sync_ended);
        controller.project_created.connect((project_id) => { new_project_sync.add.begin(project_id); });
        sync_overview.synced.connect((project_id) => { check_pull_report.begin(project_id, true); });
        var safety_line = new SafetyLine(sync_overview);
        safety_line.set_up_requested.connect(() => { show_keep_safe(); });
        safety_line.recovery_file_requested.connect(save_home_recovery_file);
        var running_line = new RunningLine(toolbox.scripts_tool.runs);
        toolbox.scripts_tool.on_show_changed.connect(() => { running_line.on_show = toolbox.scripts_tool.on_show; });
        editor_buffer.bind_property("style-scheme", toolbox.scripts_tool.code_buffer, "style-scheme",
                                    BindingFlags.SYNC_CREATE);
        running_line.show_requested.connect(show_running_script);
        workspace.footer.append(running_line);
        toolbox.scripts_tool.cards_changed.connect((project_id) => { show_what_script_changed.begin(project_id); });
        workspace.footer.append(safety_line);
        guided_setup.changed.connect(guided_setup_moved);
        // The daemon doesn't announce its own syncs.
        notify["is-active"].connect(() => { if (is_active) came_back(); });
        project_store.items_changed.connect(() => update_use_my_home_offer());
        card_store.items_changed.connect(() => update_use_my_home_offer());
        card_store.items_changed.connect(() => {
            project_lock_watch.cards_listed(controller.get_api_client(), controller.get_current_project(), a_card_id());
        });
        controller.key_refused.connect((project_id, why) => {
            project_lock_watch.card_refused(project_id, ProjectLock.from_error(why));
        });
        controller.card_opened.connect((project_id) => { project_lock_watch.card_opened(project_id); });
        project_lock_watch.changed.connect(() => { show_project_lock(); });
        workspace.locked_page.unlock_requested.connect(() => { unlock_project.begin(); });
        workspace.locked_page.open_file_requested.connect(() => { request_import_recovery_key(); });
        workspace.locked_page.no_file_requested.connect(() => { show_no_recovery_file(); });
        controller.bootstrap.begin();
        queue_update_check();
    }

    private void queue_update_check() {
        Idle.add(() => {
            run_update_check.begin();
            return Source.REMOVE;
        });
    }

    private async void run_update_check() {
        var candidate = yield update_check_service.check_if_due(settings, HolderLinux.VERSION);
        if (candidate == null) {
            return;
        }
        update_dialog_adapter.show(candidate, HolderLinux.VERSION, (shown_candidate) => {
            update_check_service.record_prompt(settings, shown_candidate.version);
        });
    }

    private void apply_sidebar_from_state() {
        var live_project = project_selection.get_selected_item() as Project;
        var effective = EffectiveSelection.resolve(
            app_state_store.selection,
            app_state_store.transition,
            live_project != null ? live_project.project_id : null
        );
        with_state_apply(() => {
            if (rendered_sidebar_data_version != app_state_store.data_version) {
                sidebar_data_renderer.apply(
                    app_state_store.projects,
                    app_state_store.cards,
                    app_state_store.ai_threads
                );
                rendered_sidebar_data_version = app_state_store.data_version;
            }
            sidebar_selection_renderer.apply_from_snapshot(
                effective.project_id,
                effective.card_id,
                effective.ai_thread_id
            );
        });
    }

    private void queue_flowboard_refresh() {
        if (flowboard_refresh_idle_id != 0) {
            return;
        }
        flowboard_refresh_idle_id = Idle.add(() => {
            flowboard_refresh_idle_id = 0;
            flowboard_controller.refresh();
            return Source.REMOVE;
        });
    }

    private static WindowStartupGeometry resolve_startup_window_state(
        Settings? settings,
        int startup_width,
        int startup_height
    ) {
        if (settings == null) {
            return WindowGeometry.resolve_startup_geometry(startup_width, startup_height, false);
        }

        return WindowGeometry.resolve_startup_geometry(
            startup_width,
            startup_height,
            true,
            settings.get_int(AppSettings.KEY_WINDOW_WIDTH),
            settings.get_int(AppSettings.KEY_WINDOW_HEIGHT),
            settings.get_boolean(AppSettings.KEY_WINDOW_MAXIMIZED),
            settings.get_int(AppSettings.KEY_TINY_CLOSE_STREAK)
        );
    }

    private void persist_window_state() {
        if (settings == null) {
            return;
        }

        settings.set_int(
            AppSettings.KEY_SIDEBAR_WIDTH,
            WindowGeometry.clamp_sidebar_width(last_sidebar_position)
        );
        settings.set_int(
            AppSettings.KEY_AI_PANEL_WIDTH,
            workspace.get_ai_panel_width_for_persist()
        );
        settings.set_int(
            AppSettings.KEY_ASSET_PREVIEW_WIDTH,
            workspace.get_asset_preview_width_for_persist()
        );
        settings.set_int(
            AppSettings.KEY_CARD_DETAILS_WIDTH,
            workspace.get_card_details_width_for_persist()
        );

        settings.set_double(AppSettings.KEY_PLACE_SHARE, workspace.place_share);

        var maximized = is_maximized();
        settings.set_boolean(AppSettings.KEY_WINDOW_MAXIMIZED, maximized);

        if (!maximized) {
            var width = get_width();
            var height = get_height();
            settings.set_int(AppSettings.KEY_WINDOW_WIDTH, width);
            settings.set_int(AppSettings.KEY_WINDOW_HEIGHT, height);

            settings.set_int(
                AppSettings.KEY_TINY_CLOSE_STREAK,
                WindowGeometry.next_tiny_close_streak(
                    false,
                    width,
                    height,
                    settings.get_int(AppSettings.KEY_TINY_CLOSE_STREAK)
                )
            );
            return;
        }

        settings.set_int(AppSettings.KEY_TINY_CLOSE_STREAK, 0); // LCOV_EXCL_LINE GCOVR_EXCL_LINE: only a window manager maximizes the window, and the tests run without one
    }

    private void show_new_project_dialog() {
        project_create_dialog_adapter.show((raw_name, is_private_mode) => {
            var submission = project_create_controller.build_submission(raw_name, is_private_mode);
            if (submission == null) {
                return;
            }
            controller.create_project_named.begin(submission.name, submission.privacy_mode);
        });
    }

    internal void handle_refresh_action() {
        controller.reload_everything.begin();
        refresh_missing_projects.begin();
    }

    internal void handle_save_action() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var visible_text = editor_buffer.get_text(start, end, false);
        workspace.tidy_editor_text(controller.tidy_text_for_save(visible_text));
        controller.save_now.begin();
    }

    internal void handle_new_project_action() {
        show_new_project_dialog();
    }

    internal void handle_new_card_action() {
        controller.create_card.begin();
    }

    internal void handle_flowboard_new_child_card_action() {
        var selected_card_id = controller.selected_card_id();
        if (WindowPresenter.is_blank(selected_card_id)) {
            return;
        }
        log_activity(
            "intent.card.create_child",
            "Create child card requested from Flowboard shortcut",
            controller.selected_project_id(),
            selected_card_id
        );
        controller.create_card.begin(selected_card_id);
    }

    private void update_menu_bar() {
        var unavailable = workspace.panel_menu.unavailable_actions();
        // Its keys are only for the card's text, too.
        if (get_focus() != workspace.editor_view || !workspace.editor_view.editable) unavailable += "format";
        if (card_selection.get_selected_item() == null) unavailable += "flowboard-new-child-card";
        window_action_binder.set_available(get_visible_dialog() != null, workspace.card_bar.visible, unavailable);
    }

    // The card in the editor, whose menu it is. The list can be at another one that is still loading.
    private string? card_of_menu() {
        return controller.get_current_card()?.card_id ?? controller.selected_card_id();
    }

    internal void handle_move_card_to_project_action() {
        choose_project_for_card(card_of_menu() ?? "");
    }

    internal void handle_move_selected_card_to_trash_action() {
        var card_id = card_of_menu();
        if (WindowPresenter.is_blank(card_id)) {
            return;
        }
        confirm_move_card_to_trash(card_id);
    }

    internal void handle_toggle_terminal_action() {
        workspace.toggle_terminal();
    }

    internal void handle_toggle_panel_action(string panel) {
        workspace.panel_menu.toggle(panel);
    }

    internal void handle_format_action(string accelerator) {
        workspace.format(accelerator);
    }

    internal void handle_find_replace_action() {
        workspace.toggle_find_replace_bar(true);
    }

    internal void handle_print_action() {
        print_current_card.begin();
    }

    internal void handle_show_preferences_action() {
        show_preferences_dialog();
    }

    internal void handle_show_about_action() {
        show_about_dialog();
    }

    internal void on_sidebar_card_move_to_trash_requested(string card_id) {
        confirm_move_card_to_trash(card_id);
    }

    internal void on_sidebar_card_context_selection_requested(string card_id) {
        selection_intent_orchestrator.open_card_with_transition.begin(
            card_id,
            "sidebar-context-card-open"
        );
    }

    internal void on_sidebar_card_create_child_requested(string card_id) {
        log_activity(
            "intent.card.create_child",
            "Create child card requested",
            controller.selected_project_id(),
            card_id
        );
        controller.create_card.begin(card_id);
    }

    internal void on_workspace_refresh_requested() {
        controller.reload_everything.begin();
        refresh_missing_projects.begin();
    }

    internal void on_workspace_new_project_requested() {
        activity_log_controller.log_new_project_requested();
        show_new_project_dialog();
    }

    internal void on_workspace_new_card_requested() {
        activity_log_controller.log_new_card_requested();
        controller.create_card.begin();
    }

    internal void on_workspace_explorer_panel_toggled(bool visible) {
        sidebar_visible = visible;
        if (visible) {
            root_paned.set_start_child(sidebar.widget);
            root_paned.set_position(WindowGeometry.clamp_sidebar_width(last_sidebar_position));
            return;
        }
        if (root_paned.get_position() > 0) {
            last_sidebar_position = WindowGeometry.clamp_sidebar_width(root_paned.get_position());
        }
        root_paned.set_start_child(null);
    }

    internal void on_workspace_ai_panel_toggled(bool visible) {
        workspace.set_ai_panel_visible(visible);
        ai_run_controller.set_panel_visible(visible);
        if (visible) {
            ai_panel.refresh_settings(controller.selected_project_id());
            ai_panel.refresh_nudges(controller.selected_project_id(), controller.selected_card_id());
            ai_nudge_controller.evaluate_title_suggestion_for_current_card.begin();
        }
    }

    internal void on_workspace_troubleshooting_requested() {
        show_about_dialog(AboutDialog.TROUBLESHOOTING);
    }

    internal void on_workspace_search_activated() {
        controller.cancel_pending_search();
        controller.run_search.begin();
    }

    internal void on_workspace_search_changed() {
        var q = search_entry.get_text().strip();
        if (WindowPresenter.is_blank(q)) {
            controller.clear_search_results();
            show_editor_mode();
            return;
        }
        controller.schedule_search();
    }

    internal void on_workspace_search_cleared() {
        search_entry.set_text("");
        controller.clear_search_results();
        show_editor_mode();
    }

    internal void on_workspace_search_focus_results_requested() {
        if (search_store.get_n_items() == 0) {
            return;
        }
        show_search_mode();
        if (search_selection.get_selected() == Gtk.INVALID_LIST_POSITION) {
            request_search_selection(0);
        }
        search_list.grab_focus();
    }

    internal void on_workspace_search_result_activated(uint position) {
        var serial = ++search_open_serial;
        var pdf = search_store.get_item(position) as SearchPdfResult;
        if (pdf != null) {
            open_pdf_search_result.begin(pdf, serial);
            return;
        }
        var result = search_store.get_item(position) as SearchCardResult;
        if (result != null && (((!) result).card_type == "ai" || ((!) result).card_type == "thread")) {
            open_chat_search_result.begin((!) result, serial);
            return;
        }
        if (result != null && ((!) result).card_type == "script") {
            workspace.show_place("scripts");
            toolbox.scripts_tool.open_script(((!) result).card_id);
            return;
        }
        selection_intent_orchestrator.on_search_result_activation.begin(position);
    }

    private async void open_chat_search_result(SearchCardResult result, uint serial) {
        var api = controller.get_api_client() as ICardReferenceApi;
        var project_id = controller.get_current_project()?.project_id;
        if (api == null || project_id == null) return;

        string? thread_id = result.card_id;
        if (result.card_type == "ai") {
            try {
                thread_id = (yield api.get_card_metadata(project_id, result.card_id)).parent_card_id;
            } catch (Error e) {
                if (is_chat_search_open_current(project_id, serial)) show_error("Could not open chat", e.message);
                return;
            }
            if (!is_chat_search_open_current(project_id, serial)) return;
        }
        if (thread_id != null && !controller.select_ai_thread_by_id((!) thread_id)) {
            // It may have come from another device since the chats were listed.
            yield controller.reload_ai_threads_for_project(project_id);
            if (!is_chat_search_open_current(project_id, serial)) return;
            if (!controller.select_ai_thread_by_id((!) thread_id)) thread_id = null;
        }
        if (thread_id == null) {
            add_toast("This chat is no longer in the project.");
            return;
        }
        workspace.show_ai_assistant();
    }

    private bool is_chat_search_open_current(string project_id, uint serial) {
        return serial == search_open_serial && controller.get_current_project()?.project_id == project_id;
    }

    private async void open_pdf_search_result(SearchPdfResult result, uint serial) {
        var api = controller.get_api_client() as IPdfPageSearchApi;
        var project_id = controller.get_current_project()?.project_id;
        if (api == null || project_id == null) return;

        ProjectResource resource;
        try {
            resource = yield api.get_pdf_search_resource(project_id, result.resource_id);
        } catch (Error e) {
            if (is_pdf_search_open_current(api, project_id, serial)) {
                show_error("Could not open PDF", e.message);
            }
            return;
        }
        if (!is_pdf_search_open_current(api, project_id, serial)) return;
        foreach (var asset in resource.assets) {
            if (asset.asset_id == result.asset_id && asset.media_type == "application/pdf") {
                if (result.attachment_sha256 != null && result.attachment_sha256 != asset.plaintext_sha256) {
                    add_toast("This PDF changed since you searched.");
                    return;
                }
                pdf_preview_project_id = project_id;
                show_resource_preview(resource, asset, result);
                load_pdf_search_references.begin(api, project_id, serial, resource);
                return;
            }
        }
        add_toast("This PDF attachment is no longer in the project.");
    }

    private bool is_pdf_search_open_current(IPdfPageSearchApi api, string project_id, uint serial) {
        return serial == search_open_serial && controller.get_current_project()?.project_id == project_id &&
            api == (controller.get_api_client() as IPdfPageSearchApi);
    }

    private async void load_pdf_search_references(IPdfPageSearchApi api, string project_id, uint serial,
                                                  ProjectResource resource) {
        try {
            yield api.load_pdf_search_references(project_id, resource);
            if (is_pdf_search_open_current(api, project_id, serial)) {
                asset_preview.refresh_references(resource);
            }
        } catch (Error e) {
            if (is_pdf_search_open_current(api, project_id, serial)) {
                add_toast("Could not load the PDF’s linked cards: " + e.message);
            }
        }
    }

    private void clear_pdf_search_preview() {
        pdf_preview_project_id = null;
        search_open_serial++;
    }

    internal void on_workspace_find_next_requested() {
        find_replace_controller.on_find_next_requested(workspace.get_find_text());
    }

    internal void on_workspace_replace_requested() {
        find_replace_controller.on_replace_requested(
            workspace.get_find_text(),
            workspace.get_replace_text()
        );
    }

    internal void on_workspace_replace_all_requested() {
        find_replace_controller.on_replace_all_requested(
            workspace.get_find_text(),
            workspace.get_replace_text()
        );
    }

    internal void on_workspace_file_dropped(File file, Gtk.TextMark insertion_mark) {
        import_attachment.begin(file, insertion_mark);
    }

    internal void on_project_selection_changed() {
        if (is_applying_state()) {
            return;
        }
        var selected = project_selection.get_selected_item() as Project;
        if (selected == null) {
            // Ignore transient deselection events emitted while list models
            // are being rebuilt during state/data updates.
            return;
        }
        // Optimistically mirror user intent so sidebar highlight does not
        // bounce back to last committed selection before transition begin.
        clear_pdf_search_preview();
        app_state_store.set_selection_snapshot(selected.project_id, null, null);
        selection_intent_orchestrator.on_project_selection_changed.begin();
    }

    internal void on_card_selection_changed() {
        if (is_applying_state()) {
            return;
        }
        clear_pdf_search_preview();
        selection_intent_orchestrator.on_card_selection_changed.begin();
    }

    internal void on_ai_thread_selection_changed() {
        if (is_applying_state()) {
            return;
        }
        selection_intent_orchestrator.on_ai_thread_selection_changed();
        ai_run_controller.refresh_selected_thread_output.begin();
    }

    internal void on_editor_buffer_changed() {
        if (editor_renderer.is_applying_content ||
            inline_resource_image_renderer.is_applying_buffer_decoration ||
            controller.get_current_card() == null) {
            return;
        }
        refresh_connections_internal_links_from_editor();
        queue_inline_resource_images_refresh();
        controller.on_editor_content_changed();
        controller.schedule_autosave();
    }

    internal void on_internal_link_click_pressed(Gtk.GestureClick gesture,
                                                 int n_press,
                                                 double x,
                                                 double y) {
        if (internal_link_navigator != null) {
            internal_link_navigator.handle_click(gesture, n_press, x, y);
        }
    }

    internal bool on_internal_link_key_pressed(uint keyval, uint keycode, Gdk.ModifierType state) {
        return internal_link_navigator != null
            ? internal_link_navigator.handle_key(keyval, keycode, state)
            : false; // LCOV_EXCL_LINE GCOVR_EXCL_LINE: the constructor always creates the navigator
    }

    internal void on_card_store_items_changed(uint position, uint removed, uint added) {
        queue_flowboard_refresh();
    }

    internal void on_flowboard_context_load_requested(string project_id, string? parent_card_id) {
        var request_serial = flowboard_context_controller.begin_request();
        flowboard_context_controller.load_context.begin(
            request_serial,
            project_id,
            parent_card_id,
            controller.get_api_client(),
            flowboard_controller
        );
    }

    internal void on_project_create_error_reported(string title_text, string details) {
        show_error(title_text, details);
    }

    private void show_running_script(ScriptRuns.Running running) {
        for (uint i = 0; i < project_selection.get_n_items(); i++) {
            var project = project_selection.get_item(i) as Project;
            if (project != null && ((!) project).project_id == running.project_id) project_selection.set_selected(i);
        }
        workspace.show_place("scripts");
        toolbox.scripts_tool.open_script(running.card_id);
    }

    private async void show_what_script_changed(string project_id) {
        if (controller.selected_project_id() != project_id) return;
        if (!(yield controller.reload_selected_project_cards_data())) return;
        var open = controller.get_current_card();
        var api = controller.get_api_client();
        if (open == null || api == null) return;
        try {
            var now = yield ((!) api).get_card(((!) open).project_id, ((!) open).card_id);
            if (now.revision != ((!) open).revision) yield controller.refresh_ai_cards(project_id, now.card_id);
        } catch (Error e) {
            // In the trash now, perhaps. The list shows that.
        }
    }

    // A script's code is saved on its own page, not by the editor.
    private bool save_script_first() {
        if (script_close_failed || !toolbox.scripts_tool.unsaved) return false;
        toolbox.scripts_tool.save_code.begin((_, result) => {
            script_close_failed = !toolbox.scripts_tool.save_code.end(result);
            if (script_close_failed) add_toast("The script isn't saved. Close again to quit without the changes.");
            else close();
        });
        return true;
    }

    internal bool on_window_close_requested() {
        if (save_script_first()) return true;
        // A hidden window has no size to remember.
        if (get_visible()) persist_window_state();
        var decision = close_guard.request_close();
        if (decision != WindowCloseDecision.BLOCK) {
            asset_preview.close_ocr_review();
            asset_preview.close_translation();
            var app = application as App;
            if (app != null) ((!) app).closing();
            controller.leave_backend();
        }
        return decision == WindowCloseDecision.BLOCK;
    }

    private void show_unsafe_close_dialog(string details) {
        var dialog = new Adw.AlertDialog(
            WindowCloseGuard.UNSAFE_DIALOG_TITLE,
            WindowCloseGuard.unsafe_dialog_body(details)
        );
        dialog.add_response("keep", "Keep Editing");
        dialog.add_response("retry", "Retry");
        dialog.add_response("quit", "Quit Without Saving");
        dialog.set_response_appearance("quit", Adw.ResponseAppearance.DESTRUCTIVE);
        dialog.set_default_response("retry");
        dialog.set_close_response("keep");
        dialog.response.connect((response) => {
            var outcome = close_guard.resolve_unsafe_dialog(response);
            if (outcome == WindowCloseDialogOutcome.RETRY) {
                Idle.add(() => {
                    close();
                    return Source.REMOVE;
                });
            } else if (outcome == WindowCloseDialogOutcome.QUIT) {
                close();
            }
        });
        dialog.present(this);
    }

    internal void show_recovery_draft(EditorRecoveryDraft draft) {
        var dialog = new Adw.AlertDialog(
            WindowPresenter.RECOVERY_DIALOG_TITLE,
            WindowPresenter.recovery_draft_body(draft.title, draft.saved_at, new TimeZone.local())
        );
        dialog.add_response("later", "Not Now");
        dialog.add_response("discard", "Keep Saved Version");
        dialog.add_response("restore", "Restore Changes");
        dialog.set_response_appearance("restore", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("restore");
        dialog.set_close_response("later");

        var preview = new Gtk.TextView();
        preview.set_editable(false);
        preview.set_cursor_visible(false);
        preview.set_wrap_mode(Gtk.WrapMode.WORD_CHAR);
        preview.get_buffer().set_text(draft.content);
        var scroll = new Gtk.ScrolledWindow();
        scroll.set_policy(Gtk.PolicyType.NEVER, Gtk.PolicyType.AUTOMATIC);
        scroll.set_min_content_height(180);
        scroll.set_max_content_height(320);
        scroll.set_child(preview);
        dialog.set_extra_child(scroll);
        dialog.response.connect((response) => {
            if (response == "restore") {
                controller.restore_recovery_draft(draft);
                add_toast("Recovered unsaved changes.");
            } else if (response == "discard") {
                controller.discard_recovery_draft(draft.card_id);
            }
        });
        dialog.present(this);
    }

    internal void on_root_paned_position_changed(int position) {
        if (sidebar_visible && position > 0) {
            last_sidebar_position = WindowGeometry.clamp_sidebar_width(position);
        }
    }

    internal void on_app_state_changed() {
        apply_sidebar_from_state();
        refresh_current_card_attachments();
        if (workspace.is_ai_panel_visible()) {
            ai_panel.set_access_project(app_state_store.selection.project_id);
            ai_panel.refresh_nudges(app_state_store.selection.project_id, app_state_store.selection.card_id);
            ai_nudge_controller.evaluate_title_suggestion_for_current_card.begin();
        }
    }

    private void refresh_current_card_attachments() {
        var api = controller.get_api_client();
        var project = controller.get_current_project();
        var card = controller.get_current_card();
        var project_id = project != null ? project.project_id : null;
        inline_image_refresh.note_current_project(project_id);
        apply_editor_settings();
        asset_preview_controller.refresh_card_attachments.begin(
            api,
            project_id,
            card != null ? card.card_id : null
        );
    }

    private void set_inline_image_previews_enabled(bool enabled) {
        inline_image_refresh.set_enabled(enabled);
    }

    private void queue_inline_resource_images_refresh() {
        inline_image_refresh.queue_refresh();
    }

    private void apply_inline_project_resources(
        string project_id,
        Gee.ArrayList<ProjectResource> resources
    ) {
        var project = controller.get_current_project();
        inline_image_refresh.apply_project_resources(
            project_id,
            resources,
            project != null ? project.project_id : null
        );
    }

    private async void refresh_inline_resource_images() {
        var current_card = controller.get_current_card();
        var current_project = controller.get_current_project();
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        yield inline_image_refresh.refresh(
            current_card != null,
            current_project != null ? current_project.project_id : null,
            editor_buffer.get_text(start, end, false),
            controller.get_api_client() as IResourceStorageApi
        );
    }

    private void preview_inline_resource(string resource_id) {
        var target = AttachmentSelection.find_inline_image(
            inline_image_refresh.project_resources,
            resource_id
        );
        if (target != null) {
            preview_resource(target.resource, target.asset);
            return;
        }
        add_toast(AttachmentSelection.NO_IMAGE_MESSAGE);
    }

    internal void apply_card_attachments(Gee.ArrayList<CardAttachment> attachments) {
        if (pdf_preview_project_id != null) {
            if (pdf_preview_project_id == controller.get_current_project()?.project_id) {
                var requested_asset = attachment_selection.pending_preview_asset_id;
                if (requested_asset == null ||
                    !attachments.any_match((attachment) => attachment.asset.asset_id == requested_asset)) {
                    retry_failed_pdf_download();
                    return;
                }
            }
            clear_pdf_search_preview();
        }
        var applied = attachment_selection.apply_attachments(attachments);
        var ticket = preview_load_ticket;
        var preserve_preview = workspace.is_asset_preview_visible() && !applied.reveal_preview &&
            ticket != null && ticket.attachment.asset.media_type == "application/pdf" &&
            attachment_selection.is_load_current(ticket);
        asset_preview.set_attachments(attachment_selection.attachments, applied.display_index, preserve_preview);
        if (applied.reveal_preview) {
            workspace.set_asset_preview_visible(true);
        }
        if (preserve_preview) {
            retry_failed_pdf_download();
        } else if (workspace.is_asset_preview_visible() && applied.has_selection) {
            load_attachment.begin(applied.selected_index);
        }
    }

    private void preview_resource(ProjectResource resource, ResourceAsset asset) {
        clear_pdf_search_preview();
        show_resource_preview(resource, asset);
    }

    private void show_resource_preview(ProjectResource resource, ResourceAsset asset,
                                       SearchPdfResult? match = null) {
        var card = controller.get_current_card();
        attachment_selection.show_single(
            new CardAttachment(card != null ? card.card_id : "", resource, asset)
        );
        asset_preview.set_attachments(attachment_selection.attachments, 0);
        workspace.set_asset_preview_visible(true);
        load_attachment.begin(0, match);
    }

    private async void load_attachment(int index, SearchPdfResult? match = null) {
        var ticket = attachment_selection.begin_load(index);
        if (ticket == null) {
            return;
        }
        preview_load_ticket = ticket;
        preview_pdf_match = match;
        saved_pdf_extraction_id = null;
        saved_pdf_translation_id = null;
        preferred_pdf_translation = null;
        preview_initial_page = match?.page_number ?? 1;
        var attachment = ((!) ticket).attachment;
        asset_preview.show_loading(attachment);
        if (attachment.asset.media_type == "application/pdf" && controller.get_api_client() is IPdfTextApi) {
            asset_preview.enable_saved_pdf_text(preview_initial_page, controller.get_api_client() is IPdfOcrApi);
            if (match?.translation_id != null) asset_preview.open_saved_pdf_text();
        }
        yield load_original_attachment(ticket, preview_initial_page);
        if (match == null && controller.get_api_client() is IPrimaryTranslationApi &&
            workspace.is_asset_preview_visible() && attachment_selection.is_load_current(ticket)) {
            asset_preview.load_pdf_text_for_translation();
        }
    }

    private void retry_failed_pdf_download() {
        var ticket = preview_load_ticket;
        if (!workspace.is_asset_preview_visible() || ticket == null ||
            !attachment_selection.is_load_current(ticket)) return;

        if (pdf_download_state == PdfDownloadState.DOWNLOADING) {
            pdf_download_state = PdfDownloadState.RETRY_QUEUED;
        } else if (pdf_download_state == PdfDownloadState.FAILED) {
            load_original_attachment.begin(ticket, preview_initial_page);
        }
    }

    private async void load_original_attachment(AttachmentLoadTicket ticket, int page_number) {
        var attachment = ticket.attachment;
        var is_pdf = attachment.asset.media_type == "application/pdf";
        while (true) {
            pdf_download_state = is_pdf ? PdfDownloadState.DOWNLOADING : PdfDownloadState.IDLE;
            string cached_path;
            try {
                cached_path = yield ensure_attachment_cached(attachment);
            } catch (Error e) {
                if (!attachment_selection.is_error_current(ticket)) return;
                if (pdf_download_state == PdfDownloadState.RETRY_QUEUED &&
                    workspace.is_asset_preview_visible() && attachment_selection.is_load_current(ticket)) {
                    continue;
                }
                pdf_download_state = is_pdf ? PdfDownloadState.FAILED : PdfDownloadState.IDLE;
                asset_preview.show_error(
                    attachment,
                    "This Asset is not available in the private cache and could not be retrieved: " + e.message
                );
                return;
            }

            if (!attachment_selection.is_load_current(ticket)) return;
            pdf_download_state = PdfDownloadState.IDLE;
            attachment_selection.selected_cache_path = cached_path;
            try {
                if (AttachmentSelection.is_image(attachment)) {
                    asset_preview.show_image(attachment, cached_path);
                } else if (is_pdf) {
                    asset_preview.show_pdf(attachment, cached_path, page_number, preview_pdf_match);
                } else {
                    asset_preview.show_document(attachment);
                }
            } catch (Error e) {
                asset_preview.show_error(attachment, "Could not preview this Asset: " + e.message);
            }
            return;
        }
    }

    private async void load_saved_pdf_text(bool use_current_extraction) {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfTextApi;
        if (ticket == null || api == null || !attachment_selection.is_load_current(ticket)) return;
        var generation = ++pdf_translation_lookup_generation;
        var project_id = ticket.attachment.resource.project_id;
        if (use_current_extraction) preview_pdf_match = null;
        var match = preview_pdf_match;
        if (match != null && match.translation_id != null) {
            yield load_matched_pdf_translation(ticket, match);
            return;
        }
        PdfExtractionText? saved = null;
        string? error = null;
        var watch_automatic = match == null && api is IPrimaryTranslationApi;
        var fast_until = get_monotonic_time() + pdf_poll_fast_window_ms * TimeSpan.MILLISECOND;
        uint delay_ms = 500;
        while (true) {
            try {
                saved = yield api.read_pdf_text(project_id, ticket.attachment.asset, match?.extraction_id);
            } catch (Error e) {
                error = e.message;
            }
            if (!is_pdf_text_lookup_current(ticket, api, match, generation)) return;
            if (saved != null || error != null || !watch_automatic) break;
            asset_preview.show_pdf_extraction_pending();
            Timeout.add(pdf_poll_delay(fast_until, delay_ms), () => {
                load_saved_pdf_text.callback();
                return Source.REMOVE;
            });
            yield;
            if (!is_pdf_text_lookup_current(ticket, api, match, generation)) return;
            delay_ms = uint.min(delay_ms * 2, 5000);
        }
        if (error != null) {
            asset_preview.show_saved_pdf_text_error(error);
            return;
        }
        var pages = saved == null ? new string[0] : saved.pages;
        if (match != null) {
            if (pages.length == 0) {
                asset_preview.show_saved_pdf_text({}, "The saved extraction for this search result is no longer available.");
                return;
            }
            var matched_index = match.page_number - 1;
            if (matched_index >= pages.length ||
                Checksum.compute_for_string(ChecksumType.SHA256, pages[matched_index]) != match.page_text_sha256) {
                asset_preview.show_saved_pdf_text({}, "The saved text on this page changed since you searched.");
                return;
            }
        }
        saved_pdf_extraction_id = saved?.extraction_id;
        asset_preview.show_saved_pdf_text(pages, null, match);
        update_pdf_translation_source(ticket, saved, watch_automatic);
        asset_preview.set_pdf_title(ticket.attachment.title ?? saved?.title);
    }

    private uint pdf_poll_delay(int64 fast_until, uint fast_delay_ms) {
        return get_monotonic_time() < fast_until ? fast_delay_ms : pdf_poll_slow_delay_ms;
    }

    private bool is_pdf_text_lookup_current(AttachmentLoadTicket ticket, IPdfTextApi api,
                                            SearchPdfResult? match, uint generation) {
        return generation == pdf_translation_lookup_generation && asset_preview.widget.get_realized() &&
            workspace.is_asset_preview_visible() &&
            attachment_selection.is_load_current(ticket) && preview_pdf_match == match &&
            controller.get_current_project()?.project_id == ticket.attachment.resource.project_id &&
            api == (controller.get_api_client() as IPdfTextApi);
    }

    private async void load_matched_pdf_translation(AttachmentLoadTicket ticket, SearchPdfResult match) {
        var api = controller.get_api_client() as IPdfTranslationApi;
        if (api == null) {
            asset_preview.show_saved_pdf_text({}, "The saved translation for this search result is unavailable.");
            return;
        }
        PdfTranslation? saved = null;
        try {
            saved = yield api.read_pdf_translation(ticket.attachment.resource.project_id,
                                                   match.extraction_id, (!) match.translation_id);
        } catch (Error e) {
            debug("Could not open the matching PDF translation: %s", e.message);
        }
        if (!attachment_selection.is_load_current(ticket) || preview_pdf_match != match ||
            controller.get_current_project()?.project_id != ticket.attachment.resource.project_id ||
            api != (controller.get_api_client() as IPdfTranslationApi)) return;
        if (saved == null) {
            asset_preview.show_saved_pdf_text({}, "The saved translation for this search result is unavailable.");
            return;
        }
        var matched_index = match.page_number - 1;
        if (matched_index >= saved.pages.length ||
            Checksum.compute_for_string(ChecksumType.SHA256, saved.pages[matched_index]) != match.page_text_sha256) {
            asset_preview.show_saved_pdf_text({}, "The saved translation on this page changed since you searched.");
            return;
        }
        saved_pdf_extraction_id = match.extraction_id;
        saved_pdf_translation_id = saved.resource_id;
        asset_preview.show_matched_translation(saved, match);
    }

    private void update_pdf_translation_source(AttachmentLoadTicket ticket, PdfExtractionText? saved,
                                               bool watch_automatic) {
        var api = controller.get_api_client() as IPdfTranslationApi;
        var generation = ++pdf_translation_lookup_generation;
        saved_pdf_translation_id = null;
        preferred_pdf_translation = null;
        var has_text = false;
        if (saved != null) {
            foreach (var page in saved.pages) {
                if (page.strip() != "") {
                    has_text = true;
                    break;
                }
            }
        }
        asset_preview.set_translation_source(api != null && has_text);
        if (saved != null && api != null)
            find_pdf_translation.begin(ticket, api, saved.extraction_id, generation, watch_automatic && has_text);
    }

    private bool is_translation_source_current(AttachmentLoadTicket ticket, IPdfTranslationApi api,
                                               string extraction_id) {
        return asset_preview.widget.get_realized() && workspace.is_asset_preview_visible() &&
            attachment_selection.is_load_current(ticket) &&
            controller.get_current_project()?.project_id == ticket.attachment.resource.project_id &&
            api == (controller.get_api_client() as IPdfTranslationApi) &&
            extraction_id == saved_pdf_extraction_id;
    }

    private bool is_translation_current(AttachmentLoadTicket ticket, IPdfTranslationApi api,
                                        string extraction_id, uint generation) {
        return generation == asset_preview.translation_generation &&
            is_translation_source_current(ticket, api, extraction_id);
    }

    private async void find_pdf_translation(AttachmentLoadTicket ticket, IPdfTranslationApi api,
                                            string extraction_id, uint generation, bool watch_primary = false) {
        var project_id = ticket.attachment.resource.project_id;
        var primary_api = api as IPrimaryTranslationApi;
        PrimaryTranslationSettings? settings = null;
        var other_results = new Gee.ArrayList<SavedPdfTranslation>();
        bool primary_is_current = false;
        var fast_until = get_monotonic_time() + pdf_poll_fast_window_ms * TimeSpan.MILLISECOND;
        uint delay_ms = 500;
        try {
            while (primary_api != null) {
                try {
                    settings = yield primary_api.get_primary_translation_settings();
                    break;
                } catch (Error e) {
                    debug("Could not read the PDF's Primary language: %s", e.message);
                    if (!watch_primary || !(e is ApiError.TRANSPORT)) break;
                }
                yield wait_for_pdf_translation_lookup(pdf_poll_delay(fast_until, delay_ms));
                if (generation != pdf_translation_lookup_generation ||
                    !is_translation_source_current(ticket, api, extraction_id)) return;
                delay_ms = uint.min(delay_ms * 2, 5000);
            }
            if (generation != pdf_translation_lookup_generation ||
                !is_translation_source_current(ticket, api, extraction_id)) return;
            Gee.ArrayList<SavedPdfTranslation> results;
            if (settings == null || primary_api == null) {
                results = yield api.list_pdf_translations(project_id, extraction_id);
            } else {
                var language = settings.language_in(project_id);
                results = yield primary_api.list_pdf_translations_in_language(project_id, extraction_id, language);
                primary_is_current = has_current_pdf_translation(results);
                foreach (var other in settings.supported_languages) {
                    if (other == language) continue;
                    var more = yield primary_api.list_pdf_translations_in_language(project_id, extraction_id, other);
                    other_results.add_all(more);
                }
                results.add_all(other_results);
            }
            if (generation != pdf_translation_lookup_generation ||
                !is_translation_source_current(ticket, api, extraction_id)) return;
            show_pdf_translations(results);
        } catch (Error e) {
            debug("Could not list saved PDF translations: %s", e.message);
        }
        if (generation != pdf_translation_lookup_generation ||
            !is_translation_source_current(ticket, api, extraction_id) || primary_api == null) return;
        try {
            AutomaticPdfTranslationNeeds needs;
            while (true) {
                try {
                    needs = yield primary_api.get_automatic_pdf_translation_needs(project_id, extraction_id);
                    break;
                } catch (ApiError.TRANSPORT e) {
                    if (!watch_primary) throw e;
                    debug("Will retry automatic PDF translation requirements: %s", e.message);
                }
                yield wait_for_pdf_translation_lookup(pdf_poll_delay(fast_until, delay_ms));
                if (generation != pdf_translation_lookup_generation ||
                    !is_translation_source_current(ticket, api, extraction_id)) return;
                delay_ms = uint.min(delay_ms * 2, 5000);
            }
            if (generation != pdf_translation_lookup_generation ||
                !is_translation_source_current(ticket, api, extraction_id)) return;
            asset_preview.show_automatic_translation_needs(needs);
            if (!watch_primary || settings == null || primary_is_current ||
                needs.missing_packs.length > 0 || needs.unsupported_languages.length > 0) return;

            // Pack installation and settings updates only schedule the daemon's work.
            // Recheck the target list without repeating the full language/model scan.
            while (true) {
                yield wait_for_pdf_translation_lookup(pdf_poll_delay(fast_until, delay_ms));
                if (generation != pdf_translation_lookup_generation ||
                    !is_translation_source_current(ticket, api, extraction_id)) return;
                delay_ms = uint.min(delay_ms * 2, 5000);
                Gee.ArrayList<SavedPdfTranslation> results;
                try {
                    results = yield primary_api.list_pdf_translations_in_language(
                        project_id, extraction_id, settings.language_in(project_id));
                } catch (ApiError.TRANSPORT e) {
                    debug("Will retry automatic PDF translation lookup: %s", e.message);
                    continue;
                }
                if (generation != pdf_translation_lookup_generation ||
                    !is_translation_source_current(ticket, api, extraction_id)) return;
                if (has_current_pdf_translation(results)) {
                    results.add_all(other_results);
                    show_pdf_translations(results);
                    return;
                }
            }
        } catch (Error e) {
            debug("Could not check automatic translation: %s", e.message);
        }
    }

    private async void wait_for_pdf_translation_lookup(uint delay_ms) {
        Timeout.add(delay_ms, () => {
            wait_for_pdf_translation_lookup.callback();
            return Source.REMOVE;
        });
        yield;
    }

    private bool has_current_pdf_translation(Gee.ArrayList<SavedPdfTranslation> results) {
        foreach (var result in results) {
            if (result.source_is_current == true) return true;
        }
        return false;
    }

    private void show_pdf_translations(Gee.ArrayList<SavedPdfTranslation> results) {
        preferred_pdf_translation = results.size > 0 ? results[0] : null;
        saved_pdf_translation_id = preferred_pdf_translation?.resource_id;
        asset_preview.offer_saved_pdf_translations(results);
    }

    private async void load_translation_catalog() {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfTranslationApi;
        var packs = api as ILanguagePackApi;
        var extraction_id = saved_pdf_extraction_id;
        var generation = asset_preview.translation_generation;
        if (ticket == null || api == null || packs == null || extraction_id == null) return;
        try {
            var catalog = yield packs.list_language_packs(LanguagePackKind.TRANSLATION);
            if (is_translation_current(ticket, api, extraction_id, generation))
                asset_preview.show_translation_languages(catalog);
        } catch (Error e) {
            if (is_translation_current(ticket, api, extraction_id, generation))
                asset_preview.show_translation_error(e.message, false, false);
        }
    }

    private async void translate_pdf(string language) {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfTranslationApi;
        var extraction_id = saved_pdf_extraction_id;
        var generation = asset_preview.translation_generation;
        if (ticket == null || api == null || extraction_id == null ||
            !is_translation_current(ticket, api, extraction_id, generation)) return;
        var project_id = ticket.attachment.resource.project_id;
        string? job_id = null;
        try {
            var job = yield api.start_pdf_translation(project_id, extraction_id, language);
            job_id = job.job_id;
            while (is_translation_current(ticket, api, extraction_id, generation)) {
                if (job.result != null) {
                    asset_preview.show_translation_result(job.result);
                    return;
                }
                if (job.status == "failed") {
                    show_pdf_translation_failure(job.error ?? "Could not translate this PDF.");
                    return;
                }
                asset_preview.set_translation_progress(job.status == "queued" ? "Translation queued…" : "Translating…");
                Timeout.add(750, () => {
                    translate_pdf.callback();
                    return Source.REMOVE;
                });
                yield;
                if (!is_translation_current(ticket, api, extraction_id, generation)) return;
                job = yield api.get_pdf_translation_job(project_id, extraction_id, job.job_id);
            }
        } catch (Error e) {
            if (is_translation_current(ticket, api, extraction_id, generation)) show_pdf_translation_failure(e.message);
        } finally {
            if (job_id != null) release_pdf_translation.begin(api, project_id, job_id);
        }
    }

    private async void release_pdf_translation(IPdfTranslationApi api, string project_id, string job_id) {
        try {
            yield api.discard_pdf_translation(project_id, job_id);
        } catch (Error e) {
            debug("Could not release PDF translation preview: %s", e.message);
        }
    }

    private void show_pdf_translation_failure(string message) {
        var needs_model = message.down().contains("model") || message.down().contains("translation pack");
        asset_preview.show_translation_error(message, true, needs_model);
    }

    private async void reopen_pdf_translation(SavedPdfTranslation? choice) {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfTranslationApi;
        var extraction_id = saved_pdf_extraction_id;
        var resource_id = choice?.resource_id ?? saved_pdf_translation_id;
        var details = choice;
        if (details == null && preferred_pdf_translation?.resource_id == resource_id &&
            preferred_pdf_translation?.source_is_current != true) {
            details = preferred_pdf_translation;
        }
        var generation = asset_preview.translation_generation;
        if (ticket == null || api == null || extraction_id == null || resource_id == null ||
            !is_translation_current(ticket, api, extraction_id, generation)) return;
        try {
            var result = yield api.read_pdf_translation(ticket.attachment.resource.project_id, extraction_id, resource_id);
            if (is_translation_current(ticket, api, extraction_id, generation))
                asset_preview.show_translation_result(result, details);
        } catch (Error e) {
            if (is_translation_current(ticket, api, extraction_id, generation))
                asset_preview.show_translation_error(e.message, false, false);
        }
    }

    private async void save_pdf_translation(PdfTranslation preview) {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfTranslationApi;
        var extraction_id = saved_pdf_extraction_id;
        var generation = asset_preview.translation_generation;
        if (ticket == null || api == null || extraction_id == null ||
            !is_translation_current(ticket, api, extraction_id, generation)) return;
        try {
            var result = yield api.save_pdf_translation(ticket.attachment.resource.project_id, extraction_id, preview);
            if (is_translation_current(ticket, api, extraction_id, generation)) {
                saved_pdf_translation_id = result.resource_id;
                preferred_pdf_translation = null;
                asset_preview.show_translation_result(result);
                find_pdf_translation.begin(ticket, api, extraction_id, ++pdf_translation_lookup_generation);
            }
        } catch (Error e) {
            if (is_translation_current(ticket, api, extraction_id, generation))
                asset_preview.show_translation_error(e.message, false, false);
        }
    }

    private bool is_ocr_review_current(AttachmentLoadTicket ticket, Object api, uint generation) {
        return workspace.is_asset_preview_visible() && attachment_selection.is_load_current(ticket) &&
            generation == asset_preview.ocr_review_generation &&
            controller.get_current_project()?.project_id == ticket.attachment.resource.project_id &&
            api == controller.get_api_client();
    }

    private async void check_german_ocr() {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as ILanguagePackApi;
        var generation = asset_preview.ocr_review_generation;
        if (ticket == null || api == null || !is_ocr_review_current(ticket, api, generation)) return;
        try {
            var packs = yield api.list_language_packs(LanguagePackKind.OCR);
            if (!is_ocr_review_current(ticket, api, generation)) return;
            foreach (var pack in packs) {
                if (pack.id == "deu" && pack.status == "installed") asset_preview.offer_german_ocr();
            }
        } catch (Error e) {
            debug("Could not check German OCR availability: %s", e.message);
        }
    }

    private async void preview_pdf_ocr(string language) {
        var ticket = preview_load_ticket;
        var api = controller.get_api_client() as IPdfOcrApi;
        var generation = asset_preview.ocr_review_generation;
        if (ticket == null || api == null || !is_ocr_review_current(ticket, api, generation)) return;
        var project_id = ticket.attachment.resource.project_id;
        try {
            var preview = yield api.preview_pdf_ocr(
                project_id, ticket.attachment.asset, saved_pdf_extraction_id, language
            );
            var review = new PendingOcrReview(api, project_id, preview);
            if (!is_ocr_review_current(ticket, api, generation)) {
                review.discard.begin();
                return;
            }
            pending_ocr_review = review;
            asset_preview.show_ocr_review_result(preview);
        } catch (Error e) {
            if (is_ocr_review_current(ticket, api, generation)) asset_preview.show_ocr_review_error(e.message);
        }
    }

    private async void save_pdf_ocr(PdfOcrPreview preview) {
        var ticket = preview_load_ticket;
        var review = pending_ocr_review;
        var generation = asset_preview.ocr_review_generation;
        if (ticket == null || review == null || review.preview != preview ||
            !is_ocr_review_current(ticket, review.api, generation)) return;
        // The save owns the preview until it finishes. Closing the view must not discard it.
        pending_ocr_review = null;
        try {
            var saved = yield review.api.save_pdf_ocr(review.project_id, ticket.attachment.asset, preview);
            if (!is_ocr_review_current(ticket, review.api, generation)) return;
            saved_pdf_extraction_id = saved.extraction_id;
            preview_pdf_match = null;
            asset_preview.finish_ocr_review(saved);
            update_pdf_translation_source(ticket, saved, true);
            asset_preview.set_pdf_title(saved.title);
        } catch (Error e) {
            if (is_ocr_review_current(ticket, review.api, generation)) {
                pending_ocr_review = review;
                asset_preview.show_ocr_review_error(e.message);
            } else {
                review.discard.begin();
            }
        }
    }

    private void discard_pending_ocr() {
        var review = pending_ocr_review;
        pending_ocr_review = null;
        if (review != null) review.discard.begin();
    }

    private async string ensure_attachment_cached(CardAttachment attachment) throws Error {
        var storage_api = controller.get_api_client() as IResourceStorageApi;
        if (storage_api == null) {
            throw new IOError.NOT_SUPPORTED("Asset storage is not available.");
        }
        return yield asset_cache.ensure_cached(storage_api, attachment.resource, attachment.asset);
    }

    private async void open_selected_asset_externally() {
        var attachment = attachment_selection.selected_attachment();
        if (attachment == null) {
            return;
        }
        try {
            var cached_path = attachment_selection.selected_cache_path ?? yield ensure_attachment_cached((!) attachment);
            attachment_selection.selected_cache_path = cached_path;
            uri_launcher.launch(File.new_for_path(cached_path).get_uri());
        } catch (Error e) {
            show_error("Failed to open Asset", e.message);
        }
    }

    private async void export_selected_asset() {
        var attachment = attachment_selection.selected_attachment();
        if (attachment == null) {
            return;
        }
        try {
            var cached_path = attachment_selection.selected_cache_path ?? yield ensure_attachment_cached((!) attachment);
            attachment_selection.selected_cache_path = cached_path;
            var destination = yield file_picker.save_file(
                this,
                "Export Asset",
                ((!) attachment).asset.original_filename
            );
            if (destination == null || destination.get_path() == null) return;
            yield asset_cache.export_cached(cached_path, (!) destination.get_path());
            add_toast("Asset exported.");
        } catch (Error e) {
            if (!(e is IOError.CANCELLED)) show_error("Failed to export Asset", e.message);
        }
    }

    internal void set_status(string text) {
        activity_feedback.set_status(text);
    }

    private async void pick_attachment() {
        var project_id = controller.selected_project_id();
        var card_id = controller.selected_card_id();
        if (controller.get_current_card() == null) {
            add_toast("Select a Card to attach a file.");
            return;
        }
        try {
            var file = yield file_picker.pick_file(this, "Attach File", false);
            if (file == null || controller.selected_project_id() != project_id ||
                controller.selected_card_id() != card_id) return;
            if (file.get_path() == null) {
                add_toast("Choose a local file to attach.");
                return;
            }
            Gtk.TextIter cursor;
            editor_buffer.get_iter_at_mark(out cursor, editor_buffer.get_insert());
            yield import_attachment(file, editor_buffer.create_mark(null, cursor, false));
        } catch (Error e) {
            if (!(e is IOError.CANCELLED)) show_error("Failed to choose file", e.message);
        }
    }

    private async void import_attachment(File file, Gtk.TextMark insertion_mark) {
        var project = controller.get_current_project();
        var card = controller.get_current_card();
        var result = yield asset_import_flow.run(
            controller.get_api_client() as IResourceStorageApi,
            project != null ? project.project_id : null,
            card != null ? card.card_id : null,
            file.get_path(),
            file.get_basename()
        );
        switch (result.outcome) {
            case AssetImportOutcome.NOT_READY:
                add_toast(result.toast_message);
                break;
            case AssetImportOutcome.NEEDS_LOCATION:
                workspace.show_place("resources");
                add_toast(result.toast_message);
                break;
            case AssetImportOutcome.COMPLETED:
                add_toast(result.toast_message);
                if (result.still_selected) {
                    var import_job = (!) result.job;
                    if (result.insert_image_markdown) {
                        workspace.insert_resource_image_markdown(
                            insertion_mark,
                            result.image_filename,
                            (!) import_job.resource_id
                        );
                    }
                    toolbox.refresh_resources(import_job.resource_id);
                    attachment_selection.pending_preview_asset_id = import_job.asset_id;
                    refresh_current_card_attachments();
                }
                break;
            default:
                show_error(result.error_title, result.error_details);
                break;
        }
        workspace.discard_file_drop_mark(insertion_mark);
    }

    internal bool show_page(string text) {
        var shown = controller.show_page(text);
        page_shown = shown || page_shown;
        return shown;
    }

    // Not once a card is open again, however it came back: loading it again could lose new words.
    private bool is_showing_page() {
        return page_shown && controller.get_current_card() == null;
    }

    // From one of the project's places, or from help. Clicking another project opens it anyway.
    internal void back_to_project(string project_id) {
        if (controller.selected_project_id() != project_id) return;
        if (is_showing_page()) {
            page_shown = false;
            var card_id = controller.selected_card_id();
            if (card_id != null) {
                controller.load_card_by_id.begin((!) card_id);
            } else {
                selection_intent_orchestrator.select_project_with_transition.begin(project_id);
            }
        }
        if (workspace.open_place != null) {
            workspace.leave_place();
            show_editor_mode();
        }
    }

    // Another card is shown once it is loaded.
    internal void back_to_card(string card_id) {
        if (controller.selected_card_id() != card_id) return;
        var open_card = controller.get_current_card();
        if (is_showing_page()) {
            page_shown = false;
            place_visit.choose_card();
            controller.load_card_by_id.begin(card_id);
        } else if (workspace.open_place != null && (open_card == null || ((!) open_card).card_id == card_id)) {
            show_editor_mode();
        }
    }

    private void show_open_card_on_flowboard() {
        toolbox.flowboard_tool.follow_open_card(workspace.card_in_view, controller.get_current_card()?.card_id);
    }

    internal void set_editor_state(string text, bool editable) {
        editor_renderer.set_editor_state(text, editable);
        var card = controller.get_current_card();
        workspace.set_card_open(card != null);
        show_open_card_on_flowboard();
        workspace.show_ai_credit(editable && card != null && card.written_by_ai && card.content == text);
        if (card != null && card.content == text) {
            workspace.set_validated_tag_occurrences(card.tag_occurrences);
        } else {
            workspace.clear_validated_tag_highlights();
        }
    }

    internal void set_validated_tag_occurrences(CardTagOccurrence[] occurrences) {
        workspace.set_validated_tag_occurrences(occurrences);
    }

    internal void update_window_title(string title_text) {
        editor_renderer.update_window_title(title_text);
    }

    internal void set_editor_save_state_text(string text) {
        editor_renderer.set_save_state_text(text);
        var card = controller.get_current_card();
        workspace.show_ai_credit(card != null && card.written_by_ai && !controller.has_unsaved_editor_changes());
    }

    internal void refresh_milestones_after_card_save() {
        toolbox.refresh_milestones();
    }

    internal void refresh_history_after_card_save(string project_id, string card_id) {
        toolbox.refresh_history(project_id, card_id);
    }

    internal void set_search_summary_text(string text) {
        editor_renderer.set_search_summary_text(text);
    }

    internal void refresh_ai_status() {
        if (!workspace.is_ai_panel_visible()) {
            return;
        }
        ai_run_controller.refresh_status.begin();
    }

    internal void request_project_selection(string? project_id) {
        with_state_apply(() => {
            selection_request_controller.request_project(project_selection, project_id);
        });
        selection_intent_orchestrator.on_project_selection_changed.begin();
    }

    internal void request_card_selection(string? card_id) {
        with_state_apply(() => {
            selection_request_controller.request_card(card_selection, card_id);
        });
        selection_intent_orchestrator.on_card_selection_changed.begin();
    }

    internal void request_search_selection(int position) {
        with_state_apply(() => {
            selection_intent_orchestrator.on_search_selection_requested(position);
        });
    }

    internal void set_ai_thread_title(string? title_text) {
        editor_renderer.set_ai_thread_title(title_text);
    }

    internal void request_ai_thread_selection(string? thread_id) {
        with_state_apply(() => {
            selection_request_controller.request_ai_thread(ai_thread_selection, thread_id);
        });
        selection_intent_orchestrator.on_ai_thread_selection_changed();
        ai_run_controller.show_selected_thread();
    }

    internal void on_api_client_connected(IHolderApi api_client) {
        asset_preview.close_ocr_review();
        asset_preview.set_translation_source(false);
        pdf_translation_lookup_generation++;
        saved_pdf_translation_id = null;
        preferred_pdf_translation = null;
        disconnect_api_diagnostics();
        diagnostic_client = api_client as ApiClient;
        if (diagnostic_client != null) {
            request_failed_handler = diagnostic_client.request_failed.connect(log_debug_line);
            repository_locked_handler = diagnostic_client.repository_locked.connect(offer_lock_removal);
        }
        ai_panel.set_api_client(api_client);
        workspace.languages.set_api_client(api_client as ILanguagePackApi);
        workspace.scripts.set_api_client(api_client as IScriptPythonApi);
        guided_setup.set_api_client(api_client);
        sync_overview.set_api_client(api_client);
        new_project_sync.set_api_client(api_client);
        guided_setup_account.set_api_client(api_client as IGitHubSharingApi);
        refresh_missing_projects.begin();
        if (workspace.is_ai_panel_visible()) {
            ai_panel.refresh_settings(controller.selected_project_id());
            ai_panel.refresh_nudges(controller.selected_project_id(), controller.selected_card_id());
            ai_nudge_controller.evaluate_title_suggestion_for_current_card.begin();
        }
        toolbox.set_api_client(api_client);
    }

    private void disconnect_api_diagnostics() {
        if (diagnostic_client != null && request_failed_handler != 0) {
            diagnostic_client.disconnect(request_failed_handler);
            request_failed_handler = 0;
            diagnostic_client.disconnect(repository_locked_handler);
            repository_locked_handler = 0;
        }
        diagnostic_client = null;
    }

    private void offer_lock_removal(string project_id) {
        repository_lock_dialog_adapter.offer_removal(project_id, (id) => { remove_locks.begin(id); });
    }

    private async void remove_locks(string project_id) {
        var api = controller.get_api_client() as IGitLocksApi;
        if (api == null) {
            return; // LCOV_EXCL_LINE: the client that reported the lock can always remove it
        }
        // Asked first, as the answer can be saved before the reply is here.
        var saving_answer = ai_run_controller.answer_waits_for_lock(project_id);
        try {
            yield api.clear_git_locks(project_id);
        } catch (Error e) {
            show_error("Could not remove the lock", e.message);
            return;
        }
        // Text waiting to be saved is saved now; any other change is the user's to repeat.
        if (controller.has_unsaved_editor_changes()) {
            yield controller.save_now();
        } else {
            add_toast(saving_answer ? "Lock removed. Holder is saving the answer." : "Lock removed. Try that again.");
        }
    }

    internal void refresh_trash_tool() {
        toolbox.refresh_trash();
    }

    private void compare_conflict_cards(string project_id, string original_id, string copy_id) {
        var api = controller.get_api_client();
        if (api == null || controller.selected_project_id() != project_id) {
            return;
        }
        var dialog = new ConflictComparisonDialog(
            settings != null && settings.get_boolean(AppSettings.KEY_CONFLICT_COMBINE_MARKERS));
        dialog.present(this);
        var comparison_api = api as IConflictComparisonApi;
        if (comparison_api == null) {
            dialog.show_load_error("This connection does not support conflict comparisons.");
            return;
        }
        dialog.refresh_requested.connect((source) => {
            load_conflict_comparison.begin(source, api, comparison_api, project_id, original_id, copy_id);
        });
        dialog.resolution_requested.connect((source, token, title, content) => {
            save_conflict_resolution.begin(source, api, comparison_api, project_id, original_id, copy_id,
                                           token, title, content);
        });
        dialog.copy_trash_requested.connect((source, token, carry_over) => {
            trash_reviewed_conflict_copy.begin(source, api, comparison_api, project_id, copy_id, token, carry_over);
        });
        dialog.separation_requested.connect((source, token, title) => {
            separate_reviewed_conflict_copy.begin(source, api, comparison_api, project_id, copy_id, token, title);
        });
        load_conflict_comparison.begin(dialog, api, comparison_api, project_id, original_id, copy_id);
    }

    private async void load_conflict_comparison(ConflictComparisonDialog dialog, IHolderApi api,
                                               IConflictComparisonApi comparison_api, string project_id,
                                               string original_id, string copy_id) {
        if (!conflict_comparison_is_current(dialog, api, project_id)) return;
        try {
            var comparison = yield comparison_api.compare_conflict_copy(project_id, copy_id);
            if (!conflict_comparison_is_current(dialog, api, project_id)) {
                return;
            }
            if (comparison.original.card_id != original_id || comparison.copy_card.card_id != copy_id ||
                comparison.original.project_id != project_id || comparison.copy_card.project_id != project_id) {
                dialog.show_load_error("The two versions changed meanwhile. Close this and compare them again.");
                return;
            }
            dialog.show_versions(comparison);
        } catch (Error e) {
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                dialog.show_load_error(e.message);
            }
        }
    }

    private async void save_conflict_resolution(ConflictComparisonDialog dialog, IHolderApi api,
                                                IConflictComparisonApi comparison_api, string project_id,
                                                string original_id, string copy_id, string token,
                                                string title, string content) {
        if (!conflict_comparison_is_current(dialog, api, project_id)) return;
        var selected_id = controller.selected_card_id();
        if ((selected_id == original_id || selected_id == copy_id) &&
            (controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight())) {
            dialog.show_resolution_error("Save any edits in the main editor before resolving this conflict.", false);
            return;
        }
        try {
            var result = yield comparison_api.resolve_conflict_copy(project_id, copy_id, token, title, content);
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                if (result.card.card_id != original_id || result.card.project_id != project_id) {
                    dialog.show_resolution_error("The saved original could not be verified.", false);
                    return;
                }
                dialog.show_resolution_saved(result.cleanup, card_store);
                refresh_cards_after_git_change.begin(project_id, "Could not refresh cards after saving the result");
            }
        } catch (Error e) {
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                dialog.show_resolution_error("Could not save the result.\n" + e.message);
            }
        }
    }

    private async void trash_reviewed_conflict_copy(ConflictComparisonDialog dialog, IHolderApi api,
                                                     IConflictComparisonApi comparison_api, string project_id,
                                                     string copy_id, string token, ConflictCarryOver? carry_over) {
        if (!conflict_comparison_is_current(dialog, api, project_id)) return;
        if (controller.selected_card_id() == copy_id &&
            (controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight())) {
            dialog.show_copy_trash_error("Save any edits to the other version in the main editor first.");
            return;
        }
        try {
            yield comparison_api.trash_conflict_copy(project_id, copy_id, token, carry_over);
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                dialog.force_close();
                refresh_cards_after_git_change.begin(project_id, "Could not refresh cards after resolving the conflict");
                var toast = new Adw.Toast("Conflict resolved. The other version is in Trash.");
                toast.set_button_label("Undo");
                toast.set_timeout(10);
                toast.button_clicked.connect(() => {
                    restore_conflict_copy.begin(api, project_id, copy_id);
                });
                activity_feedback.enqueue_toast(toast);
            }
        } catch (Error e) {
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                dialog.show_copy_trash_error(e.message + "\nClose this dialog and compare again for a fresh review.");
            }
        }
    }

    // Undo for a resolved conflict: the other version comes back out of Trash, paired again.
    private async void restore_conflict_copy(IHolderApi api, string project_id, string copy_id) {
        if (controller.get_api_client() != api || controller.selected_project_id() != project_id) return;
        try {
            yield api.restore_trash_item(project_id, "card", copy_id);
            refresh_trash_tool();
            yield refresh_cards_after_git_change(project_id, "Could not refresh cards after restoring the other version");
        } catch (Error e) {
            show_error("Could not restore the other version", e.message);
        }
    }

    private async void separate_reviewed_conflict_copy(ConflictComparisonDialog dialog, IHolderApi api,
                                                        IConflictComparisonApi comparison_api, string project_id,
                                                        string copy_id, string token, string title) {
        if (!conflict_comparison_is_current(dialog, api, project_id)) return;
        if (controller.selected_card_id() == copy_id &&
            (controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight())) {
            dialog.show_resolution_error("Save any edits in the main editor before keeping both cards.", false);
            return;
        }
        try {
            var kept = yield comparison_api.separate_conflict_copy(project_id, copy_id, token, title);
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                if (kept.card_id != copy_id || kept.project_id != project_id) {
                    dialog.show_separation_error("The kept card could not be verified.");
                    return;
                }
                dialog.force_close();
                refresh_cards_after_git_change.begin(project_id, "Could not refresh cards after keeping both");
                add_toast("Kept both versions as separate cards.");
            }
        } catch (Error e) {
            if (conflict_comparison_is_current(dialog, api, project_id)) {
                dialog.show_separation_error(e.message);
            }
        }
    }

    private bool conflict_comparison_is_current(ConflictComparisonDialog dialog, IHolderApi api,
                                                string project_id) {
        if (get_visible_dialog() != dialog) {
            return false;
        }
        if (controller.get_api_client() != api || controller.selected_project_id() != project_id) {
            dialog.force_close();
            return false;
        }
        return true;
    }

    // Reads the selected project's sync state back and announces a pull that changed something:
    // after Sync now (whose own toast leaves that to this), and when the daemon reports a change to
    // the project, as after a background pull. A background pull that brought new commits, even a
    // plain fast-forward with nothing to report, also refreshes the cards; Sync now refreshes them
    // itself. One check runs at a time; a change reported meanwhile is checked again once it
    // finishes.
    private async void check_pull_report(string project_id, bool refresh_cards) {
        if (pull_report_check_running) {
            pull_report_recheck = true;
            return;
        }
        pull_report_check_running = true;
        var current = project_id;
        var refresh = refresh_cards;
        while (true) {
            pull_report_recheck = false;
            yield announce_pull_report(current, refresh);
            var selected = controller.selected_project_id();
            if (!pull_report_recheck || selected == null) {
                break;
            }
            current = (!) selected;
            refresh = true;
        }
        pull_report_check_running = false;
    }

    private async void announce_pull_report(string project_id, bool refresh_cards) {
        var api = controller.get_api_client();
        var status_api = api as IProjectSyncStatusApi;
        if (status_api == null || controller.selected_project_id() != project_id) {
            return;
        }
        ProjectSyncState state;
        try {
            state = yield ((!) status_api).get_project_sync_status(project_id);
        } catch (Error e) {
            log_debug_line("PULL_REPORT could not read the sync state of %s: %s".printf(project_id, e.message));
            return;
        }
        if (controller.get_api_client() != api || controller.selected_project_id() != project_id) {
            return;
        }
        // Asked after Sync now too, so the pull it made is not taken for a new one later.
        var pulled = pull_watch.pulled_new_commits(project_id, state, project_revisions.get(project_id));
        var notice = pull_reports.take(project_id, state);
        if (refresh_cards && (pulled || notice != null)) {
            refresh_cards_after_git_change.begin(project_id);
        }
        if (notice != null) {
            show_pull_notice(project_id, (!) notice);
        }
    }

    private void show_pull_notice(string project_id, GitPullNotice notice) {
        var toast = new Adw.Toast(notice.message);
        if (notice.action_label.length > 0) {
            toast.set_button_label(notice.action_label);
            // Long enough to reach for the button.
            toast.set_timeout(10);
            toast.button_clicked.connect(() => {
                if (notice.opens_comparison()) {
                    compare_conflict_cards(project_id, notice.original_id, notice.copy_id);
                } else {
                    show_project_settings(project_id, "sync");
                }
            });
        }
        log_debug_line("PULL_REPORT %s: %s".printf(project_id, notice.message));
        activity_feedback.enqueue_toast(toast);
    }

    private void show_card_versions_kept(string project_id, string card_id, string copy_id) {
        var toast = new Adw.Toast("This card was also changed elsewhere. Both versions were kept.");
        toast.set_button_label("Compare");
        // Long enough to reach for the button.
        toast.set_timeout(10);
        toast.button_clicked.connect(() => {
            compare_conflict_cards(project_id, card_id, copy_id);
        });
        activity_feedback.enqueue_toast(toast);
        refresh_cards_after_git_change.begin(project_id, "Could not show the other version in the card list");
    }

    // By syncing now, or when it was given its server.
    internal void project_was_pulled(string project_id) {
        refresh_cards_after_git_change.begin(project_id);
        check_pull_report.begin(project_id, false);
        toolbox.refresh_history(project_id, controller.selected_card_id() ?? "");
    }

    // The project list shows which projects have a server, so it's told when one gets, changes or loses it.
    private async void refresh_servers() {
        var api = controller.get_api_client();
        if (api == null) return;
        try {
            var projects = yield ((!) api).list_projects();
            for (uint i = 0; i < project_store.get_n_items(); i++) {
                var listed = (Project) project_store.get_item(i);
                var now = projects.first_match((project) => project.project_id == listed.project_id);
                if (now != null && listed.git_remote_url != ((!) now).git_remote_url) {
                    listed.git_remote_url = ((!) now).git_remote_url;
                }
            }
        } catch (Error e) {
            log_debug_line("PROJECTS could not read their servers: %s".printf(e.message));
        }
    }

    private async void refresh_cards_after_git_change(string project_id,
                                                      string error_title = "Could not refresh cards after pull") {
        var api = controller.get_api_client();
        if (api == null || controller.selected_project_id() != project_id) {
            return;
        }
        var refresh = ++git_refresh_serial;
        try {
            var cards = yield api.list_cards(project_id, "recent");
            if (refresh != git_refresh_serial || controller.get_api_client() != api ||
                controller.selected_project_id() != project_id) {
                return;
            }
            var card_id = controller.selected_card_id();
            bool card_removed = card_id != null && !cards.any_match((card) => card.card_id == card_id);
            if (card_removed &&
                (controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight())) {
                add_toast("The pulled changes removed the open card. Your unsaved edits are still in the editor.");
                return;
            }
            with_state_apply(() => {
                controller.replace_cards(cards);
                selection_request_controller.request_card(card_selection, card_removed ? null : card_id);
            });
            yield refresh_project_name(api, project_id);
            if (refresh != git_refresh_serial || controller.get_api_client() != api ||
                controller.selected_project_id() != project_id) {
                return;
            }
            flowboard_controller.refresh();
            toolbox.refresh_trash();
            if (card_removed) {
                request_card_selection(null);
                return;
            }

            var current = controller.get_current_card();
            if (card_id != null && current == null) {
                yield controller.retry_failed_card();
                refresh_current_card_attachments();
                return;
            }
            if (card_id == null || current == null || current.card_id != card_id ||
                controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight()) {
                return;
            }
            var previous_content = current.content;
            var previous_updated_at = current.updated_at;
            var pulled_card = yield api.get_card(project_id, card_id);
            if (refresh != git_refresh_serial || controller.get_api_client() != api ||
                controller.selected_project_id() != project_id || controller.selected_card_id() != card_id ||
                controller.get_current_card() != current || current.content != previous_content ||
                current.updated_at != previous_updated_at ||
                controller.has_unsaved_editor_changes() || controller.is_editor_save_in_flight()) {
                return;
            }
            controller.current_card = pulled_card;
            workspace.show_ai_credit(pulled_card.written_by_ai);
            if (previous_content != pulled_card.content) {
                controller.set_loaded_card_editor_state(pulled_card);
            }
            if (current.title != pulled_card.title) {
                update_window_title(pulled_card.title);
            }
            refresh_current_card_attachments();
        } catch (Error e) {
            if (refresh == git_refresh_serial && controller.get_api_client() == api &&
                controller.selected_project_id() == project_id) {
                show_error(error_title, e.message);
            }
        }
    }

    // A pull can bring a new name for the project. A failure is only logged: the cards are here.
    private async void refresh_project_name(IHolderApi api, string project_id) {
        try {
            var projects = yield api.list_projects();
            var current = controller.get_current_project();
            if (controller.get_api_client() != api || controller.selected_project_id() != project_id ||
                current == null) {
                return;
            }
            var pulled = projects.first_match((project) => project.project_id == project_id);
            if (pulled == null || pulled.name == ((!) current).name) return;
            controller.current_project = pulled;
            with_state_apply(() => {
                controller.replace_projects(projects);
                selection_request_controller.request_project(project_selection, project_id);
            });
        } catch (Error e) {
            log_debug_line("PULL_REPORT could not refresh the name of %s: %s".printf(project_id, e.message));
        }
    }

    // Another device's project has arrived, with Home. What is selected stays selected.
    private async void refresh_project_list() {
        var api = controller.get_api_client();
        if (api == null) return;
        try {
            var projects = yield ((!) api).list_projects();
            if (controller.get_api_client() != api) return;
            var selected = controller.selected_project_id();
            var current = projects.first_match((project) => project.project_id == selected);
            if (current != null) controller.current_project = current;
            with_state_apply(() => {
                controller.replace_projects(projects);
                if (selected != null) {
                    selection_request_controller.request_project(project_selection, (!) selected);
                }
            });
        } catch (Error e) {
            log_debug_line("PROJECTS could not refresh the list: %s".printf(e.message));
        }
    }

    // What was open has gone from this device. A Home that became part of another took its cards along,
    // so the same one opens there. Text not saved yet is kept, and offered when that card opens.
    private async void leave_removed_project() {
        var card_id = controller.selected_card_id();
        try {
            controller.save_emergency_recovery_draft();
        } catch (Error e) {
            log_debug_line("PROJECTS could not keep the text that wasn't saved: %s".printf(e.message));
        }
        string? home = null;
        var api = controller.get_api_client();
        if (api == null) return;
        try {
            var projects = yield ((!) api).list_projects();
            var found = projects.first_match((project) => project.is_home);
            if (found != null) home = found.project_id;
        } catch (Error e) {
            log_debug_line("PROJECTS could not refresh the list: %s".printf(e.message));
        }
        yield controller.reload_everything_with_selection(home, null);
        refresh_missing_projects.begin();
        // Opening a project closes the card that was open, so only once that is done.
        if (home != null) yield selection_intent_orchestrator.select_project_with_transition((!) home);
        if (card_id != null && controller.selected_project_id() == home && controller.selected_card_id() == null &&
            controller.has_card_summary((!) card_id)) request_card_selection(card_id);
    }

    private bool is_home_project(string project_id) {
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = (Project) project_store.get_item(i);
            if (project.project_id == project_id) return project.is_home;
        }
        return false;
    }

    // Tells the project list which projects should be here and aren't. Failing is only logged.
    internal async void refresh_missing_projects() {
        var api = controller.get_api_client() as IMissingProjectsApi;
        if (api == null) return;
        try {
            var missing = yield ((!) api).list_missing_projects();
            if (controller.get_api_client() != (Object) api) return;
            missing_project_ids.clear();
            foreach (var project in missing) missing_project_ids.add(project.project_id);
            sidebar.set_missing_projects_summary(MissingProjectsText.summary(missing));
            missing_projects_listed(missing);
        } catch (Error e) {
            log_debug_line("PROJECTS could not list those not on this device: %s".printf(e.message));
        }
    }

    internal void show_missing_projects() {
        var api = controller.get_api_client();
        var missing_api = api as IMissingProjectsApi;
        if (api == null || missing_api == null) return;
        var dialog = new MissingProjectsDialog((!) api, (!) missing_api);
        dialog.project_arrived.connect((project_id, show) => {
            if (show) {
                close_preferences();
                controller.reload_everything_with_selection.begin(project_id, null);
            } else {
                refresh_project_list.begin();
            }
            refresh_missing_projects.begin();
        });
        dialog.list_changed.connect(() => { refresh_missing_projects.begin(); });
        dialog.refresh.begin();
        dialog.present(this);
    }

    internal async void on_trash_item_restored(string? card_id) {
        if (!(yield controller.reload_selected_project_cards_data())) {
            return;
        }
        if (card_id != null && card_id.strip().length > 0 && controller.has_card_summary(card_id)) {
            controller.card_selection_requested(card_id);
        }
    }

    internal void log_debug_line(string message) {
        activity_feedback.log_debug_line(message);
    }

    internal void log_activity(string kind,
                               string message,
                               string? project_id = null,
                               string? card_id = null,
                               ActivityDetails? details = null) {
        activity_feedback.log_activity(kind, message, project_id, card_id, details);
    }

    internal void log_status_activity(string text) {
        activity_feedback.log_status_activity(text);
    }

    internal void log_toast_activity(string message) {
        activity_feedback.log_toast_activity(message);
    }

    internal void log_error_activity(string title_text, string details) {
        activity_feedback.log_error_activity(title_text, details);
    }

    internal void add_toast(string msg) {
        activity_feedback.add_toast(msg);
    }

    internal void show_error(string title_text, string details) {
        activity_feedback.show_error(title_text, details);
    }

    internal void show_editor_mode() {
        editor_renderer.show_editor_mode();
    }

    // A card or the project's overview was loaded. That can be behind one of the project's places.
    internal void show_loaded_card() {
        page_shown = false;
        if (!place_visit.is_of(controller.selected_project_id())) workspace.forget_waiting_place();
        if (workspace.card_in_view) {
            // The place is about the project, so another card leaves it open.
            var project_id = controller.selected_project_id();
            if (!place_visit.is_of(project_id)) workspace.leave_place();
            place_visit.begin(project_id, controller.selected_card_id());
            show_editor_mode();
        } else if (workspace.open_place == null ||
            place_visit.ends_with(controller.selected_project_id(), controller.selected_card_id())) {
            show_editor_mode();
        }
    }

    internal void show_search_mode() {
        editor_renderer.show_search_mode();
    }

    private void apply_persisted_preferences() {
        if (settings == null) {
            Adw.StyleManager.get_default().set_color_scheme(Adw.ColorScheme.DEFAULT);
            apply_app_font();
            set_inline_image_previews_enabled(false);
            return;
        }

        var style_key = settings.get_string(AppSettings.KEY_STYLE_VARIANT);
        Adw.StyleManager.get_default().set_color_scheme(AppSettings.key_to_color_scheme(style_key));

        apply_app_font();
        editor_font_style.follows_app = settings.get_boolean(AppSettings.KEY_USE_CUSTOM_APP_FONT);
        editor_font_style.apply(
            settings.get_boolean(AppSettings.KEY_USE_CUSTOM_EDITOR_FONT),
            settings.get_string(AppSettings.KEY_CUSTOM_EDITOR_FONT)
        );
        apply_editor_settings();
    }

    private void apply_app_font() {
        AppFont.apply(
            Gtk.Settings.get_default(),
            settings != null && settings.get_boolean(AppSettings.KEY_USE_CUSTOM_APP_FONT),
            settings != null ? settings.get_string(AppSettings.KEY_CUSTOM_APP_FONT) : ""
        );
    }

#if HOLDER_WINDOWS
    private void watch_screen() {
        get_surface().enter_monitor.connect(fit_font_to_screen);
    }

    // The window can be moved to a screen with larger or smaller dots.
    private void fit_font_to_screen() {
        var surface = get_surface();
        var monitor = surface == null ? null : get_display().get_monitor_at_surface((!) surface);
        if (monitor == null || monitor == AppFont.monitor) return;
        AppFont.monitor = monitor;
        apply_app_font();
    }
#endif

    // The project shown can have its own.
    private void apply_editor_settings() {
        if (settings == null) return;
        var project_id = controller?.get_current_project()?.project_id;
        editor_view.set_show_line_numbers(
            !ProjectOverrides.get_boolean(settings, project_id, AppSettings.KEY_HIDE_LINE_NUMBERS)
        );
        workspace.card_bar.formatting_hidden = settings.get_boolean(AppSettings.KEY_HIDE_FORMATTING_BUTTONS);
        workspace.set_spell_check_enabled(
            !ProjectOverrides.get_boolean(settings, project_id, AppSettings.KEY_TURN_OFF_SPELL_CHECKING)
        );
        set_inline_image_previews_enabled(
            ProjectOverrides.get_boolean(settings, project_id, AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS)
        );
    }

    private void on_setting_changed(string key) {
        if (key == AppSettings.KEY_HIDE_LINE_NUMBERS || key == AppSettings.KEY_TURN_OFF_SPELL_CHECKING ||
            key == AppSettings.KEY_SHOW_INLINE_IMAGE_PREVIEWS || key == AppSettings.KEY_PROJECT_OVERRIDES ||
            key == AppSettings.KEY_HIDE_FORMATTING_BUTTONS) {
            apply_editor_settings();
        }
    }

    // An editor theme picked in Preferences stays as picked. The default one follows the app between
    // light and dark.
    private void apply_editor_scheme() {
        var picked_id = settings != null ? settings.get_string(AppSettings.KEY_STYLE_SCHEME_ID) : "";
        var picked = picked_id.length > 0
            ? GtkSource.StyleSchemeManager.get_default().get_scheme(picked_id)
            : null;
        editor_buffer.set_style_scheme(
            picked ?? MarkdownHighlighting.matching_app(editor_buffer.get_style_scheme())
        );
    }

    private bool is_applying_state() {
        return applying_state_depth > 0;
    }

    private void with_state_apply(owned StateApplyFunc apply_fn) {
        applying_state_depth++;
        try {
            apply_fn();
        } finally {
            if (applying_state_depth > 0) {
                applying_state_depth--;
            }
        }
    }

    internal void show_tool_help_page(string tool_id) {
        show_help.begin(tool_help_controller.load(tool_id));
    }

    private async void show_help(ToolHelpContent help) {
        yield controller.save_before_navigation();
        if (!show_page(help.markdown)) return;
        update_window_title(help.title);
        show_editor_mode();
        set_status(help.status_text);
    }

    // While the daemon is asked, so that pressing Delete twice asks the person once.
    private bool counting_children = false;

    internal void confirm_move_card_to_trash(string card_id) {
        if (WindowPresenter.is_blank(card_id) || counting_children) {
            return;
        }
        confirm_move_card_and_children_to_trash.begin(card_id);
    }

    private async void confirm_move_card_and_children_to_trash(string card_id) {
        var title_text = WindowPresenter.card_title_for_id(card_store, card_id);
        counting_children = true;
        var child_count = yield controller.count_card_children(card_id);
        counting_children = false;
        if (child_count < 0) {
            return;
        }
        if (child_count == 0) {
            card_action_dialog_adapter.confirm_move_to_trash(title_text, () => {
                controller.move_card_to_trash.begin(card_id);
            });
            return;
        }
        card_action_dialog_adapter.confirm_move_to_trash_with_children(title_text, child_count, (trash_subtree) => {
            controller.move_card_to_trash.begin(card_id, trash_subtree);
        });
    }

    private void choose_project_for_card(string card_id) {
        var current = project_selection.get_selected_item() as Project;
        if (current == null || WindowPresenter.is_blank(card_id)) return;
        var others = new Gee.ArrayList<Project>();
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = (Project) project_store.get_item(i);
            if (project.project_id != ((!) current).project_id) others.add(project);
        }
        card_action_dialog_adapter.choose_project_to_move_to(
            WindowPresenter.card_title_for_id(card_store, card_id),
            WindowPresenter.child_count_for_id(card_store, card_id),
            ((!) current).can_be_shared && !((!) current).is_only_here,
            ((!) current).privacy_mode == "encrypted_git",
            others,
            (target) => { controller.move_card_to_project.begin(card_id, target); }
        );
    }

    internal void reload_card_after_history_restore(string card_id) {
        controller.load_card_by_id.begin(card_id);
    }

    internal void select_ai_thread_from_history(string thread_id) {
        if (controller.select_ai_thread_by_id(thread_id)) workspace.show_ai_assistant();
    }

    private Adw.Dialog? open_dialog(Type type) {
        for (uint i = 0; i < dialogs.get_n_items(); i++) {
            var open = (Adw.Dialog) dialogs.get_item(i);
            if (open.get_type() == type) return open;
        }
        return null;
    }

    internal PreferencesDialog show_preferences_dialog() {
        // A second one would take the pages that they share out of the first.
        var open = open_dialog(typeof(PreferencesDialog)) as PreferencesDialog;
        if (open != null) {
            var about = get_visible_dialog() as AboutDialog;
            if (about != null) ((!) about).close();
            return (!) open;
        }
        var safe_group = new KeepSafeGroup(sync_overview);
        safe_group.set_up_requested.connect(() => { show_keep_safe(); });
        safe_group.recovery_file_requested.connect(save_home_recovery_file);
        var devices_group = new DevicesGroup(controller.get_api_client() as IHomeDevicesApi, sync_overview);
        devices_group.phone_requested.connect(show_add_device);
        // What follows ends in the window, with another Home in it.
        devices_group.import_requested.connect(() => { close_preferences(); show_use_my_home(); });
        var projects_group = new ProjectSyncGroup(sync_overview);
        projects_group.settings_requested.connect((project_id) => { leave_preferences_for_project(project_id, "sync"); });
        projects_group.missing_requested.connect(show_missing_projects);
        var dialog = window_actions_adapter.show_preferences(
            editor_buffer,
            editor_view,
            workspace.editor_spellcheck,
            settings,
            editor_font_style,
            workspace.languages.page,
            { safe_group, devices_group, projects_group },
            listed_projects(),
            ai_panel.settings.page,
            workspace.scripts.page
        );
        devices_group.said.connect(dialog.show_toast);
        dialog.inline_image_previews_changed.connect((enabled) => {
            // Otherwise the changed setting is applied, unless the project shown has its own.
            if (settings == null) set_inline_image_previews_enabled(enabled);
        });
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(this, missing_projects_listed.connect((missing) => { projects_group.show_missing(missing); }));
        refresh_missing_projects.begin();
        dialog.overrides_requested.connect((project_id) => { leave_preferences_for_project(project_id, "overrides"); });
        workspace.languages.failed.connect(dialog.show_message);
        workspace.languages.language_found.connect(dialog.reveal);
        workspace.languages.rows_changed.connect(dialog.search_again);
        workspace.languages.show_projects(listed_projects());
        workspace.languages.load();
        workspace.scripts.said.connect(dialog.show_message);
        workspace.scripts.load();
        ai_panel.settings.rows_changed.connect(dialog.search_again);
        ai_panel.settings.show_projects(listed_projects());
        ai_panel.settings.refresh.begin();
        ai_panel.assignments.refresh.begin();
        return dialog;
    }

    // Home's file opens every project that syncs, so it's the one to have.
    internal void save_home_recovery_file() {
        Project? home = null;
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = (Project) project_store.get_item(i);
            if (project.is_home) home = project;
        }
        if (home == null) {
            add_toast("Home isn't ready yet.");
        } else if (((!) home).is_only_here) {
            offer_file_without_server((!) home);
        } else {
            save_file_of_synced_home.begin((!) home);
        }
    }

    private async void save_file_of_synced_home(Project home) {
        // The list may be from before its first sync.
        var status = controller.get_api_client() as IProjectSyncStatusApi;
        try {
            if (status != null && !home.was_sent) home.sync = yield ((!) status).get_project_sync_status(home.project_id);
        } catch (Error e) {
            debug("sync state of Home: %s", e.message);
        }
        request_save_recovery_file(home, false, home.was_sent ? ""
            : "Home hasn't been sent to its server yet, so this file can't bring anything back until it has.");
    }

    // The file has keys and no cards, so it needs a copy of them to open: on a server, or one they made.
    private void offer_file_without_server(Project home) {
        var others_sync = false;
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            if (!((Project) project_store.get_item(i)).is_only_here) others_sync = true;
        }
        var dialog = new Adw.AlertDialog(
            others_sync ? "Home Isn't Synced Yet" : "Your Cards Aren't Synced Yet",
            others_sync
                ? "Home has the keys to your other projects. If you lose this computer without a copy of Home, a " +
                  "recovery file can't open them.\n\nSync Home too, or make your own copy of the whole Holder folder."
                : "A recovery file has your keys, but not your cards. On its own it can't bring anything back." +
                  "\n\nSync your cards, or make your own copy of the whole Holder folder. The file then opens it."
        );
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("save", "Save File Anyway…");
        dialog.add_response("sync", "Set Up Syncing…");
        dialog.set_response_appearance("sync", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("sync");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response == "sync") show_keep_safe();
            else if (response == "save") request_save_recovery_file(home, false, "", true);
        }));
        dialog.present(this);
    }

    internal void show_keep_safe() {
        var dialog = new KeepSafeDialog(guided_setup, guided_setup_account, server_access(),
                                        new AppInfoUriLauncher(), new GtkTextClipboard());
        dialog.recovery_file_requested.connect((home) => { request_save_recovery_file(home, true); });
        dialog.present(this);
    }


    // Inviting and removing people carry on after the settings are closed. Kept here, they still say
    // how they ended, and are shown again when the settings are.
    private Gee.HashMap<string, SharingSettings> project_sharing = new Gee.HashMap<string, SharingSettings>();

    private Project[] listed_projects() {
        Project[] projects = {};
        for (uint i = 0; i < project_store.get_n_items(); i++) projects += (Project) project_store.get_item(i);
        return projects;
    }

    private void close_preferences() {
        var open = open_dialog(typeof(PreferencesDialog));
        if (open != null) ((!) open).close();
    }

    // From Preferences, and back to the same page there afterwards. It's opened anew, as the project
    // may have other overrides by then.
    private void leave_preferences_for_project(string project_id, string page) {
        var open = get_visible_dialog() as PreferencesDialog;
        var category = open == null ? "editor" : ((!) open).shown_category();
        if (open != null) ((!) open).close();
        var dialog = show_project_settings(project_id, page);
        if (dialog == null) return;
        settings_lead_back = true;
        var handlers = SignalScope.until_closed((!) dialog);
        handlers.add((!) dialog, ((!) dialog).closed.connect(() => {
            // Not when it was left for something else, or with the window.
            Idle.add(() => {
                if (settings_lead_back && get_mapped() && get_visible_dialog() == null) show_preferences_dialog().show_category(category);
                return Source.REMOVE;
            });
        }));
    }

    internal ProjectSettingsDialog? show_project_settings(string project_id, string category = "sharing") {
        var api = controller.get_api_client();
        var project = imported_project(project_id);
        if (api == null || project == null) return null;
        var sharing = project_sharing.get(project_id);
        if (sharing == null || !((!) sharing).busy) {
            sharing = new SharingSettings((!) api, (!) project);
            ((!) sharing).recovery_file_requested.connect(save_home_recovery_file);
            ((!) sharing).said.connect(say_in_front);
            ((!) sharing).new_project_requested.connect(leave_settings_for_new_project);
            project_sharing.set(project_id, (!) sharing);
        }
        var sync = new SyncSettings((!) api, (!) project, server_access());
        sync.said.connect(say_in_front);
        sync.keep_safe_requested.connect(() => { show_keep_safe(); });
        sync.changed.connect(() => { refresh_servers.begin(); });
        sync.pulled.connect(() => { project_was_pulled(project_id); });
        sync.activity_requested.connect((kind, message, details) => {
            toolbox.activity_requested(kind, message, project_id, null, details);
        });
        sync.card_open_requested.connect((card_id) => {
            leave_settings_for_card.begin(project_id, () => {
                place_visit.choose_card();
                selection_intent_orchestrator.open_conflict_card.begin(project_id, card_id);
            });
        });
        sync.help_requested.connect(() => {
            leave_project_settings();
            show_tool_help_page("sync");
        });
        sync.compare_requested.connect((original_id, copy_id) => {
            leave_settings_for_card.begin(project_id, () => { compare_conflict_cards(project_id, original_id, copy_id); });
        });
        var storage = new StorageSettings((!) api, (!) project, null, null, file_picker);
        storage.said.connect(say_in_front);
        var dialog = new ProjectSettingsDialog((!) api, (!) project, (!) sharing, sync, storage, settings);
        // Here rather than in the dialog, which can be closed before the answer comes.
        dialog.card_titles.error_reported.connect((title, details) => {
            say_in_front("%s: %s".printf(title, details));
        });
        if (dialog.overrides != null) {
            // What is open is looked up again in the project's language.
            ((!) dialog.overrides).language_changed.connect(() => {
                workspace.automatic_translation_settings_changed();
            });
            ((!) dialog.overrides).cloud_access_changed.connect(ai_panel.project_access_changed);
        }
        dialog.show_category(category);
        // The guided setup opens on top, and can give the project its server.
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(guided_setup, guided_setup.project_connected.connect((connected_id) => {
            if (connected_id == project_id) sync.refresh.begin();
        }));
        dialog.present(this);
        return dialog;
    }

    private delegate void InProject();

    // For something in the window, so not back to the preferences they may have been opened from.
    private void leave_project_settings() {
        settings_lead_back = false;
        var open = get_visible_dialog() as ProjectSettingsDialog;
        if (open != null) ((!) open).close();
    }

    // Settings can be open for a project that isn't.
    private async void leave_settings_for_card(string project_id, owned InProject then) {
        leave_project_settings();
        if (controller.selected_project_id() != project_id) {
            yield selection_intent_orchestrator.select_project_with_transition(project_id);
        }
        if (controller.selected_project_id() == project_id) then();
    }

    private void leave_settings_for_new_project() {
        leave_project_settings();
        show_new_project_dialog();
    }

    // A toast in the window would be behind open settings.
    private void say_in_front(string message) {
        for (uint i = 0; i < dialogs.get_n_items(); i++) {
            var open = dialogs.get_item(i) as SettingsDialog;
            if (open != null && ((!) open).get_mapped()) {
                ((!) open).show_message(message);
                return;
            }
        }
        add_toast(message);
    }

    // Opens Languages, at the one a document needs when that is known.
    internal void show_language_preferences(string? language) {
        show_preferences_dialog().show_category(workspace.languages.page.name);
        workspace.languages.find_language(language);
    }

    internal void send_current_card_as_email() {
        var card = controller.get_current_card();
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var body_text = editor_buffer.get_text(start, end, false);
        share_controller.send_card_as_email(card, body_text);
    }

    private bool is_card_in_editor(string card_id) {
        var current = controller.get_current_card();
        return current != null && ((!) current).card_id == card_id;
    }

    // The card whose menu was used may not be the one in the editor yet. Says so when it can't be read.
    private async CardDetail? read_card(string card_id) {
        var api = controller.get_api_client();
        var project = project_selection.get_selected_item() as Project;
        if (api == null || project == null) return null;
        try {
            return yield ((!) api).get_card(((!) project).project_id, card_id);
        } catch (Error e) {
            add_toast("Couldn't open the card. %s".printf(e.message));
            return null;
        }
    }

    private async void send_card_as_email(string card_id) {
        if (is_card_in_editor(card_id)) {
            send_current_card_as_email();
            return;
        }
        var card = yield read_card(card_id);
        if (card != null) share_controller.send_card_as_email((!) card, ((!) card).content);
    }

    private async void print_card(string card_id) {
        if (is_card_in_editor(card_id)) {
            yield print_current_card();
            return;
        }
        var card = yield read_card(card_id);
        if (card != null) yield print_ui_controller.print_text(this, ((!) card).content);
    }

    // The keys open only a copy of the folder, so say where it is and what else that takes.
    private string folder_to_copy() {
        var folder = Discovery.data_folder();
        var inside = File.new_for_path(folder);
        string[] elsewhere = {};
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = (Project) project_store.get_item(i);
            // Asked of File, as it knows how paths are written on each system.
            if (inside.get_relative_path(File.new_for_path(project.root_path)) == null) elsewhere += "%s: %s".printf(project.label, project.root_path);
        }
        var body = "Quit Holder first, then copy this whole folder:\n%s\n\n".printf(folder) +
            "To use the copy, put it back in exactly the same place, under the same username.";
        if (elsewhere.length > 0) body += "\n\nThese projects are somewhere else, so copy them too:\n" + string.joinv("\n", elsewhere);
        return body;
    }

    private void request_save_recovery_file(Project project, bool from_setup, string warning = "", bool for_own_copy = false) {
        var dialog = new RecoveryFileDialog(recovery_controller, project, warning, file_picker, null,
                                            for_own_copy ? folder_to_copy() : "");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.saved.connect(() => {
            if (project.is_home) sync_overview.note_recovery_file(project);
            // Under the dialog, for when it closes.
            for (uint i = 0; i < dialogs.get_n_items(); i++) {
                var setup = dialogs.get_item(i) as KeepSafeDialog;
                if (from_setup && setup != null) ((!) setup).recovery_file_saved();
            }
        }));
        handlers.add(dialog, dialog.folder_requested.connect(() => {
            var folder = Discovery.data_folder();
            try {
                uri_launcher.launch(File.new_for_path(folder).get_uri());
            } catch (Error e) {
                add_toast("Couldn't open %s".printf(folder));
            }
        }));
        dialog.present(this);
    }

    internal void request_import_recovery_key() {
        recovery_dialog_adapter.open_import_dialog((pin, recovery_token) => {
            import_recovery_key_payload.begin(pin, recovery_token);
        });
    }

    private void update_use_my_home_offer() {
        sidebar.set_use_my_home_offered(UseMyHomeText.offered(project_store, card_store.get_n_items()));
        update_sync_quiet();
    }

    // With only Home, and in it only the welcome card or cards that haven't loaded, nothing was made yet.
    private void update_sync_quiet() {
        var nothing_made = project_store.get_n_items() <= 1 && card_store.get_n_items() <= 1;
        // Without its key, no recovery file can be saved either.
        sync_overview.quiet = nothing_made || guided_setup.running || project_lock_watch.reason != ProjectLock.NONE;
    }

    private string? a_card_id() {
        var first = card_store.get_item(0) as CardSummary;
        return first != null ? ((!) first).card_id : null;
    }

    private void show_project_lock() {
        var project = controller.get_current_project();
        workspace.show_lock(project != null ? ((!) project).label : "", project_lock_watch.reason);
        update_sync_quiet();
    }

    // Asks for a card again, which makes the system offer to unlock its password store.
    private async void unlock_project() {
        workspace.locked_page.set_busy(true);
        var opened = yield is_unlocked_now();
        workspace.locked_page.set_busy(false);
        if (!opened && project_lock_watch.reason != ProjectLock.NONE) workspace.locked_page.say("It's still locked.");
    }

    private async bool is_unlocked_now() {
        var api = controller.get_api_client();
        var project = controller.get_current_project();
        var card_id = a_card_id();
        if (api == null || project == null || card_id == null) return false;
        if (!(yield project_lock_watch.ask((!) api, (!) card_id))) return false;
        if (controller.get_current_project() != project) return true;
        add_toast("“%s” is open again.".printf(((!) project).label));
        controller.reload_everything_with_selection.begin(((!) project).project_id, controller.selected_card_id());
        return true;
    }

    private void show_no_recovery_file() {
        var project = controller.get_current_project();
        var is_home = project != null && ((!) project).is_home;
        var dialog = new Adw.AlertDialog(
            "Does Holder Still Work on Another Device?",
            "Then you can get everything back. On that device, open Preferences, choose Sync and save a recovery " +
            "file. Bring it to this computer and open it.\n\n" +
            (is_home ? "" : "If somebody else has this project too, they can also send you its file again.\n\n") +
            "No other device? Then leave everything as it is. Your cards stay on this computer, locked, and a " +
            "recovery file opens them if one turns up."
        );
        dialog.add_response("close", "Close");
        dialog.add_response("open", "Open Recovery File…");
        dialog.set_response_appearance("open", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("close");
        dialog.set_close_response("close");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response == "open") request_import_recovery_key();
        }));
        dialog.present(this);
    }

    private void new_project_sync_ended(Project project, string message, string problem) {
        refresh_servers.begin();
        refresh_project_list.begin();
        if (problem != "") log_debug_line("PROJECTS %s was not put beside Home: %s".printf(project.project_id, problem));
        add_toast(message);
    }

    private void came_back() {
        ai_run_controller.came_back();
        sync_overview.refresh.begin();
        if (!guided_setup.running) new_project_sync.try_again.begin();
    }

    private void guided_setup_moved() {
        update_sync_quiet();
        var ended = guided_setup_was_running && !guided_setup.running;
        if (guided_setup.running && !guided_setup_was_running) new_project_sync.leave_out(guided_setup.left_out());
        guided_setup_was_running = guided_setup.running;
        if (ended) sync_overview.refresh.begin();
    }

    internal void show_use_my_home() {
        var dialog = new Adw.AlertDialog(UseMyHomeText.TITLE, UseMyHomeText.HELP);
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("choose", "Choose File…");
        dialog.set_response_appearance("choose", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("choose");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response != "choose") return;
            recovery_dialog_adapter.open_import_dialog((pin, recovery_token) => {
                import_recovery_key_payload.begin(pin, recovery_token, true);
            });
        }));
        dialog.present(this);
    }

    internal void show_add_device() {
        var api = controller.get_api_client() as IHomeInvitationApi;
        if (api == null) return;
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = (Project) project_store.get_item(i);
            if (project.is_home && project.is_only_here) {
                offer_to_sync_home_for_phone();
                return;
            }
        }
        var dialog = new AddDeviceDialog((!) api);
        dialog.sync_requested.connect(show_keep_safe);
        // The list of devices may have one more.
        dialog.closed.connect(() => { sync_overview.changed(); });
        dialog.present(this);
        dialog.start.begin();
    }

    private void offer_to_sync_home_for_phone() {
        var dialog = new Adw.AlertDialog(
            "Home Isn't Synced Yet",
            "Your phone gets everything from the server that Home syncs to. Set up syncing first, then add your phone."
        );
        dialog.add_response("cancel", "Cancel");
        dialog.add_response("sync", "Set Up Syncing…");
        dialog.set_response_appearance("sync", Adw.ResponseAppearance.SUGGESTED);
        dialog.set_default_response("sync");
        dialog.set_close_response("cancel");
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.response.connect((response) => {
            if (response == "sync") show_keep_safe();
        }));
        dialog.present(this);
    }

    private async void take_off_again(Project project) {
        var api = controller.get_api_client() as IMissingProjectsApi;
        if (api == null) return;
        try {
            yield ((!) api).remove_project_from_device(project.project_id);
        } catch (Error e) {
            log_debug_line("PROJECTS could not take the other Home off: %s".printf(e.message));
        }
        yield controller.reload_everything_with_selection(null, null);
    }

    private async void take_on_home(Project project, bool was_new) {
        var api = controller.get_api_client() as IMissingProjectsApi;
        if (api == null) return;
        try {
            yield ((!) api).use_project_as_home(project.project_id);
            yield controller.reload_everything_with_selection(project.project_id, null);
            refresh_missing_projects.begin();
            // It came from its recovery file, so they have one.
            sync_overview.note_recovery_file(project);
            add_toast(UseMyHomeText.DONE);
            return;
        } catch (ApiError.CONFLICT e) {
            // Left as it was found: a second Home among the projects would only confuse.
            if (was_new) yield take_off_again(project);
            show_error("Your Home wasn't imported", UseMyHomeText.not_merged(e.message));
        } catch (Error e) {
            show_error("Couldn't switch to your Home yet", UseMyHomeText.not_yet(e.message));
        }
    }

    private async void import_recovery_key_payload(string pin, string recovery_token, bool as_home = false,
                                                          bool made_before = false) {
        var result = yield recovery_ui_controller.import_payload(pin, recovery_token);
        if (result == null) {
            if (!recovery_ui_controller.password_refused) return;
            recovery_dialog_adapter.request_pin(
                "That Didn't Open It",
                "The password may be mistyped, or this may be a different file. Nothing has been changed, so you can " +
                "try again.",
                (again) => { import_recovery_key_payload.begin(again, recovery_token, as_home, made_before); }
            );
            return;
        }
        // Home's file has the keys of the other projects too.
        if (!as_home && project_lock_watch.reason != ProjectLock.NONE && (yield is_unlocked_now())) return;

        var opened = imported_project(((!) result).project_id);
        var was_new = made_before || ((!) result).project_created;
        var api = controller.get_api_client();
        var github = api as IGitHubSharingApi;
        var has_cards = ((!) result).pull_status == "succeeded";
        // Reading a public project needs no invitation, but changing it does.
        if (opened != null && api != null && github != null && GitSyncPresenter.web_url_from_remote(
                ((!) opened).git_remote_url ?? "").has_prefix("https://github.com/") &&
            (!has_cards || ProjectFile.names_invitation(recovery_token))) {
            open_join_dialog((!) api, (!) github, (!) opened, recovery_token, as_home, was_new);
            return;
        }
        if (has_cards && opened != null && as_home) {
            yield take_on_home((!) opened, was_new);
            return;
        }
        if (as_home && opened != null && !((!) result).remote_hint_present) {
            // Kept, it would only be in the way of the file that works.
            if (was_new) yield take_off_again((!) opened);
            show_error("Your Home wasn't imported", UseMyHomeText.DOESNT_SYNC);
            return;
        }
        if (has_cards && opened != null) {
            show_opened_project((!) opened, "");
            return;
        }
        if (opened != null && api != null &&
            (yield offer_to_let_in((!) api, (!) opened, pin, recovery_token, as_home, was_new))) return;
        recovery_dialog_adapter.show_import_summary((!) result);
    }

    // When the server doesn't know this computer yet: helps with that, then opens the file again. False when something
    // else is wrong.
    private async bool offer_to_let_in(IHolderApi api, Project project, string pin, string file, bool as_home, bool was_new) {
        var address = project.git_remote_url ?? "";
        string host, port;
        if (!ServerIdentity.parse_address(address, out host, out port)) return false;
        var access = server_access();
        string problem;
        try {
            var found = yield api.test_project_git_remote(project.project_id, address);
            if (!ServerAccess.can_help(found.status)) return false;
            problem = yield access.check_repository(api, project.project_id, address);
        } catch (Error e) {
            debug("asking the server: %s", e.message);
            return false;
        }
        if (problem == "") {
            // GitLab's key is known to Holder, so trusting it can be all that was missing.
            import_recovery_key_payload.begin(pin, file, as_home, was_new);
            return true;
        }
        var dialog = new LetInDialog(api, access, project, problem, new AppInfoUriLauncher(), new GtkTextClipboard());
        var done = false;
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(dialog, dialog.let_in.connect(() => {
            done = true;
            dialog.close();
            import_recovery_key_payload.begin(pin, file, as_home, was_new);
        }));
        handlers.add(dialog, dialog.closed.connect(() => {
            if (done) return;
            // A second Home among the projects would only confuse.
            if (as_home && was_new) take_off_again.begin(project);
            add_toast("“%s” has no cards yet. Open the file again to finish.".printf(project.name));
        }));
        dialog.present(this);
        return true;
    }

    private static ServerAccess server_access() {
        return new ServerAccess(new GitSyncController(), Environment.get_home_dir());
    }

    private Project? imported_project(string project_id) {
        for (uint i = 0; i < project_store.get_n_items(); i++) {
            var project = project_store.get_item(i) as Project;
            if (project != null && ((!) project).project_id == project_id) {
                return project;
            }
        }
        return null;
    }

    private void open_join_dialog(IHolderApi api, IGitHubSharingApi github, Project project, string file,
                                  bool as_home, bool was_new) {
        var dialog = new Adw.Dialog() { title = "Open “%s”".printf(project.name), content_width = 460 };
        var content = new Adw.ToolbarView();
        content.add_top_bar(new Adw.HeaderBar());
        var join = new JoinProjectView(api, github, project, file, uri_launcher);
        content.set_content(join.widget);
        dialog.set_child(content);
        var done = false;
        var handlers = SignalScope.until_closed(dialog);
        handlers.add(join, join.finished.connect((note) => {
            done = true;
            dialog.close();
            if (as_home) take_on_home.begin(project, was_new);
            else show_opened_project(project, note);
        }));
        handlers.add(dialog, dialog.closed.connect(() => {
            join.close();
            if (!done) {
                add_toast("“%s” has no cards yet. Open the file again to finish.".printf(project.name));
            }
        }));
        dialog.present(this);
        // libadwaita 1.5 never closes a dialog that finishes before its opening has begun to show,
        // which takes until the third frame.
        var frames = 0;
        dialog.add_tick_callback(() => {
            if (++frames < 3) return Source.CONTINUE;
            join.start.begin();
            return Source.REMOVE;
        });
    }

    private void show_opened_project(Project project, string note) {
        controller.reload_everything_with_selection.begin(project.project_id, null);
        add_toast(note != "" ? note : "“%s” is ready.".printf(project.name));
    }

    // From the terminal, where somebody is busy with something else: without an open card it makes one,
    // and what is copied meanwhile ends up in that card too.
    internal void append_text_to_current_card(string text) {
        // The empty lines below the prompt are part of "all".
        var copied = text.chomp();
        if (copied == "") {
            add_toast("Nothing to copy.");
            return;
        }
        copied_texts.add(CardAppendController.as_code_block(copied));
        if (!placing_copied_texts) place_copied_texts.begin();
    }

    private async void place_copied_texts() {
        placing_copied_texts = true;
        while (copied_texts.size > 0) {
            var selected_id = controller.selected_card_id();
            if (is_showing_page() && selected_id != null) {
                yield controller.load_card_by_id((!) selected_id);
            }
            // One that never comes doesn't keep the text waiting.
            var patience = 5000 / COPY_WAIT_MS;
            while (controller.create_card_in_flight || app_state_store.transition.in_flight
                || (controller.is_card_awaited() && patience-- > 0)) {
                Timeout.add(COPY_WAIT_MS, place_copied_texts.callback);
                yield;
            }
            var text = string.joinv("\n", copied_texts.to_array());
            copied_texts.clear();
            if (controller.get_current_card() != null) {
                append_to_open_card(text);
                continue;
            }
            var title = "Terminal " + new DateTime.now_local().format("%Y-%m-%d %H:%M");
            yield controller.create_card_with_content(
                title, "# %s\n\n%s".printf(title, text), null, "Copied terminal output into a new card."
            );
        }
        placing_copied_texts = false;
    }

    private void append_to_open_card(string text) {
        Gtk.TextIter start_iter;
        Gtk.TextIter end_iter;
        editor_buffer.get_bounds(out start_iter, out end_iter);
        var insert_text = card_append_controller.build_append_suffix(
            editor_buffer.get_text(start_iter, end_iter, false), text
        );
        if (insert_text == null) {
            return;
        }
        editor_buffer.insert(ref end_iter, insert_text, -1);
        show_editor_mode();
    }

    private async void print_current_card() {
        Gtk.TextIter start;
        Gtk.TextIter end;
        editor_buffer.get_bounds(out start, out end);
        var text = editor_buffer.get_text(start, end, false);
        yield print_ui_controller.print_text(this, text);
    }

    private void show_about_dialog(string? page = null) {
        var open = open_dialog(typeof(AboutDialog)) as AboutDialog;
        if (open != null && get_visible_dialog() != open) {
            // Under another dialog, where nobody would see it.
            ((!) open).force_close();
            open = null;
        }
        var dialog = open ?? new AboutDialog(toolbox.debug_log, local_info_flow_controller, new GtkTextClipboard());
        if (page != null) dialog.show_category((!) page);
        if (open == null) dialog.present(this);
    }

    private void refresh_connections_internal_links_from_editor() {
        if (internal_link_navigator == null) {
            return;
        }
        internal_link_navigator.refresh_connections_from_editor();
    }

    // For the app view tests, built into the same program. Properties rather than methods: the app
    // itself never reads them, and valac warns about methods nothing in a program calls.
    internal MainController controller_for_tests {
        get { return controller; }
    }

    internal SidebarPane sidebar_for_tests {
        get { return sidebar; }
    }

    internal WorkspacePane workspace_for_tests {
        get { return workspace; }
    }

    internal GLib.ListStore search_store_for_tests {
        get { return search_store; }
    }

    internal GLib.ListStore card_store_for_tests {
        get { return card_store; }
    }

    protected override void dispose() {
        discard_pending_ocr();
        disconnect_api_diagnostics();
        ai_run_controller.stop();
        base.dispose();
    }

}

}
