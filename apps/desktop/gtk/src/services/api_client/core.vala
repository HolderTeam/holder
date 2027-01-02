namespace HolderLinux {

public class ApiClient : Object, IHolderApi, IAiProviderSessionApi, IAiCloudAccessApi, IAiRunnerRetryApi, IAiCardDecisionApi, ICardReferenceApi, IResourceStorageApi, IMilestoneApi, IHistoryApi, IHistoryEvidenceApi, IProjectHistoryApi, IAssignmentHistoryApi, IDelegationApi, IConflictComparisonApi, IProjectSyncStatusApi, ILanguagePackApi, IScriptPythonApi, IScriptsApi, IPrimaryTranslationApi, IProjectLanguageApi, ITranslationGpuApi, IPrimaryLanguageSeeder, IPdfPageSearchApi, IPdfTextApi, IPdfOcrApi, IPdfTranslationApi, IAttachmentTitleApi, ICardSuggestionApi, ICardTagApi, IGitLocksApi, IGitHubSharingApi, IMissingProjectsApi, IHomeInvitationApi, IHomeDevicesApi, IProjectSettingsApi { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    public async CardReferenceResolution resolve_card_reference(
        string project_id, string reference
    ) throws Error {
        return yield ApiClientCardsEndpoints.resolve_card_reference(this, project_id, reference);
    }

    public async CardReferenceCandidatePage list_card_reference_candidates(
        string project_id, string reference, string match_kind, int offset
    ) throws Error {
        return yield ApiClientCardsEndpoints.list_card_reference_candidates(this, project_id, reference, match_kind, offset);
    }

    public async CardSummary get_card_metadata(string project_id, string card_id) throws Error {
        return yield ApiClientCardsEndpoints.get_card_metadata(this, project_id, card_id);
    }

    private IApiHttpTransport transport; // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    private string base_url;
    private string auth_token;
    public signal void request_failed(string diagnostic);
    // A change was refused because Git's lock files are in the way (ApiError.REPOSITORY_LOCKED).
    public signal void repository_locked(string project_id);

    public ApiClient(string base_url, string auth_token, IApiHttpTransport? transport = null) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        this.base_url = base_url;
        this.auth_token = auth_token;
        this.transport = transport ?? new SoupApiHttpTransport(); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    // Health
    public async void health_check() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientHealthEndpoints.health_check(this);
    }

    public async HealthInfo get_health_info() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientHealthEndpoints.get_health_info(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    // Projects
    public async Gee.ArrayList<Project> list_projects() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientProjectsEndpoints.list_projects(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async ProjectSyncState get_project_sync_status(string project_id) throws Error {
        return yield ApiClientProjectsEndpoints.get_project_sync_status(this, project_id);
    }

    public async string create_project(string name, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                       string privacy_mode = "encrypted_git") throws Error {
        return yield ApiClientProjectsEndpoints.create_project(this, name, privacy_mode); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async string generate_password() throws Error {
        return yield ApiClientProjectsEndpoints.generate_password(this);
    }

    public async ProjectRecoveryTokenExport export_project_recovery_token( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        string project_id,
        string pin,
        string purpose
    ) throws Error {
        return yield ApiClientProjectsEndpoints.export_project_recovery_token(this, project_id, pin, purpose); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void import_project_recovery_token( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        string project_id,
        string pin,
        string recovery_token
    ) throws Error {
        yield ApiClientProjectsEndpoints.import_project_recovery_token(this, project_id, pin, recovery_token); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async RecoveryTokenImportResult import_recovery_token( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        string pin,
        string recovery_token
    ) throws Error {
        return yield ApiClientProjectsEndpoints.import_recovery_token(this, pin, recovery_token); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<MissingProject> list_missing_projects(bool removed = false) throws Error {
        return yield ApiClientMissingProjectsEndpoints.list(this, removed);
    }

    public async void remove_missing_project(string project_id) throws Error {
        yield ApiClientMissingProjectsEndpoints.remove_from_list(this, project_id);
    }

    public async void open_missing_project(string project_id) throws Error {
        yield ApiClientMissingProjectsEndpoints.open(this, project_id);
    }

    public async HomeInvitationState start_home_invitation() throws Error {
        return yield ApiClientHomeInvitationEndpoints.start(this);
    }

    public async HomeInvitationState get_home_invitation(string invitation_id) throws Error {
        return yield ApiClientHomeInvitationEndpoints.get_state(this, invitation_id);
    }

    public async HomeInvitationState type_home_invitation_number(string invitation_id, string number) throws Error {
        return yield ApiClientHomeInvitationEndpoints.type_number(this, invitation_id, number);
    }

    public async HomeInvitationState cancel_home_invitation(string invitation_id) throws Error {
        return yield ApiClientHomeInvitationEndpoints.cancel(this, invitation_id);
    }

    public async Gee.ArrayList<HomeDevice> list_home_devices() throws Error {
        return yield ApiClientHomeDevicesEndpoints.request(this, "GET");
    }

    public async Gee.ArrayList<HomeDevice> remove_home_device(string device_id) throws Error {
        return yield ApiClientHomeDevicesEndpoints.request(this, "DELETE", device_id);
    }

    public async Gee.ArrayList<HomeDevice> restore_home_device(string device_id) throws Error {
        return yield ApiClientHomeDevicesEndpoints.request(this, "POST", device_id, "/restore");
    }

    public async void use_project_as_home(string project_id) throws Error {
        yield ApiClientMissingProjectsEndpoints.use_as_home(this, project_id);
    }

    public async void remove_project_from_device(string project_id) throws Error {
        yield ApiClientMissingProjectsEndpoints.remove(this, project_id);
    }

    public async bool get_card_titles_in_git_history(string project_id) throws Error {
        return yield ApiClientProjectSettingsEndpoints.get_card_titles(this, project_id);
    }

    public async bool set_card_titles_in_git_history(string project_id, bool included) throws Error {
        return yield ApiClientProjectSettingsEndpoints.set_card_titles(this, project_id, included);
    }

    // Sharing over GitHub
    public async GitHubAccountState get_github_account() throws Error {
        return yield ApiClientGitHubEndpoints.get_account(this);
    }

    public async void sign_out_of_github() throws Error {
        yield ApiClientGitHubEndpoints.sign_out(this);
    }

    public async GitHubSignInState start_github_sign_in() throws Error {
        return yield ApiClientGitHubEndpoints.start_sign_in(this);
    }

    public async GitHubSignInState get_github_sign_in(string attempt_id) throws Error {
        return yield ApiClientGitHubEndpoints.get_sign_in(this, attempt_id);
    }

    public async GitHubSignInState cancel_github_sign_in(string attempt_id) throws Error {
        return yield ApiClientGitHubEndpoints.cancel_sign_in(this, attempt_id);
    }

    public async GitHubProjectSharing get_github_sharing(string project_id) throws Error {
        return yield ApiClientGitHubEndpoints.get_sharing(this, project_id);
    }

    public async GitHubContributorList list_github_contributors(string project_id) throws Error {
        return yield ApiClientGitHubEndpoints.list_contributors(this, project_id);
    }

    public async GitHubInvitationResult invite_github_contributor(string project_id, string login) throws Error {
        return yield ApiClientGitHubEndpoints.invite(this, project_id, login);
    }

    public async GitHubSetupResult set_up_github_repository(string project_id) throws Error {
        return yield ApiClientGitHubEndpoints.set_up_repository(this, project_id);
    }

    public async string write_github_share_file(string project_id, string pin, int64 invitation_id) throws Error {
        return yield ApiClientGitHubEndpoints.write_share_file(this, project_id, pin, invitation_id);
    }

    public async string join_github_project(string project_id, string file) throws Error {
        return yield ApiClientGitHubEndpoints.join(this, project_id, file);
    }

    public async string cancel_github_invitation(string project_id, GitHubInvitation invitation) throws Error {
        return yield ApiClientGitHubEndpoints.cancel_invitation(this, project_id, invitation);
    }

    public async GitHubRemovalResult remove_github_contributor(string project_id, int64 account_id) throws Error {
        return yield ApiClientGitHubEndpoints.remove_contributor(this, project_id, account_id);
    }

    // Cards
    public async Gee.ArrayList<CardSummary> list_cards(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                       string view = "tree",
                                                       string? parent_card_id = null,
                                                       int limit = 0) throws Error {
        return yield ApiClientCardsEndpoints.list_cards(this, project_id, view, parent_card_id, limit); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardContextData get_card_context(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                  string? parent_card_id = null) throws Error {
        return yield ApiClientCardsEndpoints.get_card_context(this, project_id, parent_card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardDetail get_card(string project_id, string card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.get_card(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async HistoryAuthorEvidence history_author_evidence(
        string project_id, string name, string email, int64 authored_at
    ) throws Error {
        return yield ApiClientCardsEndpoints.history_author_evidence(this, project_id, name, email, authored_at);
    }

    public async CardHistoryPage list_card_history(string project_id,
                                                   string card_id,
                                                   int limit = 50,
                                                   string? cursor = null) throws Error {
        return yield ApiClientCardsEndpoints.list_card_history(
            this, project_id, card_id, limit, cursor
        );
    }

    public async AssignmentPermission preview_tags(string project_id, string[] cards, string[] tags,
                                             string runner_id, string model) throws Error {
        return yield preview_assignment(AssignmentKind.TAGS, project_id, cards, tags, null, runner_id, model);
    }

    public async AssignmentPermission preview_links(string project_id, string[] cards, string target_id,
                                                     string runner_id, string model) throws Error {
        return yield preview_assignment(AssignmentKind.LINKS, project_id, cards, {}, target_id, runner_id, model);
    }

    public async AssignmentPermission preview_summaries(string project_id, string[] cards, string parent_id,
                                                          string runner_id, string model) throws Error {
        return yield preview_assignment(AssignmentKind.SUMMARIES, project_id, cards, {}, parent_id, runner_id, model);
    }

    private static string assignment_path(AssignmentKind kind) {
        if (kind == AssignmentKind.SUMMARIES) return "/ai/summary-assignments";
        return kind == AssignmentKind.LINKS ? "/ai/link-assignments" : "/ai/tag-assignments";
    }

    private async AssignmentPermission preview_assignment(AssignmentKind kind, string project_id, string[] cards, string[] tags,
                                                          string? target_id, string runner_id, string model) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id").add_string_value(project_id);
        body.set_member_name("runner_id").add_string_value(runner_id);
        body.set_member_name("model").add_string_value(model);
        body.set_member_name("card_ids").begin_array();
        foreach (var id in cards) body.add_string_value(id);
        body.end_array();
        if (target_id != null) {
            body.set_member_name(kind == AssignmentKind.SUMMARIES ? "parent_id" : "target_id");
            body.add_string_value((!) target_id);
        } else {
            body.set_member_name("tags").begin_array();
            foreach (var tag in tags) body.add_string_value(tag);
            body.end_array();
        }
        body.end_object();
        // The caller's array may be temporary. Own the IDs across the request.
        string[] selected = cards;
        var root = yield request_json("POST", assignment_path(kind) + "/preview",
                                      json_string_from_builder(body), null);
        var grant = (!) ApiParsersCards.parse_assignment_permission(root, false, kind);
        if (grant.project_id != project_id || grant.runner_id != runner_id || grant.card_ids.length != selected.length ||
            (target_id != null && grant.target_id != target_id) || grant.status != "preview" || grant.confirmation == "")
            throw new ApiError.PROTOCOL("The assignment preview does not match the selection.");
        for (int i = 0; i < selected.length; i++)
            if (grant.card_ids[i] != selected[i]) throw new ApiError.PROTOCOL("Unexpected note in assignment.");
        return grant;
    }

    public async AssignmentPermission? assignment_permission() throws Error {
        var root = yield request_json("GET", "/ai/tag-assignments", null, null);
        var tags = ApiParsersCards.parse_assignment_permission(root, true);
        if (tags != null) return tags;
        root = yield request_json("GET", "/ai/link-assignments", null, null);
        var links = ApiParsersCards.parse_assignment_permission(root, true, AssignmentKind.LINKS);
        if (links != null) return links;
        root = yield request_json("GET", "/ai/summary-assignments", null, null);
        return ApiParsersCards.parse_assignment_permission(root, true, AssignmentKind.SUMMARIES);
    }

    public async AssignmentPermission run_assignment(AssignmentPermission grant) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("confirmation").add_string_value(grant.confirmation);
        body.end_object();
        var path = assignment_path(grant.kind) + "/%s/run".printf(Uri.escape_string(grant.assignment_id));
        var root = yield post_slow_json(path, json_string_from_builder(body), null);
        var result = (!) ApiParsersCards.parse_assignment_permission(root, false, grant.kind);
        if (result.status == "locked") repository_locked(grant.project_id);
        return result;
    }

    public async AssignmentPermission stop_assignment(AssignmentPermission grant, bool revoke) throws Error {
        var path = assignment_path(grant.kind) + "/%s/stop".printf(Uri.escape_string(grant.assignment_id));
        var root = yield request_json("POST", path, revoke ? "{\"revoke\":true}" : "{\"revoke\":false}", null);
        return (!) ApiParsersCards.parse_assignment_permission(root, false, grant.kind);
    }

    public async AssignmentUndo undo_assignment(string project_id, string assignment_id,
                                                 string[] saves, string preview, string[] trash) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id").add_string_value(project_id);
        body.set_member_name("action").add_string_value(preview == "" ? "preview" : "undo");
        body.set_member_name("preview").add_string_value(preview);
        body.set_member_name("saves").begin_array();
        foreach (var oid in saves) body.add_string_value(oid);
        body.end_array();
        body.set_member_name("trash").begin_array();
        foreach (var oid in trash) body.add_string_value(oid);
        body.end_array();
        body.end_object();
        var root = yield request_json("POST", "/ai/assignments/%s/undo".printf(Uri.escape_string(assignment_id)),
                                      json_string_from_builder(body), null, project_id);
        var result = ApiParsersCards.parse_assignment_undo(root);
        foreach (var step in result.changes) {
            if (step.status == "locked") repository_locked(project_id);
        }
        return result;
    }

    public async AssignmentPage list_assignments(string project_id, string cursor = "") throws Error {
        var query = new HashTable<string, string>(str_hash, str_equal);
        query.insert("project_id", project_id);
        if (cursor != "") query.insert("cursor", cursor);
        var root = yield request_json("GET", "/ai/assignments", null, query);
        return ApiParsersCards.parse_assignment_page(root);
    }

    public async ProjectHistoryPage list_project_history(string project_id,
                                                          int limit = 50,
                                                          string? cursor = null,
                                                          string? kind = null) throws Error {
        return yield ApiClientCardsEndpoints.list_project_history(this, project_id, limit, cursor, kind);
    }

    public async ConflictComparison compare_conflict_copy(string project_id, string copy_id) throws Error {
        return yield ApiClientGitEndpoints.compare_conflict_copy(this, project_id, copy_id);
    }

    public async ConflictResolutionResult resolve_conflict_copy(string project_id, string copy_id, string review_token,
                                                               string title, string content) throws Error {
        return yield ApiClientGitEndpoints.resolve_conflict_copy(this, project_id, copy_id, review_token, title, content);
    }

    public async void trash_conflict_copy(string project_id, string copy_id, string cleanup_token,
                                          ConflictCarryOver? carry_over) throws Error {
        yield ApiClientGitEndpoints.trash_conflict_copy(this, project_id, copy_id, cleanup_token, carry_over);
    }

    public async CardDetail separate_conflict_copy(string project_id, string copy_id, string review_token,
                                                   string title) throws Error {
        return yield ApiClientGitEndpoints.separate_conflict_copy(this, project_id, copy_id, review_token, title);
    }

    public async CardHistoryComparison compare_card_history(string project_id,
                                                            string card_id,
                                                            string? from_oid,
                                                            string to_oid,
                                                            string mode = "since") throws Error {
        return yield ApiClientCardsEndpoints.compare_card_history(
            this, project_id, card_id, from_oid, to_oid, mode
        );
    }

    public async bool restore_card_history(string project_id, string card_id, string oid) throws Error {
        return yield ApiClientCardsEndpoints.restore_card_history(this, project_id, card_id, oid);
    }

    public async ProjectCalendar get_project_calendar(string project_id,
                                                      int64 from_epoch,
                                                      int64 to_epoch) throws Error {
        return yield ApiClientCardsEndpoints.get_project_calendar(
            this, project_id, from_epoch, to_epoch
        );
    }

    public async Gee.ArrayList<Milestone> list_card_milestones(string project_id,
                                                               string card_id) throws Error {
        return yield ApiClientCardsEndpoints.list_card_milestones(this, project_id, card_id);
    }

    public async Milestone add_card_milestone(string project_id,
                                              string card_id,
                                              int64 start_at,
                                              int64? end_at,
                                              bool all_day,
                                              string? kind,
                                              string? description) throws Error {
        return yield ApiClientCardsEndpoints.add_card_milestone(
            this, project_id, card_id, start_at, end_at, all_day, kind, description
        );
    }

    public async Milestone update_card_milestone(Milestone milestone,
                                                 int64 start_at,
                                                 int64? end_at,
                                                 bool all_day,
                                                 string? kind,
                                                 string? description) throws Error {
        return yield ApiClientCardsEndpoints.update_card_milestone(
            this, milestone, start_at, end_at, all_day, kind, description
        );
    }

    public async void remove_card_milestone(string project_id,
                                            string card_id,
                                            string milestone_id) throws Error {
        yield ApiClientCardsEndpoints.remove_card_milestone(this, project_id, card_id, milestone_id);
    }

    public async Gee.ArrayList<TagCount> list_project_tags(string project_id) throws Error {
        return yield ApiClientCardsEndpoints.list_project_tags(this, project_id);
    }

    public async Gee.ArrayList<CardSummary> list_cards_with_tag(string project_id,
                                                                string tag) throws Error {
        return yield ApiClientCardsEndpoints.list_cards_with_tag(this, project_id, tag);
    }

    public async string create_card(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                    string title,
                                    string content,
                                    string? parent_card_id = null,
                                    bool written_by_ai = false) throws Error {
        return yield ApiClientCardsEndpoints.create_card(this, project_id, title, content, parent_card_id, written_by_ai); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardDetail update_card(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                        string card_id,
                                        string? title,
                                        string content,
                                        int64 updated_at,
                                        string base_revision) throws Error {
        return yield ApiClientCardsEndpoints.update_card(this, project_id, card_id, title, content, updated_at, base_revision); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async KeptCardVersions keep_both_card_versions(string project_id,
                                                          string card_id,
                                                          string replaced_revision,
                                                          string? title,
                                                          string content) throws Error {
        return yield ApiClientCardsEndpoints.keep_both_card_versions(
            this, project_id, card_id, replaced_revision, title, content);
    }

    public async CardsMoved move_card_to_project(string project_id,
                                                 string card_id,
                                                 string target_project_id) throws Error {
        return yield ApiClientCardsEndpoints.move_card_to_project(this, project_id, card_id, target_project_id);
    }

    public async string? merge_text(string base_text, string mine, string theirs) throws Error {
        return yield ApiClientCardsEndpoints.merge_text(this, base_text, mine, theirs);
    }

    public async void update_card_position(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                           string card_id,
                                           string? parent_card_id,
                                           double sort_key,
                                           int64 updated_at) throws Error {
        yield ApiClientCardsEndpoints.update_card_position( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            this, project_id, card_id, parent_card_id, sort_key, updated_at
        );
    }

    public async int count_card_children(string project_id, string card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.count_card_children(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void delete_card(string project_id, string card_id, bool trash_subtree = false) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientCardsEndpoints.delete_card(this, project_id, card_id, trash_subtree); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardMoveResult move_card(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                          string card_id,
                                          string intent,
                                          string? target_card_id = null,
                                          string? parent_card_id = null) throws Error {
        return yield ApiClientCardsEndpoints.move_card( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            this, project_id, card_id, intent, target_card_id, parent_card_id
        );
    }

    public async Gee.ArrayList<LinkKindLabels> list_link_kinds() throws Error {
        return yield ApiClientCardsEndpoints.list_link_kinds(this);
    }

    public async Gee.ArrayList<CardLink> list_card_links(string project_id, string card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.list_card_links(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<CardLink> list_card_backlinks(string project_id, string card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.list_card_backlinks(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardLink create_card_link(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                           string from_card_id,
                                           string to_card_id,
                                           string kind = "ref",
                                           string? label = null,
                                           string to_type = "card") throws Error {
        return yield ApiClientCardsEndpoints.create_card_link( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            this, project_id, from_card_id, to_card_id, kind, label, to_type
        );
    }

    public async void delete_card_link(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                       string from_card_id,
                                       string to_card_id,
                                       string kind,
                                       string to_type = "card",
                                       string? target_project_id = null) throws Error {
        yield ApiClientCardsEndpoints.delete_card_link( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            this, project_id, from_card_id, to_card_id, kind, to_type, target_project_id
        );
    }

    // Resources
    public async ProjectResource get_pdf_search_resource(string project_id, string resource_id) throws Error {
        return yield ApiClientResourcesEndpoints.get_resource(this, project_id, resource_id);
    }

    public async void load_pdf_search_references(string project_id, ProjectResource resource) throws Error {
        yield ApiClientResourcesEndpoints.load_resource_card_references(this, project_id, resource);
    }

    public async Gee.ArrayList<ProjectResource> list_resources(string project_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientResourcesEndpoints.list_resources(this, project_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async string create_resource(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                        string kind,
                                        string uri,
                                        string label,
                                        string? desc = null,
                                        Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        return yield ApiClientResourcesEndpoints.create_resource(this, project_id, kind, uri, label, desc, extra_metadata); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void update_resource(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                      string resource_id,
                                      string? kind,
                                      string? uri,
                                      string? label,
                                      string? desc,
                                      int64? updated_at,
                                      Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error {
        yield ApiClientResourcesEndpoints.update_resource( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            this, project_id, resource_id, kind, uri, label, desc, updated_at, extra_metadata
        );
    }

    public async void delete_resource(string project_id, string resource_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientResourcesEndpoints.delete_resource(this, project_id, resource_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async StorageLocationList list_storage_locations(string project_id) throws Error {
        return yield ApiClientResourcesEndpoints.list_storage_locations(this, project_id);
    }

    public async string create_storage_location(string project_id,
                                                string name,
                                                string provider,
                                                Gee.HashMap<string, string> configuration) throws Error {
        return yield ApiClientResourcesEndpoints.create_storage_location(
            this, project_id, name, provider, configuration
        );
    }

    public async void bind_storage_location(string location_id,
                                            Gee.HashMap<string, string> values,
                                            string preview) throws Error {
        yield ApiClientResourcesEndpoints.bind_storage_location(this, location_id, values, preview);
    }

    public async void prefer_storage_location(string project_id, string location_id) throws Error {
        yield ApiClientResourcesEndpoints.prefer_storage_location(this, project_id, location_id);
    }

    public async void test_storage_location(string location_id) throws Error {
        yield ApiClientResourcesEndpoints.test_storage_location(this, location_id);
    }

    public async void delete_storage_location(string location_id) throws Error {
        yield ApiClientResourcesEndpoints.delete_storage_location(this, location_id);
    }

    public async string start_google_drive_oauth(string location_id) throws Error {
        return yield ApiClientResourcesEndpoints.start_google_drive_oauth(this, location_id);
    }

    public async AssetImportJob start_asset_import(string project_id,
                                                   string card_id,
                                                   string location_id,
                                                   string source_path) throws Error {
        return yield ApiClientResourcesEndpoints.start_asset_import(
            this, project_id, card_id, location_id, source_path
        );
    }

    public async AssetImportJob get_asset_import_job(string job_id) throws Error {
        return yield ApiClientResourcesEndpoints.get_asset_import_job(this, job_id);
    }

    public async void download_asset(string resource_id,
                                     string asset_id,
                                     string destination_path) throws Error {
        yield download_to_file(
            "/resources/%s/assets/%s/content".printf(
                Uri.escape_string(resource_id), Uri.escape_string(asset_id)
            ),
            destination_path
        );
    }

    // Trash
    public async Gee.ArrayList<TrashItem> list_trash_items(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                           string type = "all") throws Error {
        return yield ApiClientTrashEndpoints.list_trash_items(this, project_id, type); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void empty_trash(string project_id, string type = "all") throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientTrashEndpoints.empty_trash(this, project_id, type); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void restore_trash_item(string project_id, string item_type, string item_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientTrashEndpoints.restore_trash_item(this, project_id, item_type, item_id);
    }

    public async void hard_delete_trash_item(string item_type, string item_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientTrashEndpoints.hard_delete_trash_item(this, item_type, item_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    // Search
    public async CardSuggestions suggest_card_connections(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                         string card_id,
                                                         string? language,
                                                         int limit = 10) throws Error {
        return yield ApiClientSearchEndpoints.suggest_card_connections(this, project_id, card_id, language, limit); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardDetail add_card_tag(string project_id, string card_id, string tag) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.change_card_tag(this, "PUT", project_id, card_id, tag); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async CardDetail remove_card_tag(string project_id, string card_id, string tag) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.change_card_tag(this, "DELETE", project_id, card_id, tag); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void link_card_if_absent(string project_id, string from_card_id, string to_card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientCardsEndpoints.create_card_link(this, project_id, from_card_id, to_card_id, "ref", null, "card", true); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<string> card_path_titles(string project_id, string card_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientCardsEndpoints.card_path_titles(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<SearchCardResult> search_cards(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                              string query_text,
                                                              int limit = 30) throws Error {
        return yield ApiClientSearchEndpoints.search_cards(this, project_id, query_text, limit); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    // AI
    public async AiCapabilitiesInfo get_ai_capabilities(string? runner_id = null) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.get_ai_capabilities(this, runner_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async AiStatusInfo get_ai_status() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.get_ai_status(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async string start_ai_runner_pull(string model_tag,
                                             string? runner_id = null) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.start_ai_runner_pull(this, model_tag, runner_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<AiRunnerInfo> list_ai_runners() throws Error {
        return yield ApiClientAiEndpoints.list_ai_runners(this);
    }

    public async AiRunnerInfo create_ai_runner(string name,
                                               string base_url,
                                               bool enabled = true) throws Error {
        return yield ApiClientAiEndpoints.create_ai_runner(this, name, base_url, enabled);
    }

    public async AiRunnerInfo update_ai_runner(string runner_id,
                                               string? name = null,
                                               string? base_url = null,
                                               bool? enabled = null) throws Error {
        return yield ApiClientAiEndpoints.update_ai_runner(this, runner_id, name, base_url, enabled);
    }

    public async void retry_ai_runner(string runner_id) throws Error {
        yield request_json("POST", "/ai/runners/" + Uri.escape_string(runner_id, null, false) + "/retry", null, null);
    }

    public async void delete_ai_runner(string runner_id) throws Error {
        yield ApiClientAiEndpoints.delete_ai_runner(this, runner_id);
    }

    public async Gee.ArrayList<AiThreadSummary> list_ai_threads(string project_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_threads(this, project_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<AiMessage> list_ai_messages(string project_id, string thread_id) throws Error {
        return yield ApiClientAiEndpoints.list_ai_messages(this, project_id, thread_id);
    }

    public async string create_ai_thread(string project_id, string title) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.create_ai_thread(this, project_id, title); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<AiCatalogProvider> list_ai_provider_catalog() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_provider_catalog(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<AiRuntimeProvider> list_ai_runtime_providers() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_runtime_providers(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async AiLocalModelConfigInfo get_ai_local_model_config() throws Error {
        return yield ApiClientAiEndpoints.get_ai_local_model_config(this);
    }

    public async AiLocalModelConfigInfo set_ai_local_model_config(string? fast_model,
                                                                  string? strong_model,
                                                                  string? deep_model) throws Error {
        return yield ApiClientAiEndpoints.set_ai_local_model_config(
            this,
            fast_model,
            strong_model,
            deep_model
        );
    }

    public async Gee.ArrayList<AiProviderAccount> list_provider_accounts(string provider) throws Error {
        return yield ApiClientAiEndpoints.list_provider_accounts(this, provider);
    }

    public async AiProviderSignIn start_provider_sign_in(string provider, string? account,
                                                         string? mode) throws Error {
        return yield ApiClientAiEndpoints.start_provider_sign_in(this, provider, account, mode);
    }

    public async AiProviderSignIn get_provider_sign_in(string provider, string attempt) throws Error {
        return yield ApiClientAiEndpoints.get_provider_sign_in(this, provider, attempt);
    }

    public async AiProviderSignIn cancel_provider_sign_in(string provider, string attempt) throws Error {
        return yield ApiClientAiEndpoints.cancel_provider_sign_in(this, provider, attempt);
    }

    public async Gee.ArrayList<AiProviderAccount> select_provider_account(string provider,
                                                                          string account) throws Error {
        return yield ApiClientAiEndpoints.select_provider_account(this, provider, account);
    }

    public async AiProviderDisconnect disconnect_provider_account(string provider, string account) throws Error {
        return yield ApiClientAiEndpoints.disconnect_provider_account(this, provider, account);
    }

    public async Gee.ArrayList<string> list_provider_plan_models(string provider) throws Error {
        return yield ApiClientAiEndpoints.list_provider_plan_models(this, provider);
    }

    public async Gee.ArrayList<AiProviderCredentialState> list_ai_provider_credentials() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_provider_credentials(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async AiCloudAccess get_ai_cloud_access() throws Error {
        return parse_cloud_access(yield request_json("GET", "/ai/project-access", null, null));
    }

    public async AiCloudAccess set_ai_cloud_access(string? project_id, bool? allowed) throws Error {
        var body = new Json.Builder();
        body.begin_object();
        body.set_member_name("project_id");
        if (project_id == null) body.add_null_value();
        else body.add_string_value((!) project_id);
        body.set_member_name("cloud_allowed");
        if (allowed == null) body.add_null_value();
        else body.add_boolean_value((!) allowed);
        body.end_object();
        return parse_cloud_access(
            yield request_json("PUT", "/ai/project-access", json_string_from_builder(body), null)
        );
    }

    // Nothing is guessed here, as a wrong answer could send cards to a company.
    private static AiCloudAccess parse_cloud_access(Json.Object root) throws Error {
        var data = root.get_member("data");
        if (data == null || ((!) data).get_node_type() != Json.NodeType.OBJECT)
            throw new ApiError.PROTOCOL("Missing cloud AI access.");
        var values = ((!) data).get_object();
        var projects = new Gee.HashMap<string, bool>();
        var listed = values.get_member("projects");
        if (!has_bool(values, "cloud_allowed") || listed == null ||
            ((!) listed).get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PROTOCOL("Invalid cloud AI access.");
        foreach (var item in ((!) listed).get_array().get_elements()) {
            var own = item.get_node_type() == Json.NodeType.OBJECT ? item.get_object() : null;
            if (own == null || !((!) own).has_member("project_id") || !has_bool((!) own, "cloud_allowed"))
                throw new ApiError.PROTOCOL("Invalid cloud AI access of a project.");
            projects[((!) own).get_string_member("project_id")] = ((!) own).get_boolean_member("cloud_allowed");
        }
        return new AiCloudAccess(values.get_boolean_member("cloud_allowed"), projects);
    }

    private static bool has_bool(Json.Object object, string name) {
        var value = object.get_member(name);
        return value != null && ((!) value).get_value_type() == typeof(bool);
    }

    public async Gee.ArrayList<AiProviderSettingState> list_ai_provider_settings() throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_provider_settings(this); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void upsert_ai_provider_credential(string provider, string api_key) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientAiEndpoints.upsert_ai_provider_credential(this, provider, api_key); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void delete_ai_provider_credential(string provider) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientAiEndpoints.delete_ai_provider_credential(this, provider); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void set_ai_provider_enabled(string provider, bool enabled) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientAiEndpoints.set_ai_provider_enabled(this, provider, enabled); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async Gee.ArrayList<AiNudge> list_ai_nudges(string project_id,
                                                       string? card_id = null) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return yield ApiClientAiEndpoints.list_ai_nudges(this, project_id, card_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void dismiss_ai_nudge(string nudge_id) throws Error { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        yield ApiClientAiEndpoints.dismiss_ai_nudge(this, nudge_id); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async NudgeEvaluationResult evaluate_nudge_candidate(string kind,
                                                                string project_id,
                                                                string? card_id,
                                                                int64 created_at,
                                                                Json.Object facts,
                                                                string? basis_fingerprint = null,
                                                                string? basis_commit = null) throws Error {
        return yield ApiClientAiEndpoints.evaluate_nudge_candidate(
            this,
            kind,
            project_id,
            card_id,
            created_at,
            facts,
            basis_fingerprint,
            basis_commit
        );
    }

    public async void run_ai_stream(string prompt, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                    string? project_id,
                                    string? thread_id,
                                    string? context_card_id,
                                    string? context_card_title,
                                    string? context_card_body,
                                    AiRunEventHandler on_event,
                                    string? runner_id = null,
                                    string? model = null,
                                    bool draft_cards = false,
                                    string? edit_revision = null,
                                    string? connections_revision = null,
                                    string? plan_revision = null) throws Error {
        yield ApiClientAiStream.run(
            transport,
            base_url,
            auth_token,
            prompt,
            project_id,
            thread_id,
            context_card_id,
            context_card_title,
            context_card_body,
            on_event,
            runner_id,
            model,
            draft_cards,
            edit_revision,
            connections_revision,
            plan_revision
        );
    }

    public async Json.Array decide_ai_cards(string run_id, string body) throws Error {
        return yield send_card_decision(run_id, "cards", body);
    }

    public async Json.Array decide_ai_plan(string run_id, string body) throws Error {
        return yield send_card_decision(run_id, "plan", body);
    }

    public async Json.Array decide_ai_connections(string run_id, string body) throws Error {
        return yield send_card_decision(run_id, "connections", body);
    }

    public async Json.Array decide_ai_edit(string run_id, string body) throws Error {
        return yield send_card_decision(run_id, "edit", body);
    }

    private async Json.Array send_card_decision(string run_id, string operation, string body) throws Error {
        var path = "/ai/runs/%s/%s".printf(Uri.escape_string(run_id), operation);
        var result = yield request_json("POST", path, body, null);
        var data = result.get_member("data");
        if (data == null || data.get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PROTOCOL("Missing results for the reviewed cards.");
        return data.get_array();
    }

    public async void set_project_git_remote(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                             string? git_remote_url) throws Error {
        yield ApiClientGitEndpoints.set_project_git_remote(this, project_id, git_remote_url); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async GitTestRemoteResult test_project_git_remote(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                             string? remote_url = null) throws Error {
        return yield ApiClientGitEndpoints.test_project_git_remote(this, project_id, remote_url); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async void clear_git_locks(string project_id) throws Error {
        yield ApiClientGitEndpoints.clear_git_locks(this, project_id);
    }

    public async GitSyncResult sync_project_git(string project_id,
                                                        string branch = "") throws Error {
        return yield ApiClientGitEndpoints.sync_project_git(this, project_id, branch);
    }

    public async GitPushResult push_project_git(string project_id, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                string branch = "",
                                                bool set_upstream = true) throws Error {
        return yield ApiClientGitEndpoints.push_project_git(this, project_id, branch, set_upstream); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    public async PdfExtractionText? read_pdf_text(string project_id, ResourceAsset asset,
                                                  string? extraction_id = null) throws Error {
        return yield ApiClientResourcesEndpoints.read_pdf_text(this, project_id, asset, extraction_id);
    }

    public async PdfOcrPreview preview_pdf_ocr(string project_id, ResourceAsset asset,
                                              string? extraction_id, string language) throws Error {
        return yield ApiClientResourcesEndpoints.preview_pdf_ocr(this, project_id, asset, extraction_id, language);
    }

    public async PdfExtractionText save_pdf_ocr(string project_id, ResourceAsset asset,
                                                PdfOcrPreview preview) throws Error {
        return yield ApiClientResourcesEndpoints.save_pdf_ocr(this, project_id, asset, preview);
    }

    public async void discard_pdf_ocr(string project_id, string preview_id) throws Error {
        yield ApiClientResourcesEndpoints.discard_pdf_ocr(this, project_id, preview_id);
    }

    public async PdfTranslationJob start_pdf_translation(string project_id, string extraction_id,
                                                         string? source_language) throws Error {
        return yield ApiClientResourcesEndpoints.start_pdf_translation(this, project_id, extraction_id, source_language);
    }

    public async PdfTranslationJob get_pdf_translation_job(string project_id, string extraction_id,
                                                           string job_id) throws Error {
        return yield ApiClientResourcesEndpoints.get_pdf_translation_job(this, project_id, extraction_id, job_id);
    }

    public async void discard_pdf_translation(string project_id, string job_id) throws Error {
        yield ApiClientResourcesEndpoints.discard_pdf_translation(this, project_id, job_id);
    }

    public async PdfTranslation save_pdf_translation(string project_id, string extraction_id,
                                                    PdfTranslation preview) throws Error {
        return yield ApiClientResourcesEndpoints.save_pdf_translation(this, project_id, extraction_id, preview);
    }

    public async Gee.ArrayList<SavedPdfTranslation> list_pdf_translations(string project_id, string extraction_id) throws Error {
        return yield ApiClientResourcesEndpoints.list_pdf_translations(this, project_id, extraction_id);
    }

    public async Gee.ArrayList<SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language
    ) throws Error {
        return yield ApiClientResourcesEndpoints.list_pdf_translations(this, project_id, extraction_id, language);
    }

    public async TranslationGpuSettings get_translation_gpu_settings() throws Error {
        return yield read_translation_gpu_settings("GET", null);
    }

    public async TranslationGpuSettings set_translation_gpu_enabled(bool enabled) throws Error {
        var object = new Json.Object();
        object.set_boolean_member("enabled", enabled);
        var body = new Json.Node(Json.NodeType.OBJECT);
        body.set_object(object);
        return yield read_translation_gpu_settings("PUT", Json.to_string(body, false));
    }

    private async TranslationGpuSettings read_translation_gpu_settings(string method, string? body) throws Error {
        var root = yield request_json_unwrapped(method, "/translation/gpu", body, null);
        unowned var enabled = root.get_member("enabled");
        unowned var available = root.get_member("available");
        if (enabled == null || available == null ||
            enabled.get_value_type() != typeof(bool) || available.get_value_type() != typeof(bool))
            throw new ApiError.PARSE("Holder received an unreadable GPU translation preference.");
        return new TranslationGpuSettings(enabled.get_boolean(), available.get_boolean());
    }

    public async PrimaryTranslationSettings get_primary_translation_settings() throws Error {
        var root = yield request_json_unwrapped("GET", "/translation/primary-language", null, null);
        return parse_primary_translation_settings(root);
    }

    public async Gee.Map<string, string> list_attachment_titles(string project_id,
                                                               string card_id) throws Error {
        return yield ApiClientResourcesEndpoints.list_attachment_titles(this, project_id, card_id);
    }

    public async PrimaryTranslationSettings set_primary_translation_language(string language) throws Error {
        return yield write_primary_translation_language(language, false);
    }

    public async void seed_primary_translation_language(owned string[] locales) {
        try {
            var settings = yield get_primary_translation_settings();
            var candidate = primary_language_from_locales(locales, settings.supported_languages);
            if (candidate != null) yield write_primary_translation_language(candidate, true);
        } catch (Error error) {
            debug("Could not seed the Primary language: %s", error.message);
        }
    }

    private async PrimaryTranslationSettings write_primary_translation_language(
        string language, bool seed_if_unset
    ) throws Error {
        var object = new Json.Object();
        object.set_string_member("language", language);
        if (seed_if_unset) object.set_boolean_member("seed_if_unset", true);
        var body = new Json.Node(Json.NodeType.OBJECT);
        body.set_object(object);
        var root = yield request_json_unwrapped("PUT", "/translation/primary-language", Json.to_string(body, false), null);
        return parse_primary_translation_settings(root);
    }

    public async AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id
    ) throws Error {
        var path = "/projects/%s/extractions/%s/translation-needs".printf(
            Uri.escape_string(project_id), Uri.escape_string(extraction_id));
        var root = yield request_json("GET", path, null, null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) throw new ApiError.PARSE("Holder received unreadable translation requirements.");
        return new AutomaticPdfTranslationNeeds(translation_strings(data, "missing_packs"),
                                               translation_strings(data, "unsupported_languages"));
    }

    private static PrimaryTranslationSettings parse_primary_translation_settings(Json.Object root) throws Error {
        var language = root.get_string_member_with_default("language", "");
        var supported = translation_strings(root, "supported_languages");
        if (language == "" || !(language in supported))
            throw new ApiError.PARSE("Holder received an unreadable Primary language setting.");
        Gee.HashMap<string, string>? own = null;
        if (root.has_member("project_languages")) {
            own = new Gee.HashMap<string, string>();
            var projects = root.get_array_member("project_languages");
            for (uint i = 0; projects != null && i < projects.get_length(); i++) {
                var item = projects.get_object_element(i);
                ((!) own)[item.get_string_member("project_id")] = item.get_string_member("language");
            }
        }
        return new PrimaryTranslationSettings(language, supported, own);
    }

    public async PrimaryTranslationSettings set_project_translation_language(string project_id,
                                                                             string? language) throws Error {
        var object = new Json.Object();
        if (language == null) object.set_null_member("language");
        else object.set_string_member("language", (!) language);
        var body = new Json.Node(Json.NodeType.OBJECT);
        body.set_object(object);
        var root = yield request_json("PUT", "/projects/%s/translation-language".printf(Uri.escape_string(project_id)),
                                      Json.to_string(body, false), null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null) throw new ApiError.PARSE("Holder received an unreadable Primary language setting.");
        return parse_primary_translation_settings((!) data);
    }

    private static string[] translation_strings(Json.Object object, string field) throws Error {
        var list = object.get_member(field);
        if (list == null || list.get_node_type() != Json.NodeType.ARRAY)
            throw new ApiError.PARSE("Holder received an unreadable translation language list.");
        var values = new Gee.ArrayList<string>();
        foreach (unowned var item in list.get_array().get_elements()) {
            if (item.get_value_type() != typeof(string))
                throw new ApiError.PARSE("Holder received an invalid translation language.");
            values.add(item.get_string());
        }
        return values.to_array();
    }

    public async PdfTranslation read_pdf_translation(string project_id, string extraction_id,
                                                     string resource_id) throws Error {
        return yield ApiClientResourcesEndpoints.read_pdf_translation(this, project_id, extraction_id, resource_id);
    }

    public async Gee.ArrayList<SearchPdfResult> search_pdf_pages(string project_id, string query_text) throws Error {
        return yield ApiClientSearchEndpoints.search_pdf_pages(this, project_id, query_text);
    }

    public async Gee.ArrayList<LanguagePackState> list_language_packs(LanguagePackKind kind) throws Error {
        var path = kind == LanguagePackKind.OCR ? "/ocr-packs" : "/translation-packs";
        var root = yield request_json("GET", path, null, null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        var list = data == null ? null : data.get_member("packs");
        if (list == null || list.get_node_type() != Json.NodeType.ARRAY) {
            throw new ApiError.PARSE("Holder received an unreadable language catalog.");
        }
        var result = new Gee.ArrayList<LanguagePackState>();
        var packs = list.get_array();
        for (uint i = 0; i < packs.get_length(); i++) {
            var item = packs.get_element(i);
            if (item.get_node_type() != Json.NodeType.OBJECT) {
                throw new ApiError.PARSE("Holder received an unreadable language entry.");
            }
            result.add(parse_language_pack(kind, item.get_object()));
        }
        return result;
    }

    public async LanguagePackState install_language_pack(LanguagePackKind kind, string id) throws Error {
        var path = kind == LanguagePackKind.OCR ? "/ocr-packs" : "/translation-packs";
        var root = yield request_json("POST", "%s/%s/install".printf(path, Uri.escape_string(id)), null, null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        if (data == null || data.get_string_member_with_default("pack_id", "") != id) {
            throw new ApiError.PARSE("Holder received an unexpected language entry.");
        }
        return parse_language_pack(kind, data);
    }

    private static LanguagePackState parse_language_pack(LanguagePackKind kind, Json.Object data) throws Error {
        var id = data.get_string_member_with_default("pack_id", "");
        var source = data.get_string_member_with_default("source_language", "");
        var name = data.get_string_member_with_default("source_name", "");
        var target = data.get_string_member_with_default("target_language", "");
        if (id == "" || (kind == LanguagePackKind.TRANSLATION && (source == "" || name == "" || target == ""))) {
            throw new ApiError.PARSE("Holder received an incomplete language entry.");
        }
        var status = data.get_string_member_with_default("status", "");
        var bytes = data.get_int_member_with_default("download_bytes", 0);
        if (bytes <= 0 || !(status == "available" || status == "installing"
                           || status == "installed" || status == "failed")) {
            throw new ApiError.PARSE("Holder received an unreadable language entry.");
        }
        return new LanguagePackState(id, status, bytes, data.get_int_member_with_default("received_bytes", 0),
                                     ApiParsersCommon.nullable_string_member_or_null(data, "error"),
                                     source, name, target);
    }

    public async ScriptPythonState script_python(ScriptPythonRequest request) throws Error {
        var method = "GET";
        var path = "/scripts/python";
        if (request == ScriptPythonRequest.INSTALL || request == ScriptPythonRequest.CANCEL) {
            method = "POST";
            path += request == ScriptPythonRequest.INSTALL ? "/install" : "/cancel";
        } else if (request == ScriptPythonRequest.REMOVE) {
            method = "DELETE";
        }
        var root = yield request_json(method, path, null, null);
        var data = ApiParsersCommon.object_member_or_null(root, "data");
        var status = data == null ? "" : data.get_string_member_with_default("status", "");
        var bytes = data == null ? 0 : data.get_int_member_with_default("download_bytes", 0);
        if (data == null || status == "" || (bytes <= 0 && status != "unsupported")) {
            throw new ApiError.PARSE("Holder received an unreadable answer about Python.");
        }
        return new ScriptPythonState(status, data.get_string_member_with_default("version", ""), bytes,
                                     data.get_int_member_with_default("received_bytes", 0),
                                     ApiParsersCommon.nullable_string_member_or_null(data, "error"));
    }

    public async Gee.ArrayList<ScriptSummary> list_scripts(string project_id) throws Error {
        return yield ApiClientScriptsEndpoints.list(this, project_id);
    }

    public async ScriptDetails get_script(string project_id, string card_id) throws Error {
        return yield ApiClientScriptsEndpoints.details(this, "GET", project_id, card_id, "", null);
    }

    public async ScriptDetails allow_script(string project_id, string card_id, string code) throws Error {
        return yield ApiClientScriptsEndpoints.details(this, "PUT", project_id, card_id, "/permission", code);
    }

    public async ScriptDetails forbid_script(string project_id, string card_id) throws Error {
        return yield ApiClientScriptsEndpoints.details(this, "DELETE", project_id, card_id, "/permission", null);
    }

    public async ScriptRun run_script(string project_id, string card_id) throws Error {
        return yield ApiClientScriptsEndpoints.run(this, project_id, card_id);
    }

    public async ScriptRunDetails get_script_run(string run_id) throws Error {
        return yield ApiClientScriptsEndpoints.run_details(this, "GET", run_id, "");
    }

    public async ScriptRunDetails stop_script_run(string run_id) throws Error {
        return yield ApiClientScriptsEndpoints.run_details(this, "POST", run_id, "/stop");
    }

    public async string create_script(string project_id, string title, string content) throws Error {
        return yield ApiClientScriptsEndpoints.create(this, project_id, title, content);
    }

    public async CardDetail read_script_card(string project_id, string card_id) throws Error {
        return yield get_card(project_id, card_id);
    }

    public async CardDetail save_script_card(CardDetail card, string title, string content) throws Error {
        return yield update_card(card.project_id, card.card_id, title, content, card.updated_at, card.revision);
    }

    public async void trash_script(string project_id, string card_id) throws Error {
        yield delete_card(project_id, card_id);
    }

    // Transport internals
    internal async Json.Object request_json(string method, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                            string path,
                                            string? request_body,
                                            HashTable<string, string>? query,
                                            string? lock_project_id = null) throws Error {
        try {
            return yield ApiClientTransport.request_json( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                transport,
                base_url,
                auth_token,
                method,
                path,
                request_body,
                query,
                (line) => { request_failed(line); }
            );
        } catch (ApiError.REPOSITORY_LOCKED e) {
            // Assistant requests may identify the project only in the body or via a message ID.
            // Use the project captured by the caller, even if the selection has changed since.
            var parts = path.split("/");
            string? project_id = lock_project_id ?? (query == null ? null : query.lookup("project_id"));
            if (parts.length > 2 && parts[1] == "projects") {
                project_id = Uri.unescape_string(parts[2]) ?? parts[2];
            }
            if (project_id != null && !path.has_suffix("/git/clear-locks")) repository_locked(project_id);
            throw e;
        }
    }

    internal async Json.Object post_slow_json(string path, string? request_body,
                                              HashTable<string, string>? query) throws Error {
        return yield ApiClientTransport.post_slow_json(
            transport, base_url, auth_token, path, request_body, query, (line) => { request_failed(line); }
        );
    }

    // For work that can take any time, such as copying large files.
    internal async Json.Object request_json_without_limit(string method, string path, string request_body) throws Error {
        return yield ApiClientTransport.request_json_without_limit(
            transport, base_url, auth_token, method, path, request_body, (line) => { request_failed(line); });
    }

    internal async Json.Object request_json_unwrapped(string method, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                      string path,
                                                      string? request_body,
                                                      HashTable<string, string>? query) throws Error {
        return yield ApiClientTransport.request_json_unwrapped( // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
            transport,
            base_url,
            auth_token,
            method,
            path,
            request_body,
            query,
            (line) => { request_failed(line); }
        );
    }

    internal async void download_to_file(string path, string destination_path) throws Error {
        var url = ApiClientTransport.build_url(base_url, path, null);
        var message = new Soup.Message("GET", url);
        message.request_headers.append("Authorization", "Bearer %s".printf(auth_token));
        ApiHttpStreamResponse response;
        try {
            response = yield transport.send(message);
        } catch (Error e) {
            throw new ApiError.TRANSPORT("Transport error for GET %s: %s".printf(path, e.message));
        }
        if (response.status < 200 || response.status >= 300) {
            throw new ApiError.HTTP("HTTP %u for GET %s".printf(response.status, path));
        }
        var destination = File.new_for_path(destination_path);
        var output = yield destination.replace_async(
            null, false, FileCreateFlags.REPLACE_DESTINATION, Priority.DEFAULT, null
        );
        yield output.splice_async(
            response.stream,
            OutputStreamSpliceFlags.CLOSE_SOURCE | OutputStreamSpliceFlags.CLOSE_TARGET,
            Priority.DEFAULT,
            null
        );
    }

    public async Json.Object request_json_unwrapped_for_tests(string method, // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
                                                              string path,
                                                              string? request_body,
                                                              HashTable<string, string>? query = null) throws Error {
        return yield request_json_unwrapped(method, path, request_body, query); // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
    }

    internal string json_string_from_builder(Json.Builder builder) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return ApiClientTransport.json_string_from_builder(builder);
    }
}

public class DefaultApiFactory : Object, IApiFactory {
    public IHolderApi create(string base_url, string auth_token) { // LCOV_EXCL_BR_LINE GCOVR_EXCL_BR_LINE: delegation-only branch artifact
        return new ApiClient(base_url, auth_token);
    }
}

}
