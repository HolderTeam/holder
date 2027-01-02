// Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
// git, github, history, home, identities, language, links, locations, maintenance, messages,
// milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
// titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
//
// The C++ declarations core implements: one function per operation. A missing implementation fails
// to link.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

struct holder_context;
struct holder_error;

namespace holder::contract {

/// Base of the error kinds operations throw. Anything else thrown is an unexpected failure.
struct Error : std::runtime_error {
  using std::runtime_error::runtime_error;
};

/// Thrown for an argument the contract's checks cannot catch.
struct InvalidArgument : Error {
  using Error::Error;
};

/// The name of the project Holder makes on a device that has none. It can't be renamed, but another
/// project can be called the same: is_home says which one it is.
inline constexpr std::string_view HOME_PROJECT_NAME = "Home";

/// What to tell someone who tries to share a Home.
inline constexpr std::string_view HOME_IS_PRIVATE =
    "Home is private to you, so it can't be shared. To share cards, make a project for them.";

/// The content of Home's welcome card. Its first line, without the heading's hashes, is the card's
/// title.
inline constexpr std::string_view WELCOME_CARD =
    "# Welcome to Holder\n"
    "\n"
    "Click here to edit your first card (tap if you are using a touchscreen).\n"
    "\n"
    "The first line is the card’s title. By Markdown convention, we declare the title with a hash (#), but you don't have to.\n"
    "\n"
    "Try changing the title above.\n"
    "\n"
    "Two square brackets create an internal link: [[MySecondCard]]\n"
    "\n"
    "Follow the link to it. Since it doesn’t exist yet, you’ll be prompted to create it.\n"
    "\n"
    "Create more cards whenever you like, or simply by making internal links.\n"
    "\n"
    "Explore the other tools when you’re ready, this is enough to get started.\n"
    "\n"
    "Happy card writing!\n";

/// A field of a partial update: nullopt keeps it, an empty value clears it, and a value sets it.
template <class T> using Change = std::optional<std::optional<T>>;

/// The thing asked for does not exist, or is in the trash.
struct NotFound : Error {
  using Error::Error;
};

/// The request conflicts with what exists: what would be created already exists, such as a card
/// with the same ID or file, or the thing to change is not in the state the request needs, such as
/// restoring a card that is not in the trash, or removing a tag that a card would still carry in
/// its prose.
struct Conflict : Error {
  using Error::Error;
};

/// The Git server answered, but doesn't let this device do it: it doesn't know the device's key or
/// sign-in, only lets it read, or shows it no such repository. Trying again helps only once that is
/// changed on the server.
struct AccessDenied : Error {
  using Error::Error;
};

/// The keyring that holds an encrypted project's key cannot be used: it is locked, or this device
/// has none.
struct KeyringUnavailable : Error {
  using Error::Error;
};

/// An encrypted project's key is not on this device; the project's recovery token restores it.
struct KeyMissing : Error {
  using Error::Error;
};

/// A project's stored data is damaged or unsafe: an encrypted file does not decrypt or holds
/// plaintext, or the YAML at the top of a card's file cannot be read.
struct DataCorrupted : Error {
  using Error::Error;
};

/// Git's lock files stop Holder changing the project: another program is using its repository, or
/// one stopped before it finished and left them behind. The change is not saved. Trying again works
/// once the other program is done; if none is running, clear_git_locks removes them.
struct RepositoryLocked : Error {
  using Error::Error;
};

/// A card cannot go where it was asked to: under itself or one of its descendants, beside a card
/// that cannot be its sibling, or up a level from the top.
struct InvalidMove : Error {
  using Error::Error;
};

/// A card's ancestor chain is broken, cyclic or too deep to follow.
struct HierarchyInvalid : Error {
  using Error::Error;
};

/// The project's Git history cannot be read right now.
struct HistoryUnavailable : Error {
  using Error::Error;
};

/// This device cannot use the encrypted project's key to read its history.
struct HistoryKeyUnavailable : Error {
  using Error::Error;
};

/// A commit ID prefix matches more than one revision; use a longer prefix or the full ID.
struct RevisionAmbiguous : Error {
  using Error::Error;
};

/// The bounded History response would exceed 2 MiB.
struct HistoryResponseTooLarge : Error {
  using Error::Error;
};

/// A project's files cannot be read back into the database.
struct RebuildFailed : Error {
  using Error::Error;
};

/// The recovery token was made by an older or newer Holder. The message says which, and what to do,
/// for the user.
struct RecoveryTokenFromAnotherVersion : Error {
  using Error::Error;
};

/// The recovery token or its password is invalid, or the token belongs to another project.
struct RecoveryTokenInvalid : Error {
  using Error::Error;
};

/// The item still exists but is not in Trash, so permanent removal is refused.
struct NotTrashed : Error {
  using Error::Error;
};

/// One page of a listing.
template <class T> struct Page {
  std::vector<T> items; ///< The page's items.
  std::optional<std::string>
      next_cursor; ///< Pass back to get the next page; null on the last page.
};

/// Stable fact identity.
enum class LanguageSampleKind { DocumentLanguageSample };

/// Reference to text evidence available for a language detection attempt.
struct LanguageSample {
  LanguageSampleKind kind = LanguageSampleKind::DocumentLanguageSample; ///< Stable fact identity.
  std::string value; ///< The run-local evidence reference.
};

/// Stable fact identity.
enum class SourceLanguageKind { DocumentSourceLanguage };

/// The accepted source language of the input.
struct SourceLanguage {
  SourceLanguageKind kind = SourceLanguageKind::DocumentSourceLanguage; ///< Stable fact identity.
  std::string value; ///< Canonical language tag, such as fr.
};

/// Stable fact identity.
enum class OcrConfigurationKind { OcrConfiguration };

/// A usable OCR configuration selected for the input.
struct OcrConfiguration {
  OcrConfigurationKind kind = OcrConfigurationKind::OcrConfiguration; ///< Stable fact identity.
  std::string value; ///< Engine-qualified recognizer configuration, such as tesseract:fra.
};

/// Stable fact identity.
enum class UsableTitleKind { TitleUsable };

/// An accepted title for the input in focus.
struct UsableTitle {
  UsableTitleKind kind = UsableTitleKind::TitleUsable; ///< Stable fact identity.
  std::string value; ///< The title accepted by the action that produced it.
};

/// Stable fact identity.
enum class SourceTextAvailableKind { SourceTextAvailable };

/// Whether nonblank source text is available for the input in focus.
struct SourceTextAvailable {
  SourceTextAvailableKind kind =
      SourceTextAvailableKind::SourceTextAvailable; ///< Stable fact identity.
  bool value{}; ///< True when the source has nonblank text.
};

/// Stable fact identity.
enum class ReadyModelKind { ModelReady };

/// A model selected and available for this planning request.
struct ReadyModel {
  ReadyModelKind kind = ReadyModelKind::ModelReady; ///< Stable fact identity.
  std::string value; ///< An opaque binding identifier that Actions resolve within this request.
};

using Fact = std::variant<
    LanguageSample,
    SourceLanguage,
    OcrConfiguration,
    UsableTitle,
    SourceTextAvailable,
    ReadyModel>;

/// Observed facts for one input and run.
struct State {
  std::vector<Fact> facts; ///< At most one observed value per fact kind. Absence means unknown.
};

/// The fact that must have a value.
enum class KnownFactKind {
  DocumentLanguageSample,
  DocumentSourceLanguage,
  OcrConfiguration,
  TitleUsable,
  SourceTextAvailable,
  ModelReady
};

/// A condition requiring a value of the specified fact kind.
struct Known {
  KnownFactKind fact_kind; ///< The fact that must have a value.
};

/// Require an exact fact or any value of a fact kind.
struct Condition {
  std::optional<Fact> exact; ///< The required value, when matching by equality.
  std::optional<Known> known; ///< The required fact kind, when matching by presence.
};

/// Conditions to satisfy together.
struct Goal {
  std::vector<Condition> conditions; ///< Every condition must hold.
};

/// The fact that successful execution may establish.
enum class ObserveFactKind {
  DocumentLanguageSample,
  DocumentSourceLanguage,
  OcrConfiguration,
  TitleUsable,
  SourceTextAvailable,
  ModelReady
};

/// An effect whose value can only be supplied by execution.
struct Observe {
  ObserveFactKind fact_kind; ///< The fact that successful execution may establish.
};

/// Project one assignment or one observation.
struct Effect {
  std::optional<Fact> assign; ///< The exact value projected by this Action.
  std::optional<Observe> observe; ///< The fact whose value this Action may learn.
};

/// An available step offered by the host.
struct Action {
  std::string action_id; ///< Identifies the Action with its inputs bound for this request.
  std::vector<Condition> preconditions; ///< Conditions that must hold before the step.
  std::vector<Effect> effects; ///< Projected assignments and observations if the step succeeds.
  std::int32_t cost{}; ///< Relative cost of the step.
};

/// Inputs to a bounded, context-free planning call.
struct PlanningRequest {
  State state; ///< The observed State.
  Goal goal; ///< The Goal to satisfy.
  std::vector<Action> actions; ///< Available Actions in stable order, with unique IDs.
  std::int32_t max_expansions{}; ///< Maximum number of projected States expanded.
};

/// The scheme to split and normalise with.
enum class TokenizeRequestScheme { Index, Segments, Stems };

/// Text to split into tokens, and how.
struct TokenizeRequest {
  std::string text; ///< The text to split.
  std::optional<std::string> language; ///< The text's language, or null to process it without one.
                                       ///< Required: the caller chooses.
  TokenizeRequestScheme scheme; ///< The scheme to split and normalise with.
};

/// Text to divide into tokens and sentences.
struct SegmentRequest {
  std::string text; ///< The text to divide.
  std::optional<std::string> language; ///< The text's language, or null to divide it without one.
                                       ///< Required: the caller chooses.
};

/// Two edits of one text, and the text both started from.
struct MergeTextRequest {
  std::string base; ///< The text both edits started from.
  std::string mine; ///< One edit.
  std::string theirs; ///< The other edit.
};

/// How the text is written. For markdown, headings, emphasis and link text weigh more; code, HTML,
/// link targets and markup are left out.
enum class KeyphraseRequestFormat { Plain, Markdown };

/// Text to find keyphrases in, and how many.
struct KeyphraseRequest {
  std::string text; ///< The text to read.
  std::optional<std::string> language; ///< The text's language, or null to read it without one.
                                       ///< Required: the caller chooses.
  KeyphraseRequestFormat
      format; ///< How the text is written. For markdown, headings, emphasis and link text weigh
              ///< more; code, HTML, link targets and markup are left out.
  std::int32_t limit = 10; ///< The most phrases to return.
  std::int32_t max_words = 3; ///< The most words in a phrase.
};

/// Storage provider kind.
enum class NewStorageLocationProvider { LocalDirectory, S3Compatible, GoogleDrive };

/// A portable location declaration to create.
struct NewStorageLocation {
  std::optional<std::string>
      location_id; ///< Optional imported ID; Holder makes one when omitted or empty.
  std::string project_id; ///< The owning project.
  std::string name; ///< Display name.
  NewStorageLocationProvider provider; ///< Storage provider kind.
  std::optional<std::map<std::string, std::string>>
      configuration; ///< Portable non-secret provider configuration; empty when omitted.
  std::optional<long long> created_at; ///< Imported creation time; current time when omitted.
  std::optional<long long> updated_at; ///< Imported update time; creation time when omitted.
};

/// Changes to a portable location declaration.
struct StorageLocationUpdate {
  std::optional<std::string> name; ///< Replacement display name.
  std::optional<std::map<std::string, std::string>>
      configuration; ///< Replacement configuration map.
  std::optional<long long> updated_at; ///< Update time; current time when omitted.
};

/// Which cards may match.
enum class CardReferenceResolveRequestScope { Live, Trashed, Either };

/// A reference to resolve among one project's cards.
struct CardReferenceResolveRequest {
  std::string project_id; ///< The project to search.
  std::string reference; ///< A full canonical UUID, eligible UUID prefix, or card title. A title
                         ///< matches exactly first, then ignoring case: full Unicode case folding
                         ///< with canonical normalisation, so "straße" finds "Strasse".
  CardReferenceResolveRequestScope scope; ///< Which cards may match.
};

/// The winning match kind returned by the resolver.
enum class CardReferenceCandidatesRequestMatchKind { IdPrefix, ExactTitle, TitleIgnoringCase };

/// Request a page of live matches for an ambiguous card reference.
struct CardReferenceCandidatesRequest {
  std::string project_id; ///< The project to search.
  std::string reference; ///< The reference originally passed to the resolver.
  CardReferenceCandidatesRequestMatchKind
      match_kind; ///< The winning match kind returned by the resolver.
  std::int32_t limit = 8; ///< The maximum number of candidates on this page.
  std::int32_t offset = 0; ///< The number of matching cards to skip.
};

/// script for a program, whose first block of Python is its code. Holder makes the other types
/// itself.
enum class NewCardCardType { Plain, Script };

/// A card to create.
struct NewCard {
  std::string title; ///< The card's title.
  std::string content = ""; ///< The card's body.
  std::optional<std::string>
      parent_card_id; ///< The card's parent; null or omitted for a root card.
  std::optional<double>
      sort_key; ///< The card's place among its siblings; omit to let Holder choose.
  std::optional<long long> created_at; ///< When the card was created, for imports; omit for now.
  std::optional<long long>
      updated_at; ///< When the card was last changed, for imports; omit to use created_at.
  bool written_by_ai = false; ///< Credit an assistant for this card's initial text.
  NewCardCardType card_type =
      NewCardCardType::Plain; ///< script for a program, whose first block of Python is its code.
                              ///< Holder makes the other types itself.
};

/// Changes to a card. Each field left out keeps its value.
struct CardUpdate {
  std::optional<std::string> title; ///< The card's new title.
  std::optional<std::string> content; ///< The card's new body.
  Change<std::string> parent_card_id; ///< The card's new parent; null makes it a root card.
  std::optional<double> sort_key; ///< The card's new place among its siblings.
  std::optional<long long> updated_at; ///< When the card was changed, for imports; omit for now.
  std::optional<std::string>
      base_revision; ///< The revision the new title or content was written from. Required to change
                     ///< either, unless overwrite is true.
  bool overwrite = false; ///< Replace the title and content whatever they are now, losing any
                          ///< change made since they were read. Not with base_revision.
};

/// New text for a card, and the version of the card it replaces.
struct CardVersionToKeep {
  std::string
      replaced_revision; ///< The revision the new text replaces, which is kept as a separate card.
  std::optional<std::string> title; ///< The card's new title. Left out, the title stays as it is.
  std::string content; ///< The card's new body, which can be empty.
};

/// into makes the card target_card_id's last child; before and after place it beside
/// target_card_id, as its sibling; left and right move it past its previous or next sibling, and
/// past any the main lists leave out, or for an AI card or thread any of another type; to_start and
/// to_end make it the first or last of its siblings; up_level makes it its grandparent's last
/// child.
enum class CardMoveIntent { Into, Before, After, Left, Right, ToStart, ToEnd, UpLevel };

/// Where to move a card, relative to another card or among its siblings.
struct CardMove {
  CardMoveIntent
      intent; ///< into makes the card target_card_id's last child; before and after place it beside
              ///< target_card_id, as its sibling; left and right move it past its previous or next
              ///< sibling, and past any the main lists leave out, or for an AI card or thread any
              ///< of another type; to_start and to_end make it the first or last of its siblings;
              ///< up_level makes it its grandparent's last child.
  std::optional<std::string> target_card_id; ///< The card to move into, before or after; required
                                             ///< for those intents, and ignored by the others.
  Change<std::string> parent_card_id; ///< For left, right, to_start and to_end: the parent among
                                      ///< whose children to place it, null for the root cards; omit
                                      ///< for its current parent. Ignored by the other intents.
};

/// The project a card moves to, and where that project keeps the files attached to it.
struct CardMoveToProject {
  std::string project_id; ///< The project to move the card to.
  std::optional<std::string>
      location_id; ///< The storage location, in that project, for the attached files. May be left
                   ///< out when it has only one, or when nothing is attached.
};

/// What the link points at.
enum class NewLinkTargetType { Card, AiMessage, AiThread, Resource, Identity };

/// A link to make from a card. Its source is the card it is made from.
struct NewLink {
  NewLinkTargetType target_type; ///< What the link points at.
  std::string target_id; ///< The ID of what the link points at.
  std::optional<std::string>
      target_project_id; ///< Omit for the source card's project. Only a card can be in another
                         ///< project, which need not be on this device.
  std::string kind = "ref"; ///< What the link means.
  std::optional<std::string> label; ///< A note on the link; null or omitted for none.
  std::optional<long long> created_at; ///< When the link was made, for imports; omit for now. A
                                       ///< link that already exists keeps its own.
  std::optional<bool> if_absent; ///< Make the link only if it doesn't exist yet, leaving one that
                                 ///< does as it is, label and all: for accepting a suggestion that
                                 ///< may be out of date. Omit for false.
};

/// One of a milestone's dates: a role and exactly one of a day or an instant.
struct MilestoneDate {
  std::string role; ///< What the date is for.
  std::optional<std::string> date; ///< The calendar day; present when the date is a day.
  std::optional<std::string> datetime; ///< The instant; present when the date is an instant.
};

/// A participant has no implied obligation. A responsible person owes the action to the person
/// promised_to.
enum class MilestonePersonRole { Participant, Responsible, PromisedTo };

/// One person's role on this particular milestone.
struct MilestonePerson {
  std::string identity_id; ///< A person in the card's project. A name alone cannot identify them.
  MilestonePersonRole role; ///< A participant has no implied obligation. A responsible person owes
                            ///< the action to the person promised_to.
};

/// Outstanding until explicitly completed, cancelled or skipped. Only outstanding milestones remain
/// open.
enum class MilestoneResolutionOutcome { Outstanding, Completed, Cancelled, Skipped };

/// The current outcome recorded by the user. It neither requires nor supplies a date.
struct MilestoneResolution {
  MilestoneResolutionOutcome outcome; ///< Outstanding until explicitly completed, cancelled or
                                      ///< skipped. Only outstanding milestones remain open.
};

/// A milestone to put on a card.
struct NewMilestone {
  std::vector<MilestoneDate>
      dates; ///< The milestone's dates, in order; empty for a milestone without a date.
  std::optional<std::string> kind; ///< What kind of milestone it is; null or omitted for none.
  std::optional<std::string> description; ///< A note on the milestone; null or omitted for none.
  std::optional<std::vector<MilestonePerson>> people; ///< People and their roles. Omit for none.
  std::optional<MilestoneResolution> resolution; ///< Omit for an outstanding milestone.
};

/// A change to a milestone. Each field left out keeps its value.
struct MilestoneUpdate {
  std::optional<std::vector<MilestoneDate>>
      dates; ///< The milestone's new dates, replacing all of them; empty for none.
  Change<std::string> kind; ///< What kind of milestone it is; null for none.
  Change<std::string> description; ///< A note on the milestone; null for none.
  std::optional<std::vector<MilestonePerson>>
      people; ///< Replace the people and roles. An empty list clears them. Omit to keep them.
  std::optional<MilestoneResolution>
      resolution; ///< Record or correct the outcome. Set outstanding to reopen. Omit to keep it.
};

/// A local file to import into a project resource and attach to a card.
struct AssetImportRequest {
  std::string project_id; ///< The project that will own the asset.
  std::string card_id; ///< The card to attach the imported resource to.
  std::string location_id; ///< The storage location to receive the asset.
  std::string
      source_path; ///< A local readable regular file; its path is never saved in project metadata.
};

/// A resource to make.
struct NewResource {
  std::optional<std::string> resource_id; ///< The resource's ID, for imports; omit for a new one.
  std::string type; ///< What kind of thing the resource is.
  std::string label; ///< The resource's name.
  std::optional<std::map<std::string, std::vector<std::string>>>
      metadata; ///< What is known about the resource; omit for nothing. A name without values is
                ///< left out.
  std::optional<long long> created_at; ///< When the resource was made, for imports; omit for now.
  std::optional<long long>
      updated_at; ///< When the resource was last changed, for imports; omit for when it was made.
};

/// A change to a resource. Each field left out keeps its value.
struct ResourceUpdate {
  std::optional<std::string> type; ///< What kind of thing the resource is.
  std::optional<std::string> label; ///< The resource's name.
  std::optional<std::map<std::string, std::vector<std::string>>>
      metadata; ///< Names whose values change: each name's values replace its old ones, an empty
                ///< list removes the name, and names left out are kept.
  std::optional<long long>
      updated_at; ///< When the resource was changed, for imports; omit for now.
};

/// A saved text resource at a particular revision of its project.
struct DocumentRevision {
  std::string resource_id; ///< The ID of the saved source resource.
  std::string revision_oid; ///< The full lowercase hexadecimal Git commit ID containing the source
                            ///< snapshot.
};

/// Text translated from one page of the pinned extraction.
struct TranslationPage {
  std::int32_t source_page_number{}; ///< The one-based page number in the pinned extraction.
  std::string text; ///< The translated text for this page. It may be empty.
  std::optional<bool> language_unclassified; ///< True when automatic translation kept this page
                                             ///< verbatim because its language was inconclusive.
};

/// How the translation was generated, with commit history recording later edits.
struct TranslationProvenance {
  std::string processor; ///< The tool or provider that generated the translation.
  std::string processor_version; ///< The tool or provider version used for the translation.
  std::optional<std::string> model; ///< The model used by the processor, when recorded.
  std::optional<std::string>
      instructions; ///< The instructions used to guide the translation, when recorded.
  std::optional<std::string>
      source_language; ///< The source language tag used by the engine, when recorded.
};

/// The text and provenance to save as a new translation.
struct NewTranslation {
  DocumentRevision source; ///< The exact Extraction snapshot in this project.
  std::string target_language; ///< The language tag for the translated text.
  std::vector<TranslationPage>
      pages; ///< One entry per source page, in order, including pages with empty text.
  TranslationProvenance provenance; ///< The recorded generation details for this translation.
  std::optional<std::string>
      title; ///< The translation of the original title identified by source_title.
  std::optional<std::string> source_title; ///< The original title translated by the caller,
                                           ///< independently of the page revision.
};

/// The exact asset bytes from which text was extracted.
struct ExtractionSource {
  std::string resource_id; ///< The resource that owns the source asset.
  std::string asset_id; ///< The source asset's ID.
  std::string plaintext_sha256; ///< The SHA-256 of the source bytes in lower-case hex.
};

/// The operation, tool and settings that produced this revision.
struct ExtractionProvenance {
  std::string operation; ///< The operation performed, such as pdf_embedded_text or image_ocr.
  std::string processor; ///< The name of the tool that produced the text.
  std::string processor_version; ///< The tool's version when it processed the file.
  std::string text_layout; ///< The text ordering used by the processor.
};

/// Text on a PDF page or the single page of an image asset.
struct ExtractionPage {
  std::int32_t page_number{}; ///< The one-based position of the page in the source.
  std::string text; ///< The UTF-8 text extracted from the page.
};

/// A source page whose text came from OCR.
struct OcrPage {
  std::int32_t page_number{}; ///< The one-based position of the recognized page.
};

/// Tesseract settings and source pages with recognized text.
struct OcrProvenance {
  std::string processor_version; ///< The Tesseract version used to recognize the text.
  std::string language; ///< The Tesseract language configuration used for recognition.
  std::vector<OcrPage> pages; ///< Source pages whose saved text came from OCR, in source order.
};

/// Text extracted locally from one attachment, before saving to the project.
struct AutomaticExtraction {
  ExtractionSource source; ///< The exact asset bytes that were processed.
  ExtractionProvenance provenance; ///< The operation, processor and layout used.
  std::vector<ExtractionPage> pages; ///< All pages in order, including empty ones.
  std::optional<OcrProvenance> ocr; ///< Recognition details when pages were read by OCR.
  std::optional<bool>
      defer_blank_pdf_pages; ///< Mark blank PDF pages as pending because recognition was disabled.
  std::optional<std::string>
      base_revision; ///< The revision to complete when filling deferred OCR pages.
  std::optional<std::string> page_layout_title; ///< A title candidate inferred from first-page PDF
                                                ///< text bounds, when available.
};

/// How the project's files are stored.
enum class NewProjectPrivacyMode { EncryptedGit, Plain };

/// How to generate the project's ID and new card IDs. UUIDv7 IDs sort by creation time. Choose
/// UUIDv4 for randomly ordered IDs that contain no timestamp. An explicitly supplied project ID
/// stays as given.
enum class NewProjectIdScheme { Uuid7, Uuid4 };

/// A project to make.
struct NewProject {
  std::optional<std::string> project_id; ///< The project's ID, for imports; omit for a new one.
  std::string name; ///< The project's name.
  std::optional<std::string>
      root_path; ///< The directory for the project's repository, an absolute path; omit for one
                 ///< under this device's projects directory, named for the project.
  std::optional<std::string>
      git_remote_url; ///< The Git remote to sync with; null or omitted for none. One Git does not
                      ///< accept is an invalid argument.
  std::optional<std::string>
      git_provider; ///< Who hosts the Git remote; null or omitted when unknown.
  NewProjectPrivacyMode privacy_mode =
      NewProjectPrivacyMode::EncryptedGit; ///< How the project's files are stored.
  std::optional<long long>
      created_at; ///< When the project was made, for imports, after the epoch; omit for now.
  std::optional<long long> updated_at; ///< When the project's settings last changed, for imports,
                                       ///< after the epoch; omit for when it was made.
  NewProjectIdScheme id_scheme =
      NewProjectIdScheme::Uuid7; ///< How to generate the project's ID and new card IDs. UUIDv7 IDs
                                 ///< sort by creation time. Choose UUIDv4 for randomly ordered IDs
                                 ///< that contain no timestamp. An explicitly supplied project ID
                                 ///< stays as given.
};

/// A change to a project's settings. Each field left out keeps its value.
struct ProjectUpdate {
  std::optional<std::string> name; ///< The project's name.
  Change<std::string> git_remote_url; ///< The Git remote to sync with; null for none.
  Change<std::string> git_provider; ///< Who hosts the Git remote; null when unknown.
};

/// A change to a project's shared settings. Each field left out keeps its value.
struct ProjectSettingsUpdate {
  std::optional<bool>
      card_titles_in_git_history; ///< Whether Git's own history names cards, files and storage
                                  ///< locations as people do. This only affects changes made from
                                  ///< now on: what is in the history already stays as it is.
};

/// A device given access to a project's Git repository, such as a collaborator's phone added as a
/// deploy key.
///
/// Kept in the project, one file per device, so every device of the project sees it after a sync.
struct ProjectDevice {
  long long deploy_key_id{}; ///< The access key's ID on the Git host.
  std::string key_fingerprint; ///< The fingerprint of the device's public key, such as SHA256:...
  std::optional<std::string>
      repository; ///< The repository the key was added to, such as owner/repo on the Git host,
                  ///< since a project's remote can change; null when unknown, so taken as the
                  ///< project's remote.
  std::optional<std::string>
      device_name; ///< The device's name as its request gave it; null when it gave none.
  std::optional<long long>
      host_user_id; ///< The numeric ID of the account on the Git host that asked for the device,
                    ///< which never changes; null when the request came without one, such as a key
                    ///< pasted by hand.
  std::optional<std::string>
      host_login; ///< That account's login when the device was added; null with host_user_id.
  std::optional<std::int32_t> request_number; ///< The number of the request on the Git host, such
                                              ///< as an issue's; null when there was none.
  long long added_at{}; ///< When the device was added.
  std::optional<std::string>
      added_by; ///< The login of the account that added it; null when unknown.
};

/// Ask for a repair plan, or apply it.
struct HierarchyRepairRequest {
  bool apply = false; ///< Apply the repair. Without it, only report.
};

/// The project whose files should be read into the database.
struct RebuildRequest {
  std::string project_id; ///< The project to rebuild.
};

/// The new project's privacy mode.
enum class RecoverySnapshotRestorePrivacyMode { EncryptedGit, Plain };

/// A snapshot to restore into a new project.
struct RecoverySnapshotRestore {
  std::string project_name; ///< The new project's name.
  RecoverySnapshotRestorePrivacyMode privacy_mode; ///< The new project's privacy mode.
  std::string snapshot; ///< All lines from read_recovery_snapshot, separated by newlines.
  std::string commit_message; ///< The message of the commit that adds the restored cards.
};

/// Its privacy mode.
enum class BackupRestorePrivacyMode { EncryptedGit, Plain };

/// A device's backup of one project, to bring back.
struct BackupRestore {
  std::string project_name; ///< The project's name when the backup was made.
  BackupRestorePrivacyMode privacy_mode; ///< Its privacy mode.
  bool is_home{}; ///< Whether it was that device's Home.
  std::string snapshot; ///< All lines from read_recovery_snapshot, separated by newlines. It may
                        ///< have been cut short.
  std::optional<std::string> commit; ///< The commit of the last page in the backup.
  std::optional<std::string> synced_commit; ///< The synced_commit of the first page in the backup.
  std::string commit_message; ///< The message of the commit that adds the restored cards.
};

/// Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its
/// owner keeps, to open the project again on a device of their own.
enum class RecoveryTokenExportRequestPurpose { Share, Recover };

/// Password for the file, and who the file is for.
struct RecoveryTokenExportRequest {
  std::string pin; ///< Password that will open the file, as typed: Core ignores spaces, invisible
                   ///< characters and the case of A to Z. At least 12 characters without those.
                   ///< Ignored, and may be empty, for a plain project, whose file holds no key.
  RecoveryTokenExportRequestPurpose purpose =
      RecoveryTokenExportRequestPurpose::Share; ///< Share for a file someone else will open, which
                                                ///< a Home never has: a Conflict. Recover for one
                                                ///< its owner keeps, to open the project again on a
                                                ///< device of their own.
};

/// Password and recovery key message to restore.
struct RecoveryTokenImportRequest {
  std::string
      pin; ///< Password the file was made with, as typed; Core ignores the same differences as when
           ///< exporting. Ignored, and may be empty, for a plain project, whose file holds no key.
  std::string recovery_token; ///< A Holder Message (.holder) of type recovery.key.
};

/// A message to read.
struct HolderMessageRead {
  std::string message; ///< The message as its file holds it.
};

/// A device asking to be added to a project's repository with its own SSH key.
struct DeviceRequest {
  std::string public_key; ///< The device's OpenSSH public key line, without a comment.
  std::optional<std::string> device_name; ///< The device's name, as its owner would know it.
  std::optional<std::string>
      repository; ///< The repository as owner/repo, when the device knows it.
};

/// A device request to write as a message.
struct DeviceRequestMessageRequest {
  DeviceRequest request; ///< What the device asks.
  std::optional<std::string> project_id; ///< The project the request is about.
  std::optional<std::string>
      project_name; ///< The project's name, shown to whoever opens the message.
};

/// Text that may hold a device request, such as a pasted message.
struct DeviceRequestText {
  std::string text; ///< The text.
};

/// A device request's issue, as the Git host reports it now.
struct DeviceRequestIssue {
  long long author_id{}; ///< The numeric ID of the account that filed it, which never changes.
  bool open{}; ///< Whether it is open.
  std::vector<std::string> labels; ///< Its labels' names.
  std::string body; ///< Its body.
};

/// What a decision to add a device rests on.
struct DeviceRequestCheck {
  std::string repository; ///< The repository the issue is on, as owner/repo.
  long long shown_author_id{}; ///< The account that filed the request, as the owner was shown it.
  DeviceRequest shown_request; ///< The request, as the owner was shown it.
  DeviceRequestIssue issue; ///< The issue, fetched again for this decision.
  bool automatic{}; ///< Whether the device would be added without the owner looking. An edited
                    ///< issue is then left for them.
  std::optional<bool> edited; ///< Whether the issue was edited after it was filed; null when that
                              ///< couldn't be confirmed. Only an automatic decision uses it.
  std::optional<std::string> permission; ///< The author's permission on the repository now, as the
                                         ///< host names it; null when it couldn't be confirmed.
};

/// An account on the Git host.
struct GitHostAccount {
  long long account_id{}; ///< Its numeric ID, which never changes.
  std::string login; ///< Its login now.
};

/// A device's key to describe.
struct DeviceKeyDescriptionRequest {
  DeviceRequest request; ///< The device's request. Its own repository is not used.
  std::string repository; ///< The repository the key is for, as owner/repo.
  std::optional<GitHostAccount> account; ///< The account that asked, as the host reports it; null
                                         ///< for a key that came without one, such as in a file.
};

/// A deploy key as the Git host lists it.
struct RepositoryDeviceKey {
  long long deploy_key_id{}; ///< Its ID on the host.
  std::string title; ///< Its title.
};

/// A repository's deploy keys.
struct RepositoryDeviceKeys {
  std::vector<RepositoryDeviceKey> keys; ///< The keys, as the host lists them.
};

/// What a search for leftover keys compares.
struct LeftoverDeviceKeySearch {
  std::vector<RepositoryDeviceKey> keys; ///< The repository's deploy keys, as the host lists them.
  std::vector<GitHostAccount> members; ///< The repository's direct collaborators, with its owner.
                                       ///< Only their IDs are compared, as logins can change.
};

/// Title and body to keep on the original card.
struct ConflictResolution {
  std::string review_token; ///< The token returned with the reviewed comparison.
  std::string title; ///< The replacement title.
  std::string content; ///< The replacement card content, which can be empty.
};

/// The reviewed pair and the title the preserved copy keeps as a card of its own.
struct SeparateConflictCopyRequest {
  std::string review_token; ///< The token returned with the reviewed comparison.
  std::string title; ///< The copy's new title, usually without the "(conflicted copy)" suffix.
};

/// What the link points at.
enum class ConflictCopyLinkTargetTargetType { Card, AiMessage, AiThread, Resource, Identity };

/// One of the copy's own links, as the cleanup review listed it in copy_links.
struct ConflictCopyLinkTarget {
  std::string target_project_id; ///< The project of what the link points at.
  ConflictCopyLinkTargetTargetType target_type; ///< What the link points at.
  std::string target_id; ///< The ID of what the link points at.
  std::string kind; ///< What the link means.
};

/// One milestone from the cleanup review's copy_milestones.
struct ConflictCopyMilestoneChoice {
  std::string milestone_id; ///< The milestone's ID on the copy.
};

/// One tag from the cleanup review's copy_tags.
struct ConflictCopyTagChoice {
  std::string tag; ///< The tag, without its #.
};

/// One card from the cleanup review's children.
struct ConflictCopyChildChoice {
  std::string card_id; ///< The child's ID.
};

/// A card's link to the copy, as the cleanup review listed it in backlinks.
struct ConflictCopyBacklinkSource {
  std::string source_project_id; ///< The project of the card the link is from.
  std::string source_id; ///< The card the link is from.
  std::string kind; ///< What the link means.
};

/// Confirmation of the cleanup effects returned when the resolution was saved, and which of the
/// copy's own details to carry over to the original first. Everything named must be in the reviewed
/// cleanup; anything not carried over stays with the copy in Trash.
struct TrashConflictCopyRequest {
  std::string cleanup_token; ///< The token returned with the cleanup review.
  std::optional<std::vector<ConflictCopyLinkTarget>>
      carry_links; ///< Links from copy_links to make on the original, with their labels.
  std::optional<std::vector<ConflictCopyMilestoneChoice>>
      carry_milestones; ///< Milestones from copy_milestones to put on the original, as new
                        ///< milestones with the same dates.
  std::optional<std::vector<ConflictCopyTagChoice>>
      carry_tags; ///< Tags from copy_tags to add to the original.
  std::optional<std::vector<ConflictCopyChildChoice>>
      adopt_children; ///< Children of the copy to move under the original instead of up a level.
  std::optional<std::vector<ConflictCopyBacklinkSource>>
      retarget_backlinks; ///< Card links from backlinks to point at the original instead of the
                          ///< copy.
};

/// How to push.
struct PushOptions {
  std::optional<std::string> branch; ///< The branch to push; omit for the repository's default.
  bool set_upstream = true; ///< Whether the remote branch becomes the local branch's upstream.
};

/// A remote to test.
struct RemoteTest {
  std::optional<std::string> remote_url; ///< The Git remote to test; omit for the project's own.
};

/// Confirm, correct or clear the owner's choice without changing earlier claims.
struct MyIdentityChoice {
  std::optional<std::string>
      expected_identity_id; ///< The previous choice, or null if none was set.
  std::optional<std::string>
      identity_id; ///< An existing person in this project, or null to clear the choice.
};

/// Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit.
enum class MyCommitAuthorChoiceMode { Automatic, Anonymous, Git, Github, Custom, Pseudonym };

/// Confirm an exact preview or provide a custom pair. This never publishes an attribution claim.
struct MyCommitAuthorChoice {
  std::optional<std::string>
      expected_revision; ///< Revision read before choosing. Null if no preference was saved.
  MyCommitAuthorChoiceMode
      mode; ///< Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit.
  std::string name; ///< Exact Git name to accept.
  std::string email; ///< Exact address to accept. Holder's fallback is reserved for anonymous or
                     ///< automatic credit.
};

/// Select a display name only if the previous choice is still current.
struct PreferredName {
  std::optional<std::string>
      expected_claim_id; ///< The preferred claim ID last read, or null if none was chosen.
  std::optional<std::string>
      claim_id; ///< A live known_as claim about this person, or null to clear the choice.
};

/// The kind of object being referenced.
enum class ClaimReferenceObjectType { Identity, Card, Resource, Claim };

/// An object in the enclosing claim's project. Its kind and ID together identify it there.
struct ClaimReference {
  ClaimReferenceObjectType object_type; ///< The kind of object being referenced.
  std::string object_id; ///< The object's ID within that kind, preserved even if the object becomes
                         ///< unavailable.
};

/// Selects a text value.
enum class ClaimTextKind { Text };

/// A literal spelling, such as a name or email address.
struct ClaimText {
  ClaimTextKind kind; ///< Selects a text value.
  std::string text; ///< The text as recorded, retaining the original spelling.
};

/// Selects an account value.
enum class ClaimAccountKind { Account };

/// Whether the service assigned a stable account ID or only a login is known.
enum class ClaimAccountIdentifierType { Id, Login };

/// An external account identifier scoped to a particular service and installation.
struct ClaimAccount {
  ClaimAccountKind kind; ///< Selects an account value.
  std::string service; ///< The service, such as github or gitlab.
  std::string host; ///< The service host, such as github.com or git.example.org.
  ClaimAccountIdentifierType identifier_type; ///< Whether the service assigned a stable account ID
                                              ///< or only a login is known.
  std::string identifier; ///< The account ID or login as text, scoped to this service and host.
};

/// Selects a reference value.
enum class ClaimRelationshipKind { Reference };

/// A relationship from the subject to another object.
struct ClaimRelationship {
  ClaimRelationshipKind kind; ///< Selects a reference value.
  ClaimReference target; ///< The other end of the relationship.
};

using ClaimValue = std::variant<ClaimText, ClaimAccount, ClaimRelationship>;

/// Selects a period with a known start.
enum class ClaimFromKind { From };

/// A period with a known beginning and possibly a known length.
struct ClaimFrom {
  ClaimFromKind kind; ///< Selects a period with a known start.
  long long valid_from{}; ///< The first second for which the assertion applies.
  std::optional<long long>
      duration_seconds; ///< The length of the period in seconds, or null if its end is unknown.
};

/// Selects a period with only a known end.
enum class ClaimUntilKind { Until };

/// A period whose end alone is known.
struct ClaimUntil {
  ClaimUntilKind kind; ///< Selects a period with only a known end.
  long long valid_until{}; ///< The first second for which the assertion no longer applies.
};

using ClaimValidity = std::variant<ClaimFrom, ClaimUntil>;

/// An assertion to record. Holder supplies the project, ID and recording time.
struct NewClaim {
  ClaimReference subject; ///< Who or what the assertion concerns.
  std::string
      property; ///< Use known_as with a text value and an Identity subject for a name or alias.
  ClaimValue value; ///< The asserted value or the other end of a relationship.
  std::optional<ClaimValidity> validity; ///< When the assertion applies. A former name can have an
                                         ///< end date and still be an alias.
  std::optional<std::string> asserted_by; ///< Who made this assertion, if known.
  std::optional<ClaimReference> source; ///< The evidence for this particular assertion, if known.
  std::optional<std::string> corrects; ///< An earlier assertion about this subject and property. It
                                       ///< remains available independently.
};

/// One explicit association for an exact Git author name and address in this project.
struct GitAuthorConfirmation {
  std::string identity_id; ///< The person the user identified.
  std::string name; ///< Author name exactly as recorded.
  std::string email; ///< Author address exactly as recorded. The Holder fallback is reserved.
  std::optional<ClaimValidity>
      validity; ///< Optional period of authorship. A start is inclusive and an end exclusive.
  std::optional<ClaimReference> source; ///< Optional supporting evidence, such as a card or an
                                        ///< independently verified account claim.
  std::optional<std::string> asserted_by; ///< Who confirmed this association, if known.
};

/// One recorded author pair and all live claims seen during review, including other periods.
struct ReviewedGitAuthor {
  std::string name; ///< Exact name from list_git_authors.
  std::string email; ///< Exact address from the same commit.
  std::vector<std::string> expected_claim_ids; ///< All live git_author claim IDs for this pair in
                                               ///< claim ID order, empty for an unlinked pair.
};

/// Correct and withdraw operate on one pair and require previous_claim_id.
enum class GitAuthorReviewAction { Link, Correct, Withdraw };

/// One confirmed review. Apply all links, any new person and any withdrawal together.
struct GitAuthorReview {
  GitAuthorReviewAction
      action; ///< Correct and withdraw operate on one pair and require previous_claim_id.
  std::string expected_head_oid; ///< Project HEAD from list_git_contributors when the affected
                                 ///< commits were reviewed.
  std::vector<ReviewedGitAuthor>
      authors; ///< Distinct author pairs. A link can credit several pairs to the same person.
  std::optional<std::string> previous_claim_id; ///< Withdraw this association. A replacement cites
                                                ///< it in corrects and keeps the exact pair.
  std::optional<std::string> identity_id; ///< Credit this existing project person. For a new person
                                          ///< supply new_name instead.
  std::optional<std::string>
      new_name; ///< Create a person with this preferred name as part of the confirmed change.
  std::optional<ClaimValidity>
      validity; ///< Period for the new links, from an inclusive start to an exclusive end.
  std::optional<std::string>
      asserted_by; ///< Reviewer to cite on the new assertions, only with explicit consent.
  std::optional<ClaimReference> source; ///< Optional evidence to cite on the new Git author claims.
};

/// Ask whether two existing records in this project describe the same person.
struct IdentityMatchProposal {
  std::string other_id; ///< The second Identity, distinct from the first.
  std::optional<ClaimReference> source; ///< Evidence for the proposal, such as a card or a letter.
  std::optional<std::string> asserted_by; ///< Who proposed the match, if known.
};

/// Confirm or decline the proposed association.
enum class IdentityMatchReviewDecision { Confirm, Decline };

/// One independent decision about a particular proposal.
struct IdentityMatchReview {
  IdentityMatchReviewDecision decision; ///< Confirm or decline the proposed association.
  std::optional<ClaimReference> source; ///< Evidence for this decision.
  std::optional<std::string> asserted_by; ///< Who made this decision, if known.
};

/// A specific entry in the Resource metadata the caller inspected.
struct ResourceCredit {
  std::string field; ///< The metadata name, such as author.
  std::int32_t index{}; ///< Zero-based position in that field's ordered values.
  std::string
      text; ///< The exact spelling at this position. A change before saving causes a conflict.
};

/// This person's role on this Resource.
enum class NewResourceAttributionRole { Creator, Sender, Recipient, DepictedPerson };

/// An explicit match between a Resource and one person in this project.
struct NewResourceAttribution {
  std::string identity_id; ///< The person the caller has identified.
  NewResourceAttributionRole role; ///< This person's role on this Resource.
  std::optional<ResourceCredit>
      credit; ///< Quote a metadata entry in a separate text claim cited by this attribution.
  std::optional<ClaimReference>
      source; ///< Supporting evidence. With a credit, the credit claim cites this source.
  std::optional<std::string> asserted_by; ///< Who made this assertion, if known.
  std::optional<std::string> replaces; ///< Withdraw this live attribution for the same Resource and
                                       ///< role as part of saving its correction.
};

/// Terms to count across one project's cards, in one language.
struct TermStatisticsRequest {
  std::string project_id; ///< The project whose cards to count.
  std::optional<std::string>
      language; ///< The language to tokenise the cards with, or null to tokenise them without one.
                ///< Counts are kept by the primary subtag, so en and en-GB share them. Required:
                ///< the caller chooses.
  std::vector<std::string> terms; ///< At most 1,000 terms, together at most 64 KiB, as tokenize's
                                  ///< stems scheme normalises them: lookups are exact.
  std::int32_t budget_ms =
      2000; ///< How long to spend counting cards that changed, in milliseconds. At least one card
            ///< is counted, and a call may pass its budget by one card's counting and one save. A
            ///< caller that must keep other writes waiting briefly, such as Android's save lane,
            ///< asks for short reads in turn. With 0, nothing is counted and nothing is written,
            ///< for a caller that may not write: counts that are behind, or were never made, are
            ///< incomplete.
};

/// A card to find keyphrases in, weighed against its project.
struct CardKeyphrasesRequest {
  std::string project_id; ///< The card's project.
  std::string card_id; ///< The card.
  std::optional<std::string> language; ///< The card's language, or null to read it without one.
                                       ///< Required: the caller chooses.
  std::int32_t limit = 10; ///< The most phrases to return.
  std::int32_t max_words = 3; ///< The most words in a phrase.
  std::int32_t budget_ms =
      2000; ///< How long to spend counting the project's cards that changed, as get_term_statistics
            ///< does, in milliseconds. At least one card is counted, and a call may pass its budget
            ///< by one card's counting and one save. A caller that must keep other writes waiting
            ///< briefly, such as Android's save lane, asks for short reads in turn. With 0, nothing
            ///< is counted and nothing is written, for a caller that may not write: counts that are
            ///< behind, or were never made, are incomplete.
};

/// A card to find similar cards to, within its project.
struct SimilarCardsRequest {
  std::string project_id; ///< The card's project.
  std::string card_id; ///< The card.
  std::optional<std::string> language; ///< The card's language, or null to read it without one.
                                       ///< Required: the caller chooses.
  std::int32_t limit = 10; ///< The most cards to return.
  std::int32_t budget_ms =
      2000; ///< How long to spend counting the project's changed cards, in milliseconds, as
            ///< get_card_keyphrases does: with 0, nothing is counted and nothing is written.
            ///< Comparing cards isn't budgeted, but stops early while people's work is waiting.
};

/// A card to suggest tags and links for, from its project's own vocabulary.
struct CardConnectionsRequest {
  std::string project_id; ///< The card's project.
  std::string card_id; ///< The card.
  std::optional<std::string> language; ///< The card's language, or null to read it without one.
                                       ///< Required: the caller chooses.
  std::int32_t limit = 10; ///< The most tags, and the most links, to suggest.
  std::int32_t budget_ms =
      2000; ///< How long to spend counting the project's changed cards, in milliseconds, as
            ///< get_card_keyphrases does: with 0, nothing is counted and nothing is written.
            ///< Matching isn't budgeted: it starts afresh each call, so a budget would keep a large
            ///< project from ever being matched in full. It stops early, between batches of tags
            ///< and titles, only while people's work is waiting.
};

/// A run of the input text, by UTF-8 byte offsets.
struct Span {
  std::int32_t start{}; ///< Offset of the run's first byte.
  std::int32_t end{}; ///< Offset just past the run's last byte.
};

/// The tokens and sentences of one input text, in order.
struct Segmentation {
  std::string segmenter; ///< What divided the text: the host's segmenter, such as ICU's, or core's
                         ///< own fallback.
  std::vector<Span>
      tokens; ///< Every run of the text that isn't whitespace: each word, number, punctuation mark,
              ///< symbol and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a
              ///< token becomes a token of its own, as does a punctuation mark beside it. Only
              ///< whitespace lies between them. Emoji and symbols beside a word are tokens of their
              ///< own, as in "shoes" and "❤️", or "#" and "hashtag": a card's tags come from its tag
              ///< operations, not from here. So are numbers words don't hold, such as ², ½ and ①.
  std::vector<Span> sentences; ///< Each sentence, without the spaces around it.
};

/// The version of the core library loaded.
struct CoreVersion {
  std::string version; ///< The whole version, such as 1.4.2.
  std::int32_t major{}; ///< Its major number.
  std::int32_t minor{}; ///< Its minor number.
  std::int32_t patch{}; ///< Its patch number.
};

/// What rebuilding a data directory's database from its project files found, or would find.
struct DatabaseRebuildReport {
  bool dry_run{}; ///< Whether the database was left as it was and only counted.
  std::string previous_health; ///< The old database's state: healthy, missing, corrupt or stale.
  std::int32_t projects{}; ///< Projects read.
  std::int32_t cards{}; ///< Cards read.
  std::int32_t ai_threads{}; ///< AI threads read.
  std::int32_t ai_messages{}; ///< AI messages read.
  std::int32_t resources{}; ///< Resources read.
  std::int32_t assets{}; ///< Assets read.
  std::int32_t placements{}; ///< Asset placements read.
  std::int32_t locations{}; ///< Storage locations read.
  std::int32_t quarantined_cards{
  }; ///< Cards left out because their file is missing; each is logged beside the database.
  std::optional<std::string> backup_path; ///< Where the old database was kept; null when there was
                                          ///< none to keep, or on a dry run.
};

/// Outcome of the bounded search.
enum class PlanStatus { Found, Unreachable, BudgetExhausted };

/// The result of searching from the supplied State.
struct Plan {
  PlanStatus status; ///< Outcome of the bounded search.
  std::vector<std::string>
      action_ids; ///< Ordered steps. Empty when the Goal already holds or no plan was found.
};

/// What the token is, so callers can keep only the kinds they need.
enum class TokenKind { Word, Number, Punctuation, Symbol, Emoji };

/// One token of the input text.
struct Token {
  std::int32_t start{}; ///< Offset of the token's first byte in the UTF-8 input.
  std::int32_t end{}; ///< Offset just past the token's last byte.
  std::string text; ///< The token as it appears in the input.
  TokenKind kind; ///< What the token is, so callers can keep only the kinds they need.
  std::string
      normalized; ///< The token as the scheme compares it. index keeps at most the whole characters
                  ///< within the first 32,768 bytes, the most of a term search stores. segments
                  ///< case-folds words and numbers; stems case-folds them, then stems words when
                  ///< the language has a stemmer. Other kinds keep their text as written.
  bool stopword{}; ///< Whether the token is a word on the language's stopword list, such as "the"
                   ///< or "und", so callers can set aside words that carry little meaning. Only
                   ///< segments and stems mark them, and only when the language has a list
                   ///< (Snowball's, in contract/data/stopwords); false otherwise.
};

/// The scheme that produced the tokens.
enum class TokenizationScheme { Index, Segments, Stems };

/// The tokens of one input text, in order.
struct Tokenization {
  TokenizationScheme scheme; ///< The scheme that produced the tokens.
  std::optional<std::string> language; ///< The language the request gave, or null when it gave none
                                       ///< and for index, which uses none.
  std::optional<std::string>
      stemmer; ///< The code that chose the stemmer stems used, the language's primary subtag such
               ///< as en, or null when it had none: for segments and index, and for stems without a
               ///< language Snowball knows.
  std::optional<std::string>
      stopwords; ///< The ISO 639-1 code of the stopword list the scheme used, such as no for nb, or
                 ///< null when it had none: for index, and without a language that has a list.
  std::optional<std::string> segmenter; ///< What divided the text, as segment reports it, or null
                                        ///< for index, which divides it as search does.
  std::int32_t version{
  }; ///< Holder's version of its schemes, raised whenever their splitting, folding, stemming or
     ///< stopwords change, so stored results can tell they are stale.
  std::string
      unicode_version; ///< The Unicode version core's character data follows, such as 16.0.0.
  std::vector<Token>
      tokens; ///< Every token, in input order: for segments and stems, everything but spaces.
  std::optional<std::vector<Span>>
      sentences; ///< Each sentence, as segment finds them, or null for index.
};

/// Two edits of one text, merged.
struct MergedText {
  std::optional<std::string> text; ///< The text with both edits; null when they clash, changing the
                                   ///< same lines or lines next to each other.
};

/// One phrase that says what the text is about.
struct Keyphrase {
  std::string text; ///< The phrase as written most often, its words joined by single spaces: what
                    ///< to show people, never a stem.
  std::string key; ///< The phrase's words as tokenize's stems scheme normalises them, joined by
                   ///< single spaces: the same for "Search indexes" and "search index", and
                   ///< comparable with term statistics.
  double score{}; ///< How well the phrase describes the text, above 0 and below 1, higher being
                  ///< better. Comparable within one result, not across texts.
  std::vector<Span> occurrences; ///< Where the phrase occurs, in text order, from its first word's
                                 ///< start to its last word's end.
};

/// The best phrases of one input text, best first.
struct Keyphrases {
  std::optional<std::string> language; ///< The language the request gave.
  std::optional<std::string>
      stemmer; ///< The code that chose the stemmer keys use, as tokenize's stems scheme reports it.
  std::optional<std::string> stopwords; ///< The stopword list phrases may not begin or end with, as
                                        ///< tokenize's stems scheme reports it.
  std::string segmenter; ///< What divided the text, as segment reports it.
  std::int32_t version{}; ///< Holder's version of keyphrase extraction, raised whenever its
                          ///< candidates, scoring or merging change.
  std::int32_t text_version{
  }; ///< The version of the stems scheme keys come from, as tokenize reports it.
  std::string
      unicode_version; ///< The Unicode version core's character data follows, such as 16.0.0.
  std::vector<Keyphrase> keyphrases; ///< The phrases, best first; equal scores in text order.
};

/// Storage provider kind.
enum class ProjectStorageLocationProvider { LocalDirectory, S3Compatible, GoogleDrive };

/// A portable declaration with this device's binding status.
struct ProjectStorageLocation {
  std::string location_id; ///< The location's ID.
  std::string project_id; ///< The owning project.
  std::string name; ///< Display name.
  ProjectStorageLocationProvider provider; ///< Storage provider kind.
  std::map<std::string, std::string> configuration; ///< Portable non-secret provider configuration.
  bool bound{}; ///< Whether this device has a private binding.
  std::optional<std::string>
      binding_preview; ///< Safe binding display text, or null; credentials are never returned.
  long long created_at{}; ///< When the declaration was created.
  long long updated_at{}; ///< When the declaration was last updated.
};

/// A project's storage locations, with this device's binding status, and this device's preferred
/// one.
struct StorageLocationList {
  std::vector<ProjectStorageLocation>
      data; ///< The project's locations, most recently updated first; none for a project with none,
            ///< or one this device does not have.
  std::optional<std::string> preferred_location_id; ///< This device's preferred location for the
                                                    ///< project; null when it has none.
};

/// The location affected by an action.
struct LocationDeleteResult {
  std::string location_id; ///< The affected location ID.
};

/// A tag written in a card's content.
struct TagOccurrence {
  std::string tag; ///< The normalized tag.
  long long byte_start{}; ///< Inclusive byte offset of the leading # in the content.
  long long byte_end{}; ///< Exclusive byte offset after the tag's name.
};

/// What an AI card was asked, what answered, and how that ended. The answer is the card's content.
struct CardPrompt {
  std::string prompt; ///< What was asked.
  std::optional<std::string> provider; ///< The service that answered, or null when it isn't known.
  std::optional<std::string> model; ///< The model that answered, or null when it isn't known.
  std::optional<std::string>
      outcome; ///< How the run ended: answered; length, filtered or other when the service stopped
               ///< before the reply was finished; declined when the reply is the model's
               ///< explanation for not answering; or failed. Null while it runs, or if Holder
               ///< stopped before it ended.
  std::optional<std::string> failure; ///< Why a failed run failed, in Holder's words.
  std::optional<std::string>
      proposal; ///< Holder's details, as JSON, of the changes the reply proposes for a person to
                ///< review; null when it proposes none.
};

/// Everything about a card except its content.
struct CardMetadata {
  std::string card_id; ///< The card's ID.
  std::string project_id; ///< The project the card belongs to.
  std::string title; ///< The card's title.
  std::string rel_path; ///< The card's file, relative to the project's root.
  std::optional<std::string> parent_card_id; ///< The card's parent; null for a root card.
  double sort_key{}; ///< The card's place among its siblings; lower comes first.
  long long created_at{}; ///< When the card was created.
  long long updated_at{}; ///< When the card was last changed.
  std::optional<long long>
      deleted_at; ///< When the card was moved to the trash; null when it is not in the trash.
  std::optional<std::string>
      card_type; ///< What kind of card this is: null for a plain card, ai for a prompt and its
                 ///< reply, thread for the parent of a conversation's cards, and script for a
                 ///< program. It is set when the card is made. A newer Holder may write others:
                 ///< show such a card, but don't offer to edit it.
};

/// A card, with its content and tags.
struct Card : CardMetadata {
  std::string content; ///< The card's body.
  std::string revision; ///< Which saved state of the card this is. Send it as base_revision when
                        ///< changing the title or content.
  std::vector<std::string> tags; ///< The card's normalized tags: those Holder keeps with the card,
                                 ///< and those written in its content. Tags written in an AI card's
                                 ///< or a thread's content don't count, as nobody chose them.
  std::vector<TagOccurrence>
      tag_occurrences; ///< Each tag written in the content that counts as the card's, in order.
  std::vector<std::string> removable_tags; ///< The tags remove_card_tag would take off the card:
                                           ///< those not written in its content. A tag written in
                                           ///< the content stays until the content is edited.
  std::optional<CardPrompt> prompted; ///< The prompt behind the card's content; null for a card
                                      ///< with none, such as a plain one.
  bool written_by_ai{}; ///< Whether the title and body still match text credited to an assistant.
                        ///< An attribution, never a permission.
};

/// Whether this step names the project or a card.
enum class CardBreadcrumbKind { Project, Card };

/// One project or live card in a card's path from its project root.
struct CardBreadcrumb {
  CardBreadcrumbKind kind; ///< Whether this step names the project or a card.
  std::string id; ///< The project or card ID.
  std::string title; ///< The project or card title.
};

/// Just enough to name a card, as in a reference or a backlink.
struct CardSummary {
  std::string card_id; ///< The card's ID.
  std::string title; ///< The card's title.
  std::optional<long long>
      deleted_at; ///< When the card was moved to the trash; null when it is not in the trash.
};

/// The cards around a live card: edited just before and after it, and beside it among its siblings.
struct CardNeighbours {
  std::optional<CardSummary>
      newer; ///< The live card in the project edited next after this one; null when this one was
             ///< edited last. Cards edited in the same second are ordered by card ID.
  std::optional<CardSummary> older; ///< The live card in the project edited just before this one;
                                    ///< null when this one was edited first.
  std::optional<CardSummary> next_sibling; ///< The live sibling after this one, in sibling order;
                                           ///< null when it is the last.
  std::optional<CardSummary> previous_sibling; ///< The live sibling before this one, in sibling
                                               ///< order; null when it is the first.
};

/// A card that matches a reference.
struct CardReferenceCandidate {
  std::string card_id; ///< The card's canonical full UUID.
  std::string title; ///< The card's title.
  std::optional<long long> deleted_at; ///< When the card entered Trash, or null while live.
};

/// The resolution outcome.
enum class CardReferenceResolveDataStatus { Resolved, Ambiguous, NotFound };

/// A resolved, ambiguous, or absent card reference.
struct CardReferenceResolveData {
  CardReferenceResolveDataStatus status; ///< The resolution outcome.
  std::optional<std::string>
      match_kind; ///< How a reference matched: full_id, id_prefix, exact_title or
                  ///< title_ignoring_case. Absent when no card matched.
  std::optional<CardReferenceCandidate> card; ///< The matching card for a resolved reference.
  std::optional<std::vector<CardReferenceCandidate>>
      candidates; ///< Two candidate cards for an ambiguous reference.
};

/// Live candidates ordered by full card ID.
struct CardReferenceCandidatePage {
  std::vector<CardReferenceCandidate> candidates; ///< The matching cards on this page.
  std::optional<std::int32_t>
      next_offset; ///< Offset for the next page, absent when there are no more matches.
};

/// A card in a listing.
struct CardListItem : CardMetadata {
  std::optional<std::int32_t> child_count; ///< The card's live children; present when asked for.
  std::optional<std::string> content; ///< The card's body; present when asked for.
  std::optional<std::string> revision; ///< The revision the content came from; present with it.
  std::optional<CardPrompt> prompted; ///< What an AI card was asked and how that ended; present
                                      ///< with the content, for AI cards only.
};

/// A card's two versions, each now a card.
struct KeptCardVersions {
  Card card; ///< The card, with the new text.
  std::optional<Card> copy_card; ///< A new card holding the version that was replaced; null when
                                 ///< the new text is what the card already had.
};

/// The ID a card had, and the one it has in its new project.
struct MovedCard {
  std::string old_card_id; ///< The card's ID in the project it came from, where it is in the trash.
  std::string new_card_id; ///< The card's ID in the project it moved to.
};

/// A card in its new project, with what came along and what didn't.
struct CardsMoved {
  Card card; ///< The card, in the project it moved to.
  std::vector<MovedCard>
      moved; ///< The card and every card below it, parents before their children.
  std::vector<std::string>
      people_left_behind; ///< The IDs of people the cards were linked to, or who are credited on
                          ///< their attached files. They are only known in the project the cards
                          ///< came from, so those links stayed there.
  std::int32_t text_links_left_behind{
  }; ///< How many [[links]] in cards' text no longer find their card, because it is now in another
     ///< project than the text, or because the other project had a card with that title already.
     ///< The text is as it was.
};

/// A tag and how many of a project's live cards carry it.
struct TagCount {
  std::string tag; ///< The tag, normalized: in lower case.
  std::int32_t card_count{
  }; ///< The live cards in the project that carry the tag: at least one, or the tag is not listed.
};

/// One of the link kinds Holder knows, with how it reads from each end of a link. A link's kind is
/// free text; a kind Holder does not know has no labels of its own.
struct LinkKindLabels {
  std::string kind; ///< The kind, as a link names it.
  std::string forward_label; ///< How the link reads from the card it is from, such as Depends on.
  std::string reverse_label; ///< How the link reads from what it points at, such as Required by.
};

/// What the link is from.
enum class LinkSourceType { Card, AiMessage };

/// What the link points at.
enum class LinkTargetType { Card, AiMessage, AiThread, Resource, Identity };

/// A link from a card, or from an AI message, to something in a project. A link names both of its
/// ends in full: each end's project, type and ID.
struct Link {
  std::string source_project_id; ///< The project of the card or AI message the link is from.
  LinkSourceType source_type; ///< What the link is from.
  std::string source_id; ///< The ID of the card or AI message the link is from.
  std::string target_project_id; ///< The project of what the link points at: the source's own
                                 ///< project, or, for a card, another project, which need not be on
                                 ///< this device. A link grants no access to its target.
  LinkTargetType target_type; ///< What the link points at.
  std::string target_id; ///< The ID of what the link points at.
  std::string kind; ///< What the link means.
  std::optional<std::string> label; ///< A note on the link; null when it has none.
  long long created_at{}; ///< When the link was made.
};

/// A milestone on a card: its dates, which may repeat a role or be none, and what it is.
struct Milestone {
  std::string milestone_id; ///< The milestone's ID.
  std::string project_id; ///< The project of the card the milestone is on.
  std::string card_id; ///< The card the milestone is on.
  std::vector<MilestoneDate> dates; ///< The milestone's dates, in the order they were given.
  std::optional<std::string> kind; ///< What kind of milestone it is; null when it has none.
  std::optional<std::string> description; ///< A note on the milestone; null when it has none.
  long long created_at{}; ///< When the milestone was made.
  long long updated_at{}; ///< When the milestone was last changed.
  std::vector<MilestonePerson> people; ///< People in recorded order. Each person and role pair can
                                       ///< appear once. Roles do not imply completion.
  MilestoneResolution resolution; ///< The recorded outcome, independent of every date, including
                                  ///< occurred and resolved.
};

/// A milestone on a calendar, with the title of its card.
struct CalendarMilestone : Milestone {
  std::string card_title; ///< The title of the card the milestone is on.
};

/// What happens in a project over a window of time: its milestones, and the cards made and changed.
struct Calendar {
  std::vector<CalendarMilestone>
      milestones; ///< The milestones with a date in the window, as a day in its days or an instant
                  ///< in its instants, each once, by when they were made and then by ID.
  std::vector<CardMetadata> created_cards; ///< The live cards made in the window, without AI cards
                                           ///< and threads, by when they were made and then by ID.
  std::vector<CardMetadata>
      updated_cards; ///< The live cards last changed in the window, other than by being made,
                     ///< without AI cards and threads, by when and then by ID.
};

/// What importing a local file made or reused.
struct AssetImport {
  std::string resource_id; ///< The resource holding the file: a new one, or the one already holding
                           ///< the same bytes.
  std::string asset_id; ///< The asset holding the file's bytes.
  bool duplicate_reused{
  }; ///< Whether the project already held the same bytes, so nothing new was stored.
  bool link_created{
  }; ///< Whether an attachment link from the card was made; false when it already existed.
};

/// A file an asset's bytes were written to.
struct AssetFile {
  std::string path; ///< The local file written.
  std::string original_filename; ///< The file's name when it was imported.
  std::string media_type; ///< The file's media type.
  long long byte_size{}; ///< The file's size in bytes.
};

/// How the copy is stored: as the file is, or encrypted for the project.
enum class AssetPlacementEncoding { Plain, HolderAssetV1 };

/// One stored copy of an asset.
struct AssetPlacement {
  std::string placement_id; ///< The copy's ID.
  std::string location_id; ///< The storage location that holds the copy.
  AssetPlacementEncoding
      encoding; ///< How the copy is stored: as the file is, or encrypted for the project.
  long long stored_byte_size{}; ///< The size of the stored copy, in bytes.
  long long created_at{}; ///< When the copy was stored.
};

/// A file that belongs to a resource.
struct ResourceAsset {
  std::string asset_id; ///< The asset's ID.
  std::string original_filename; ///< The file's name when it was imported.
  std::string media_type; ///< The file's media type, such as application/pdf.
  long long byte_size{}; ///< The file's size, in bytes.
  std::string plaintext_sha256; ///< The SHA-256 of the file's content, in lower-case hex.
  std::vector<AssetPlacement> placements; ///< The stored copies of the file.
  long long created_at{}; ///< When the asset was imported.
  long long updated_at{}; ///< When the asset was last changed.
};

/// A resource in a project, with its files.
struct Resource {
  std::string resource_id; ///< The resource's ID.
  std::string project_id; ///< The project the resource belongs to.
  std::string type; ///< What kind of thing the resource is.
  std::string label; ///< The resource's name.
  std::map<std::string, std::vector<std::string>>
      metadata; ///< What is known about the resource, by name.
  std::vector<ResourceAsset> assets; ///< The resource's files.
  long long created_at{}; ///< When the resource was made.
  long long updated_at{}; ///< When the resource was last changed.
};

/// A saved translation of one PDF extraction into the requested language.
struct Translation : NewTranslation {
  std::string resource_id; ///< The ID of the saved translation resource.
  std::string project_id; ///< The project that owns the translation and its source.
  long long created_at{}; ///< When the translation was first saved.
  std::optional<std::string>
      current_source_title; ///< The attachment's current original title. The translated title is
                            ///< shown only when its source matches.
};

/// A saved translation linked to an extraction.
struct TranslationReference {
  std::string resource_id; ///< The resource ID to pass to get_translation.
  std::string label; ///< The current label of the saved translation.
  long long created_at{}; ///< When the translation was first saved.
  bool automatic{}; ///< Whether Holder saved this translation automatically.
  std::optional<bool> source_is_current; ///< Whether the pinned extraction matches the current
                                         ///< snapshot, if both are available.
};

/// Whether an automatic extraction was added or completed.
struct ExtractionSaveResult {
  bool saved{}; ///< True when a new extraction was saved or deferred pages were completed.
};

/// Pages still awaiting recognition in a saved PDF extraction.
struct DeferredPdfOcr {
  std::optional<std::string>
      revision; ///< The pinned extraction revision, absent if there is no pending work.
  std::vector<OcrPage> pages; ///< The pages to recognize, in source order.
};

/// The current pages of a saved extraction and the commit that contains them.
struct PinnedExtraction {
  DocumentRevision source; ///< The snapshot to pass to create_translation as the source.
  std::vector<ExtractionPage>
      pages; ///< All pages in source order, including pages with empty text.
  std::optional<std::string>
      title; ///< The current original-language title of the attachment, when known.
};

/// Whether an extraction needs an automatic translation, and the text to translate.
struct AutomaticTranslationSource {
  std::optional<PinnedExtraction>
      pinned; ///< The current text to translate, or none when no automatic translation is needed.
};

/// The result of saving an automatic translation.
struct AutomaticTranslationSave {
  std::optional<Translation> saved; ///< The saved translation, or none when the text changed or a
                                    ///< translation already covers it.
};

/// A saved translation of an attachment's text.
struct AttachmentTranslation {
  std::string resource_id; ///< The ID to pass to get_translation.
  std::string target_language; ///< The language the text was translated into.
  std::optional<std::string>
      source_language; ///< The language the text was translated from, when recorded.
  std::optional<std::string>
      title; ///< The saved translated title, or a legacy text title when available.
  std::string processor; ///< The tool or provider that made the translation.
  bool automatic{}; ///< Whether Holder saved this translation automatically.
  std::optional<bool>
      source_is_current; ///< Whether it was made from the text in the summary's extraction_id as
                         ///< that text is now, if known. A translation of another saved text of the
                         ///< same file is never current.
};

/// One file attached to a card, and what Holder has made from it. A resource with several
/// files has a summary for each, in the resource's order.
struct AttachmentSummary {
  std::string resource_id; ///< The attached resource.
  std::string asset_id; ///< The resource's file.
  std::string file_name; ///< The file's name when it was imported.
  std::string media_type; ///< The file's media type, such as application/pdf.
  std::optional<std::string>
      title; ///< The saved document title when available, with a fallback for older documents.
  std::optional<std::int32_t>
      page_count; ///< The number of pages in the saved text, or none when there is no text yet.
  std::optional<std::string>
      extraction_id; ///< The saved text's resource, or none when there is no text yet.
  std::vector<AttachmentTranslation>
      translations; ///< Saved translations of the text, newest first.
};

/// The accepted title of a document and where it came from.
struct DocumentTitle {
  std::string text; ///< The original-language title.
  std::string method; ///< The source, such as pdf_metadata, filename, page_layout, model or user.
};

/// A durable project resource containing extracted text and its source.
struct Extraction {
  std::string extraction_id; ///< The ID of the saved Extraction resource.
  std::string project_id; ///< The project that owns the extraction.
  ExtractionSource source; ///< The asset and bytes from which this text was derived.
  ExtractionProvenance provenance; ///< How this text was produced.
  std::vector<ExtractionPage>
      pages; ///< All pages in source order, including pages with empty text.
  long long created_at{}; ///< When the extraction was saved.
  std::optional<DocumentTitle> title; ///< The title accepted for the source asset, when available.
};

/// How the project's files are stored.
enum class ProjectPrivacyMode { EncryptedGit, Plain };

/// A project on this device.
struct Project {
  std::string project_id; ///< The project's ID.
  std::string name; ///< The project's name.
  std::string root_path; ///< The directory that holds the project's repository on this device.
  std::optional<std::string>
      git_remote_url; ///< The Git remote the project syncs with; null when it has none.
  std::optional<std::string>
      git_provider; ///< Who hosts the Git remote, such as github; null when unknown.
  ProjectPrivacyMode privacy_mode; ///< How the project's files are stored.
  std::optional<std::string>
      project_key_id; ///< The ID of an encrypted project's key; null for a plain project.
  long long created_at{}; ///< When the project was made.
  long long updated_at{}; ///< When the project's settings last changed.
  bool is_home{}; ///< Whether this is this device's Home: the project that is private to one
                  ///< person. Its name doesn't decide it. A device may have none.
  bool can_be_shared{}; ///< False for a Home, this device's or one that another device made: every
                        ///< way of sharing it is refused.
};

/// What ensure_home_project did.
struct HomeProject {
  std::optional<Project> project; ///< The Home project it made; null when the device already had a
                                  ///< project, which it left alone.
};

/// A project in a listing.
struct ProjectListItem : Project {
  std::optional<std::int32_t> card_count; ///< The project's live cards, without AI cards and
                                          ///< threads; present when asked for.
  std::optional<std::int32_t> root_card_count; ///< The project's live root cards, without AI cards
                                               ///< and threads; present when asked for.
};

/// How much a project holds and when it last changed, for showing projects in a list.
struct ProjectCardActivity {
  std::string project_id; ///< The project's ID.
  std::int32_t card_count{}; ///< The project's live cards, without AI cards and threads.
  std::optional<long long>
      last_card_change_at; ///< When a card in the project last changed, moving one to the trash
                           ///< included; absent when it has no cards.
};

/// Why its cards aren't here. removed_here: it was taken off this device. never_synced: only the
/// device that made it has its cards, and that device has to sync it first. not_fetched: it is
/// among this device's projects, but its first sync hasn't worked yet. cannot_open: Home lists it,
/// but this device couldn't open it.
enum class MissingProjectReason { RemovedHere, NeverSynced, NotFetched, CannotOpen };

/// One of the person's projects whose cards aren't on this device.
struct MissingProject {
  std::string project_id; ///< The project's ID.
  std::optional<std::string>
      name; ///< The project's name; null when Home's record of it can't be read.
  MissingProjectReason
      reason; ///< Why its cards aren't here. removed_here: it was taken off this device.
              ///< never_synced: only the device that made it has its cards, and that device has to
              ///< sync it first. not_fetched: it is among this device's projects, but its first
              ///< sync hasn't worked yet. cannot_open: Home lists it, but this device couldn't open
              ///< it.
  bool can_be_opened{}; ///< Whether open_missing_project has what it needs. One that is not_fetched
                        ///< needs a sync instead.
  std::optional<std::string> error; ///< What went wrong, for a not_fetched project when it was last
                                    ///< synced; null when nothing did.
};

/// What a project's people chose for it. The choices are part of the project, so everyone who has
/// it shares them. Each is off until somebody turns it on.
struct ProjectSettings {
  bool card_titles_in_git_history{
  }; ///< Whether Git's own history names cards, files and storage locations as people do, rather
     ///< than by ID. A Git server can read those names, even in an encrypted project. A project
     ///< that isn't encrypted always has them.
};

/// Whether an encrypted project's card files are safe to push.
struct EncryptionSafetyCheck {
  bool ok{}; ///< Whether every checked file passed.
  std::int32_t checked_files{}; ///< Card files examined.
  std::int32_t unsafe_files{}; ///< Card files that failed the safety check.
  std::vector<std::string> unsafe_paths; ///< Project-relative paths of unsafe files.
  std::string message; ///< A short explanation of the result.
};

/// How the project's files are stored.
enum class ProjectEncryptionCheckPrivacyMode { EncryptedGit, Plain };

/// A project's privacy mode and the result of checking its files.
struct ProjectEncryptionCheck {
  std::string project_id; ///< The project checked.
  ProjectEncryptionCheckPrivacyMode privacy_mode; ///< How the project's files are stored.
  EncryptionSafetyCheck check; ///< The safety check's result.
};

/// A hidden branch's top card and its new parent.
struct HierarchyRepairMove {
  std::string card_id; ///< The hidden branch's top card.
  std::optional<std::string> parent_card_id; ///< Its new parent, or null for a project root.
};

/// A plan to make hidden live cards reachable, and whether it was applied.
struct HierarchyRepair {
  bool applied{}; ///< Whether changes were written.
  std::vector<HierarchyRepairMove> moved; ///< The hidden branches whose top cards move.
  std::int32_t changed_card_count{}; ///< Cards moved or re-spaced to make room.
  std::vector<std::string> cycle_card_ids; ///< Cards in parent cycles; left for manual repair.
};

/// The numbers of entities restored from a project's files.
struct RebuildResult {
  std::string project_id; ///< The project rebuilt.
  std::int32_t cards{}; ///< Cards restored.
  std::int32_t ai_messages{}; ///< AI messages restored.
  std::int32_t ai_threads{}; ///< AI threads restored.
  std::int32_t links{}; ///< Links restored.
};

/// Completion of a full database search-index rebuild.
struct ReindexResult {
  std::string message; ///< A short completion message.
};

/// Restore keeps links to cards, resources and people in the snapshot, and explicit external card
/// links.
enum class RecoverySnapshotLinkTargetType { Card, AiMessage, AiThread, Resource, Identity };

/// A card's link, as a snapshot holds it.
struct RecoverySnapshotLink {
  RecoverySnapshotLinkTargetType
      target_type; ///< Restore keeps links to cards, resources and people in the snapshot, and
                   ///< explicit external card links.
  std::string target_id; ///< What the link points at, by its ID when the snapshot was read.
  std::optional<std::string> target_project_id; ///< For a card in another project, that project;
                                                ///< restore keeps such a link as it is.
  std::string kind; ///< What the link means.
  std::optional<std::string> label; ///< The link's label; null when it has none.
};

/// A card's milestone, as a snapshot holds it.
struct RecoverySnapshotMilestone {
  std::vector<MilestoneDate> dates; ///< The milestone's dates.
  std::optional<std::string> kind; ///< What the milestone is; null when unset.
  std::optional<std::string> description; ///< More about the milestone; null when unset.
  std::vector<MilestonePerson> people; ///< People with roles on this milestone. Restore remaps them
                                       ///< with the project's other identity references.
  MilestoneResolution resolution; ///< The recorded outcome. Milestones from snapshots before
                                  ///< version 4 are outstanding.
};

/// How the copy's bytes are stored.
enum class RecoverySnapshotPlacementEncoding { Plain, HolderAssetV1 };

/// Where a stored copy of an asset's bytes is, so a restored resource can still be read.
struct RecoverySnapshotPlacement {
  std::string
      placement_id; ///< The placement's ID when the snapshot was read; restore gives it a new one.
  std::string
      location_id; ///< The storage location holding the copy, one of the snapshot card's locations.
  std::string object_key; ///< The copy's key within its storage location.
  RecoverySnapshotPlacementEncoding encoding; ///< How the copy's bytes are stored.
  long long stored_byte_size{}; ///< The stored copy's size in bytes.
  std::string stored_sha256; ///< The SHA-256 of the stored copy's bytes, as hex.
  long long created_at{}; ///< When the copy was stored.
};

/// A file kept for a resource, as a snapshot holds it.
struct RecoverySnapshotAsset {
  std::string asset_id; ///< The asset's ID when the snapshot was read; restore gives it a new one.
  std::string original_filename; ///< The file's name when it was imported.
  std::string media_type; ///< The file's media type.
  long long byte_size{}; ///< The file's size in bytes.
  std::string plaintext_sha256; ///< The SHA-256 of the file's bytes, as hex.
  std::vector<RecoverySnapshotPlacement> placements; ///< Where stored copies of the file are.
  long long created_at{}; ///< When the asset was imported.
  long long updated_at{}; ///< When the asset last changed.
};

/// A resource a card links to, as a snapshot holds it.
struct RecoverySnapshotResource {
  std::string
      resource_id; ///< The resource's ID when the snapshot was read; restore gives it a new one and
                   ///< updates links and holder://resource/ references in content to it.
  std::string type; ///< What kind of thing the resource is.
  std::string label; ///< The resource's label.
  std::map<std::string, std::vector<std::string>> metadata; ///< The resource's metadata.
  std::vector<RecoverySnapshotAsset> assets; ///< The files kept for the resource.
  long long created_at{}; ///< When the resource was made.
  long long updated_at{}; ///< When the resource last changed.
};

/// Storage provider kind.
enum class RecoverySnapshotLocationProvider { LocalDirectory, S3Compatible, GoogleDrive };

/// A storage location a card's resources use, as a snapshot holds it: its portable declaration
/// only.
struct RecoverySnapshotLocation {
  std::string
      location_id; ///< The location's ID when the snapshot was read; restore gives it a new one.
  std::string name; ///< Display name.
  RecoverySnapshotLocationProvider provider; ///< Storage provider kind.
  std::map<std::string, std::string> configuration; ///< Portable non-secret provider configuration.
  long long created_at{}; ///< When the declaration was made.
  long long updated_at{}; ///< When the declaration last changed.
};

/// That project's privacy mode.
enum class RecoverySnapshotCardPrivacyMode { EncryptedGit, Plain };

/// A card, as a snapshot holds it.
struct RecoverySnapshotCard {
  std::string card_id; ///< The card's ID when the snapshot was read. Restore gives every card a new
                       ///< ID and uses this one only to keep links and the card tree between the
                       ///< cards it restores.
  std::string project_id; ///< The project the card was read from.
  std::string project_name; ///< That project's name.
  RecoverySnapshotCardPrivacyMode privacy_mode; ///< That project's privacy mode.
  std::string title; ///< The card's title.
  std::string content; ///< The card's body.
  std::vector<std::string> tags; ///< The tags kept with the card, normalized. Tags written in its
                                 ///< content are not listed.
  std::optional<std::string>
      card_type; ///< What kind of card this is, such as ai or thread; null for a plain card.
                 ///< Snapshots before version 5 hold only plain cards.
  std::optional<CardPrompt>
      prompted; ///< What an AI card was asked and how that ended; null for other cards.
  std::optional<std::string>
      parent_card_id; ///< The card's parent; null for a root card. Restore keeps a parent it also
                      ///< restores, and otherwise makes the card a root.
  double sort_key{}; ///< The card's place among its siblings; lower comes first.
  long long created_at{}; ///< When the card was created.
  long long updated_at{}; ///< When the card was last changed.
  std::vector<RecoverySnapshotLink> links; ///< The card's outgoing links.
  std::vector<RecoverySnapshotMilestone> milestones; ///< The card's milestones.
  std::vector<RecoverySnapshotResource> resources; ///< The resources the card links to.
  std::vector<RecoverySnapshotLocation>
      locations; ///< The storage locations those resources' assets are placed in.
  bool written_by_ai{}; ///< Whether the saved title and body are credited to an assistant.
};

/// One page of a project's recovery snapshot.
struct RecoverySnapshotPage {
  std::vector<RecoverySnapshotCard> cards; ///< Card previews in this page, most recently updated
                                           ///< first. A page may contain only people or claims.
  std::vector<std::string> lines; ///< All records in Core's encoding. Store every line, including
                                  ///< those without a card preview.
  std::optional<std::string>
      next_cursor; ///< Pass back to read the next page; null on the last page.
  std::optional<std::string>
      commit; ///< The project's last commit when this page was read. Everything on this page and
              ///< the ones before it is in its history. Null if something wasn't committed.
  std::optional<std::string>
      synced_commit; ///< The last commit of the project that its remote had too, when this page was
                     ///< read. Null if it never synced.
};

/// What restoring a backup did.
struct RestoredBackup {
  Project project; ///< Where the backup's cards are.
  std::int32_t added_cards{
  }; ///< How many cards were added. Zero if everything in the backup was here.
};

/// A password Core made up.
struct GeneratedPassword {
  std::string password; ///< Six ordinary words in lower case, with a space between each. Nothing
                        ///< keeps a copy, so show it to the user.
};

/// A portable encrypted project key.
struct ProjectRecoveryTokenExportResult {
  std::string project_id; ///< The project whose key was exported.
  std::string key_id; ///< The encrypted project's key ID; empty for a plain project.
  std::string recovery_token; ///< A Holder Message (.holder) of type recovery.key.
};

/// The project whose key was restored.
struct ProjectRecoveryTokenImportResult {
  std::string project_id; ///< The project whose key was restored.
};

/// Outcome of the attempted pull.
enum class RecoveryTokenGlobalImportResultPullStatus { NotAttempted, Succeeded, Failed };

/// The result of restoring a token to this device.
struct RecoveryTokenGlobalImportResult : ProjectRecoveryTokenImportResult {
  bool project_created{}; ///< Whether this device made the project from the token.
  bool remote_hint_present{}; ///< Whether the token names a Git remote.
  bool remote_configured{}; ///< Whether that remote was configured.
  std::optional<std::string> remote_error; ///< Why remote configuration failed, or null.
  RecoveryTokenGlobalImportResultPullStatus pull_status; ///< Outcome of the attempted pull.
  std::optional<std::string> pull_error; ///< Why pulling failed, or null.
};

/// What the message is.
enum class HolderMessageSummaryType { RecoveryKey, DeviceRequest };

/// What a message is, read without acting on it. A recovery key's payload stays sealed: importing
/// it takes its password.
struct HolderMessageSummary {
  std::string id; ///< The message's ID.
  HolderMessageSummaryType type; ///< What the message is.
  long long created_at{}; ///< When the message was made, as its sender's clock had it.
  std::optional<std::string> project_id; ///< The project the message is about. A recovery key names
                                         ///< none: its project stays inside its encryption.
  std::optional<std::string>
      project_name; ///< That project's name, as the sender named it; absent for a recovery key.
  std::optional<std::string> from_device; ///< The device that sent it, as the sender named it.
  std::optional<DeviceRequest> device_request; ///< For a device request, what the device asks.
};

/// A message written for sending.
struct HolderMessageFile {
  std::string id; ///< The message's ID.
  std::string message; ///< The message as its file holds it.
  std::string file_name; ///< A name for its file, ending .holder.
};

/// What was found.
enum class DeviceRequestReadingStatus { Found, NoKey, Ambiguous, Incomplete, InvalidDetails };

/// What a text holds.
struct DeviceRequestReading {
  DeviceRequestReadingStatus status; ///< What was found.
  std::optional<DeviceRequest> request; ///< The request, when status is found.
};

/// A device request written as text, and as the issue that carries it.
struct DeviceRequestIssueText {
  std::string text; ///< The request as plain text, for sending by hand.
  std::string title; ///< The issue's title.
  std::string body; ///< The issue's body: the text, and an ID of its own.
  std::string label; ///< The label that marks the issue as a device request. It proves nothing
                     ///< about who made it.
};

/// The decision. Only approve means the device may be added.
enum class DeviceRequestVerdictDecision {
  Approve,
  Unreadable,
  Changed,
  Edited,
  NotAllowed,
  Unconfirmed
};

/// Whether to add a device.
struct DeviceRequestVerdict {
  DeviceRequestVerdictDecision
      decision; ///< The decision. Only approve means the device may be added.
};

/// What a collaborator's permission allows.
struct PushPermission {
  bool can_push{}; ///< Whether it lets them push.
};

/// How a device's key is named on the Git host and recognised.
struct DeviceKeyDescription {
  std::string title; ///< The deploy key's title. It ends with the account's login and ID when there
                     ///< is one: only the repository's admins can set a key's title, so that says
                     ///< whose device it is.
  std::string
      key_fingerprint; ///< The key's fingerprint, SHA256:..., as ssh-keygen and GitHub show it.
};

/// Whose device a deploy key is for, from its title.
struct DeviceKeyOwner {
  long long deploy_key_id{}; ///< The key's ID on the host.
  std::optional<long long> account_id; ///< The account Holder added it for; null for a key Holder
                                       ///< didn't title for one, such as one added by hand.
  std::optional<std::string>
      login; ///< That account's login when the key was added; null with account_id.
  std::optional<std::string>
      device_name; ///< The device's name; null with account_id, or when its request gave none.
};

/// What the file holds.
enum class PullClashKind { Card, Resource, Location, AiData, ProjectSettings, Unknown };

/// Whose version was kept: the other device's, unless one device removed something the other had
/// changed or still used, which stays.
enum class PullClashKept { ThisDevice, AnotherDevice };

/// A change to a project file other than a card that could not be combined with another device's
/// change to it. The version that was not kept is in project history.
struct PullClash {
  PullClashKind kind; ///< What the file holds.
  std::string path; ///< The file, relative to the project, as project history names it.
  std::optional<std::string>
      label; ///< What the file describes, such as a resource's label; null when it has no name.
  std::optional<std::string>
      field; ///< The part both devices changed, such as "name"; null when it is the whole file.
  PullClashKept kept; ///< Whose version was kept: the other device's, unless one device removed
                      ///< something the other had changed or still used, which stays.
  std::optional<std::string> dropped_text; ///< The text that was not kept, so it can be shown or
                                           ///< put back; null when it was not short text.
};

/// What a pull changed on this device to bring two devices' versions of the same project together.
/// Each card change is its own commit, so card history can undo it.
struct PullChanges {
  std::vector<std::string>
      merged_card_ids; ///< Cards changed on both devices in different parts (title, place, text,
                       ///< links or milestones), now holding both changes.
  std::vector<std::string>
      kept_out_of_trash_card_ids; ///< Cards moved to Trash on this device while the other device
                                  ///< edited them. They stay out of Trash with that edit and can be
                                  ///< moved to Trash again.
  std::vector<std::string>
      restored_from_trash_card_ids; ///< Cards edited on this device while the other device moved
                                    ///< them to Trash. They are back out of Trash with this
                                    ///< device's edit.
  std::vector<std::string> conflict_copy_ids; ///< New cards holding this device's version of a card
                                              ///< whose changes clashed with the other device's.
                                              ///< The original holds the other device's version.
  std::int32_t hidden_cards_repaired{
  }; ///< Live cards the pull left under a missing or trashed parent, made reachable again.
  std::vector<PullClash> clashes; ///< Project files other than cards that both devices changed in
                                  ///< ways that could not all be kept.
};

/// The most recent pull that changed anything, kept until a later pull changes something. This
/// device only; a rebuilt database starts without it.
struct LastPullChanges : PullChanges {
  long long pulled_at{}; ///< When that pull happened.
};

/// A local card version preserved during a divergent pull.
struct ConflictCopy {
  std::string
      original_card_id; ///< The original card's identity, even if the card no longer exists.
  std::optional<CardSummary>
      original; ///< The original's current title and Trash status, or null if it no longer exists.
  CardSummary copy_card; ///< The preserved card's current identity and title.
};

/// What this device last recorded about a project's sync: its last pull and push, what is waiting
/// to go, and when it will retry.
struct SyncState {
  std::string project_id; ///< The project.
  std::optional<long long>
      last_commit_at; ///< When the project's repository last had a commit; null when unknown.
  std::optional<long long> last_push_at; ///< When the project was last pushed; null when never.
  std::optional<long long> last_pull_at; ///< When the project was last pulled; null when never.
  std::int32_t uncommitted_changes_count{}; ///< Files changed and not yet committed.
  std::int32_t unpushed_commits_count{}; ///< Commits not yet on the remote.
  std::optional<std::string>
      last_push_status; ///< How the last push ended, as a PushStatus; null when never.
  std::optional<std::string> last_pull_status; ///< How the last pull ended; null when never.
  std::optional<std::string>
      last_sync_error; ///< The last failure's message; null when the last sync succeeded.
  std::optional<long long>
      last_sync_error_at; ///< When the last failure happened; null when none is recorded.
  std::int32_t retry_count{}; ///< Failed pushes in a row.
  std::optional<long long>
      next_retry_at; ///< When a push will next be tried; null when none is waiting.
  std::int32_t pull_retry_count{}; ///< Failed pulls in a row.
  std::optional<long long>
      next_pull_retry_at; ///< When a pull will next be tried; null when none is waiting.
  std::optional<long long>
      updated_at; ///< When this state was last recorded; null when nothing has been.
  std::optional<LastPullChanges>
      last_pull_changes; ///< What the most recent pull that changed anything did; null when no pull
                         ///< has changed anything here.
  std::optional<std::vector<ConflictCopy>>
      conflict_copies; ///< Live copies with a durable original association, newest first. Omitted
                       ///< when there are none.
};

/// A highlighted line in a conflict comparison.
struct ConflictChangedLine {
  std::int32_t line{}; ///< The one-based line number within this card's content.
};

/// Which device made the latest change to the original.
enum class ConflictComparisonOriginalEditedOn { ThisDevice, AnotherDevice, Unknown };

/// Which device made the latest change to the preserved copy.
enum class ConflictComparisonCopyEditedOn { ThisDevice, AnotherDevice, Unknown };

/// The two live cards in a recorded conflict pair, read together for review.
struct ConflictComparison {
  Card original; ///< The current state of the original card.
  Card copy_card; ///< The current state of the preserved copy.
  std::vector<ConflictChangedLine> original_changed_lines; ///< One-based lines of the original's
                                                           ///< content that differ from the copy.
  std::vector<ConflictChangedLine>
      copy_changed_lines; ///< One-based lines of the copy's content that differ from the original.
  bool truncated{}; ///< Whether the bounded diff could only highlight part of the change.
  ConflictComparisonOriginalEditedOn
      original_edited_on; ///< Which device made the latest change to the original.
  ConflictComparisonCopyEditedOn
      copy_edited_on; ///< Which device made the latest change to the preserved copy.
  std::string review_token; ///< An opaque token for both reviewed versions, required when saving a
                            ///< resolution.
};

/// What stays on the preserved copy or is affected if the copy moves to Trash.
struct ConflictCopyCleanupReview {
  std::string cleanup_token; ///< An opaque token for the saved result, preserved copy, and the
                             ///< reviewed cleanup effects.
  std::vector<Link>
      copy_links; ///< Outgoing links and attachments without an equivalent on the original.
  std::vector<Milestone> copy_milestones; ///< Milestones without an equivalent kind, description
                                          ///< and dates on the original.
  std::vector<Link> backlinks; ///< Live links on this device that point to the copy itself.
  std::vector<CardSummary>
      children; ///< Live children that would move up a level using the normal Trash behavior.
  std::optional<CardSummary>
      promotion_parent; ///< Where children of the copy would move, or null for the project root.
  bool placement_differs{
  }; ///< Whether the parent or position of the copy differs from that of the original.
  bool preserves_original{
  }; ///< Whether moving the copy to Trash can leave the original's placement untouched.
  std::vector<std::string>
      copy_tags; ///< Tags present on the copy and absent from the saved original.
};

/// The durably saved original and a review for optional cleanup.
struct ConflictResolutionResult {
  Card card; ///< The original after saving.
  ConflictCopyCleanupReview cleanup; ///< The copy and effects to review before moving it to Trash.
};

/// How the pull ended.
enum class PullPhaseStatus { NotAttempted, Succeeded, RemoteUnset, Failed };

/// What a pull did.
struct PullPhase {
  bool attempted{}; ///< Whether a pull was tried.
  PullPhaseStatus status; ///< How the pull ended.
  std::int32_t conflicts_resolved{
  }; ///< Local card versions actually preserved as new cards by this pull.
  std::int32_t hidden_cards_repaired{
  }; ///< Live cards the pull left under a missing or trashed parent, made reachable again.
  PullChanges changes; ///< What the pull changed to bring the two devices' versions together; all
                       ///< empty when nothing, or when the pull failed.
  std::optional<std::string> error_message; ///< Why the pull failed; null when it did not.
};

/// How the push ended.
enum class PushPhaseStatus {
  NotAttempted,
  Pushed,
  UpToDate,
  AuthFailed,
  NotFound,
  NetworkError,
  NonFastForward,
  RemoteUnset,
  UnknownError
};

/// What a push did.
struct PushPhase {
  bool attempted{}; ///< Whether a push was tried.
  PushPhaseStatus status; ///< How the push ended.
  std::int32_t ahead_count{}; ///< Commits here that the remote does not have.
  std::int32_t behind_count{}; ///< Commits on the remote that are not here.
  std::optional<std::string>
      local_head_commit; ///< The commit this device's branch is at; null when unknown.
  std::optional<std::string> error_message; ///< Why the push failed; null when it did not.
};

/// Whether every phase tried succeeded.
enum class SyncResultStatus { Succeeded, Failed };

/// What a pull, a push or a sync did, as recorded in the project's sync state. A Git failure is an
/// outcome here, not an error.
struct SyncResult {
  std::string project_id; ///< The project.
  SyncResultStatus status; ///< Whether every phase tried succeeded.
  std::optional<std::string> remote_url; ///< The Git remote used; null when the project has none.
  PullPhase pull; ///< The pull; not attempted for a push.
  PushPhase push; ///< The push; not attempted for a pull, or after a pull that failed.
};

/// A scheduled sync's pull and push outcomes. Both phases are not attempted when neither is due or
/// the project has no remote. A due push may still run after a failed pull so local changes get
/// another chance.
struct DueSyncResult {
  std::string project_id; ///< The project.
  std::optional<std::string> remote_url; ///< The configured remote; null when there is none.
  PullPhase pull; ///< The pull, or not attempted when it is not due.
  PushPhase push; ///< The push, or not attempted when it is not due.
};

/// What clearing a project's Git lock files removed.
struct ClearedGitLocks {
  std::vector<std::string> removed; ///< The lock files removed, relative to the repository's Git
                                    ///< directory. Empty when there were none.
};

/// The SSH key a Git server says it is by.
struct GitServerKey {
  std::string host; ///< The server's name or address.
  std::int32_t port{}; ///< The port it was reached on.
  std::string key; ///< The key, as OpenSSH writes one: its type and base64.
  std::string fingerprint; ///< The key's fingerprint, SHA256:..., as ssh and Git servers' own pages
                           ///< show it.
  bool trusted_elsewhere{}; ///< Whether another of the person's devices already trusts this key for
                            ///< the server, as Home has it.
};

/// What testing the remote found; remote_unset when there was none to test. unknown_server when
/// this device has no key for the SSH server, and server_changed when the server has a different
/// key from the one it knows.
enum class RemoteTestResultStatus {
  Reachable,
  AuthFailed,
  NotFound,
  NetworkError,
  InvalidRemoteUrl,
  RemoteUnset,
  UnknownError,
  UnknownServer,
  ServerChanged
};

/// Whether a Git remote can be reached with this device's credentials.
struct RemoteTestResult {
  std::string project_id; ///< The project.
  RemoteTestResultStatus
      status; ///< What testing the remote found; remote_unset when there was none to test.
              ///< unknown_server when this device has no key for the SSH server, and server_changed
              ///< when the server has a different key from the one it knows.
  std::optional<std::string> remote_url; ///< The remote tested; null when there was none.
  bool remote_has_head{}; ///< Whether the remote has any commits.
  std::optional<std::string>
      error_message; ///< Why the remote could not be reached; null when it could.
  std::optional<GitServerKey> server; ///< The key the server showed, for the person to check, with
                                      ///< unknown_server and server_changed; null otherwise.
};

/// One matching person, competing people, no match, or different answers among grouped card saves.
enum class HistoryAttributionState { Resolved, Ambiguous, Unknown, Mixed };

/// The project's current interpretation of a Git author. It confers no access or proof of
/// authorship.
struct HistoryAttribution {
  HistoryAttributionState state; ///< One matching person, competing people, no match, or different
                                 ///< answers among grouped card saves.
  std::optional<std::string>
      identity_id; ///< The project Identity for a resolved author, otherwise null.
  std::optional<std::string> display_name; ///< The resolved person's current live preferred name,
                                           ///< or null if none is selected.
};

/// The author recorded on a Git commit.
struct HistoryAuthor {
  std::string name; ///< The author's name.
  std::string email; ///< The author's email address.
  std::optional<std::string> username; ///< A username suggested by a recognised no-reply address,
                                       ///< or null. This does not establish account ownership.
  std::optional<HistoryAttribution>
      attribution; ///< Explicit project matches for the original name and email at author time.
                   ///< Absent on older servers and when the evidence is unavailable. For mixed
                   ///< autosaves inspect each save's attribution.
};

/// A changed path with any display details found in its historical version.
struct HistoryAffectedPath {
  std::string path; ///< The path relative to the project root.
  std::optional<std::string> title; ///< A historical title, when available.
  std::optional<std::string> detail; ///< A historical detail, when available.
};

/// What kind of object these paths belong to.
enum class HistoryAffectedObjectKind { Card, Resource, Location, AiData, ProjectSettings, Unknown };

/// Paths changed together in one commit, grouped by Holder object kind.
struct HistoryAffectedObject {
  HistoryAffectedObjectKind kind; ///< What kind of object these paths belong to.
  std::vector<std::string> paths; ///< The changed paths, retained for existing clients.
  std::vector<HistoryAffectedPath> items; ///< The changed paths with historical display details.
};

/// One Git commit affecting a project.
struct ProjectActivity {
  std::string oid; ///< The full commit object ID.
  std::vector<std::string> parent_oids; ///< The commit's parents.
  HistoryAuthor author; ///< The commit's author.
  long long authored_at{}; ///< When the commit was authored.
  long long committed_at{}; ///< When the commit was committed.
  std::string message; ///< The commit message. Where Git's history has only the ID of a card, file
                       ///< or storage location, this has its name.
  std::vector<HistoryAffectedObject>
      affected_objects; ///< Changed paths grouped by Holder object kind.
  bool is_merge{}; ///< Whether the commit has multiple parents.
};

/// One bounded page of project activity, newest first.
struct ProjectHistoryPage {
  std::optional<std::string>
      head_oid; ///< The project HEAD captured for this page; null for an empty repository.
  std::vector<ProjectActivity> activities; ///< The activities on this page, newest first.
  std::optional<std::string> next_cursor; ///< The cursor for another page; null at the end.
  bool scan_limited{}; ///< Whether History reached its bounded scan before the end.
};

/// One exact commit saved for a card.
struct CardHistorySave {
  std::string oid; ///< The full commit ID.
  std::vector<std::string> parent_oids; ///< The commit's parents.
  long long authored_at{}; ///< When the commit was authored.
  long long committed_at{}; ///< When the commit was committed.
  std::string message; ///< The commit message. Where Git's history has only the ID of a card, file
                       ///< or storage location, this has its name.
  std::optional<HistoryAttribution>
      attribution; ///< The entry's recorded author resolved at this save's own authored_at, when
                   ///< evidence is available.
};

/// One displayed card change, possibly grouping adjacent autosaves.
struct CardHistoryEntry {
  std::string first_oid; ///< The first commit in the entry.
  std::string last_oid; ///< The last commit in the entry.
  std::vector<std::string> parent_oids; ///< Parents of the first commit.
  std::vector<std::string> visible_parent_oids; ///< Direct parents represented on this page;
                                                ///< omitted connections must not be inferred.
  HistoryAuthor author; ///< The author's name and email.
  long long started_at{}; ///< When the first commit was authored.
  long long ended_at{}; ///< When the last commit was committed.
  std::string kind; ///< The kind of change shown: attached, detached, attachment_text and
                    ///< attachment_translation are events of the card's attachments.
  std::string summary; ///< A short description of the change.
  std::int32_t commit_count{}; ///< The number of commits grouped in this entry.
  bool is_merge{}; ///< Whether this entry includes a merge commit.
  std::vector<CardHistorySave> saves; ///< Exact saved commits in chronological order.
  std::optional<std::string> resource_id; ///< For an attachment event, the attached resource.
  std::optional<std::string> linked_resource_id; ///< For a text or translation event, the saved
                                                 ///< text or translation to open.
  std::optional<std::string>
      resource_title; ///< For an attachment event, the first line of the file's text, else its file
                      ///< name; for an attachment that no longer exists, its label.
  std::optional<std::string> language; ///< For a translation event, the language translated into.
};

/// One bounded page of saved card changes, newest first.
struct CardHistoryPage {
  std::optional<std::string>
      head_oid; ///< The project HEAD captured for this page; null for an empty repository.
  std::vector<CardHistoryEntry> entries; ///< The card changes on this page.
  std::optional<std::string> next_cursor; ///< The cursor for another page; null at the end.
  bool scan_limited{}; ///< Whether History reached its bounded scan before the end.
};

/// A card's saved state at one commit, including an explicit absent state.
struct CardHistoryVersion {
  bool exists{}; ///< Whether the card existed in this snapshot.
  std::string oid; ///< The full commit ID.
  std::string title; ///< The card's saved title, empty when absent.
  std::string body; ///< The card's saved body, empty when absent.
};

/// One line in a card comparison.
struct CardHistoryDiffLine {
  std::string origin; ///< Space for unchanged, plus for added, minus for removed.
  std::string text; ///< The line's text.
  std::optional<long long> old_line; ///< Its old line number; null for an addition.
  std::optional<long long> new_line; ///< Its new line number; null for a removal.
};

/// A bounded line comparison of two saved card states.
struct CardHistoryComparison {
  CardHistoryVersion before; ///< The earlier state.
  CardHistoryVersion after; ///< The later state.
  std::string summary; ///< A short description of the difference.
  std::vector<std::string>
      added_tags; ///< The tags Holder keeps for the card, outside its text, that it gained. Tags
                  ///< written in the text show in the lines.
  std::vector<std::string>
      removed_tags; ///< The tags Holder keeps for the card, outside its text, that it lost.
  std::vector<CardHistoryDiffLine> lines; ///< The comparison's lines.
  bool truncated{}; ///< Whether the line comparison was cut short.
};

/// A card's state at a selected revision.
struct CardHistorySnapshot {
  std::string card_id; ///< The card being inspected.
  CardHistoryVersion snapshot; ///< The state at the selected commit.
};

/// A card restored from a saved state by creating a new commit.
struct CardHistoryRestoreResult {
  std::string card_id; ///< The restored card.
  std::string restored_from_oid; ///< The full commit ID of the selected historical snapshot.
  std::string result_oid; ///< The full commit ID created by restoring it.
  std::string title; ///< The card's title after restoration.
  long long updated_at{}; ///< When the restored card was updated.
  std::optional<long long> deleted_at; ///< When the restored card is in Trash; null when live.
};

/// A commit that created, removed or changed resource metadata against its first parent.
struct ResourceHistoryRevision {
  std::string oid; ///< The full commit ID.
  HistoryAuthor author; ///< The recorded author.
  long long committed_at{}; ///< When the revision was committed.
  std::string message; ///< The commit message. Where Git's history has only the ID of a card, file
                       ///< or storage location, this has its name.
  std::optional<long long> authored_at; ///< Git author time used for attribution. Older servers
                                        ///< return committed_at only.
};

/// A page of resource metadata revisions, newest first.
struct ResourceHistoryPage {
  std::optional<std::string> head_oid; ///< The project HEAD captured for this page.
  std::vector<ResourceHistoryRevision> revisions; ///< Revisions changing the resource's type, label
                                                  ///< or metadata, including creation and deletion.
  std::optional<std::string>
      next_cursor; ///< A cursor for another page. A page may be empty while more history remains.
  bool scan_limited{}; ///< Whether the Git walk reached its scan limit.
};

/// A resource's saved descriptive metadata.
struct ResourceHistoryMetadata {
  std::string type; ///< The kind of resource at the selected commit.
  std::string label; ///< The saved name of the resource.
  std::map<std::string, std::vector<std::string>>
      metadata; ///< Names and their ordered values at the selected commit.
};

/// A resource's descriptive metadata at one saved revision.
struct ResourceHistorySnapshot {
  std::string resource_id; ///< The resource being inspected.
  std::string oid; ///< The full commit ID.
  std::optional<ResourceHistoryMetadata> snapshot; ///< The saved type, label and metadata, or null
                                                   ///< if the resource did not exist at the commit.
};

/// A new commit restoring an existing resource's saved descriptive metadata.
struct ResourceHistoryRestoreResult {
  std::string resource_id; ///< The resource whose metadata was restored.
  std::string restored_from_oid; ///< The full commit ID of the selected metadata snapshot.
  std::string result_oid; ///< The full commit ID created by restoring it.
};

/// The owner's private choice in this project. It grants no access and proves no authorship.
struct MyIdentity {
  std::string project_id; ///< The project in which the person was chosen.
  std::optional<std::string> identity_id; ///< The saved person, even before their record arrives on
                                          ///< this device. Null means no choice.
  bool available{}; ///< True when the chosen person is present here and can be cited in a claim.
};

/// The selected or previewed policy. Automatic follows the host account then Git settings.
enum class MyCommitAuthorMode { Automatic, Anonymous, Git, Github, Custom, Pseudonym };

/// Why this pair was selected. Unavailable and invalid use Holder's anonymous fallback.
enum class MyCommitAuthorSource {
  Host,
  Git,
  Github,
  Custom,
  Pseudonym,
  Anonymous,
  Unavailable,
  Invalid
};

/// The Git author and committer for the next Holder save on this device, or a preview.
struct MyCommitAuthor {
  std::string project_id; ///< The project whose local Git checkout supplied the settings.
  std::optional<std::string> revision; ///< Current private preference revision. Null until the
                                       ///< first choice, even for previews.
  MyCommitAuthorMode mode; ///< The selected or previewed policy. Automatic follows the host account
                           ///< then Git settings.
  MyCommitAuthorSource source; ///< Why this pair was selected. Unavailable and invalid use Holder's
                               ///< anonymous fallback.
  std::string name; ///< Name visible to everyone with Git history, even for encrypted projects.
  std::string
      email; ///< Address visible alongside the name. A no-reply address can identify an account.
};

/// A person a project refers to, whether or not they use Holder.
struct Identity {
  std::string project_id; ///< The project that owns this Identity and scopes its references.
  std::string identity_id; ///< The person's ID, unchanged by a change of name, address or account.
  long long created_at{}; ///< When the project created this record.
  std::optional<std::string>
      preferred_name_claim_id; ///< The chosen known_as claim for this person, or null if none is
                               ///< chosen. Other names are aliases.
};

/// The best matching live name or alias, with its original spelling.
struct IdentityNameMatch {
  std::string claim_id; ///< Open this claim to see the evidence for the name.
  std::string name; ///< The spelling as recorded.
  bool preferred{}; ///< Whether this is the selected name claim.
  bool spelling_variant{}; ///< True if matching required ignoring Latin accents or treating
                           ///< straight and curly apostrophes alike.
};

/// One matching live card explicitly linked to this person.
struct IdentityCardMatch {
  std::string card_id; ///< Open this card in the searched project.
  std::string title; ///< The card title.
  std::string
      excerpt; ///< Matching text from the title, body or tags, with matches in square brackets.
  std::vector<std::string> roles; ///< Up to three recorded link kinds, in lexical order. A mention
                                  ///< alone says nothing about expertise.
  long long role_count{
  }; ///< How many roles the person has on this card, including any omitted above.
  bool phrase_match{
  }; ///< True for a phrase match. False when all the words occur on this card in any order.
};

/// One person and the reasons they matched, even when someone else shares their name.
struct IdentitySearchHit {
  std::string identity_id; ///< Use this ID for the person and their backlinks.
  std::optional<std::string>
      preferred_name; ///< The selected live spelling, or null if none is available.
  std::optional<IdentityNameMatch>
      matched_name; ///< The highest-ranked matching name, breaking ties by folded spelling then
                    ///< claim ID, or null for a card-only match.
  std::vector<IdentityCardMatch>
      cards; ///< Up to three matching cards by relevance, breaking ties by card ID.
  long long matching_card_count{
  }; ///< The total number of distinct live cards matching this query for this person.
};

/// One live card link, including the recorded reason for showing the card.
struct BriefingCard {
  std::string card_id; ///< Open this card in the briefing's project.
  std::string title; ///< The card title.
  std::string role; ///< The link kind as recorded, such as mentions or authored_by.
  long long updated_at{}; ///< When the card changed. This says nothing about when the people met.
};

/// One unwithdrawn assertion about a person and a Resource, including correspondence.
struct BriefingResource {
  std::string resource_id; ///< Open this Resource in the briefing's project.
  std::string label; ///< The Resource label.
  std::string claim_id; ///< Open this claim to check its source, attribution and validity.
  std::string role; ///< The recorded relationship property, such as sender or recipient.
  long long updated_at{}; ///< When the Resource changed. Delivery and reading status are unknown.
};

/// Evidence about a person, with independent limits for each section.
struct IdentityBriefing {
  std::string project_id; ///< The project in which every source ID must be opened.
  std::string identity_id; ///< The person the briefing concerns.
  std::optional<std::string>
      viewer_id; ///< The explicitly requested other person, or null for any counterpart.
  std::vector<BriefingCard>
      recent_cards; ///< Live links by card update descending, then card ID and link kind.
  std::vector<BriefingResource> recent_resources; ///< Resource claims by Resource update
                                                  ///< descending, then Resource ID and claim ID.
  std::vector<Milestone>
      recorded_days; ///< Meetings with an occurred day, latest matching day first.
  std::vector<Milestone>
      recorded_instants; ///< Meetings with an occurred instant, latest matching instant first.
  std::vector<Milestone> unconfirmed_days; ///< Outstanding meetings with a start day before the
                                           ///< as_of day, latest matching day first.
  std::vector<Milestone> unconfirmed_instants; ///< Outstanding meetings with a start instant before
                                               ///< as_of, latest matching instant first.
  std::vector<Milestone>
      upcoming_days; ///< Outstanding meetings with a start day, earliest matching day first.
  std::vector<Milestone> upcoming_instants; ///< Outstanding meetings with a start instant, earliest
                                            ///< matching instant first.
  std::vector<Milestone> responsible; ///< Open work this person owes, newest creation first. The
                                      ///< viewer, if supplied, is promised_to.
  std::vector<Milestone> promised_to; ///< Open work promised to this person, newest creation first.
                                      ///< The viewer, if supplied, is responsible.
  std::vector<std::string> more; ///< Names of sections with omitted results. Increase limit or use
                                 ///< the underlying reads to explore further.
};

/// One assertion. Independent assertions keep distinct IDs even when their contents agree.
struct Claim {
  std::string
      project_id; ///< The owning project. All Holder references in this record are local to it.
  std::string claim_id; ///< The stable ID used to cite, correct or challenge this assertion.
  ClaimReference subject; ///< Who or what the assertion concerns.
  std::string property; ///< What is asserted, such as known_as, email, account, worked_with or
                        ///< attributed_to.
  ClaimValue value; ///< The asserted value or the other end of a relationship.
  std::optional<ClaimValidity>
      validity; ///< When this applied in the world, or null if neither boundary is known.
  long long recorded_at{}; ///< When Holder recorded the assertion.
  std::optional<std::string>
      asserted_by; ///< Who made the assertion, if known. Project history records who saved it.
  std::optional<ClaimReference>
      source; ///< The cited evidence, such as a card or a particular edition of a work, if known.
  std::optional<std::string> corrects; ///< The earlier claim this one corrects, if any. Both remain
                                       ///< independently addressable.
  bool withdrawn{}; ///< Whether this assertion has been withdrawn. Its original content remains
                    ///< available for citation.
};

/// The original Git author on one commit reachable from this project's HEAD.
struct GitAuthorObservation {
  std::string oid; ///< Full commit ID for checking the evidence.
  std::string name; ///< Name from the author field, preserving the recorded spelling.
  std::string email; ///< Address from the author field. A no-reply address does not establish a
                     ///< service login.
  long long authored_at{
  }; ///< Author time in Unix seconds. Use this time when resolving this observation.
};

/// One exact Git author pair in a contributor's share of this page.
struct GitContributorAuthor {
  std::string name; ///< Recorded Git name.
  std::string email; ///< Recorded Git address.
  long long commit_count{}; ///< Commits attributed to this group under this pair on this page.
  std::string example_oid; ///< First commit seen for the pair in this group, in Git walk order.
  long long example_authored_at{
  }; ///< Use this author time with resolve_git_author to check the example.
};

/// Fallback and invalid authors are never assigned to people. Ambiguous means competing claims.
enum class GitContributorState { Resolved, Ambiguous, Unknown, Fallback, Invalid };

/// One project person or one unresolved pair with a particular attribution state.
struct GitContributor {
  GitContributorState state; ///< Fallback and invalid authors are never assigned to people.
                             ///< Ambiguous means competing claims.
  std::optional<std::string>
      identity_id; ///< The project person for a resolved group. All other groups have no person.
  std::optional<std::string>
      display_name; ///< Current preferred name, if available. Names are never grouping keys.
  long long commit_count{}; ///< Number of commits in this group on this page, including merges.
  long long first_authored_at{}; ///< Earliest author time in this group on this page.
  long long last_authored_at{}; ///< Latest author time in this group on this page.
  std::vector<GitContributorAuthor>
      authors; ///< Exact author pairs in order of first appearance in this group.
};

/// A bounded portion of the contributor directory, grouped after resolving individual commits.
struct GitContributorPage {
  std::optional<std::string>
      head_oid; ///< Project HEAD for this walk, null for an empty repository.
  std::vector<GitContributor>
      items; ///< Groups in order of first appearance. A group may continue on another page.
  std::optional<std::string>
      next_cursor; ///< Resume at the same HEAD. Restart from the first page if the project changed.
};

/// The project records changed in the single review commit.
struct GitAuthorReviewResult {
  std::vector<Claim>
      changes; ///< Withdrawn original, new preferred name and new associations, as applicable.
};

/// Resolved only for exactly one distinct Identity with applicable claims.
enum class GitAuthorResolutionState { Resolved, Ambiguous, Unknown };

/// Why this author was resolved or left unresolved.
enum class GitAuthorResolutionReason {
  ExactAuthor,
  CompetingIdentities,
  NoMatchingClaim,
  HolderFallback,
  InvalidAuthor
};

/// Which project person, if any, the evidence identifies at the given author time.
struct GitAuthorResolution {
  GitAuthorResolutionState
      state; ///< Resolved only for exactly one distinct Identity with applicable claims.
  std::optional<std::string>
      identity_id; ///< That Identity's ID, or null for ambiguous and unknown authors.
  GitAuthorResolutionReason reason; ///< Why this author was resolved or left unresolved.
  std::vector<std::string> claim_ids; ///< All applicable claims in ID order. Open each with
                                      ///< get_claim to inspect its subject, source and dates.
};

/// Only a confirmed pair connects records. Active confirmations and declines together mean
/// disputed.
enum class IdentityMatchState { Proposed, Confirmed, Declined, Disputed };

/// Live evidence for one unordered pair. Open each claim ID with get_claim.
struct IdentityMatch {
  std::string first_id; ///< The smaller Identity ID in lexical order.
  std::string second_id; ///< The other Identity ID.
  IdentityMatchState state; ///< Only a confirmed pair connects records. Active confirmations and
                            ///< declines together mean disputed.
  std::vector<std::string>
      proposal_ids; ///< Unwithdrawn same_person_as claims in either direction, by ID.
  std::vector<std::string> confirmation_ids; ///< Live confirmations of those proposals, by ID. Each
                                             ///< decision's subject identifies its proposal.
  std::vector<std::string> decline_ids; ///< Live declines of those proposals, by ID.
};

/// The records connected by confirmed matches in one project snapshot.
struct IdentityGroup {
  std::string project_id; ///< The project that owns all the records and evidence.
  std::string identity_id; ///< The starting record.
  std::vector<std::string> identity_ids; ///< The starting record and everyone reachable through
                                         ///< confirmed pairs, once each in ID order.
  std::vector<IdentityMatch> matches; ///< All pairs touching these records, including unresolved
                                      ///< proposals, ordered by first and second ID.
};

/// The kind of item.
enum class TrashItemType { Card, AiMessage };

/// A trashed card or AI message.
struct TrashItem {
  TrashItemType type; ///< The kind of item.
  std::string project_id; ///< The project that owns the item.
  std::optional<std::string> card_id; ///< The card ID, present for a card.
  std::optional<std::string> message_id; ///< The message ID, present for an AI message.
  std::optional<std::string> thread_id; ///< The AI thread containing a message.
  std::optional<std::string> title; ///< The card title, if this is a card.
  std::optional<std::string> role; ///< The AI message role, if this is a message.
  long long deleted_at{}; ///< When the item entered Trash.
  std::optional<long long> created_at; ///< When the AI message was created.
  std::optional<std::string> rel_path; ///< The card's relative file path.
};

/// The project whose Trash was emptied.
struct TrashEmptyResult {
  std::string project_id; ///< The requested project, including when it had no trashed items.
};

/// The ID of a permanently removed item.
struct TrashDeleteResult {
  std::optional<std::string> card_id; ///< The removed card's ID, or null for a message.
  std::optional<std::string> message_id; ///< The removed AI message's ID, or null for a card.
};

/// A card matching a full-text query.
struct SearchCard {
  std::string card_id; ///< The matching card's ID.
  std::string title; ///< The card's current title.
  long long updated_at{}; ///< When the card was last updated.
  long long created_at{}; ///< When the card was created.
  std::string snippet; ///< A highlighted excerpt from the match.
  double rank{}; ///< The FTS relevance score; lower scores rank first.
  std::optional<std::string>
      card_type; ///< What kind of card this is, as on the card: null for a plain card.
};

/// An AI message matching a full-text query.
struct SearchMessage {
  std::string message_id; ///< The matching message's ID.
  long long created_at{}; ///< When the message was created.
  std::string snippet; ///< A highlighted excerpt from the match.
  double rank{}; ///< The FTS relevance score; lower scores rank first.
};

/// A resource matching a full-text query.
struct SearchResource {
  std::string resource_id; ///< The matching resource's ID.
  std::string label; ///< The resource's current label.
  std::string snippet; ///< A highlighted excerpt from the match.
  double rank{}; ///< The FTS relevance score. Lower scores rank first.
};

/// The location of a match in an attached PDF.
struct SearchPdfPage {
  std::string asset_id; ///< The attached PDF's asset ID.
  std::string filename; ///< The original filename of the PDF.
  std::int32_t page_number{}; ///< The one-based page position in the PDF.
};

/// A matched range in plain UTF-8 text.
struct SearchTextRange {
  std::int32_t start_byte{}; ///< The inclusive byte offset of the match.
  std::int32_t end_byte{}; ///< The exclusive byte offset of the match.
};

/// A page matching either saved extracted text or a saved translation.
struct SearchPdfMatch {
  std::string resource_id; ///< The resource carrying the PDF attachment.
  std::string label; ///< The resource's current label.
  std::string snippet; ///< A plain-text excerpt from the page.
  double rank{}; ///< The FTS relevance score. Lower scores rank first.
  SearchPdfPage pdf_page; ///< The attachment and page of the match.
  std::string extraction_id; ///< The saved extraction that matched or served as the source for the
                             ///< translation.
  std::string page_text_sha256; ///< The SHA-256 of the exact matched page text encoded as UTF-8, in
                                ///< lower-case hex.
  std::optional<std::string>
      translation_id; ///< The saved translation that matched, if the query matched translated text.
  std::optional<std::string>
      attachment_sha256; ///< The plaintext hash of the PDF attachment at the time of the match.
  std::vector<SearchTextRange>
      snippet_ranges; ///< The matched ranges in the excerpt, in order without overlaps.
  std::vector<SearchTextRange>
      page_match_ranges; ///< The matched ranges in the full page identified by page_text_sha256, in
                         ///< order without overlaps.
};

/// How often one term occurs across the counted cards.
struct TermStatistic {
  std::string term; ///< The term asked for.
  long long cards{}; ///< How many counted cards contain it, 0 when none do.
  long long occurrences{}; ///< How many times it occurs in them altogether.
};

/// Word and number counts across a project's live cards, by their stems scheme forms.
struct TermStatistics {
  std::optional<std::string>
      language; ///< The primary subtag the cards were tokenised with, or null for none.
  std::string segmenter; ///< What divided the text, as tokenize reports it.
  std::optional<std::string>
      stemmer; ///< The stemmer used, as tokenize reports it, or null when there was none.
  std::int32_t version{}; ///< Holder's version of its schemes, as tokenize reports it.
  std::string unicode_version; ///< The Unicode version core's character data follows.
  long long live_cards{}; ///< How many live cards the project has.
  long long counted_cards{
  }; ///< How many of them the totals describe. Every total covers exactly these cards.
  long long distinct_terms{}; ///< How many different terms the counted cards hold.
  long long occurrences{}; ///< How many terms the counted cards hold altogether.
  bool complete{
  }; ///< Whether every live card was counted as it stands. False when counting ran out of time or a
     ///< card changed meanwhile: ask again to count the rest, and until then a zero may only mean
     ///< not counted yet. While cards that have left, such as trashed ones, are still being
     ///< removed, every count is zero: the counted cards are always live ones.
  std::vector<TermStatistic> terms; ///< Each term asked for, in the same order.
};

/// One phrase that says what a card is about.
struct CardKeyphrase {
  std::string text; ///< The phrase as written most often, its words joined by single spaces: what
                    ///< to show people, never a stem.
  std::string key; ///< The phrase's words as tokenize's stems scheme normalises them, joined by
                   ///< single spaces.
  double score{}; ///< How well the phrase describes the card, above 0 and below 1, higher being
                  ///< better. Comparable within one result, not across cards.
  std::vector<Span> title; ///< Where the phrase occurs in the card's title, in order.
  std::vector<Span> body; ///< Where the phrase occurs in the card's body, in order.
};

/// The best phrases of one card, best first.
struct CardKeyphrases {
  std::optional<std::string> language; ///< The primary subtag the card and the project's cards were
                                       ///< tokenised with, or null for none.
  std::optional<std::string>
      stemmer; ///< The code that chose the stemmer keys use, as tokenize's stems scheme reports it.
  std::optional<std::string> stopwords; ///< The stopword list phrases may not begin or end with, as
                                        ///< tokenize's stems scheme reports it.
  std::string segmenter; ///< What divided the text, as segment reports it.
  std::int32_t version{
  }; ///< Holder's version of keyphrase extraction, as extract_keyphrases reports it.
  std::int32_t text_version{
  }; ///< The version of the stems scheme keys come from, as tokenize reports it.
  std::string unicode_version; ///< The Unicode version core's character data follows.
  long long live_cards{}; ///< How many live cards the project has, as term statistics report it.
  long long counted_cards{
  }; ///< How many of them rarity was measured across, as term statistics report it.
  bool complete{}; ///< Whether every live card was counted, as term statistics report it. When
                   ///< false, ask again for rarity across more of the project.
  std::vector<CardKeyphrase> keyphrases; ///< The phrases, best first; equal scores in text order.
};

/// Another live card in the project that shares telling words with the card.
struct SimilarCard {
  CardSummary card; ///< The similar card.
  double score{
  }; ///< How similar the two cards' words are, above 0 and at most 1: the cosine of their word
     ///< counts, rarer words weighing more. The same whichever of the two is asked about.
  std::vector<std::string>
      shared; ///< Up to five words the two share, as the card asked about writes them, those that
              ///< counted most first. Never only stopwords.
};

/// Cards similar to one card, best first.
struct SimilarCards {
  std::optional<std::string>
      language; ///< The primary subtag the cards were tokenised with, or null for none.
  std::int32_t version{}; ///< Holder's version of finding similar cards. Raised when the same cards
                          ///< may give another answer.
  long long live_cards{}; ///< How many live cards the project has, as term statistics report it.
  long long counted_cards{}; ///< How many of them could be found, and rarity was measured across,
                             ///< as term statistics report it.
  bool complete{}; ///< Whether every live card was counted and nothing stopped the comparison
                   ///< early. When false, ask again. It doesn't promise that no closer card exists.
  std::vector<SimilarCard>
      cards; ///< The similar cards, highest score first; equal scores by card ID.
};

/// How it was found: vocabulary, by matching the card's words against the project's tags; similar,
/// only because similar cards carry it.
enum class SuggestedTagFoundBy { Vocabulary, Similar };

/// A tag the project already uses that the card's text mentions, or that similar cards carry.
struct SuggestedTag {
  std::string tag; ///< The tag, in full, such as garden/roses.
  SuggestedTagFoundBy
      found_by; ///< How it was found: vocabulary, by matching the card's words against the
                ///< project's tags; similar, only because similar cards carry it.
  bool exact{}; ///< Whether the words matched as written, ignoring case; false when only their
                ///< stems did, or the card doesn't mention it.
  double score{}; ///< How strongly the card mentions it, below 1; 0 when it doesn't.
  std::vector<Span> title; ///< Where the card's title mentions it, in order.
  std::vector<Span> body; ///< Where the card's body mentions it, in order.
  std::vector<CardSummary>
      similar_cards; ///< The similar cards that carry it, most similar first, when enough do to
                     ///< count for the tag; otherwise empty. Never empty when found_by is similar.
};

/// How it was found: vocabulary, by matching the card's words against the project's titles.
enum class SuggestedLinkFoundBy { Vocabulary };

/// Another live card in the project whose title the card's text mentions.
struct SuggestedLink {
  CardSummary card; ///< The card to link to.
  bool ambiguous{}; ///< Whether another live card in the project has the same title, ignoring case:
                    ///< show where each one is before linking.
  SuggestedLinkFoundBy found_by; ///< How it was found: vocabulary, by matching the card's words
                                 ///< against the project's titles.
  bool exact{
  }; ///< Whether the words matched as written, ignoring case; false when only their stems did.
  double score{}; ///< How strongly the card mentions it, above 0 and below 1. For ordering within
                  ///< one result: exact matches come first, then by score.
  std::vector<Span> title; ///< Where the card's title mentions it, in order.
  std::vector<Span> body; ///< Where the card's body mentions it, in order.
};

/// Tags and links to suggest for a card, best first. Suggestions are never stored.
struct CardConnections {
  std::optional<std::string> language; ///< The primary subtag the card and its project's vocabulary
                                       ///< were tokenised with, or null.
  std::int32_t version{}; ///< Holder's version of suggesting connections. Raised when the same
                          ///< cards may give another answer.
  long long live_cards{}; ///< How many live cards the project has, as term statistics report it.
  long long counted_cards{
  }; ///< How many of them rarity was measured across, as term statistics report it.
  bool complete{}; ///< Whether the card was checked against every tag and title, and rarity and
                   ///< similar cards cover every live card. When false, ask again: once people's
                   ///< work is done, or for more cards.
  std::vector<SuggestedTag>
      tags; ///< Tags the card doesn't carry yet, best first: those the card mentions and similar
            ///< cards carry, then those its title mentions exactly, then the rest similar cards
            ///< carry, then the rest it mentions.
  std::vector<SuggestedLink> links; ///< Cards it doesn't link to yet, best first.
};

/// A device that uses the person's Home.
struct HomeDevice {
  std::string device_id; ///< Its ID in Home.
  std::string name; ///< What it calls itself. It can be empty.
  long long added_at{}; ///< When it was added, in seconds since the Unix epoch.
  std::optional<long long> joined_at; ///< When it first had Home's cards; null for one that never
                                      ///< finished, which may still be able to open Home.
  std::optional<std::string> ssh_key; ///< The fingerprint of its own SSH key, as in SHA256:…, to
                                      ///< find it by on a Git server; null when it has none.
  bool this_device{}; ///< Whether it's the one asked.
};

/// Where a code would have a device join a Home. Show it on both devices, for the person to
/// compare. That helps against a mistake, not against somebody else's code, which can say anything.
struct HomeToJoin {
  std::string address; ///< Home's Git address.
  std::string server; ///< The server in that address, with any port. Show it by itself: the rest
                      ///< can be made to look like another's.
  std::optional<std::string> account; ///< Whose it is on GitHub; null for another server.
  std::optional<std::string>
      computer; ///< What the device that shows the code calls itself; null when it hasn't said.
  std::optional<std::string>
      home_code; ///< The end of Home's ID, in groups of four; null when the code doesn't say.
};

/// How joining a Home stands. Without a number, the other device hasn't answered yet.
struct HomeJoinProgress {
  std::optional<std::string> number; ///< Six digits to show, for the person to type on the other
                                     ///< device; null until it has answered.
  bool needs_confirming{
  }; ///< The number was typed, but this device has cards or projects of its own, which would go to
     ///< that Home. So ask the person whether their other device says that this one can open Home
     ///< now. A code from somebody else can look right in every other way. Nothing is here yet, and
     ///< stopping leaves it so.
  std::optional<Project> project; ///< Home, once the number was typed, and confirmed if needed. Its
                                  ///< cards come with its first sync.
};

/// The device's time-zone rules, used where core has no native zone database.
class TimeZoneProvider {
 public:
  virtual ~TimeZoneProvider() = default;
  /// The zone's seconds east of UTC at an instant, or null when the zone is unknown.
  virtual std::optional<long long> utc_offset(const std::string& zone, long long utc_seconds) = 0;
  /// The device's current time-zone identifier, such as Europe/London.
  virtual std::string current_zone() = 0;
};

/// Whether people's work is waiting on this device, so derived work can give way to it.
class UserWork {
 public:
  virtual ~UserWork() = default;
  /// Whether a save, or other work someone is waiting for, is queued or running.
  virtual bool waiting() = 0;
};

/// A process-wide secure store for device secrets and project encryption keys.
class KeyringProvider {
 public:
  virtual ~KeyringProvider() = default;
  /// Return a secret, or null when absent. Failure is distinct from absence.
  virtual std::optional<std::string> lookup(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id
  ) = 0;
  /// Store a secret; failure leaves the caller informed.
  virtual void store(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id,
      const std::string& label,
      const std::string& secret
  ) = 0;
  /// Remove a secret; an absent secret is not a failure.
  virtual void remove(
      int kind,
      const std::string& service,
      const std::string& account,
      const std::optional<std::string>& project_id
  ) = 0;
};

/// Signs SSH authentication challenges with a host-owned private key.
class SshSigner {
 public:
  virtual ~SshSigner() = default;
  /// Return a DER-encoded P-256 ECDSA signature for the challenge bytes.
  virtual std::vector<unsigned char> sign(const std::vector<unsigned char>& data) = 0;
};

/// The GitHub account the person is signed in to on this device, for Git to sync with.
class GitSignIn {
 public:
  virtual ~GitSignIn() = default;
  /// A token that works now, or null when there is no sign-in to use.
  virtual std::optional<std::string> access_token() = 0;
  /// Who is signed in, or null: the account's ID and login as ID+login, such as 583231+octocat.
  virtual std::optional<std::string> account() = 0;
};

class StorageProviderFailure : public std::runtime_error {
 public:
  StorageProviderFailure(int error_code, const std::string& message)
      : std::runtime_error(message),
        code(error_code) {}
  int code;
};

/// Stores opaque asset objects under a host-managed provider name.
class StorageProvider {
 public:
  virtual ~StorageProvider() = default;
  /// Upload a staged file. A typed failure leaves the source intact.
  virtual void put(
      const std::string& object_key,
      const std::string& staged_file_path,
      long long stored_size,
      const std::string& stored_sha256
  ) = 0;
  /// Download an object to the destination file.
  virtual void get(const std::string& object_key, const std::string& destination_file_path) = 0;
  /// Return false when absent; an inability to check is a failure.
  virtual bool exists(const std::string& object_key) = 0;
  /// Remove an object; absence is not a failure.
  virtual void remove(const std::string& object_key) = 0;
};

/// Token and sentence boundaries for any language, such as ICU's dictionary-based breaking.
class TextSegmenter {
 public:
  virtual ~TextSegmenter() = default;
  /// Every token and sentence of text, in order; language is null when the caller gave none.
  virtual Segmentation segment(
      const std::string& text,
      const std::optional<std::string>& language
  ) = 0;
};

/// The version of the core library loaded.
CoreVersion version();

/// Install this device's time-zone provider for the process.
/// Registration takes ownership of the provider even when validation fails. A replacement
/// releases the previous provider after active callbacks finish. Callbacks may run on any
/// thread. Null offset means an unknown zone; a callback failure is an unexpected error.
void register_time_zone_provider(std::shared_ptr<TimeZoneProvider> provider);

/// Install this process's view of people's work, so derived work gives way to it.
/// Term statistics and card keyphrases ask it between cards and saves, and stop early when
/// work is waiting, as when their budget runs out: the work done is kept, at least one card
/// is counted, and the result says it is incomplete. Without one, derived work never stops
/// early for it. Registration takes ownership even when validation fails; a replacement
/// releases the previous one after active callbacks finish. A callback failure counts as no
/// work waiting.
void register_user_work(std::shared_ptr<UserWork> provider);

/// Install a process-wide secure store for secrets.
/// Registration takes ownership even on failure. Replacement releases the previous provider
/// after active callbacks finish. Callbacks may run on any thread. A null lookup result means
/// no secret; callback failure remains distinct from a miss.
void register_keyring_provider(std::shared_ptr<KeyringProvider> provider);

/// Install a context's SSH identity, replacing its previous signer.
/// public_key_blob is the raw SSH wire-format ecdsa-sha2-nistp256 key. Registration
/// takes ownership of the signer even when validation fails; replacement or context
/// destruction releases it after active signing calls finish. Callbacks may run on any thread.
void register_ssh_signer(
    holder_context* context,
    std::string username,
    std::vector<unsigned char> public_key_blob,
    std::shared_ptr<SshSigner> provider
);

/// Install this process's GitHub sign-in, so projects on GitHub sync as that person.
/// Git connects to repositories on github.com over HTTPS with the account's token, and with
/// the context's SSH signer when there is no token or GitHub refuses it. Changes to those
/// projects, and to ones without a remote, name the account as their author. Other hosts
/// never see the sign-in. Registration takes ownership even when validation fails; a
/// replacement releases the previous provider after active callbacks finish. Callbacks may
/// run on any thread.
void register_git_sign_in(std::shared_ptr<GitSignIn> provider);

enum class RegisterStorageProviderKind { S3Compatible, GoogleDrive };

/// Install or replace the process-wide storage provider for one location provider kind.
/// local_directory is built into core and cannot be registered. Registration takes
/// ownership even on failure; replacement releases the old provider after active asset
/// operations finish. Callbacks may run on any thread. Storage callback failures carry
/// one of StorageProvider's declared error codes and a message.
void register_storage_provider(
    RegisterStorageProviderKind kind,
    std::shared_ptr<StorageProvider> provider
);

/// Set libgit2's process-wide home directory before Git operations.
/// On Android, pass a writable app-private directory so SSH can find its known_hosts file.
/// Call once before Git work starts; desktop hosts with a normal home directory need no override.
void configure_git_home(std::string path);

/// Trust the certificate authorities in a PEM file when Git connects over HTTPS.
/// For a system whose own list Git can't find, as on Android; without it Git refuses every HTTPS
/// server there. Call once before Git work starts. Desktop systems need no override, and macOS and
/// Windows, which check with the system itself, refuse one.
void configure_git_certificates(std::string path);

/// Trust an SSH server's key from now on, as RemoteTestResult's server gives it.
/// Call it only after the person has seen the key's fingerprint and said so. It replaces any other
/// key this device has for that host and port, in the known_hosts file SSH uses. Holder never does
/// either by itself.
void trust_git_server(std::string host, std::int32_t port, std::string key);

/// Open a context on a data directory: the handle every other operation works through.
/// Opening makes the directory's database, or rebuilds it from the project files when it is
/// missing, damaged or from an older schema; that needs schema_sql. A context holds one database
/// connection and must not run two calls at once: open one per thread or serial worker, the first
/// before the others since it may rebuild. The platform keyring must be registered first when
/// encrypted projects may need rebuilding. Release the context with context_destroy.
/// @return A new context, which the caller owns and releases with the closing operation.
holder_context* context_open(std::string data_dir, std::optional<std::string> schema_sql);

/// Release a context. No call on it may still be running, and it must not be used again.
void context_destroy(holder_context* context) noexcept;

/// Rebuild a data directory's database from its project files, keeping the old one aside.
/// No context on the directory may be open while this runs: close them all first and open them
/// again after. The platform keyring must be registered first when encrypted projects are present.
/// A dry run only counts what a rebuild would read.
DatabaseRebuildReport database_rebuild(std::string data_dir, std::string schema_sql, bool dry_run);

/// The message of an error core returned, as UTF-8 text.
/// The text belongs to the error and lasts until error_destroy releases it. An error that is null
/// has the empty message.
const char* error_message(const holder_error* error) noexcept;

/// Release an error core returned. Releasing null does nothing; an error must not be used again.
void error_destroy(holder_error* error) noexcept;

/// Find a lowest-cost sequence of Actions that projects the Goal.
/// Equal-cost choices follow discovery order using the supplied Action order.
/// Exactly one form is required per condition and effect. An observation
/// can support a presence condition during search, but cannot establish
/// equality to a concrete value. Projected facts are never observations.
/// The operation does not execute Actions or mutate the input State.
Plan plan_actions(const PlanningRequest& request);

/// Split text into tokens with a named scheme.
/// The caller chooses the language. Null asks for processing without one; core never
/// substitutes a device setting such as the primary language. index splits and normalises
/// text as Holder's search index does, so its normalised tokens are the terms search
/// matches. It does not depend on language and reports none. segments takes every token segment
/// finds for the language, with its kind, and case-folds words and numbers. stems also reduces
/// words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
/// stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
/// they used. Results carry a version, so stored ones can tell when they are stale.
Tokenization tokenize(const TokenizeRequest& request);

/// Divide text into tokens and sentences.
/// The caller chooses the language; null asks for division without one. A registered
/// TextSegmenter does the work, so languages written without spaces are divided properly;
/// without one, core divides by Unicode's character properties, and segmenter says which did
/// it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
/// one's kind.
Segmentation segment(const SegmentRequest& request);

/// Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.
/// For an editor whose text changed while a save was under way: base is the text it sent, mine the
/// text it holds now, and theirs the content update_card returned. Text holding a NUL is an
/// InvalidArgument.
MergedText merge_text(const MergeTextRequest& request);

/// Find the phrases that best say what a text is about.
/// Reads the text alone: nothing about other texts or a project. Candidates are runs of up
/// to max_words words and numbers within a sentence, beginning and ending with a word that
/// is not a stopword, so "bank of England" can be one. Each word is scored from the text
/// itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
/// how early, how often capitalised, how many sentences hold it and how varied its
/// neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
/// same key are one; a phrase that only occurs within a longer one, which occurs at least
/// twice, gives way to it; one that shares at least 80% of its character trigrams with a
/// better phrase, or occurs once and contains one, is left out.
Keyphrases extract_keyphrases(const KeyphraseRequest& request);

/// Install this device's text segmenter for the process.
/// Registration takes ownership of the segmenter even when validation fails. A replacement
/// releases the previous one after active callbacks finish. Callbacks may run on any
/// thread. A callback failure, or spans outside the text or out of order, is an unexpected
/// error.
void register_text_segmenter(std::shared_ptr<TextSegmenter> provider);

/// List a project's storage declarations, with this device's binding status and preferred location.
/// Locations are most recently updated first. A project with none, or one this device does not
/// have, lists none. The daemon serves this as GET /locations.
/// @throws KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
StorageLocationList list_storage_locations(holder_context& context, std::string project_id);

/// Get a storage declaration and this device's binding status.
/// @throws NotFound
ProjectStorageLocation get_storage_location(holder_context& context, std::string location_id);

/// Create a project's portable storage declaration.
/// @throws NotFound, RepositoryLocked
ProjectStorageLocation create_storage_location(
    holder_context& context,
    const NewStorageLocation& request
);

/// Change a storage declaration; configuration replaces the whole map.
/// @throws NotFound, RepositoryLocked
ProjectStorageLocation update_storage_location(
    holder_context& context,
    std::string location_id,
    const StorageLocationUpdate& request
);

/// Delete an unused declaration, its binding and its preferred setting on this device.
/// @throws NotFound, Conflict, RepositoryLocked
LocationDeleteResult delete_storage_location(holder_context& context, std::string location_id);

/// Fetch a card.
/// A card in the trash or in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card get_card(holder_context& context, std::string project_id, std::string card_id);

/// Fetch a live card's metadata without reading its content.
/// A card in the trash or in another project is not found.
/// @throws NotFound
CardMetadata get_card_metadata(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Read a card's metadata in its owning project, including a card in Trash.
/// Embedders use this to keep a card handle usable for restore and purge. It does
/// not read the card's content or expose a cross-project lookup.
/// @throws NotFound
CardMetadata get_card_any_state(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Read a live card's path from its project root.
/// The project comes first, then live ancestor cards and the requested card. A missing or trashed
/// card is not found; a broken or cyclic ancestor chain is invalid.
/// @throws NotFound, HierarchyInvalid
std::vector<CardBreadcrumb> get_card_breadcrumbs(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Read the cards around a live card: edited just before and after it, and beside it among its
/// siblings. Lets a client offer next and previous cards without listing the project. For a card
/// the main views show, these are other cards they show; for an AI card or a thread, others of its
/// type. A missing or trashed card is not found.
/// @throws NotFound
CardNeighbours get_card_neighbours(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Resolve a card reference within a project and deletion scope.
/// @throws NotFound
CardReferenceResolveData resolve_card_reference(
    holder_context& context,
    const CardReferenceResolveRequest& request
);

/// List live card candidates for a reference, preserving the resolver's winning match kind.
/// @throws NotFound
CardReferenceCandidatePage list_card_reference_candidates(
    holder_context& context,
    const CardReferenceCandidatesRequest& request
);

struct ListCardsParentRoots {};
using ListCardsParent = std::variant<ListCardsParentRoots, std::string>;
enum class ListCardsOrder { CardIdAsc, UpdatedDesc, SortKeyAsc, CreatedDesc, TitleAsc };
enum class ListCardsCardType { Any, Ai, Thread, Script };

/// Page through a project's live cards.
/// By default this is what the main views show: plain cards, and with tag also the AI cards and
/// threads someone gave that tag. Pass card_type for the others, such as a conversation's cards
/// with its ID as parent.
///
/// Tag result views use updated_desc, which puts the latest card update first and breaks ties by
/// descending card ID. Rebuilding the projection from the same card files preserves this order.
///
/// Filters combine. Each page reads current data; iterating is not a snapshot.
/// @param parent Omit for every level; roots selects root cards; a card ID selects its children.
/// @param tag Only cards with this tag.
/// @param order updated_desc and created_desc put the latest first and break ties by descending
/// card ID; sort_key_asc follows sibling order; title_asc orders titles ignoring case (full Unicode
/// case folding with canonical normalisation, compared on the first 1,024 bytes) and breaks ties by
/// card ID.
/// @param limit At most 1000 when include_content is true.
/// @param cursor The previous page's next_cursor. Keep the project, filters and order unchanged.
/// @param include_content Include each card's body, and an AI card's prompt.
/// @param include_child_count Include each card's count of live children: those the main views
/// show, or every one when card_type is given.
/// @param card_type Omit for the cards the main views show; any selects every card, including types
/// this Holder doesn't know; ai, thread and script select only that type.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<CardListItem> list_cards(
    holder_context& context,
    std::string project_id,
    std::optional<ListCardsParent> parent,
    std::optional<std::string> tag,
    ListCardsOrder order,
    std::int32_t limit,
    std::optional<std::string> cursor,
    bool include_content,
    bool include_child_count,
    std::optional<ListCardsCardType> card_type
);

/// Create a card.
/// Fails with NotFound when the project or the parent does not exist. A parent that is a
/// conversation, an AI card or a script is an InvalidArgument: the main views don't show those, so
/// they wouldn't show the card either.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card create_card(holder_context& context, std::string project_id, const NewCard& card);

/// Change a card.
/// Each field left out keeps its value, and an update that leaves every field out changes nothing.
/// The title and content are written first, then the parent and place, each as its own change in
/// the project's history. A card in the trash or in another project is not found, and neither is a
/// new parent that does not exist or is in the trash; a parent under the card itself, or a
/// conversation, AI card or script as the parent of a plain card, is an InvalidMove.
///
/// A new title or content needs base_revision, the revision it was written from. When the card has
/// changed since, both changes are merged as Git merges a file, so the card returned may hold more
/// than was sent. Changes to the same lines or lines next to each other, two different new titles,
/// and a revision Holder can't find are a Conflict, and nothing is saved: read the card again and
/// redo the change.
/// @throws NotFound, Conflict, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted,
/// RepositoryLocked
Card update_card(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const CardUpdate& update
);

/// Save a card's new text and keep the version it replaces as a separate card.
/// For an editor whose text clashes with a change made elsewhere: update_card refuses it with
/// Conflict, and this saves it without losing the other version. The version replaced becomes a new
/// card, the last of the card's siblings, titled "<title> (conflicted copy)", with that version's
/// text, tags, links and milestones. It is a conflict copy like those a sync makes, so
/// compare_conflict_copy and the operations beside it work on it.
///
/// Both cards are written as one change in the project's history. When the card is no longer at
/// replaced_revision nothing is written and the error is Conflict: get the card again to see which
/// version would now be replaced.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
KeptCardVersions keep_both_card_versions(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const CardVersionToKeep& version
);

enum class TrashCardChildren { Promote, TrashSubtree };

/// Move a card to the trash.
/// The card and every card that changes with it are written as one change in the project's history.
/// A card already in the trash, or in another project, is not found. A conversation always takes
/// its cards with it, whatever children says. Returns the card as it is in the trash.
/// @param children promote moves the card's live children into its place among its siblings,
/// keeping their own descendants; trash_subtree moves every live descendant to the trash with it.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card trash_card(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    TrashCardChildren children
);

/// Restore a card from the trash.
/// Restores this card only, except that a conversation brings back the cards trashed with it, and a
/// reply brings back its conversation when that is in the trash too. It returns to its parent when
/// that parent is live and reachable, otherwise to its nearest live, reachable ancestor or the top
/// level. Children promoted when it was trashed stay where they are;
/// descendants trashed with it stay in the trash, and come back under it when restored. A card in
/// another project is not found, and one that is not in the trash is a Conflict.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card restore_card(holder_context& context, std::string project_id, std::string card_id);

/// Move a card in its project's hierarchy.
/// When the card's new neighbours leave no room between their places, nearby siblings are re-spaced
/// in the same change, keeping their order; other cards' sort_key values a caller holds may then be
/// out of date. A card in the trash or in another project is not found, and neither is a target or
/// parent that does not exist or is in the trash. A plain card can't go in a conversation or under
/// an AI card, which the main views don't show: that is an InvalidMove. A move that changes nothing
/// writes nothing.
/// @throws NotFound, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card move_card(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const CardMove& move
);

/// Move a card, and the cards below it, to another project.
/// They go to the end of that project's top level, with their text, tags, milestones and attached
/// files. Each gets a new ID, and its history there starts now. The originals go to the trash of
/// the project they came from, whose history still has them, so anyone who shares that project can
/// still read them.
///
/// Links between these cards and others keep working, in both directions. [[Links]] in the text
/// only do so between cards that move together, as they can't lead to another project. Links to
/// people and to conversations with the Assistant stay behind, and so does text read from an
/// attached file, which can be read again.
///
/// Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the
/// project has nowhere to keep it or several places and location_id doesn't say which, or when a
/// script or a conversation with the Assistant is among the cards. Moving a card to the project it
/// is in is an InvalidMove.
/// @throws NotFound, Conflict, InvalidMove, KeyringUnavailable, KeyMissing, DataCorrupted,
/// RepositoryLocked
CardsMoved move_card_to_project(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const CardMoveToProject& destination
);

/// Tag a card.
/// The tag is kept with the card, apart from its content, which is not changed. A card that already
/// carries the tag, kept with it or written in its content, is left as it is. A card in the trash
/// or in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card add_card_tag(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string tag
);

/// Take a tag off a card.
/// A card that does not carry the tag is left as it is. Holder does not rewrite a card's content,
/// so a tag that is written there is a Conflict, and the card is left as it is. A card in the trash
/// or in another project is not found.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card remove_card_tag(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string tag
);

