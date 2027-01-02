namespace HolderLinux {

public errordomain ApiError {
    TRANSPORT,
    HTTP,
    CONFLICT,
    REPOSITORY_LOCKED,
    KEY_MISSING,
    KEYRING_UNAVAILABLE,
    RECOVERY_FILE_REFUSED,
    PROTOCOL,
    PARSE
}

public delegate void AiRunEventHandler(string event_name, Json.Object data);

public class CardReferenceCandidate : Object {
    public string card_id { get; construct; }
    public string title { get; construct; }

    public CardReferenceCandidate(string card_id, string title) {
        Object(card_id: card_id, title: title);
    }
}

public class CardReferenceResolution : Object {
    public Gee.ArrayList<CardReferenceCandidate> candidates { get; private set; }
    public string? match_kind { get; private set; }

    public CardReferenceResolution(Gee.ArrayList<CardReferenceCandidate> candidates, string? match_kind = null) {
        this.candidates = candidates;
        this.match_kind = match_kind;
    }
}

public class CardReferenceCandidatePage : Object {
    public Gee.ArrayList<CardReferenceCandidate> candidates { get; private set; }
    public int next_offset { get; private set; }

    public CardReferenceCandidatePage(Gee.ArrayList<CardReferenceCandidate> candidates, int next_offset = 0) {
        this.candidates = candidates;
        this.next_offset = next_offset;
    }
}

public interface ICardReferenceApi : Object {
    public abstract async CardReferenceResolution resolve_card_reference(
        string project_id, string reference
    ) throws Error;
    public abstract async CardReferenceCandidatePage list_card_reference_candidates(
        string project_id, string reference, string match_kind, int offset
    ) throws Error;
    public abstract async CardSummary get_card_metadata(string project_id, string card_id) throws Error;
}

public class PdfExtractionText : Object {
    public string extraction_id { get; private set; }
    public string? title { get; private set; }
    public string[] pages;

    public PdfExtractionText(string extraction_id, string[] pages, string? title = null) {
        this.extraction_id = extraction_id;
        this.pages = pages;
        this.title = title;
    }
}

public interface IAttachmentTitleApi : Object {
    public abstract async Gee.Map<string, string> list_attachment_titles(string project_id,
                                                                        string card_id) throws Error;
}

public class PdfOcrPreview : Object {
    public string preview_id { get; private set; }
    public PdfExtractionText result { get; private set; }
    public bool replaces_saved { get; private set; }
    public string? planning_explanation { get; private set; }

    public PdfOcrPreview(string preview_id, PdfExtractionText result, bool replaces_saved,
                         string? planning_explanation = null) {
        this.preview_id = preview_id;
        this.result = result;
        this.replaces_saved = replaces_saved;
        this.planning_explanation = planning_explanation;
    }
}

public interface IPdfTextApi : Object {
    public abstract async PdfExtractionText? read_pdf_text(string project_id, ResourceAsset asset,
                                                           string? extraction_id = null) throws Error;
}

public interface IPdfOcrApi : Object {
    public abstract async PdfOcrPreview preview_pdf_ocr(string project_id, ResourceAsset asset,
                                                       string? extraction_id, string language) throws Error;
    public abstract async PdfExtractionText save_pdf_ocr(string project_id, ResourceAsset asset,
                                                         PdfOcrPreview preview) throws Error;
    public abstract async void discard_pdf_ocr(string project_id, string preview_id) throws Error;
}

public class PdfTranslation : Object {
    public string? resource_id { get; private set; }
    public string[] pages;
    internal Json.Object payload { get; private set; }

    public PdfTranslation(string? resource_id, string[] pages, Json.Object payload) {
        this.resource_id = resource_id;
        this.pages = pages;
        this.payload = payload;
    }
}

public class SavedPdfTranslation : Object {
    public string resource_id { get; private set; }
    public string? label { get; private set; }
    public string? target_language { get; private set; }
    public int64? created_at;
    public bool? automatic;
    public bool? source_is_current;

    public SavedPdfTranslation(string resource_id, string? label, int64? created_at, bool? automatic,
                               bool? source_is_current, string? target_language = null) {
        this.resource_id = resource_id;
        this.label = label;
        this.target_language = target_language;
        this.created_at = created_at;
        this.automatic = automatic;
        this.source_is_current = source_is_current;
    }
}

public class PdfTranslationJob : Object {
    public string job_id;
    public string status;
    public PdfTranslation? result;
    public string? error;

    public PdfTranslationJob(string job_id, string status, PdfTranslation? result = null, string? error = null) {
        this.job_id = job_id;
        this.status = status;
        this.result = result;
        this.error = error;
    }
}

public interface IPdfTranslationApi : Object {
    public abstract async PdfTranslationJob start_pdf_translation(string project_id, string extraction_id,
                                                                  string? source_language) throws Error;
    public abstract async PdfTranslationJob get_pdf_translation_job(string project_id, string extraction_id,
                                                                    string job_id) throws Error;
    public abstract async void discard_pdf_translation(string project_id, string job_id) throws Error;
    public abstract async PdfTranslation save_pdf_translation(string project_id, string extraction_id,
                                                             PdfTranslation preview) throws Error;
    public abstract async Gee.ArrayList<SavedPdfTranslation> list_pdf_translations(string project_id, string extraction_id) throws Error;
    public abstract async PdfTranslation read_pdf_translation(string project_id, string extraction_id,
                                                              string resource_id) throws Error;
}

public interface IPdfPageSearchApi : Object {
    public abstract async Gee.ArrayList<SearchPdfResult> search_pdf_pages(string project_id,
                                                                          string query_text) throws Error;
    public abstract async ProjectResource get_pdf_search_resource(string project_id, string resource_id) throws Error;
    public abstract async void load_pdf_search_references(string project_id, ProjectResource resource) throws Error;
}

public enum LanguagePackKind {
    OCR,
    TRANSLATION
}

public class LanguagePackState : Object {
    public string id { get; private set; }
    public string source_language { get; private set; }
    public string source_name { get; private set; }
    public string target_language { get; private set; }
    public string status { get; private set; }
    public int64 download_bytes { get; private set; }
    public int64 received_bytes { get; private set; }
    public string? failure { get; private set; }

    public LanguagePackState(string id, string status, int64 download_bytes,
                             int64 received_bytes = 0, string? failure = null,
                             string source_language = "", string source_name = "", string target_language = "") {
        this.id = id;
        this.source_language = source_language;
        this.source_name = source_name;
        this.target_language = target_language;
        this.status = status;
        this.download_bytes = download_bytes;
        this.received_bytes = received_bytes;
        this.failure = failure;
    }
}

public interface ILanguagePackApi : Object {
    public abstract async Gee.ArrayList<LanguagePackState> list_language_packs(LanguagePackKind kind) throws Error;
    public abstract async LanguagePackState install_language_pack(LanguagePackKind kind, string id) throws Error;
}

// The Python that Holder installs to run scripts.
public class ScriptPythonState : Object {
    public string status { get; private set; }
    public string version { get; private set; }
    public int64 download_bytes { get; private set; }
    public int64 received_bytes { get; private set; }
    public string? failure { get; private set; }

    public ScriptPythonState(string status, string version, int64 download_bytes, int64 received_bytes = 0,
                             string? failure = null) {
        this.status = status;
        this.version = version;
        this.download_bytes = download_bytes;
        this.received_bytes = received_bytes;
        this.failure = failure;
    }
}

public enum ScriptPythonRequest {
    READ,
    INSTALL,
    CANCEL,
    REMOVE
}

public interface IScriptPythonApi : Object {
    // How it is after the request. An installation goes on afterwards.
    public abstract async ScriptPythonState script_python(ScriptPythonRequest request) throws Error;
}

public class ScriptRun : Object {
    public string run_id { get; private set; }
    public int64 started_at { get; private set; }
    public int64 ended_at { get; private set; } // 0 when that isn't known
    public string status { get; private set; }
    public bool running { get { return status == "running"; } }

    public ScriptRun(string run_id, string status, int64 started_at, int64 ended_at = 0) {
        this.run_id = run_id;
        this.status = status;
        this.started_at = started_at;
        this.ended_at = ended_at;
    }
}

public class ScriptRunDetails : Object {
    public ScriptRun run { get; private set; }
    public string code { get; private set; }
    public string output { get; private set; }

    public ScriptRunDetails(ScriptRun run, string code, string output) {
        this.run = run;
        this.code = code;
        this.output = output;
    }
}

public class ScriptSummary : Object {
    public string card_id { get; private set; }
    public string revision { get; private set; } // the card's
    public string title { get; private set; }
    public string description { get; private set; }
    public string permission { get; private set; } // on this computer: none, changed or allowed
    public ScriptRun? last_run { get; private set; }

    public ScriptSummary(string card_id, string revision, string title, string description,
                         string permission, ScriptRun? last_run = null) {
        this.card_id = card_id;
        this.revision = revision;
        this.title = title;
        this.description = description;
        this.permission = permission;
        this.last_run = last_run;
    }
}

public class ScriptDetails : Object {
    public ScriptSummary script { get; private set; }
    public string? code { get; private set; }
    public string? allowed_code { get; private set; }
    public int64 allowed_at { get; private set; }
    public Gee.ArrayList<ScriptRun> runs { get; private set; }

    public ScriptDetails(ScriptSummary script, string? code, string? allowed_code, int64 allowed_at,
                         Gee.ArrayList<ScriptRun> runs) {
        this.script = script;
        this.code = code;
        this.allowed_code = allowed_code;
        this.allowed_at = allowed_at;
        this.runs = runs;
    }
}

// The scripts of a project, and what they may do and did on this computer.
public interface IScriptsApi : Object {
    public abstract async Gee.ArrayList<ScriptSummary> list_scripts(string project_id) throws Error;
    public abstract async ScriptDetails get_script(string project_id, string card_id) throws Error;
    // Only after somebody has read this code and said yes.
    public abstract async ScriptDetails allow_script(string project_id, string card_id, string code) throws Error;
    public abstract async ScriptDetails forbid_script(string project_id, string card_id) throws Error;
    public abstract async ScriptRun run_script(string project_id, string card_id) throws Error;
    public abstract async ScriptRunDetails get_script_run(string run_id) throws Error;
    public abstract async ScriptRunDetails stop_script_run(string run_id) throws Error;
    // The ID of its card.
    public abstract async string create_script(string project_id, string title, string content) throws Error;
    public abstract async CardDetail read_script_card(string project_id, string card_id) throws Error;
    // Changes made since [card] was read are merged, so the answer can hold more than was sent.
    public abstract async CardDetail save_script_card(CardDetail card, string title, string content) throws Error;
    public abstract async void trash_script(string project_id, string card_id) throws Error;
}

public interface IPrimaryLanguageSeeder : Object {
    public abstract async void seed_primary_translation_language(owned string[] locales);
}

internal string? primary_language_from_locales(string[] locales, string[] supported) {
    foreach (var locale in locales) {
        var tag = locale.split_set(".@", 2)[0].replace("_", "-").ascii_down();
        foreach (var target in supported) {
            if (target.ascii_down() == tag) return target;
        }
        var language = tag.split("-", 2)[0];
        if (language in supported) return language;
    }
    return null;
}

public class PrimaryTranslationSettings : Object {
    public string language { get; private set; }
    public string[] supported_languages { get; private set; }
    // The projects that have their own, by ID. Null when this Holder can't do that yet.
    public Gee.Map<string, string>? project_languages { get; private set; }

    public PrimaryTranslationSettings(string language, string[] supported_languages,
                                      Gee.Map<string, string>? project_languages = null) {
        this.language = language;
        this.supported_languages = supported_languages;
        this.project_languages = project_languages;
    }

    public string? own_language(string project_id) {
        return project_languages == null ? null : ((!) project_languages)[project_id];
    }

    // What applies in the project.
    public string language_in(string project_id) {
        return own_language(project_id) ?? language;
    }

    public static string name_of(string code) {
        switch (code) {
        case "en": return "English";
        case "fr": return "French";
        default: return code;
        }
    }
}

public class AutomaticPdfTranslationNeeds : Object {
    public string[] missing_packs { get; private set; }
    public string[] unsupported_languages { get; private set; }

    public AutomaticPdfTranslationNeeds(string[] missing_packs, string[] unsupported_languages) {
        this.missing_packs = missing_packs;
        this.unsupported_languages = unsupported_languages;
    }
}

// A tag the project already uses that a card mentions, or that similar cards carry:
// suggest_card_connections.
public class SuggestedTag : Object {
    public string tag { get; construct; }
    public PdfSearchRange[] title;
    public PdfSearchRange[] body;
    // How many similar cards carry it, or 0 when that isn't why it's suggested.
    public int similar_cards = 0;

    public SuggestedTag(string tag) {
        Object(tag: tag);
    }
}

// Another card whose title a card mentions. Ambiguous when another card has the same title.
public class SuggestedLink : Object {
    public CardSummary card { get; construct; }
    public bool ambiguous { get; construct; }
    public PdfSearchRange[] title;
    public PdfSearchRange[] body;

    public SuggestedLink(CardSummary card, bool ambiguous) {
        Object(card: card, ambiguous: ambiguous);
    }
}

// Tags and links to suggest for a card, best first.
public class CardSuggestions : Object {
    public Gee.ArrayList<SuggestedTag> tags = new Gee.ArrayList<SuggestedTag>();
    public Gee.ArrayList<SuggestedLink> links = new Gee.ArrayList<SuggestedLink>();
    public bool complete;
}

// Suggestions from a project's own tags and titles, and the calls that accept them.
public interface ICardSuggestionApi : Object {
    public abstract async CardSuggestions suggest_card_connections(string project_id,
                                                                  string card_id,
                                                                  string? language,
                                                                  int limit = 10) throws Error;
    // Links with kind ref, unless the card already links there.
    public abstract async void link_card_if_absent(string project_id,
                                                   string from_card_id,
                                                   string to_card_id) throws Error;
    // The titles of the cards above it, from the top, then its own.
    public abstract async Gee.ArrayList<string> card_path_titles(string project_id, string card_id) throws Error;
}

// The tags Holder keeps for a card, apart from its text. Both return the card as it then is.
public interface ICardTagApi : Object {
    public abstract async CardDetail add_card_tag(string project_id, string card_id, string tag) throws Error;
    // Fails for a tag written in the card's text, which Holder doesn't rewrite.
    public abstract async CardDetail remove_card_tag(string project_id, string card_id, string tag) throws Error;
}

public class TranslationGpuSettings : Object {
    public bool enabled { get; private set; }
    public bool available { get; private set; }

    public TranslationGpuSettings(bool enabled, bool available) {
        this.enabled = enabled;
        this.available = available;
    }
}

public interface ITranslationGpuApi : Object {
    public abstract async TranslationGpuSettings get_translation_gpu_settings() throws Error;
    public abstract async TranslationGpuSettings set_translation_gpu_enabled(bool enabled) throws Error;
}

public interface IProjectLanguageApi : Object {
    // Null for the primary language again.
    public abstract async PrimaryTranslationSettings set_project_translation_language(string project_id,
                                                                                      string? language) throws Error;
}

public interface IPrimaryTranslationApi : Object {
    public abstract async PrimaryTranslationSettings get_primary_translation_settings() throws Error;
    public abstract async PrimaryTranslationSettings set_primary_translation_language(string language) throws Error;
    public abstract async AutomaticPdfTranslationNeeds get_automatic_pdf_translation_needs(
        string project_id, string extraction_id) throws Error;
    public abstract async Gee.ArrayList<SavedPdfTranslation> list_pdf_translations_in_language(
        string project_id, string extraction_id, string language) throws Error;
}

// Makes a password up for a file.
public interface IPasswordMaker : Object {
    public abstract async string make_password() throws Error;
}

public interface IHolderApi : Object {
    public abstract async void health_check() throws Error;
    public abstract async HealthInfo get_health_info() throws Error;
    public abstract async Gee.ArrayList<Project> list_projects() throws Error;
    public abstract async string create_project(string name,
                                                string privacy_mode = "encrypted_git") throws Error;
    // Six words, which nothing keeps a copy of.
    public abstract async string generate_password() throws Error;
    // [purpose] is "share" for a file for someone else, which a Home never has, or "recover".
    public abstract async ProjectRecoveryTokenExport export_project_recovery_token(
        string project_id,
        string pin,
        string purpose
    ) throws Error;
    public abstract async void import_project_recovery_token(
        string project_id,
        string pin,
        string recovery_token
    ) throws Error;
    public abstract async RecoveryTokenImportResult import_recovery_token(
        string pin,
        string recovery_token
    ) throws Error;
    public abstract async Gee.ArrayList<CardSummary> list_cards(string project_id,
                                                                 string view = "tree",
                                                                 string? parent_card_id = null,
                                                                 int limit = 0) throws Error;
    public abstract async CardContextData get_card_context(string project_id,
                                                           string? parent_card_id = null) throws Error;
    public abstract async CardDetail get_card(string project_id, string card_id) throws Error;
    public abstract async Gee.ArrayList<TagCount> list_project_tags(string project_id) throws Error;
    public abstract async Gee.ArrayList<CardSummary> list_cards_with_tag(string project_id,
                                                                         string tag) throws Error;
    public abstract async Gee.ArrayList<LinkKindLabels> list_link_kinds() throws Error;
    public abstract async Gee.ArrayList<CardLink> list_card_links(string project_id, string card_id) throws Error;
    public abstract async Gee.ArrayList<CardLink> list_card_backlinks(string project_id, string card_id) throws Error;
    public abstract async Gee.ArrayList<ProjectResource> list_resources(string project_id) throws Error;
    public abstract async Gee.ArrayList<TrashItem> list_trash_items(string project_id,
                                                                     string type = "all") throws Error;
    public abstract async void empty_trash(string project_id, string type = "all") throws Error;
    public abstract async void restore_trash_item(string project_id, string item_type, string item_id) throws Error;
    public abstract async void hard_delete_trash_item(string item_type, string item_id) throws Error;
    public abstract async string create_resource(string project_id,
                                                 string kind,
                                                 string uri,
                                                 string label,
                                                 string? desc = null,
                                                 Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error;
    public abstract async void update_resource(string project_id,
                                               string resource_id,
                                               string? kind,
                                               string? uri,
                                               string? label,
                                               string? desc,
                                               int64? updated_at,
                                               Gee.HashMap<string, Gee.ArrayList<string>>? extra_metadata = null) throws Error;
    public abstract async void delete_resource(string project_id, string resource_id) throws Error;
    public abstract async CardLink create_card_link(string project_id,
                                                    string from_card_id,
                                                    string to_card_id,
                                                    string kind = "ref",
                                                    string? label = null,
                                                    string to_type = "card") throws Error;
    public abstract async void delete_card_link(string project_id,
                                                string from_card_id,
                                                string to_card_id,
                                                string kind,
                                                string to_type = "card",
                                                string? target_project_id = null) throws Error;
    public abstract async Gee.ArrayList<SearchCardResult> search_cards(string project_id,
                                                                       string query_text,
                                                                       int limit = 30) throws Error;
    public abstract async AiCapabilitiesInfo get_ai_capabilities(string? runner_id = null) throws Error;
    public abstract async AiStatusInfo get_ai_status() throws Error;
    public abstract async string start_ai_runner_pull(string model_tag, string? runner_id = null) throws Error;
    public abstract async Gee.ArrayList<AiRunnerInfo> list_ai_runners() throws Error;
    public abstract async AiRunnerInfo create_ai_runner(string name,
                                                        string base_url,
                                                        bool enabled = true) throws Error;
    public abstract async AiRunnerInfo update_ai_runner(string runner_id,
                                                        string? name = null,
                                                        string? base_url = null,
                                                        bool? enabled = null) throws Error;
    public abstract async void delete_ai_runner(string runner_id) throws Error;
    public abstract async Gee.ArrayList<AiThreadSummary> list_ai_threads(string project_id) throws Error;
    public abstract async Gee.ArrayList<AiMessage> list_ai_messages(string project_id, string thread_id) throws Error;
    public abstract async string create_ai_thread(string project_id, string title) throws Error;
    public abstract async Gee.ArrayList<AiCatalogProvider> list_ai_provider_catalog() throws Error;
    public abstract async Gee.ArrayList<AiRuntimeProvider> list_ai_runtime_providers() throws Error;
    public abstract async AiLocalModelConfigInfo get_ai_local_model_config() throws Error;
    public abstract async AiLocalModelConfigInfo set_ai_local_model_config(string? fast_model,
                                                                           string? strong_model,
                                                                           string? deep_model) throws Error;
    public abstract async Gee.ArrayList<AiProviderCredentialState> list_ai_provider_credentials() throws Error;
    public abstract async Gee.ArrayList<AiProviderSettingState> list_ai_provider_settings() throws Error;
    public abstract async void upsert_ai_provider_credential(string provider, string api_key) throws Error;
    public abstract async void delete_ai_provider_credential(string provider) throws Error;
    public abstract async void set_ai_provider_enabled(string provider, bool enabled) throws Error;
    public abstract async Gee.ArrayList<AiNudge> list_ai_nudges(string project_id,
                                                                string? card_id = null) throws Error;
    public abstract async void dismiss_ai_nudge(string nudge_id) throws Error;
    public abstract async NudgeEvaluationResult evaluate_nudge_candidate(string kind,
                                                                         string project_id,
                                                                         string? card_id,
                                                                         int64 created_at,
                                                                         Json.Object facts,
                                                                         string? basis_fingerprint = null,
                                                                         string? basis_commit = null) throws Error;
    public abstract async void set_project_git_remote(string project_id,
                                                      string? git_remote_url) throws Error;
    public abstract async GitTestRemoteResult test_project_git_remote(string project_id,
                                                                      string? remote_url = null) throws Error;
    public abstract async GitSyncResult sync_project_git(string project_id,
                                                        string branch = "") throws Error;
    public abstract async GitPushResult push_project_git(string project_id,
                                                         string branch = "",
                                                         bool set_upstream = true) throws Error;
    public abstract async void run_ai_stream(string prompt,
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
                                             string? plan_revision = null) throws Error;
    public abstract async string create_card(string project_id,
                                             string title,
                                             string content,
                                             string? parent_card_id = null,
                                             bool written_by_ai = false) throws Error;
    // Saves new text written from base_revision. Changes made since are merged, so the card returned can
    // hold more than was sent; ApiError.CONFLICT when they clash. A null title stays as it is.
    public abstract async CardDetail update_card(string project_id,
                                                 string card_id,
                                                 string? title,
                                                 string content,
                                                 int64 updated_at,
                                                 string base_revision) throws Error;
    // Saves new text and keeps the version it replaces as a conflict copy. ApiError.CONFLICT when the card
    // is no longer at replaced_revision.
    public abstract async KeptCardVersions keep_both_card_versions(string project_id,
                                                                   string card_id,
                                                                   string replaced_revision,
                                                                   string? title,
                                                                   string content) throws Error;
    // Moves a card, with the cards below it, to another project. ApiError.CONFLICT, with nothing moved,
    // when it can't all go.
    public abstract async CardsMoved move_card_to_project(string project_id,
                                                          string card_id,
                                                          string target_project_id) throws Error;
    // Two changes to one text, merged line by line; null when they clash.
    public abstract async string? merge_text(string base_text, string mine, string theirs) throws Error;
    public abstract async void update_card_position(string project_id,
                                                    string card_id,
                                                    string? parent_card_id,
                                                    double sort_key,
                                                    int64 updated_at) throws Error;
    // Its live children, AI cards and threads included, which the lists leave out.
    public abstract async int count_card_children(string project_id, string card_id) throws Error;
    // trash_subtree sends every live descendant to Trash too; otherwise children move up a level.
    public abstract async void delete_card(string project_id, string card_id, bool trash_subtree = false) throws Error;
    public abstract async CardMoveResult move_card(string project_id,
                                                   string card_id,
                                                   string intent,
                                                   string? target_card_id = null,
                                                   string? parent_card_id = null) throws Error;
}

public interface IAiCardDecisionApi : Object {
    public abstract async Json.Array decide_ai_cards(string run_id, string body) throws Error;
    public abstract async Json.Array decide_ai_plan(string run_id, string body) throws Error;
    public abstract async Json.Array decide_ai_connections(string run_id, string body) throws Error;
    public abstract async Json.Array decide_ai_edit(string run_id, string body) throws Error;
}

// Looks for a model runner again. Otherwise the daemon only does so when it starts.
public interface IAiRunnerRetryApi : Object {
    public abstract async void retry_ai_runner(string runner_id) throws Error;
}

public interface IAiCloudAccessApi : Object {
    public abstract async AiCloudAccess get_ai_cloud_access() throws Error;
    // For every project without a choice of its own, or only for one. Null for [allowed] removes that one's choice.
    public abstract async AiCloudAccess set_ai_cloud_access(string? project_id, bool? allowed) throws Error;
}

// Kept separate so controller fakes need not implement browser sign-in.
public interface IAiProviderSessionApi : Object {
    public abstract async Gee.ArrayList<AiProviderAccount> list_provider_accounts(string provider) throws Error;
    public abstract async AiProviderSignIn start_provider_sign_in(string provider, string? account,
                                                                 string? mode) throws Error;
    public abstract async AiProviderSignIn get_provider_sign_in(string provider, string attempt) throws Error;
    public abstract async AiProviderSignIn cancel_provider_sign_in(string provider, string attempt) throws Error;
    public abstract async Gee.ArrayList<AiProviderAccount> select_provider_account(string provider,
                                                                                   string account) throws Error;
    public abstract async AiProviderDisconnect disconnect_provider_account(string provider,
                                                                           string account) throws Error;
    public abstract async Gee.ArrayList<string> list_provider_plan_models(string provider) throws Error;
}

// Kept separate so lightweight controller fakes and non-storage clients are not forced to expose
// machine-local paths or credentials. ApiClient implements both interfaces.
public interface IResourceStorageApi : Object {
    public abstract async StorageLocationList list_storage_locations(string project_id) throws Error;
    public abstract async string create_storage_location(string project_id,
                                                         string name,
                                                         string provider,
                                                         Gee.HashMap<string, string> configuration) throws Error;
    public abstract async void bind_storage_location(string location_id,
                                                     Gee.HashMap<string, string> values,
                                                     string preview) throws Error;
    public abstract async void prefer_storage_location(string project_id,
                                                       string location_id) throws Error;
    public abstract async void test_storage_location(string location_id) throws Error;
    public abstract async void delete_storage_location(string location_id) throws Error;
    // Starts a Google Drive connect attempt for an already-created "google-drive"
    // Location and returns the URL to open in the system browser. Binding happens out of
    // band -- the daemon's own OAuth callback route binds the refresh token once the user
    // finishes in their browser, not this call -- so the caller polls
    // list_storage_locations afterward for that Location's bound flag turning true.
    public abstract async string start_google_drive_oauth(string location_id) throws Error;
    public abstract async AssetImportJob start_asset_import(string project_id,
                                                            string card_id,
                                                            string location_id,
                                                            string source_path) throws Error;
    public abstract async AssetImportJob get_asset_import_job(string job_id) throws Error;
    public abstract async void download_asset(string resource_id,
                                              string asset_id,
                                              string destination_path) throws Error;
}

// Calendar work is separate from the broad application API so small controller fakes do not
// need milestone methods. ApiClient implements this alongside IHolderApi.
public interface IMilestoneApi : Object {
    public abstract async ProjectCalendar get_project_calendar(string project_id,
                                                               int64 from_epoch,
                                                               int64 to_epoch) throws Error;
    public abstract async Gee.ArrayList<Milestone> list_card_milestones(string project_id,
                                                                        string card_id) throws Error;
    public abstract async Milestone add_card_milestone(string project_id,
                                                       string card_id,
                                                       int64 start_at,
                                                       int64? end_at,
                                                       bool all_day,
                                                       string? kind,
                                                       string? description) throws Error;
    // Changes the milestone's start and end, keeping its other dates.
    public abstract async Milestone update_card_milestone(Milestone milestone,
                                                          int64 start_at,
                                                          int64? end_at,
                                                          bool all_day,
                                                          string? kind,
                                                          string? description) throws Error;
    public abstract async void remove_card_milestone(string project_id,
                                                     string card_id,
                                                     string milestone_id) throws Error;
}

// Git history is a separate read-only capability so small API fakes need not implement it.
public interface IConflictComparisonApi : Object {
    public abstract async ConflictComparison compare_conflict_copy(string project_id, string copy_id) throws Error;
    public abstract async ConflictResolutionResult resolve_conflict_copy(string project_id, string copy_id,
                                                                         string review_token, string title,
                                                                         string content) throws Error;
    // carry_over names the copy's own details to put on the original first; null carries nothing.
    public abstract async void trash_conflict_copy(string project_id, string copy_id,
                                                   string cleanup_token, ConflictCarryOver? carry_over) throws Error;
    // Keeps the copy as an ordinary card with the given title, no longer paired with the original.
    public abstract async CardDetail separate_conflict_copy(string project_id, string copy_id,
                                                            string review_token, string title) throws Error;
}

public interface IHistoryEvidenceApi : Object {
    public abstract async HistoryAuthorEvidence history_author_evidence(
        string project_id, string name, string email, int64 authored_at
    ) throws Error;
}

public interface IHistoryApi : Object {
    public abstract async CardHistoryPage list_card_history(string project_id,
                                                            string card_id,
                                                            int limit = 50,
                                                            string? cursor = null) throws Error;
    public abstract async CardHistoryComparison compare_card_history(string project_id,
                                                                     string card_id,
                                                                     string? from_oid,
                                                                     string to_oid,
                                                                     string mode = "since") throws Error;
    public abstract async bool restore_card_history(string project_id,
                                                    string card_id,
                                                    string oid) throws Error;
}

public interface IDelegationApi : Object {
    public abstract async AssignmentPermission preview_tags(string project_id, string[] cards, string[] tags,
                                                     string runner_id, string model) throws Error;
    public abstract async AssignmentPermission preview_links(string project_id, string[] cards, string target_id,
                                                               string runner_id, string model) throws Error;
    public abstract async AssignmentPermission preview_summaries(string project_id, string[] cards, string parent_id,
                                                                   string runner_id, string model) throws Error;
    public abstract async AssignmentPermission? assignment_permission() throws Error;
    public abstract async AssignmentPermission run_assignment(AssignmentPermission grant) throws Error;
    public abstract async AssignmentPermission stop_assignment(AssignmentPermission grant, bool revoke) throws Error;
}

public interface IAssignmentHistoryApi : Object {
    public abstract async AssignmentUndo undo_assignment(string project_id, string assignment_id,
                                                          string[] saves, string preview, string[] trash) throws Error;
    public abstract async AssignmentPage list_assignments(string project_id, string cursor = "") throws Error;
}

public interface IProjectHistoryApi : Object {
    public abstract async ProjectHistoryPage list_project_history(string project_id,
                                                                   int limit = 50,
                                                                   string? cursor = null,
                                                                   string? kind = null) throws Error;
}

public interface IApiFactory : Object {
    public abstract IHolderApi create(string base_url, string auth_token);
}

public interface IServerDiscovery : Object {
    public abstract ServerInfo discover_server() throws Error;
    public abstract string holder_info_path();
}

public class EnsureOutcome : Object {
    public bool ok { get; construct; }
    // "running" (already up), "started" (this call started it) or "failed".
    public string state { get; construct; }
    public string message { get; construct; }
    // What was run and how it ended, for the debug log.
    public string details { get; construct; }
    // The daemon had not answered by the time limit, but may still be starting.
    public bool timed_out { get; construct; }

    public EnsureOutcome(bool ok, string state, string message, string details = "", bool timed_out = false) {
        Object(ok: ok, state: state, message: message, details: details, timed_out: timed_out);
    }
}

// Makes sure a compatible daemon is running, starting one if needed.
public interface IBackendStarter : Object {
    public abstract async EnsureOutcome ensure() throws Error;
}

// Tells the daemon this app is here, for as long as it is started.
public interface IPresence : Object {
    public abstract void start();
    public abstract void stop();
    // The app is closing: say goodbye to the backend, waiting at most timeout_ms, then let go.
    // Never fails; the backend copes without it.
    public abstract void leave(uint timeout_ms);
    // The daemon reported a change to this project's own records, its sync state among them, as
    // when a background pull finishes. git_revision is the project's current commit, when known.
    public signal void project_changed(string project_id, string? git_revision);
    // The project is no longer on this device, as when its Home became part of another one.
    public signal void project_removed(string project_id);
}

// One project's recorded sync state, read on its own. A separate capability so small API fakes
// need not implement it.
public interface IProjectSyncStatusApi : Object {
    public abstract async ProjectSyncState get_project_sync_status(string project_id) throws Error;
}

// Removes the lock files Git left in a project. Its own capability so small API fakes need not
// implement it.
public interface IGitLocksApi : Object {
    public abstract async void clear_git_locks(string project_id) throws Error;
}

public interface IClock : Object {
    public abstract int64 now_epoch_seconds();
}

public class SystemClock : Object, IClock {
    public int64 now_epoch_seconds() {
        return new DateTime.now_utc().to_unix();
    }
}

public interface IScheduler : Object {
    public abstract uint schedule_once(uint delay_ms, owned SourceFunc callback);
    public abstract uint schedule_repeating(uint interval_ms, owned SourceFunc callback);
    public abstract bool cancel(uint source_id);
}

public interface ISelectionState : Object {
    public abstract Object? get_selected_item();
    public abstract uint get_selected_index();
    public abstract void set_selected_index(uint index);
}

public interface ITextProvider : Object {
    public abstract string get_text();
}

public interface IExplorerStateSink : Object {
    public abstract void replace_projects_snapshot(Gee.ArrayList<Project> projects);
    public abstract void replace_cards_snapshot(Gee.ArrayList<CardSummary> cards);
    public abstract void replace_ai_threads_snapshot(Gee.ArrayList<AiThreadSummary> ai_threads);
}

public class MainLoopScheduler : Object, IScheduler {
    public uint schedule_once(uint delay_ms, owned SourceFunc callback) {
        return Timeout.add(delay_ms, () => {
            callback();
            return Source.REMOVE;
        });
    }

    public uint schedule_repeating(uint interval_ms, owned SourceFunc callback) {
        return Timeout.add(interval_ms, (owned) callback);
    }

    public bool cancel(uint source_id) {
        if (source_id == 0) {
            return false;
        }
        return Source.remove(source_id);
    }
}

public interface IAiRunContext : Object {
    public abstract bool has_unsaved_editor_changes();
    public abstract bool is_editor_save_in_flight();
    public abstract async void refresh_ai_cards(string project_id, string? edited_id = null);
    // Makes a card that links back to the reply, and opens it. [source] names what wrote the reply.
    public abstract async void create_card_from_reply(string title, string content, string message_id, string source);
    public abstract IHolderApi? get_api_client();
    public abstract string? selected_project_id();
    public abstract Project? get_current_project();
    public abstract CardDetail? get_current_card();
    public abstract AiThreadSummary? get_current_ai_thread();
    public abstract async Gee.ArrayList<AiMessage> list_ai_messages(string project_id, string thread_id) throws Error;
    public abstract int64 now_epoch_seconds();
    public abstract async string create_ai_thread(string title) throws Error;
    public abstract async void reload_ai_threads_for_project(string project_id,
                                                             string? preferred_thread_id = null);
    public abstract bool select_ai_thread_by_id(string thread_id);
}

public interface IRecoveryContext : Object {
    public abstract IHolderApi? get_api_client();
    public abstract async void reload_everything();
}

}