/// List a project's tags.
/// Each tag carried by a live card in the project, with how many carry it, by descending count and
/// then by tag.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<TagCount> list_project_tags(holder_context& context, std::string project_id);

/// List the link kinds Holder knows, with their labels.
/// The list is the same for every project and device. A link may have any other kind.
std::vector<LinkKindLabels> list_link_kinds(holder_context& context);

/// List a card's links.
/// The links the card makes, newest first. A link to a missing Identity stays listed by ID so it
/// can be corrected or removed. A card in the trash or in another project is not found.
/// @param include_deleted Include links to targets in the trash. A link to a card in another
/// project is listed whether or not that card can be found here.
/// @throws NotFound
std::vector<Link> list_card_links(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    bool include_deleted
);

enum class ListCardBacklinksScope { Local, External, AllAvailable };

/// List the links to a card.
/// Links from cards and AI messages, newest first. External links come only from projects on this
/// device, so they are never all there may be. A card in the trash or in another project is not
/// found.
/// @param scope local lists links from the card's own project; external, links from the other
/// projects on this device; all_available, both.
/// @param include_deleted Include links from cards and AI messages in the trash.
/// @throws NotFound
std::vector<Link> list_card_backlinks(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    ListCardBacklinksScope scope,
    bool include_deleted
);

/// Link a card to something.
/// Use target_type identity with a person in this project and a kind such as about, mentions or
/// authored_by. A link is one target, of one type in one project, with one kind. Making a link that
/// already exists sets its label and keeps when it was made, unless if_absent asks to leave it as
/// it is. A target in the card's project must exist and not be in the trash; a card in another
/// project may be one this device does not have. A card in the trash or in another project is not
/// found, and neither is a target that does not exist or is in the trash.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Link add_card_link(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const NewLink& link
);

enum class RemoveCardLinkTargetType { Card, AiMessage, AiThread, Resource, Identity };

/// Remove a link from a card.
/// Removes the one link to that target, of that type in that project, with that kind, and returns
/// the card's remaining links as list_card_links lists them by default. A card without that link is
/// left as it is. A card in the trash or in another project is not found.
/// @param target_project_id Omit for the card's own project.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Link> remove_card_link(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    RemoveCardLinkTargetType target_type,
    std::string target_id,
    std::string kind,
    std::optional<std::string> target_project_id
);

/// List a card's milestones.
/// By when they were made, then by ID. A card in the trash or in another project is not found.
/// @throws NotFound
std::vector<Milestone> list_card_milestones(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Put a milestone on a card.
/// The milestone gets a new ID. Each date must be a real day or instant. Use a person from the
/// card's project for each role. Repeating a person and role pair is invalid. A card in the trash
/// or a card or person in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Milestone add_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    const NewMilestone& milestone
);

/// Change a milestone.
/// Each field left out keeps its value, and an update that changes nothing writes nothing. Each
/// date must be a real day or instant. Supplied people must exist in the card's project. Supply the
/// full list of roles to correct them. A card in the trash or in another project is not found, and
/// neither is a milestone that is not on the card.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Milestone update_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string milestone_id,
    const MilestoneUpdate& update
);

/// Take a milestone off a card.
/// Returns the card's remaining milestones, as list_card_milestones lists them. A card without the
/// milestone is left as it is. A card in the trash or in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Milestone> remove_card_milestone(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string milestone_id
);

enum class ListIdentityMilestonesRole { Any, Participant, Responsible, PromisedTo };
enum class ListIdentityMilestonesOutcome { Any, Outstanding, Completed, Cancelled, Skipped };

/// List a person's milestones on live cards in this project, including undated commitments.
/// Use responsible for what this person owes and promised_to for what they are waiting for.
/// A counterpart must have the opposite role, or also be a participant for a participant search.
/// Participation alone implies no promise. Both people must exist in the project.
///
/// A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
/// open. A search by day leaves out dates with a time, and a search by instant leaves out dates
/// without one. To find the latest of all, such as when two people last met, do both searches and
/// compare. With bounds, order by the latest matching value first, otherwise by newest creation
/// first. Break ties by milestone ID ascending. Each milestone appears once with all dates, roles
/// and source IDs. Use occurred for recorded events. Neither a planned date nor a resolution proves
/// an event happened.
/// @param role This person's role on the milestone.
/// @param counterpart_id Another person on the same milestone. Requires a specific role.
/// @param outcome The recorded outcome, independent of dates.
/// @param kind Exact milestone kind.
/// @param date_role Require this date role, such as due or occurred.
/// @param first_day Earliest calendar day, inclusive.
/// @param last_day Latest calendar day, inclusive.
/// @param first_instant Earliest Unix second, inclusive.
/// @param last_instant Latest Unix second, inclusive.
/// @param cursor Continue with the same people and filters.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Milestone> list_identity_milestones(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    ListIdentityMilestonesRole role,
    std::optional<std::string> counterpart_id,
    ListIdentityMilestonesOutcome outcome,
    std::optional<std::string> kind,
    std::optional<std::string> date_role,
    std::optional<std::string> first_day,
    std::optional<std::string> last_day,
    std::optional<long long> first_instant,
    std::optional<long long> last_instant,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// List a project's milestones with a day in a range.
/// The range holds first_day, last_day and the days between; it is empty when first_day is after
/// last_day. A milestone is listed once, by its first day in the range and then by ID. Milestones
/// on cards in the trash are left out.
/// @param role Only dates with this role; omit for any.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Milestone> list_milestones_by_day(
    holder_context& context,
    std::string project_id,
    std::string first_day,
    std::string last_day,
    std::optional<std::string> role
);

/// List a project's milestones with an instant in a range.
/// The range holds first_instant, last_instant and the instants between; it is empty when
/// first_instant is after last_instant. A milestone is listed once, by its first instant in the
/// range and then by ID. Milestones on cards in the trash are left out.
/// @param role Only dates with this role; omit for any.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Milestone> list_milestones_by_instant(
    holder_context& context,
    std::string project_id,
    long long first_instant,
    long long last_instant,
    std::optional<std::string> role
);

/// What happens in a project over a window of days in a time zone.
/// The window runs from the start of first_day to the end of last_day in the zone, so it is empty
/// when first_day is after last_day. A milestone is in it when one of its days is in the days, or
/// one of its instants falls in the window; a day has no time zone, so it is compared with the
/// days, never turned into an instant. Cards are made and changed at instants. Core works out the
/// window's instants from the zone, across daylight-saving changes, so every client gets the same
/// answer. An unknown zone is an invalid argument. With include_cards false, created_cards and
/// updated_cards are empty, for a client that wants only the milestones over a long window.
/// @param time_zone The zone the days are in, such as Europe/London; omit for this device's zone.
/// @param include_cards Whether to list the cards made and changed in the window; false for
/// milestones only.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Calendar get_calendar(
    holder_context& context,
    std::string project_id,
    std::string first_day,
    std::string last_day,
    std::optional<std::string> time_zone,
    bool include_cards
);

/// Import a local file into a project and attach it to a card.
/// The file is hashed, stored in the storage location through this device's provider for it,
/// encrypted first in an encrypted project, and recorded as a resource and asset with a placement.
/// Bytes the project already holds reuse their resource. The card gets an attachment link to the
/// resource; its content is not changed. The source path is never saved. The source must be a
/// readable regular file. The daemon does not serve this: its asset imports run as jobs.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
AssetImport import_asset_file(holder_context& context, const AssetImportRequest& request);

/// Write an asset's bytes from one of its placements to a local file.
/// The stored copy is fetched through this device's provider for its storage location, checked
/// against the asset's size and hash, and decrypted in an encrypted project. Bytes that fail the
/// check are data corrupted, and any existing destination is preserved. Without a placement ID,
/// this uses the first stored placement. The daemon streams asset content over HTTP.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
AssetFile retrieve_asset_file(
    holder_context& context,
    std::string resource_id,
    std::string asset_id,
    std::optional<std::string> placement_id,
    std::string destination_path
);

/// List a project's resources.
/// By when they last changed, latest first, then by ID.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Resource> list_resources(holder_context& context, std::string project_id);

/// Fetch a resource.
/// A resource in another project is not found.
/// @throws NotFound
Resource get_resource(holder_context& context, std::string project_id, std::string resource_id);

/// Make a resource.
/// A project that does not exist is not found. Resource IDs are unique on this device, so an ID
/// already in use, in this project or another, is a Conflict. Use the translation operation to
/// create a translation resource.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Resource create_resource(
    holder_context& context,
    std::string project_id,
    const NewResource& resource
);

/// Change a resource.
/// Each field left out keeps its value. A resource in another project is not found.
/// A resource update can rename a translation. Its type and metadata are protected.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Resource update_resource(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    const ResourceUpdate& update
);

/// Delete a resource.
/// The resource goes, and so do the links to it from cards. Its files' stored copies are left where
/// they are. Returns the resource as it was. A resource in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Resource delete_resource(holder_context& context, std::string project_id, std::string resource_id);

/// List the links to a resource.
/// Links of every kind, attachments among them, from cards and AI messages in the resource's
/// project, newest first. A resource in another project is not found.
/// @param include_deleted Include links from cards and AI messages in the trash.
/// @throws NotFound
std::vector<Link> list_resource_backlinks(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    bool include_deleted
);

/// List the resources attached to a card.
/// By when they last changed, latest first, then by ID. A card in the trash or in another project
/// is not found.
/// @throws NotFound
std::vector<Resource> list_card_resources(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// Attach a resource to a card.
/// An attachment is the card's link of kind attachment to the resource. A card that has it already
/// is left as it is. Returns the card's attached resources, as list_card_resources lists them. A
/// card in the trash or in another project is not found, and neither is a resource that is not in
/// the card's project.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Resource> attach_card_resource(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string resource_id
);

/// Detach a resource from a card.
/// The resource itself is kept. A card without the attachment is left as it is, and a resource that
/// no longer exists can still be detached. Returns the card's attached resources, as
/// list_card_resources lists them. A card in the trash or in another project is not found.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Resource> detach_card_resource(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string resource_id
);

/// Save supplied translated pages as a new project resource.
/// The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
/// A missing or foreign source is not found. Submitted page numbers must exactly match the source
/// pages, in order, including pages with empty text. Each successful call creates a separate
/// resource.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked
Translation create_translation(
    holder_context& context,
    std::string project_id,
    const NewTranslation& translation
);

/// Read saved translated pages, even if the PDF or the source commit is unavailable.
/// The source reference can be passed to the resource history snapshot operation to read the
/// original page text and PDF hash when project history is available.
/// @throws NotFound, DataCorrupted
Translation get_translation(
    holder_context& context,
    std::string project_id,
    std::string resource_id
);

/// List saved translations for an extraction and target language.
/// List translations of the current extraction revision first when it is available.
/// Within each group, reviewed translations precede automatic translations, and
/// newer saves come first. Each result remains readable without the PDF or its source history.
/// @throws NotFound
std::vector<TranslationReference> list_extraction_translations(
    holder_context& context,
    std::string project_id,
    std::string extraction_id,
    std::string target_language
);

/// Save the first automatic extraction for these exact asset bytes.
/// Pages must be contiguous from one. Images use image_ocr and a single page.
/// PDFs use pdf_embedded_text, with OCR provenance for recognized pages.
/// A base revision enables completion of deferred PDF pages only. The saved
/// embedded text is preserved. Stale, deleted or suppressed sources are skipped.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked
ExtractionSaveResult save_automatic_extraction(
    holder_context& context,
    std::string project_id,
    const AutomaticExtraction& request
);

/// Read the PDF pages skipped by automatic extraction and their pinned revision.
DeferredPdfOcr get_deferred_pdf_ocr(
    holder_context& context,
    std::string project_id,
    const ExtractionSource& source
);

/// Read the current pages of a saved extraction with the commit that contains them.
/// Translate these pages and pass the source to create_translation, so the saved
/// translation records exactly the text that was translated.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted
PinnedExtraction pin_extraction(
    holder_context& context,
    std::string project_id,
    std::string extraction_id
);

/// Pin an extraction's current text if it should be translated automatically.
/// Returns no text when the extraction is not a PDF's, when its OCR is unfinished, when any
/// translation into the target language already covers the current text, or when the user
/// deleted an earlier automatic translation of it.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted
AutomaticTranslationSource pending_automatic_translation(
    holder_context& context,
    std::string project_id,
    std::string extraction_id,
    std::string target_language
);

/// Save the automatic translation of text pinned by pending_automatic_translation.
/// Saves nothing if the text has changed since it was pinned or another translation now covers
/// it. Every device derives the same ID for an extraction and language, so devices don't
/// duplicate each other's work.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted, RepositoryLocked
AutomaticTranslationSave save_automatic_translation(
    holder_context& context,
    std::string project_id,
    const NewTranslation& translation
);

/// Summarise the files attached to a card, in the order list_card_resources gives.
/// Resources without a file are left out. A translation that can't be read is left out rather
/// than hiding the rest. A card in the trash or in another project is not found.
/// @throws NotFound, KeyMissing, KeyringUnavailable, DataCorrupted
std::vector<AttachmentSummary> list_card_attachments(
    holder_context& context,
    std::string project_id,
    std::string card_id
);

/// List saved translations of the selected asset bytes in all languages, newest first.
/// The pinned extraction must identify the selected resource, asset and content hash.
/// Its current resource need not exist, and the original asset bytes need not be available.
/// @throws NotFound
std::vector<TranslationReference> list_asset_translations(
    holder_context& context,
    std::string project_id,
    const ExtractionSource& source
);

/// Read saved extractions for an asset, most recently updated first.
/// Uses the project's saved documents, so the asset bytes need not be available on this device.
/// An asset with no saved results returns an empty list. A project that does not exist is not
/// found.
/// @throws NotFound
std::vector<Extraction> list_asset_extractions(
    holder_context& context,
    std::string project_id,
    std::string asset_id
);

/// Read the saved recognition settings and OCR page numbers for an extraction.
/// An extraction without recognized text, or one outside the requested project, is not found.
/// The original PDF or image need not be available on this device.
/// @throws NotFound, DataCorrupted
OcrProvenance get_extraction_ocr(
    holder_context& context,
    std::string project_id,
    std::string resource_id
);

/// Make Home, with its welcome card, on a device that has no project; otherwise make sure the
/// device knows its Home. Home is named HOME_PROJECT_NAME, is encrypted_git, and holds one card
/// with WELCOME_CARD as its content. The check and the making happen together, so calling this
/// again, or from a second context, never makes a second Home. Projects that already exist keep
/// their privacy mode. The app decides when to call it: the daemon calls it when it starts, and
/// does not serve it over HTTP.
///
/// On a device from before Homes were marked, the encrypted project called HOME_PROJECT_NAME
/// becomes Home, unless somebody else could have it: it has synced, has other devices, or was
/// opened from a file. Then it stays an ordinary project and the device has no Home yet.
/// @throws KeyringUnavailable, RepositoryLocked
HomeProject ensure_home_project(holder_context& context);

/// Register a durable plain project in an empty context database.
/// The project must be an immediate child of the context's projects directory and
/// contain independent ordinary files. This preserves project and card identities,
/// rebuilds indexes, and leaves the durable files untouched. Encrypted projects are
/// not supported. No other operation may use this context during import.
/// @throws RepositoryLocked
Project import_project(holder_context& context, std::string project_root);

enum class ListProjectsOrder {
  UpdatedAtDesc,
  UpdatedAtAsc,
  CreatedAtDesc,
  CreatedAtAsc,
  NameDesc,
  NameAsc
};

/// List the projects on this device.
/// Filters combine. Projects that tie in the order keep the order they were stored in.
/// @param name Only projects whose name contains this text.
/// @param updated_after Only projects last changed at or after this instant.
/// @param updated_before Only projects last changed at or before this instant.
/// @param order Omit for Home first, then the latest changed. Without a Home, a project of that
/// name is first.
/// @param offset How many of the ordered projects to skip.
/// @param include_card_counts Include each project's counts of live cards.
std::vector<ProjectListItem> list_projects(
    holder_context& context,
    std::optional<std::string> name,
    std::optional<long long> updated_after,
    std::optional<long long> updated_before,
    std::optional<ListProjectsOrder> order,
    std::int32_t limit,
    std::int32_t offset,
    bool include_card_counts
);

/// List each project's activity.
/// For every project on this device: how many live cards it has, and when a card in it last
/// changed. One call for a whole project list, so showing the list doesn't ask once per project.
std::vector<ProjectCardActivity> list_project_activity(holder_context& context);

/// List the person's projects whose cards aren't on this device, by name, and why.
/// Home lists every project its person has. A device that has a Home opens the ones that have
/// synced by itself, so what is left here needs someone to know about it. On a device without a
/// Home, only projects waiting for their first sync are listed.
/// @param removed List the projects the person removed from their list instead.
/// @throws KeyringUnavailable, KeyMissing, DataCorrupted
std::vector<MissingProject> list_missing_projects(holder_context& context, bool removed);

/// Open a project from Home's list on this device, such as one that was taken off it.
/// A project whose folder is still here comes back with the cards in it, those that never synced
/// included. Otherwise its cards come with its next sync. A project that isn't in Home's list is
/// NotFound. One that is here already, that only another device has, or whose record can't be used,
/// is a Conflict. One that was removed from the list is in it again.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Project open_missing_project(holder_context& context, std::string project_id);

/// Remove a project from Home's list, on all of the person's devices.
/// For a project they are finished with, that isn't on this device. No device lists it or opens it
/// by itself any more; one that has its cards keeps them. Nothing is deleted from a server. Home
/// keeps the project's key, so open_missing_project can still bring it back.
///
/// A project that isn't in Home's list is NotFound. One that is on this device, or whose record
/// can't be read, is a Conflict. Doing it again changes nothing.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
MissingProject remove_missing_project(holder_context& context, std::string project_id);

/// Make the Home a person already has, from another device, this device's Home too.
/// Open its recovery file and let its cards arrive first. Only for someone who says it is theirs:
/// this Home is then given every project on this device, with its key. The person's other projects
/// follow from its list.
///
/// The Home this device made when it first started goes. Anything the person put in it moves into
/// the other first, and keeps its IDs. If that Home has files Holder doesn't know, that is a
/// Conflict and nothing changes. So is a Home that hasn't been fetched yet. A project that isn't a
/// Home is InvalidArgument.
///
/// If the Home this device made syncs, the person's other devices have it too. Both Homes sync
/// first, which uses the network. If they can't, it fails without being a Conflict, and can be
/// tried again. The other devices then follow at their next sync, and bring what they hadn't sent.
/// That Home's repository stays on its server.
///
/// If the key of the Home this device made is gone, what this device's database can still tell
/// moves: cards, conversations, people, and what is known about attachments. The attachments
/// themselves stay locked, and cards in the Trash stay behind. All but the people get new IDs if
/// that Home synced, as other devices may still have it. Its folder stays, in case the key turns
/// up. A keyring that is locked or can't be reached may still have the key, so that is
/// KeyringUnavailable and nothing changes.
///
/// Doing it again changes nothing.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Project use_project_as_home(holder_context& context, std::string project_id);

/// Fetch a project.
/// @throws NotFound
Project get_project(holder_context& context, std::string project_id);

/// Make a project.
/// Its repository is made, with its settings, and an encrypted project's key. An ID a project on
/// this device has is a Conflict. Making a project that was removed from this device makes it known
/// here again.
/// @throws Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Project create_project(holder_context& context, const NewProject& project);

/// Change a project's settings.
/// Each field left out keeps its value, and an update that changes nothing writes nothing. The
/// settings are committed to the project's repository; a Git remote is set there before it is
/// stored, and one Git does not accept is an invalid argument.
///
/// A Home can't be given another name than HOME_PROJECT_NAME: a Conflict. Apps show their own word
/// for it, in the person's language.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Project update_project(
    holder_context& context,
    std::string project_id,
    const ProjectUpdate& update
);

/// What a project's people chose for it.
/// A project that waits for its first sync doesn't have its settings yet, which is a Conflict.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted
ProjectSettings get_project_settings(holder_context& context, std::string project_id);

/// Change what a project's people chose for it.
/// The choice is committed to the project's repository, so it reaches everyone who syncs it. An
/// update that changes nothing writes nothing. A project that waits for its first sync can't be
/// changed yet, which is a Conflict.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
ProjectSettings update_project_settings(
    holder_context& context,
    std::string project_id,
    const ProjectSettingsUpdate& update
);

/// Remove a project from this device.
/// The project's files and keys are kept, and its removal is remembered, so that looking for
/// projects does not bring it back; making it again does. Returns the project as it was.
///
/// This device's Home can't be removed: a Conflict. It holds what opens the person's other
/// projects. Nor can a Home that it is becoming part of, once the person's other devices may have
/// been told. For a Home, that takes the keyring.
/// @throws NotFound, Conflict, KeyringUnavailable
Project delete_project(holder_context& context, std::string project_id);

/// Record a device given access to the project's Git repository.
/// Writes it to the project, encrypted for an encrypted project, and commits it under a fixed
/// subject, so the next sync shares it. A device recorded again with the same deploy_key_id is
/// updated: fields the new record leaves empty keep their earlier values, and added_at keeps the
/// earlier time. Returns the record as stored. A recovered project that has not pulled yet is a
/// Conflict: a commit there would start a history unrelated to its remote's.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
ProjectDevice record_project_device(
    holder_context& context,
    std::string project_id,
    const ProjectDevice& device
);

/// List the devices recorded in the project, oldest first.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
std::vector<ProjectDevice> list_project_devices(holder_context& context, std::string project_id);

/// Remove a device's record from the project, and commit that.
/// Only the record: removing the access on the Git host is the caller's. A device not recorded is
/// NotFound.
/// @throws NotFound, Conflict, RepositoryLocked
void remove_project_device(
    holder_context& context,
    std::string project_id,
    long long deploy_key_id
);

/// Check whether an encrypted project's card files are safe to push.
/// A plain project needs no check and reports a successful result with zero files.
/// @throws NotFound
ProjectEncryptionCheck check_project_encryption(holder_context& context, std::string project_id);

/// Find hidden live card branches, and optionally move them into the reachable tree.
/// An empty body plans without writing. Applying moves each hidden branch to its nearest reachable
/// ancestor in one commit; a second apply changes nothing. Parent cycles are reported and left
/// alone.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
HierarchyRepair repair_project_hierarchy(
    holder_context& context,
    std::string project_id,
    const HierarchyRepairRequest& request
);

/// Rebuild a project's database state from its files.
/// A missing project is NotFound. Files that cannot be read back give RebuildFailed.
/// @throws NotFound, RebuildFailed, RepositoryLocked
RebuildResult rebuild_project(holder_context& context, const RebuildRequest& request);

/// Rebuild all search indexes from database state.
ReindexResult reindex_search(holder_context& context);

/// Read up to limit records of a project's recovery snapshot.
/// Store every line until next_cursor is null. People and claims have their own lines without
/// card previews. The daemon serves the complete snapshot separately.
///
/// The project can change between two pages. For the whole snapshot, use the last page's commit and
/// the first page's synced_commit.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
RecoverySnapshotPage read_recovery_snapshot(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> cursor,
    std::int32_t limit
);

/// Make a new project from a recovery snapshot's lines and commit the restored cards to it.
/// Cards, resources, assets, placements, locations, people and claims get new IDs. Links, evidence,
/// milestone roles, relationships, holder://resource/ references and the card tree follow them.
/// Supply lines of one version (1, 2 or 3) in any order. Claims and roles can outlive their
/// targets. Each absent target gets one fresh ID without creating a record. Invalid records
/// or missing required storage locations leave no project.
/// The daemon does not serve this.
/// @throws RepositoryLocked
Project restore_recovery_snapshot(holder_context& context, const RecoverySnapshotRestore& request);

/// Bring back a project from a device's backup, as that device had it.
/// The project and its cards, resources, people and claims keep their IDs, unless something else
/// here has one of them. The cards of a Home go into this device's Home. Restoring a backup again
/// only adds cards that are no longer here, not even in the Trash.
///
/// A project that is here already is never changed. If its history has the backup's commit, it has
/// had everything in the backup, so nothing is added. Otherwise, the cards that don't read the same
/// there go into a new project. Nothing is decided by dates.
/// The daemon does not serve this.
/// @throws Conflict, DataCorrupted, KeyMissing, KeyringUnavailable, RepositoryLocked
RestoredBackup restore_backup(holder_context& context, const BackupRestore& request);

/// Restore a plain project with verified local copies of its assets.
/// The caller extracts each plaintext payload as a file named by its SHA-256 in
/// asset_directory. Core checks the bytes, copies them into the private workspace,
/// and replaces source placements with local ones. A failed restore leaves no project.
/// @throws DataCorrupted, RepositoryLocked
Project restore_recovery_bundle(
    holder_context& context,
    const RecoverySnapshotRestore& request,
    std::string asset_directory
);

/// Restore a local recovery JSON Lines file into a new unencrypted project.
/// Uses the same ID remapping as restore_recovery_snapshot. The caller keeps the
/// file unchanged for the duration of the call and owns its cleanup. Supply an
/// asset directory with SHA-256-named plaintext files to verify and restore
/// local copies of the assets in a private workspace.
/// @throws DataCorrupted, RepositoryLocked
Project restore_recovery_snapshot_file(
    holder_context& context,
    std::string snapshot_path,
    std::string project_name,
    std::optional<std::string> asset_directory
);

/// Make up a password for a recovery file or an invitation.
/// Six words chosen at random, which is too many to guess and few enough to write down. Each call
/// gives another. It is not logged or stored.
GeneratedPassword generate_password();

/// Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
/// travels without any user or password in it. A plain project's token holds no key and needs no
/// password: it names the project and its Git remote, so another device with access to that remote
/// can add the project. A plain project without a remote is InvalidArgument, as is an encrypted
/// project with a password under 12 characters. A Home can only be exported to recover it:
/// otherwise it is a Conflict.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted
ProjectRecoveryTokenExportResult export_project_recovery_token(
    holder_context& context,
    std::string project_id,
    const RecoveryTokenExportRequest& request
);

/// Restore an encrypted project's key from a token for that project. A plain project's token holds
/// no key, so it's RecoveryTokenInvalid.
/// @throws NotFound, RecoveryTokenInvalid, RecoveryTokenFromAnotherVersion, KeyringUnavailable,
/// DataCorrupted, RepositoryLocked
ProjectRecoveryTokenImportResult import_project_recovery_token(
    holder_context& context,
    std::string project_id,
    const RecoveryTokenImportRequest& request
);

/// Restore a token, finding its project here or making one from the token's metadata.
/// If the token names a Git remote, configure it and attempt a pull. A project this device already
/// has keeps its own remote: the token's only fills in a missing one. Remote and pull failures are
/// reported in the result. Returns 201 when the project was created, otherwise 200. A plain
/// project's token needs no password; one for a project this device holds in the other privacy mode
/// is RecoveryTokenInvalid. A project removed from this device while the import waited is NotFound.
/// @throws NotFound, RecoveryTokenInvalid, RecoveryTokenFromAnotherVersion, KeyringUnavailable,
/// DataCorrupted, RepositoryLocked
RecoveryTokenGlobalImportResult import_recovery_token_global(
    holder_context& context,
    const RecoveryTokenImportRequest& request
);

/// Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too
/// big, or has a format version or type this Holder doesn't know is InvalidArgument.
HolderMessageSummary read_holder_message(holder_context& context, const HolderMessageRead& request);

/// Write a device request as a Holder Message for its sender to deliver. A public key that isn't a
/// complete OpenSSH key is InvalidArgument; its comment is dropped.
HolderMessageFile write_device_request_message(
    holder_context& context,
    const DeviceRequestMessageRequest& request
);

/// Find the device request in a text, such as an issue's body or a pasted message.
/// A bare public key is a request without details. Quoting and line wrapping by a mail client are
/// undone, and a key's comment is dropped. Only a complete key counts, and every key in the text
/// must be the same one, so the details can only belong to it.
DeviceRequestReading read_device_request_text(const DeviceRequestText& request);

/// Write a device request as text, and as an issue for the repository's owner to find.
/// read_device_request_text reads either back. A key that isn't complete, a repository that isn't
/// owner/repo or a name that is too long is InvalidArgument.
DeviceRequestIssueText write_device_request_issue(const DeviceRequest& request);

/// Decide whether a device that asked through an issue may be added.
/// The issue must still be the request the owner was shown: open, labelled, from the same account
/// and asking for the same thing, for this repository. Its author must be able to push now. An
/// automatic decision also needs the issue never to have been edited. Anything unconfirmed is never
/// approved.
DeviceRequestVerdict check_device_request(const DeviceRequestCheck& check);

/// Whether a collaborator's permission, as GitHub names it (admin, write, read or none), lets them
/// push.
PushPermission read_push_permission(std::string permission);

/// Give the title to add a device's key under, and its fingerprint.
DeviceKeyDescription describe_device_key(const DeviceKeyDescriptionRequest& request);

/// Say whose device each of a repository's deploy keys is for, in the order given.
/// Only the end of a title that describe_device_key wrote counts: the device's name before it is
/// the requester's.
std::vector<DeviceKeyOwner> read_device_key_owners(const RepositoryDeviceKeys& request);

/// Find the keys Holder added for accounts that are not among a repository's direct collaborators.
/// These are only candidates: an organization's team can give access too, so check each account's
/// permission before removing its key. Keys added by hand are left out.
std::vector<DeviceKeyOwner> find_leftover_device_keys(const LeftoverDeviceKeySearch& request);

/// What this device last recorded about a project's sync.
/// @throws NotFound
SyncState get_project_sync_state(holder_context& context, std::string project_id);

/// Compare a preserved copy with its recorded original.
/// Reads both saved cards together. A missing association, an original or copy in Trash, or a card
/// that no longer exists is NotFound. A pair changed during the read is Conflict. The operation
/// does not change either card.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
ConflictComparison compare_conflict_copy(
    holder_context& context,
    std::string project_id,
    std::string copy_id
);

/// Save reviewed text to the original card without changing the preserved copy.
/// Holder verifies the token against both live cards before changing anything. A stale token is
/// Conflict. A missing association or a card that is missing or in Trash is NotFound. Changes
/// to the title and content make a new Git commit. The original's identity, hierarchy, links and
/// milestones are retained. Saving the existing title and content makes no commit. The result
/// includes a review for optional cleanup of the preserved copy.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
ConflictResolutionResult resolve_conflict_copy(
    holder_context& context,
    std::string project_id,
    std::string copy_id,
    const ConflictResolution& resolution
);

/// Keep a preserved copy as an ordinary card instead of resolving it into the original.
/// Holder verifies the token against both live cards before changing anything. A stale token is
/// Conflict. A missing association or a card that is missing or in Trash is NotFound. The copy
/// takes the new title and loses its recorded association with the original, in one Git commit, so
/// it is no longer listed as a conflict copy. Both cards keep their content, place, links and
/// milestones.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Card separate_conflict_copy(
    holder_context& context,
    std::string project_id,
    std::string copy_id,
    const SeparateConflictCopyRequest& request
);

/// Move a reviewed conflict copy to Trash after choosing a result.
/// Holder verifies the cleanup token against both live cards and the reviewed effects.
/// A stale token, cleanup that would move the original, or a detail to carry over that the review
/// did not list is Conflict. A missing association or a card missing or in Trash is NotFound.
/// Holder first carries the chosen details over to the original: links, milestones and tags are
/// added to it, chosen children move under it, and chosen card links to the copy point at it
/// instead. Each is its own change. The original is otherwise untouched. The copy can be restored,
/// and its other live children move up a level.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
CardMetadata trash_conflict_copy(
    holder_context& context,
    std::string project_id,
    std::string copy_id,
    const TrashConflictCopyRequest& confirmation
);

/// Pull a project's checked-out branch from its Git remote.
/// Changes fast-forward, or merge card by card where both sides changed, and the project's index is
/// updated before the result returns. A Git failure is an outcome in the result, recorded in the
/// sync state. Git work on one project runs one at a time.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
SyncResult pull_project(holder_context& context, std::string project_id);

/// Push a project to its Git remote.
/// An encrypted project is checked first, so no plaintext card leaves the device: one whose files
/// are not safe to push is DataCorrupted, and nothing is pushed. A Git failure is an outcome in the
/// result, recorded in the sync state.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
SyncResult push_project(
    holder_context& context,
    std::string project_id,
    const PushOptions& options
);

/// Pull a project, then push it.
/// The push is tried only when the pull succeeds. Otherwise as pull_project and push_project.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
SyncResult sync_project(
    holder_context& context,
    std::string project_id,
    const PushOptions& options
);

/// Try the project's pull and push phases only when their cadence and retry policy say they are
/// due. Zero uses the built-in intervals (20 minutes for push, 5 minutes for pull). A project
/// without a remote and a project with nothing due return both phases as not attempted without
/// changing sync state. A due push can run after a failed pull; this keeps scheduled pushes
/// independent from the pull retry schedule. Git failures are phase outcomes and are recorded in
/// the project's sync state.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted
DueSyncResult sync_project_if_due(
    holder_context& context,
    std::string project_id,
    std::int32_t push_interval_seconds,
    std::int32_t pull_interval_seconds
);

/// Remove the lock files Git left in a project's repository, for RepositoryLocked.
/// Holder clears old leftovers itself, so call this only when the user asks for it: they know
/// whether another program, such as a Git client, is still working on the project. Cards, history
/// and settings stay as they are. A lock file that can't be removed is RepositoryLocked.
/// @throws NotFound, RepositoryLocked
ClearedGitLocks clear_git_locks(holder_context& context, std::string project_id);

/// Test whether a Git remote can be reached, with this device's credentials.
/// Lists the remote's refs and nothing more: nothing is fetched, and neither the project nor its
/// repository changes.
/// @throws NotFound
RemoteTestResult test_project_remote(
    holder_context& context,
    std::string project_id,
    const RemoteTest& remote
);

enum class ListProjectHistoryKind { Card, Resource, Location, AiData, ProjectSettings, Unknown };

/// Return bounded, cursor-paginated Git activities for a project.
/// Each commit groups its changed paths by Holder object kind. Unrecognised paths remain visible as
/// unknown. A missing decryption key is HistoryKeyUnavailable; other history read failures are
/// HistoryUnavailable.
/// @param cursor A full commit OID from next_cursor.
/// @param kind Only activities affecting this object kind.
/// @throws NotFound, HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable
ProjectHistoryPage list_project_history(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor,
    std::optional<ListProjectHistoryKind> kind
);

/// List saved history for a card.
/// Returns commits reachable from the captured project HEAD that changed the card. Adjacent
/// autosaves may be grouped into one displayed entry.
/// @param cursor A full commit ID from next_cursor.
/// @throws NotFound, HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable
CardHistoryPage list_card_history(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::int32_t limit,
    std::optional<std::string> cursor
);

enum class CompareCardHistoryMode { Since, Change };

/// Compare saved card versions or one revision's change.
/// In since mode, compares the selected before and after snapshots. In change mode, compares the
/// first parent of to_oid with to_oid. A root commit has a previously nonexistent card as its
/// before state; a merge uses only its first parent.
/// @param to_oid The ending revision, or the change to inspect.
/// @param from_oid Required in since mode; ignored in change mode.
/// @param mode Compare two snapshots or one introduced change.
/// @throws NotFound, RevisionAmbiguous, HistoryKeyUnavailable, HistoryResponseTooLarge,
/// HistoryUnavailable
CardHistoryComparison compare_card_history(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string to_oid,
    std::optional<std::string> from_oid,
    CompareCardHistoryMode mode
);

/// Read a card snapshot at a selected revision, including an explicit absent state.
/// @param oid The revision containing the card snapshot.
/// @throws NotFound, RevisionAmbiguous, HistoryKeyUnavailable, HistoryResponseTooLarge,
/// HistoryUnavailable
CardHistorySnapshot get_card_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string oid
);

/// Restore a card to a saved snapshot.
/// Restores the complete snapshot as a new commit, preserving the old history. Lifecycle rules
/// still apply: restoring a trashed snapshot promotes live children, and restoring a live snapshot
/// places the card under a reachable parent.
/// @param oid The revision containing the snapshot to restore.
/// @throws NotFound, RevisionAmbiguous, DataCorrupted, HistoryKeyUnavailable, HistoryUnavailable,
/// RepositoryLocked
CardHistoryRestoreResult restore_card_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string card_id,
    std::string oid
);

/// List saved metadata revisions for a resource.
/// Returns commits reachable from project HEAD whose first-parent change created or removed the
/// resource or changed its type, label or metadata, as well as explicit metadata restores. Asset
/// and placement changes alone do not make a metadata revision. The resource need not be present at
/// HEAD. A page can be empty with a continuation cursor.
/// @param cursor A full commit ID from next_cursor.
/// @throws NotFound, HistoryKeyUnavailable, HistoryResponseTooLarge, HistoryUnavailable
ResourceHistoryPage list_resource_history(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Read a resource snapshot at a selected revision, including an explicit absent state.
/// @param oid The revision containing the resource snapshot.
/// @throws NotFound, RevisionAmbiguous, HistoryKeyUnavailable, HistoryResponseTooLarge,
/// HistoryUnavailable
ResourceHistorySnapshot get_resource_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::string oid
);

/// Restore saved metadata to an existing resource.
/// Replaces the resource's type, label and complete metadata as a new commit, preserving previous
/// revisions. Keeps the resource's current assets, placements and links. The resource must exist
/// both now and at the selected revision. A successful restore is recorded even when the selected
/// metadata already matches.
/// @param oid The revision containing the snapshot to restore.
/// @throws NotFound, RevisionAmbiguous, HistoryKeyUnavailable, HistoryUnavailable, RepositoryLocked
ResourceHistoryRestoreResult restore_resource_history_snapshot(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::string oid
);

/// Read the private choice of who I am in this project.
/// If unset, offer existing people or create one on request. Never infer a choice from a name.
/// Wait for a saved person to sync before using their ID as asserted_by.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
MyIdentity get_my_identity(holder_context& context, std::string project_id);

/// Remember who I am in this project privately in Home, or on this device until Home is ready.
/// A stale choice is a conflict. This never changes the person, any claims or Git author details.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
MyIdentity set_my_identity(
    holder_context& context,
    std::string project_id,
    const MyIdentityChoice& choice
);

enum class GetMyCommitAuthorPreview { Current, Automatic, Anonymous, Git, Github, Pseudonym };

/// Show the next save's public Git fields privately, without changing any settings.
/// Preview a different policy before choosing it. A pseudonym preview proposes a random
/// address if this checkout has none. A custom choice supplies both fields directly.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked,
/// HistoryUnavailable
MyCommitAuthor get_my_commit_author(
    holder_context& context,
    std::string project_id,
    GetMyCommitAuthorPreview preview
);

/// Choose future Git credit in this checkout only. No commit, shared claim or access change.
/// A stale revision or changed preview is a conflict. Automatic may disclose a different
/// name or address as accounts, remotes or Git configuration change.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked,
/// HistoryUnavailable, Conflict
MyCommitAuthor set_my_commit_author(
    holder_context& context,
    std::string project_id,
    const MyCommitAuthorChoice& choice
);

/// Create an unnamed person in this project.
/// Record names as known_as claims. People can share names and need no account.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Identity create_identity(holder_context& context, std::string project_id);

/// List people by ID, optionally matching a whole name.
/// Each person appears once. Omit the filter to include unnamed people. A blank filter is invalid.
/// @param name Match a name or alias, ignoring case and surrounding whitespace.
/// @param cursor Continue this project's same listing.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Identity> list_identities(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> name,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Find people by name, alias or the subject of a linked card.
/// Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
/// the start of a name, then prefixes starting at later words. Repeat that order for spelling
/// variants ignoring Latin accents and matching straight and curly apostrophes.
///
/// Search titles, bodies and tags for the phrase. If no live card linked to a person in
/// this project matches it, try all the words in any order on one card. Quotes and words
/// like OR never act as operators. People found only through cards follow by best card
/// relevance. Ties use identity ID. A mention does not establish expertise.
/// @param project_id The project to search.
/// @param q The start of any word in a name or alias, or words remembered from a linked card.
/// @param cursor Continue the same project and query.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<IdentitySearchHit> search_identities(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Catch up on one person from explicit project records.
/// Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
/// Recent card links and Resource claims use source updates. Meeting participants need kind meeting
/// and a matching occurred or start date. Neither participation nor a scheduled start proves
/// attendance. For outstanding meetings without any occurred date, starts from since up to but
/// excluding as_of are unconfirmed. Starts from as_of through until are upcoming. A start today
/// without a time stays upcoming all day. Check both recorded_days and recorded_instants for the
/// latest recorded meeting. Compare matching dates in the caller's time zone. A calendar day has no
/// time of day. Open responsibilities and promises include overdue and undated work outside the
/// window. Milestone ties use ascending milestone ID. The more list identifies truncated sections.
///
/// Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
/// caller is the other party. Open the returned cards, Resources and claims to check the evidence.
/// @param since Start of recent activity, inclusive.
/// @param as_of End of recent activity and start of upcoming meetings, inclusive.
/// @param until End of upcoming meetings, inclusive.
/// @param viewer_id Require this co-participant or opposite promise role.
/// @param limit Maximum items in each section.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
IdentityBriefing get_identity_briefing(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    std::string since,
    std::string as_of,
    std::string until,
    std::optional<std::string> viewer_id,
    std::int32_t limit
);

/// Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Identity get_identity(holder_context& context, std::string project_id, std::string identity_id);

/// List the cards that refer to a person in this project, newest link first.
/// Group by kind to distinguish authorship, mentions and subject matter. Open each card by
/// source_id. Purged cards never appear. An Identity missing from this project is not found.
/// @param include_deleted Include links from cards in the trash.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<Link> list_identity_backlinks(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    bool include_deleted
);

/// Choose or clear a person's display name, keeping all their aliases.
/// A stale choice is a conflict. The new name must be a live text claim about this person.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Identity set_preferred_name(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    const PreferredName& choice
);

/// Record a name, fact, relationship or correction with its own ID.
/// Names must contain a non-whitespace character. Holder keeps the original spelling.
/// References must be in this project. A correction cites the original without withdrawing it.
/// Record independent accounts separately, even when they agree.
/// Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
/// Use propose_identity_match and decide_identity_match for same_person_as and
/// same_person_decision. These two properties require undated claims without corrects. Withdraw a
/// mistaken one by ID.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim add_claim(holder_context& context, std::string project_id, const NewClaim& claim);

/// Read a claim by ID, including a withdrawn claim or one whose evidence is no longer available.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Claim get_claim(holder_context& context, std::string project_id, std::string claim_id);

enum class ListClaimsObjectType { Identity, Card, Resource, Claim };
enum class ListClaimsScope { About, Incoming, Relationships };

/// Read claims about an object, incoming relationships or relationships in either direction.
/// Pages are ordered by claim ID, including withdrawn assertions and references to unavailable
/// objects. A relationship to the same object appears once.
/// @param cursor Continue for the same project, object and scope.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Claim> list_claims(
    holder_context& context,
    std::string project_id,
    ListClaimsObjectType object_type,
    std::string object_id,
    ListClaimsScope scope,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Review recorded Git authors, one observation per commit, newest first in project history order.
/// Repeated authors retain their individual commit IDs and author times. No host lookup is made.
/// @param cursor Continue the same project's commit walk.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked,
/// HistoryUnavailable
Page<GitAuthorObservation> list_git_authors(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Group a page of local commits by contributor, resolving every pair at its own author time.
/// Walk from HEAD in the same order as list_git_authors. Combine pages by identity_id for resolved
/// people and by state, name and email otherwise. Counts and date ranges cover this page only.
/// @param limit Commits to examine before grouping.
/// @param cursor Resume this project's contributor walk.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked,
/// HistoryUnavailable
GitContributorPage list_git_contributors(
    holder_context& context,
    std::string project_id,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Record the user's explicit Git author association. This creates a git_author text claim on the
/// person. Use the exact name and email from list_git_authors. Both must be nonblank with no angle
/// brackets or line breaks. Never infer consent or account ownership from an address. Use
/// withdraw_claim to undo.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim confirm_git_author(
    holder_context& context,
    std::string project_id,
    const GitAuthorConfirmation& confirmation
);

/// Apply a confirmed contributor review after checking HEAD and each pair's live evidence.
/// Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
/// On conflict preview again. A correction can change the person or dates for the same pair.
/// A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked,
/// HistoryUnavailable, Conflict
GitAuthorReviewResult apply_git_author_review(
    holder_context& context,
    std::string project_id,
    const GitAuthorReview& review
);

/// Inspect unwithdrawn Git author associations in claim ID order, including past and future
/// periods.
/// @param identity_id Only this person's associations.
/// @param cursor Continue the same listing.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Claim> list_git_author_claims(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> identity_id,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// List explicit account claims about people in this project, in claim ID order.
/// Only unwithdrawn account values applicable at as_of. These associations confer no access and
/// establish no authorship. Compare account IDs only within their service and host.
/// @param as_of When the association must apply, in Unix seconds.
/// @param cursor Continue the same project and time.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Claim> list_contributor_accounts(
    holder_context& context,
    std::string project_id,
    long long as_of,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Resolve the exact author pair at the commit's author time using only explicit project claims.
/// Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
/// Contact details, host logins, the current remote and same-person links never assign commits.
/// @param name Exact Git author name.
/// @param email Exact Git author email.
/// @param authored_at Author time in Unix seconds.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
GitAuthorResolution resolve_git_author(
    holder_context& context,
    std::string project_id,
    std::string name,
    std::string email,
    long long authored_at
);

/// Propose that two project records describe one person. This records a same_person_as claim.
/// A proposal alone never joins the records. Keep the returned claim_id to confirm, decline or
/// withdraw it.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim propose_identity_match(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    const IdentityMatchProposal& proposal
);

/// Record an explicit confirmation or decline of a live same_person_as proposal.
/// Never infer a decision from a name, email address or account. Conflicting decisions stay
/// disputed. Use withdraw_claim on a decision to undo it or on its proposal to retire all its
/// decisions.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim decide_identity_match(
    holder_context& context,
    std::string project_id,
    std::string claim_id,
    const IdentityMatchReview& review
);

/// Find the records currently treated as one person and the evidence for each link.
/// Follow confirmed pairs in either direction, including chains and cycles. A decline blocks that
/// direct pair, even with a confirmation. Other confirmed paths can still connect its endpoints.
/// Use get_claim to inspect sources. Read each member separately for its original cards and
/// commitments. Grouping changes no IDs, private choices, attribution or permissions.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
IdentityGroup get_identity_group(
    holder_context& context,
    std::string project_id,
    std::string identity_id
);

/// Record one person's role on a Resource without editing the Resource.
/// Only link a person explicitly identified by the caller. A spelling alone cannot identify
/// someone. A cited credit must match the current metadata. Open the returned source claim for its
/// exact text. For disputed authorship add independent claims. Supply replaces only to correct a
/// specific match. The new claim cites the withdrawn original in corrects. Use withdraw_claim to
/// retract without replacing.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim add_resource_attribution(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    const NewResourceAttribution& attribution
);

enum class ListResourceAttributionsRole { Creator, Sender, Recipient, DepictedPerson };

/// List active attributions on this Resource in claim ID order, one per assertion.
/// Open each target Identity and follow source for evidence. Independent assertions may disagree.
/// Read the Resource itself for the original credit order.
/// @param role Only this role.
/// @param cursor Continue for the same Resource and role.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Claim> list_resource_attributions(
    holder_context& context,
    std::string project_id,
    std::string resource_id,
    std::optional<ListResourceAttributionsRole> role,
    std::int32_t limit,
    std::optional<std::string> cursor
);

enum class ListIdentityAttributionsRole { Creator, Sender, Recipient, DepictedPerson };

/// List this person's active Resource attributions in claim ID order, one per assertion.
/// Open the subject Resource for the work and follow source for evidence. Withdrawn claims and
/// unavailable Resources are absent. Use list_claims for the full history.
/// @param role Only this role.
/// @param cursor Continue for the same person and role.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
Page<Claim> list_identity_attributions(
    holder_context& context,
    std::string project_id,
    std::string identity_id,
    std::optional<ListIdentityAttributionsRole> role,
    std::int32_t limit,
    std::optional<std::string> cursor
);

/// Withdraw one assertion without deleting it or changing any other assertions.
/// Repeating this operation returns the same record. A withdrawn name stops matching name searches.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked, Conflict
Claim withdraw_claim(holder_context& context, std::string project_id, std::string claim_id);

/// List a project's trashed cards and AI messages.
/// A project that is not registered has an empty Trash.
/// @param project_id The project whose Trash is listed.
/// @param type card, ai_message, or all; an unknown type lists nothing.
/// @throws KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<TrashItem> list_trash(
    holder_context& context,
    std::string project_id,
    std::optional<std::string> type
);

enum class EmptyTrashType { Card, AiMessage, All };

/// Permanently remove a project's trashed items.
/// An empty or unregistered project succeeds without changes. Old Git revisions of cards remain
/// available.
/// @param project_id The project whose Trash is emptied.
/// @param type Which item kinds to remove.
/// @throws KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
TrashEmptyResult empty_trash(holder_context& context, std::string project_id, EmptyTrashType type);

enum class DeleteTrashItemType { Card, AiMessage };

/// Permanently remove a trashed item by its global ID (legacy route).
/// @throws NotFound, NotTrashed, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
TrashDeleteResult delete_trash_item(
    holder_context& context,
    DeleteTrashItemType type,
    std::string id
);

enum class DeleteProjectTrashItemType { Card, AiMessage };

/// Permanently remove a trashed item from the named project.
/// Old Git revisions of cards remain available.
/// @throws NotFound, NotTrashed, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
TrashDeleteResult delete_project_trash_item(
    holder_context& context,
    std::string project_id,
    DeleteProjectTrashItemType type,
    std::string id
);

/// Search a project's cards, ordered by relevance, best first.
/// @param project_id The project to search.
/// @param q An SQLite FTS5 query for card titles and bodies.
std::vector<SearchCard> search_cards(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
);

/// Find live cards by their attached image and PDF text, once per card, best match first.
/// @param q An SQLite FTS5 query for attachment text.
std::vector<SearchCard> search_attachment_cards(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
);

/// Find live cards with exactly this title, ordered by card ID.
/// @param title The literal, case-sensitive card title.
std::vector<CardSummary> search_cards_by_exact_title(
    holder_context& context,
    std::string project_id,
    std::string title,
    std::int32_t limit,
    std::int32_t offset
);

/// Search a project's AI messages, ordered by relevance, best first.
/// @param project_id The project to search.
/// @param q An SQLite FTS5 query for AI message content.
std::vector<SearchMessage> search_ai_messages(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
);

/// Search a project's resources, ordered by relevance, best first.
/// @param project_id The project to search.
/// @param q An SQLite FTS5 query for resource labels, types, and metadata.
std::vector<SearchResource> search_resources(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
);

/// Search extracted and translated PDF pages in a project, ordered by relevance, best first.
/// @param project_id The project to search.
/// @param q An SQLite FTS5 query applied to each PDF page.
std::vector<SearchPdfMatch> search_pdf_pages(
    holder_context& context,
    std::string project_id,
    std::string q,
    std::int32_t limit,
    std::int32_t offset
);

/// Count how often terms occur across a project's live cards.
/// Counts words and numbers in each card's title and body, as search indexes them, by the
/// forms tokenize's stems scheme gives them in the language; stopwords are counted too.
/// Counts are kept on this device, never in project files, and brought up to date as they
/// are read, so a read may take a while after many changes. It stops counting when its
/// budget runs out, two seconds unless asked for less, and says so; the work done is kept.
/// @throws NotFound
TermStatistics get_term_statistics(holder_context& context, const TermStatisticsRequest& request);

/// Find the phrases that best say what a card is about, among its project's cards.
/// Reads the card's title and body as search indexes them, the body as Markdown and the title
/// weighed as a top heading, and finds phrases as extract_keyphrases does. Each word then
/// counts for more the rarer it is across the project's cards, by term statistics: a word
/// on every card says little about this one. Rarity covers the cards counted so far, as
/// get_term_statistics counts them. A missing or trashed card is not found.
/// @throws NotFound
CardKeyphrases get_card_keyphrases(holder_context& context, const CardKeyphrasesRequest& request);

/// Find cards similar to a card among its project's cards.
/// Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
/// them, words rarer in the project weighing more. Tags listed in a card's front matter don't
/// count. Every card returned shares a telling word with this one, but they are not promised
/// to be the most similar in the project: in a large one, a closer card may be missed. How
/// cards are found may change between versions. AI cards and threads are not returned, as in the
/// main lists, but this card may be one. A missing or trashed card is not found.
/// @throws NotFound
SimilarCards find_similar_cards(holder_context& context, const SimilarCardsRequest& request);

/// Suggest tags and links for a card from its project's own tags and card titles.
/// Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
/// scheme, run as a project tag's words or another live card's title does, next to each
/// other within a sentence. AI cards and threads are not suggested as links. A tag's words are its
/// last part, split at - and _; a title has at most eight words. Words within the card's own tags
/// are left out, as are tags it carries, itself, and cards it already links to. A title of one word
/// matches only as written, ignoring case. Exact matches come first, then those whose words are
/// rarer across the project, by term statistics, and that occur more often and earlier, the title
/// counting three times.
///
/// Tags that similar cards carry are suggested too, whether or not the card mentions them.
/// Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
/// must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
/// counted. A missing or trashed card is not found.
/// @throws NotFound
CardConnections suggest_card_connections(
    holder_context& context,
    const CardConnectionsRequest& request
);

/// List the devices that use the person's Home, oldest first.
/// Each lists itself when Home syncs, so there are none before that, or without a Home. Those that
/// were taken off the list aren't here.
/// @throws KeyringUnavailable, KeyMissing, DataCorrupted
std::vector<HomeDevice> list_home_devices(holder_context& context);

/// Take a device off the list, on all of the person's devices once Home has synced. Returns those
/// that are left. That doesn't lock it out, and it keeps what it has. To keep a lost one from
/// getting more, the person has to block it on the Git server. The device this is asked on is a
/// Conflict.
/// @throws NotFound, Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<HomeDevice> remove_home_device(holder_context& context, std::string device_id);

/// Put a device back on the list, when it was taken off by mistake. Returns the whole list.
/// @throws NotFound, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
std::vector<HomeDevice> restore_home_device(holder_context& context, std::string device_id);

/// Say what this device calls itself, for the list of devices in Home.
/// Call it whenever the app starts. Core then lists the device at Home's next sync. ssh_key is the
/// fingerprint of the device's own SSH key, if it has one.
void name_this_device(
    holder_context& context,
    std::string name,
    std::optional<std::string> ssh_key
);

/// Read where a code scanned from another device leads, without the network.
/// Ask the person whether that is their own Home before joining it: what is on this device would
/// move into it. A Conflict if this device already has this Home. Its own may sync somewhere else:
/// use_project_as_home says what happens to it then. What isn't one of these codes is
/// InvalidArgument.
/// @throws Conflict, KeyringUnavailable
HomeToJoin read_home_code(holder_context& context, std::string code);

/// Ask the device that showed the code to let this one join, and wait for the network.
/// Not ready to use: the fixes for its security review haven't been checked yet. After an error,
/// asking again with the same code is safe. A new code ends the earlier attempt. The attempt is
/// this context's, and goes with it. A Git server that shows another key than the code has is a
/// Conflict. AccessDenied means that the server is the right one, but the person has to let this
/// device in there first.
/// @throws AccessDenied, Conflict, KeyringUnavailable
void ask_to_join_home(holder_context& context, std::string code, std::string device_name);

/// Look for the other device's answer, and wait for the network. Call it every few seconds.
/// confirmed is whether the person has said that their other device says this one can open Home
/// now. Pass false until the progress has needs_confirming.
///
/// Once it returns the project, the attempt is over: sync that project, then call
/// use_project_as_home. If the app is stopped in between, ensure_home_project does the last step
/// when the cards are here. A Conflict when this context isn't joining a Home, when somebody else
/// answered the code too, or when what came isn't a Home this device can take: it never replaces a
/// key that is here.
/// @throws Conflict, KeyringUnavailable, KeyMissing, DataCorrupted, RepositoryLocked
HomeJoinProgress check_joining_home(holder_context& context, bool confirmed);

/// Forget the attempt to join a Home, if there is one. The other device's code stays until it's
/// closed.
void stop_joining_home(holder_context& context);

namespace detail {

/// Core supplies this: sets *out_error (when not null) to a new holder_error with message, and
/// returns code.
int fail(holder_error** out_error, int code, const std::string& message);

} // namespace detail

} // namespace holder::contract
