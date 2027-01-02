/*
 * Generated from contract/interface (ai, cards, daemon, documents, errors.py, events, extractions,
 * git, github, history, home, identities, language, links, locations, maintenance, messages,
 * milestones, pagination, planning, projects, recovery, resources, runtime, scripts, search, text,
 * titles, trash) by compiler. Do not edit; change the contract, then run make -C contract update.
 *
 * The standalone C declarations for the contract's operations. Results live in the holder_arena the
 * caller passes, until holder_arena_free.
 */
#ifndef HOLDER_API_H
#define HOLDER_API_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct holder_context holder_context;
typedef struct holder_error holder_error;
typedef struct holder_arena holder_arena;

/* An error code is the HTTP status it echoes plus one digit, so it reads as that
 * status: an invalid argument is 4000, an unexpected failure is 5000.
 * Contract error kinds use the same scheme. */
#define HOLDER_OK 0
#define HOLDER_ERROR_INVALID_ARGUMENT 4000
#define HOLDER_ERROR_RUNTIME 5000
#define HOLDER_ERROR_ALLOCATION 5001

/* The recovery token or its password is invalid, or the token belongs to another project. */
#define HOLDER_ERROR_RECOVERY_TOKEN_INVALID 4001
/* A project's files cannot be read back into the database. */
#define HOLDER_ERROR_REBUILD_FAILED 4002
/* The recovery token was made by an older or newer Holder. The message says which, and what to do,
 * for the user. */
#define HOLDER_ERROR_RECOVERY_TOKEN_FROM_ANOTHER_VERSION 4003
/* The Git server answered, but doesn't let this device do it: it doesn't know the device's key or
 * sign-in, only lets it read, or shows it no such repository. Trying again helps only once that is
 * changed on the server. */
#define HOLDER_ERROR_ACCESS_DENIED 4030
/* The thing asked for does not exist, or is in the trash. */
#define HOLDER_ERROR_NOT_FOUND 4040
/* The request conflicts with what exists: what would be created already exists, such as a card with
 * the same ID or file, or the thing to change is not in the state the request needs, such as
 * restoring a card that is not in the trash, or removing a tag that a card would still carry in its
 * prose. */
#define HOLDER_ERROR_CONFLICT 4090
/* An encrypted project's key is not on this device; the project's recovery token restores it. */
#define HOLDER_ERROR_KEY_MISSING 4091
/* A card's ancestor chain is broken, cyclic or too deep to follow. */
#define HOLDER_ERROR_HIERARCHY_INVALID 4092
/* This device cannot use the encrypted project's key to read its history. */
#define HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE 4093
/* A commit ID prefix matches more than one revision; use a longer prefix or the full ID. */
#define HOLDER_ERROR_REVISION_AMBIGUOUS 4094
/* The item still exists but is not in Trash, so permanent removal is refused. */
#define HOLDER_ERROR_NOT_TRASHED 4095
/* Git's lock files stop Holder changing the project: another program is using its repository, or
 * one stopped before it finished and left them behind. The change is not saved. Trying again works
 * once the other program is done; if none is running, clear_git_locks removes them. */
#define HOLDER_ERROR_REPOSITORY_LOCKED 4096
/* The bounded History response would exceed 2 MiB. */
#define HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE 4130
/* A card cannot go where it was asked to: under itself or one of its descendants, beside a card
 * that cannot be its sibling, or up a level from the top. */
#define HOLDER_ERROR_INVALID_MOVE 4220
/* A project's stored data is damaged or unsafe: an encrypted file does not decrypt or holds
 * plaintext, or the YAML at the top of a card's file cannot be read.
 */
#define HOLDER_ERROR_DATA_CORRUPTED 5002
/* The keyring that holds an encrypted project's key cannot be used: it is locked, or this device
 * has none. */
#define HOLDER_ERROR_KEYRING_UNAVAILABLE 5030
/* The project's Git history cannot be read right now. */
#define HOLDER_ERROR_HISTORY_UNAVAILABLE 5031

holder_arena* holder_arena_new(void);
void holder_arena_free(holder_arena* arena);
/* size zeroed bytes with fundamental alignment (alignof(max_align_t)), that live until
 * holder_arena_free; NULL when memory runs out. Host callbacks build record results in the
 * arena core passes them. */
void* holder_arena_alloc(holder_arena* arena, size_t size);

typedef struct holder_string_list {
  const char* const* items;
  size_t count;
} holder_string_list;

/* Called once to release callback user data, including on rejected registration. */
typedef void (*holder_destroy_fn)(void* user_data);

struct holder_segmentation;

/* The device's time-zone rules, used where core has no native zone database. */
typedef struct holder_time_zone_provider_callbacks {
  /* The zone's seconds east of UTC at an instant, or null when the zone is unknown. */
  int (*utc_offset)(
      void* user_data,
      const char* zone,
      int64_t utc_seconds,
      int64_t* out_value,
      int* out_present,
      char** out_error
  );
  /* The device's current time-zone identifier, such as Europe/London. */
  int (*current_zone)(void* user_data, char** out_value, char** out_error);
} holder_time_zone_provider_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

/* Whether people's work is waiting on this device, so derived work can give way to it. */
typedef struct holder_user_work_callbacks {
  /* Whether a save, or other work someone is waiting for, is queued or running. */
  int (*waiting)(void* user_data, int* out_value, char** out_error);
} holder_user_work_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

/* A process-wide secure store for device secrets and project encryption keys. */
typedef struct holder_keyring_provider_callbacks {
  /* Return a secret, or null when absent. Failure is distinct from absence. */
  int (*lookup)(
      void* user_data,
      int32_t kind,
      const char* service,
      const char* account,
      const char* project_id,
      char** out_value,
      char** out_error
  );
  /* Store a secret; failure leaves the caller informed. */
  int (*store)(
      void* user_data,
      int32_t kind,
      const char* service,
      const char* account,
      const char* project_id,
      const char* label,
      const char* secret,
      char** out_error
  );
  /* Remove a secret; an absent secret is not a failure. */
  int (*remove)(
      void* user_data,
      int32_t kind,
      const char* service,
      const char* account,
      const char* project_id,
      char** out_error
  );
} holder_keyring_provider_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

/* Signs SSH authentication challenges with a host-owned private key. */
typedef struct holder_ssh_signer_callbacks {
  /* Return a DER-encoded P-256 ECDSA signature for the challenge bytes. */
  int (*sign)(
      void* user_data,
      const unsigned char* data,
      size_t data_len,
      unsigned char** out_value,
      size_t* out_value_len,
      char** out_error
  );
} holder_ssh_signer_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

/* The GitHub account the person is signed in to on this device, for Git to sync with. */
typedef struct holder_git_sign_in_callbacks {
  /* A token that works now, or null when there is no sign-in to use. */
  int (*access_token)(void* user_data, char** out_value, char** out_error);
  /* Who is signed in, or null: the account's ID and login as ID+login, such as 583231+octocat. */
  int (*account)(void* user_data, char** out_value, char** out_error);
} holder_git_sign_in_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

typedef enum holder_storage_error_code {
  HOLDER_STORAGE_ERROR_UNAVAILABLE = 0,
  HOLDER_STORAGE_ERROR_AUTHENTICATION = 1,
  HOLDER_STORAGE_ERROR_PERMISSION = 2,
  HOLDER_STORAGE_ERROR_CAPACITY = 3,
  HOLDER_STORAGE_ERROR_INTEGRITY = 4,
  HOLDER_STORAGE_ERROR_CONFLICT = 5,
  HOLDER_STORAGE_ERROR_INVALID_CONFIGURATION = 6,
  HOLDER_STORAGE_ERROR_TRANSIENT = 7,
} holder_storage_error_code;

/* Stores opaque asset objects under a host-managed provider name. */
typedef struct holder_storage_provider_callbacks {
  /* Upload a staged file. A typed failure leaves the source intact. */
  int (*put)(
      void* user_data,
      const char* object_key,
      const char* staged_file_path,
      int64_t stored_size,
      const char* stored_sha256,
      int* out_error_code,
      char** out_error
  );
  /* Download an object to the destination file. */
  int (*get)(
      void* user_data,
      const char* object_key,
      const char* destination_file_path,
      int* out_error_code,
      char** out_error
  );
  /* Return false when absent; an inability to check is a failure. */
  int (*exists)(
      void* user_data,
      const char* object_key,
      int* out_value,
      int* out_error_code,
      char** out_error
  );
  /* Remove an object; absence is not a failure. */
  int (*remove)(void* user_data, const char* object_key, int* out_error_code, char** out_error);
} holder_storage_provider_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0. */

/* Token and sentence boundaries for any language, such as ICU's dictionary-based breaking. */
typedef struct holder_text_segmenter_callbacks {
  /* Every token and sentence of text, in order; language is null when the caller gave none. */
  int (*segment)(
      void* user_data,
      const char* text,
      const char* language,
      struct holder_arena* arena,
      struct holder_segmentation* out_value,
      char** out_error
  );
} holder_text_segmenter_callbacks;

/* Each callback returns zero on success; nonzero may set malloc-owned *out_error.
 * String and byte results must be malloc-allocated; core frees them after copying.
 * Null strings mean absence only for nullable results.
 * A null numeric result sets *out_present=0.
 * A record or list result is written into *out_value, which core zeroes first;
 * its strings and arrays must come from holder_arena_alloc(arena, ...). */

/* Portable non-secret provider options. */
typedef struct holder_location_configuration_entry {
  const char* key;
  const char* values;
} holder_location_configuration_entry;

typedef struct holder_location_configuration {
  const holder_location_configuration_entry* items;
  size_t count;
} holder_location_configuration;

/* What is known about a resource: each name, such as identifier or author, with its values in
 * order. A name is not empty.
 */
typedef struct holder_resource_metadata_entry {
  const char* key;
  holder_string_list values;
} holder_resource_metadata_entry;

typedef struct holder_resource_metadata {
  const holder_resource_metadata_entry* items;
  size_t count;
} holder_resource_metadata;

/* What a partial update does to a field. */
typedef enum holder_change {
  HOLDER_KEEP = 0, /* Leave it as it is. */
  HOLDER_SET = 1, /* Set it to value. */
  HOLDER_CLEAR = 2, /* Make it null. */
  HOLDER_CHANGE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_change;

typedef struct holder_string_change {
  holder_change change;
  const char* value; /* Read when change is HOLDER_SET. */
} holder_string_change;

typedef enum holder_fact_tag {
  HOLDER_FACT_LANGUAGE_SAMPLE = 1,
  HOLDER_FACT_SOURCE_LANGUAGE = 2,
  HOLDER_FACT_OCR_CONFIGURATION = 3,
  HOLDER_FACT_USABLE_TITLE = 4,
  HOLDER_FACT_SOURCE_TEXT_AVAILABLE = 5,
  HOLDER_FACT_READY_MODEL = 6,
  HOLDER_FACT_MAX_ENUM = 0x7FFFFFFF
} holder_fact_tag;
typedef struct holder_fact {
  holder_fact_tag tag;
  union {
    const struct holder_language_sample* language_sample;
    const struct holder_source_language* source_language;
    const struct holder_ocr_configuration* ocr_configuration;
    const struct holder_usable_title* usable_title;
    const struct holder_source_text_available* source_text_available;
    const struct holder_ready_model* ready_model;
  } value;
} holder_fact;
typedef struct holder_fact_list {
  const holder_fact* items;
  size_t count;
} holder_fact_list;

typedef enum holder_claim_value_tag {
  HOLDER_CLAIM_VALUE_CLAIM_TEXT = 1,
  HOLDER_CLAIM_VALUE_CLAIM_ACCOUNT = 2,
  HOLDER_CLAIM_VALUE_CLAIM_RELATIONSHIP = 3,
  HOLDER_CLAIM_VALUE_MAX_ENUM = 0x7FFFFFFF
} holder_claim_value_tag;
typedef struct holder_claim_value {
  holder_claim_value_tag tag;
  union {
    const struct holder_claim_text* claim_text;
    const struct holder_claim_account* claim_account;
    const struct holder_claim_relationship* claim_relationship;
  } value;
} holder_claim_value;
typedef struct holder_claim_value_list {
  const holder_claim_value* items;
  size_t count;
} holder_claim_value_list;

typedef enum holder_claim_validity_tag {
  HOLDER_CLAIM_VALIDITY_CLAIM_FROM = 1,
  HOLDER_CLAIM_VALIDITY_CLAIM_UNTIL = 2,
  HOLDER_CLAIM_VALIDITY_MAX_ENUM = 0x7FFFFFFF
} holder_claim_validity_tag;
typedef struct holder_claim_validity {
  holder_claim_validity_tag tag;
  union {
    const struct holder_claim_from* claim_from;
    const struct holder_claim_until* claim_until;
  } value;
} holder_claim_validity;
typedef struct holder_claim_validity_list {
  const holder_claim_validity* items;
  size_t count;
} holder_claim_validity_list;

/* Stable fact identity. */
typedef enum holder_language_sample_kind {
  HOLDER_LANGUAGE_SAMPLE_KIND_DEFAULT = 0, /* document.language_sample */
  HOLDER_LANGUAGE_SAMPLE_KIND_DOCUMENT_LANGUAGE_SAMPLE = 1,
  HOLDER_LANGUAGE_SAMPLE_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_language_sample_kind;

/* Reference to text evidence available for a language detection attempt. */
typedef struct holder_language_sample {
  holder_language_sample_kind
      kind; /* Stable fact identity. Zero for the default, document.language_sample. */
  const char* value; /* The run-local evidence reference. */
} holder_language_sample;

/* Stable fact identity. */
typedef enum holder_source_language_kind {
  HOLDER_SOURCE_LANGUAGE_KIND_DEFAULT = 0, /* document.source_language */
  HOLDER_SOURCE_LANGUAGE_KIND_DOCUMENT_SOURCE_LANGUAGE = 1,
  HOLDER_SOURCE_LANGUAGE_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_source_language_kind;

/* The accepted source language of the input. */
typedef struct holder_source_language {
  holder_source_language_kind
      kind; /* Stable fact identity. Zero for the default, document.source_language. */
  const char* value; /* Canonical language tag, such as fr. */
} holder_source_language;

/* Stable fact identity. */
typedef enum holder_ocr_configuration_kind {
  HOLDER_OCR_CONFIGURATION_KIND_DEFAULT = 0, /* ocr.configuration */
  HOLDER_OCR_CONFIGURATION_KIND_OCR_CONFIGURATION = 1,
  HOLDER_OCR_CONFIGURATION_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_ocr_configuration_kind;

/* A usable OCR configuration selected for the input. */
typedef struct holder_ocr_configuration {
  holder_ocr_configuration_kind
      kind; /* Stable fact identity. Zero for the default, ocr.configuration. */
  const char* value; /* Engine-qualified recognizer configuration, such as tesseract:fra. */
} holder_ocr_configuration;

/* Stable fact identity. */
typedef enum holder_usable_title_kind {
  HOLDER_USABLE_TITLE_KIND_DEFAULT = 0, /* title.usable */
  HOLDER_USABLE_TITLE_KIND_TITLE_USABLE = 1,
  HOLDER_USABLE_TITLE_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_usable_title_kind;

/* An accepted title for the input in focus. */
typedef struct holder_usable_title {
  holder_usable_title_kind kind; /* Stable fact identity. Zero for the default, title.usable. */
  const char* value; /* The title accepted by the action that produced it. */
} holder_usable_title;

/* Stable fact identity. */
typedef enum holder_source_text_available_kind {
  HOLDER_SOURCE_TEXT_AVAILABLE_KIND_DEFAULT = 0, /* source.text_available */
  HOLDER_SOURCE_TEXT_AVAILABLE_KIND_SOURCE_TEXT_AVAILABLE = 1,
  HOLDER_SOURCE_TEXT_AVAILABLE_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_source_text_available_kind;

/* Whether nonblank source text is available for the input in focus. */
typedef struct holder_source_text_available {
  holder_source_text_available_kind
      kind; /* Stable fact identity. Zero for the default, source.text_available. */
  bool value; /* True when the source has nonblank text. */
} holder_source_text_available;

/* Stable fact identity. */
typedef enum holder_ready_model_kind {
  HOLDER_READY_MODEL_KIND_DEFAULT = 0, /* model.ready */
  HOLDER_READY_MODEL_KIND_MODEL_READY = 1,
  HOLDER_READY_MODEL_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_ready_model_kind;

/* A model selected and available for this planning request. */
typedef struct holder_ready_model {
  holder_ready_model_kind kind; /* Stable fact identity. Zero for the default, model.ready. */
  const char* value; /* An opaque binding identifier that Actions resolve within this request. */
} holder_ready_model;

/* Observed facts for one input and run. */
typedef struct holder_state {
  holder_fact_list facts; /* At most one observed value per fact kind. Absence means unknown. */
} holder_state;

/* The fact that must have a value. */
typedef enum holder_known_fact_kind {
  HOLDER_KNOWN_FACT_KIND_DOCUMENT_LANGUAGE_SAMPLE = 1,
  HOLDER_KNOWN_FACT_KIND_DOCUMENT_SOURCE_LANGUAGE = 2,
  HOLDER_KNOWN_FACT_KIND_OCR_CONFIGURATION = 3,
  HOLDER_KNOWN_FACT_KIND_TITLE_USABLE = 4,
  HOLDER_KNOWN_FACT_KIND_SOURCE_TEXT_AVAILABLE = 5,
  HOLDER_KNOWN_FACT_KIND_MODEL_READY = 6,
  HOLDER_KNOWN_FACT_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_known_fact_kind;

/* A condition requiring a value of the specified fact kind. */
typedef struct holder_known {
  holder_known_fact_kind fact_kind; /* The fact that must have a value. */
} holder_known;

/* Require an exact fact or any value of a fact kind. */
typedef struct holder_condition {
  const holder_fact* exact; /* The required value, when matching by equality. May be NULL. */
  const holder_known* known; /* The required fact kind, when matching by presence. May be NULL. */
} holder_condition;

typedef struct holder_condition_list {
  const holder_condition* items;
  size_t count;
} holder_condition_list;

/* Conditions to satisfy together. */
typedef struct holder_goal {
  holder_condition_list conditions; /* Every condition must hold. */
} holder_goal;

/* The fact that successful execution may establish. */
typedef enum holder_observe_fact_kind {
  HOLDER_OBSERVE_FACT_KIND_DOCUMENT_LANGUAGE_SAMPLE = 1,
  HOLDER_OBSERVE_FACT_KIND_DOCUMENT_SOURCE_LANGUAGE = 2,
  HOLDER_OBSERVE_FACT_KIND_OCR_CONFIGURATION = 3,
  HOLDER_OBSERVE_FACT_KIND_TITLE_USABLE = 4,
  HOLDER_OBSERVE_FACT_KIND_SOURCE_TEXT_AVAILABLE = 5,
  HOLDER_OBSERVE_FACT_KIND_MODEL_READY = 6,
  HOLDER_OBSERVE_FACT_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_observe_fact_kind;

/* An effect whose value can only be supplied by execution. */
typedef struct holder_observe {
  holder_observe_fact_kind fact_kind; /* The fact that successful execution may establish. */
} holder_observe;

/* Project one assignment or one observation. */
typedef struct holder_effect {
  const holder_fact* assign; /* The exact value projected by this Action. May be NULL. */
  const holder_observe* observe; /* The fact whose value this Action may learn. May be NULL. */
} holder_effect;

typedef struct holder_effect_list {
  const holder_effect* items;
  size_t count;
} holder_effect_list;

/* An available step offered by the host. */
typedef struct holder_action {
  const char* action_id; /* Identifies the Action with its inputs bound for this request. */
  holder_condition_list preconditions; /* Conditions that must hold before the step. */
  holder_effect_list effects; /* Projected assignments and observations if the step succeeds. */
  int32_t cost; /* Relative cost of the step. */
} holder_action;

typedef struct holder_action_list {
  const holder_action* items;
  size_t count;
} holder_action_list;

/* Inputs to a bounded, context-free planning call. */
typedef struct holder_planning_request {
  holder_state state; /* The observed State. */
  holder_goal goal; /* The Goal to satisfy. */
  holder_action_list actions; /* Available Actions in stable order, with unique IDs. */
  int32_t max_expansions; /* Maximum number of projected States expanded. */
} holder_planning_request;

/* The scheme to split and normalise with. */
typedef enum holder_tokenize_request_scheme {
  HOLDER_TOKENIZE_REQUEST_SCHEME_INDEX = 1,
  HOLDER_TOKENIZE_REQUEST_SCHEME_SEGMENTS = 2,
  HOLDER_TOKENIZE_REQUEST_SCHEME_STEMS = 3,
  HOLDER_TOKENIZE_REQUEST_SCHEME_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_tokenize_request_scheme;

/* Text to split into tokens, and how. */
typedef struct holder_tokenize_request {
  const char* text; /* The text to split. */
  const char* language; /* The text's language, or null to process it without one. Required: the
                           caller chooses. May be NULL. */
  holder_tokenize_request_scheme scheme; /* The scheme to split and normalise with. */
} holder_tokenize_request;

/* Text to divide into tokens and sentences. */
typedef struct holder_segment_request {
  const char* text; /* The text to divide. */
  const char* language; /* The text's language, or null to divide it without one. Required: the
                           caller chooses. May be NULL. */
} holder_segment_request;

/* Two edits of one text, and the text both started from. */
typedef struct holder_merge_text_request {
  const char* base; /* The text both edits started from. */
  const char* mine; /* One edit. */
  const char* theirs; /* The other edit. */
} holder_merge_text_request;

/* How the text is written. For markdown, headings, emphasis and link text weigh more; code, HTML,
 * link targets and markup are left out. */
typedef enum holder_keyphrase_request_format {
  HOLDER_KEYPHRASE_REQUEST_FORMAT_PLAIN = 1,
  HOLDER_KEYPHRASE_REQUEST_FORMAT_MARKDOWN = 2,
  HOLDER_KEYPHRASE_REQUEST_FORMAT_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_keyphrase_request_format;

/* Text to find keyphrases in, and how many. */
typedef struct holder_keyphrase_request {
  const char* text; /* The text to read. */
  const char* language; /* The text's language, or null to read it without one. Required: the caller
                           chooses. May be NULL. */
  holder_keyphrase_request_format
      format; /* How the text is written. For markdown, headings, emphasis and link text weigh more;
                 code, HTML, link targets and markup are left out. */
  const int32_t* limit; /* The most phrases to return. NULL for the default, 10. */
  const int32_t* max_words; /* The most words in a phrase. NULL for the default, 3. */
} holder_keyphrase_request;

/* Storage provider kind. */
typedef enum holder_new_storage_location_provider {
  HOLDER_NEW_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY = 1,
  HOLDER_NEW_STORAGE_LOCATION_PROVIDER_S3_COMPATIBLE = 2,
  HOLDER_NEW_STORAGE_LOCATION_PROVIDER_GOOGLE_DRIVE = 3,
  HOLDER_NEW_STORAGE_LOCATION_PROVIDER_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_storage_location_provider;

/* A portable location declaration to create. */
typedef struct holder_new_storage_location {
  const char* location_id; /* Optional imported ID; Holder makes one when omitted or empty. NULL
                              when absent. */
  const char* project_id; /* The owning project. */
  const char* name; /* Display name. */
  holder_new_storage_location_provider provider; /* Storage provider kind. */
  const holder_location_configuration* configuration; /* Portable non-secret provider configuration;
                                                         empty when omitted. NULL when absent. */
  const int64_t*
      created_at; /* Imported creation time; current time when omitted. NULL when absent. */
  const int64_t*
      updated_at; /* Imported update time; creation time when omitted. NULL when absent. */
} holder_new_storage_location;

/* Changes to a portable location declaration. */
typedef struct holder_storage_location_update {
  const char* name; /* Replacement display name. NULL when absent. */
  const holder_location_configuration*
      configuration; /* Replacement configuration map. NULL when absent. */
  const int64_t* updated_at; /* Update time; current time when omitted. NULL when absent. */
} holder_storage_location_update;

/* Which cards may match. */
typedef enum holder_card_reference_resolve_request_scope {
  HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_LIVE = 1,
  HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_TRASHED = 2,
  HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_EITHER = 3,
  HOLDER_CARD_REFERENCE_RESOLVE_REQUEST_SCOPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_card_reference_resolve_request_scope;

/* A reference to resolve among one project's cards. */
typedef struct holder_card_reference_resolve_request {
  const char* project_id; /* The project to search. */
  const char* reference; /* A full canonical UUID, eligible UUID prefix, or card title. A title
                            matches exactly first, then ignoring case: full Unicode case folding
                            with canonical normalisation, so "straße" finds "Strasse". */
  holder_card_reference_resolve_request_scope scope; /* Which cards may match. */
} holder_card_reference_resolve_request;

/* The winning match kind returned by the resolver. */
typedef enum holder_card_reference_candidates_request_match_kind {
  HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_ID_PREFIX = 1,
  HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_EXACT_TITLE = 2,
  HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_TITLE_IGNORING_CASE = 3,
  HOLDER_CARD_REFERENCE_CANDIDATES_REQUEST_MATCH_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_card_reference_candidates_request_match_kind;

/* Request a page of live matches for an ambiguous card reference. */
typedef struct holder_card_reference_candidates_request {
  const char* project_id; /* The project to search. */
  const char* reference; /* The reference originally passed to the resolver. */
  holder_card_reference_candidates_request_match_kind
      match_kind; /* The winning match kind returned by the resolver. */
  const int32_t*
      limit; /* The maximum number of candidates on this page. NULL for the default, 8. */
  const int32_t* offset; /* The number of matching cards to skip. NULL for the default, 0. */
} holder_card_reference_candidates_request;

/* script for a program, whose first block of Python is its code. Holder makes the other types
 * itself. */
typedef enum holder_new_card_card_type {
  HOLDER_NEW_CARD_CARD_TYPE_DEFAULT = 0, /* plain */
  HOLDER_NEW_CARD_CARD_TYPE_PLAIN = 1,
  HOLDER_NEW_CARD_CARD_TYPE_SCRIPT = 2,
  HOLDER_NEW_CARD_CARD_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_card_card_type;

/* A card to create. */
typedef struct holder_new_card {
  const char* title; /* The card's title. */
  const char* content; /* The card's body. NULL for the default, "". */
  const char* parent_card_id; /* The card's parent; null or omitted for a root card. May be NULL. */
  const double* sort_key; /* The card's place among its siblings; omit to let Holder choose. NULL
                             when absent. */
  const int64_t*
      created_at; /* When the card was created, for imports; omit for now. NULL when absent. */
  const int64_t* updated_at; /* When the card was last changed, for imports; omit to use created_at.
                                NULL when absent. */
  const bool* written_by_ai; /* Credit an assistant for this card's initial text. NULL for the
                                default, false. */
  holder_new_card_card_type
      card_type; /* script for a program, whose first block of Python is its code. Holder makes the
                    other types itself. Zero for the default, plain. */
} holder_new_card;

/* Changes to a card. Each field left out keeps its value. */
typedef struct holder_card_update {
  const char* title; /* The card's new title. NULL when absent. */
  const char* content; /* The card's new body. NULL when absent. */
  holder_string_change
      parent_card_id; /* The card's new parent; null makes it a root card. Zero keeps it. */
  const double* sort_key; /* The card's new place among its siblings. NULL when absent. */
  const int64_t*
      updated_at; /* When the card was changed, for imports; omit for now. NULL when absent. */
  const char* base_revision; /* The revision the new title or content was written from. Required to
                                change either, unless overwrite is true. NULL when absent. */
  const bool*
      overwrite; /* Replace the title and content whatever they are now, losing any change made
                    since they were read. Not with base_revision. NULL for the default, false. */
} holder_card_update;

/* New text for a card, and the version of the card it replaces. */
typedef struct holder_card_version_to_keep {
  const char*
      replaced_revision; /* The revision the new text replaces, which is kept as a separate card. */
  const char*
      title; /* The card's new title. Left out, the title stays as it is. NULL when absent. */
  const char* content; /* The card's new body, which can be empty. */
} holder_card_version_to_keep;

/* into makes the card target_card_id's last child; before and after place it beside target_card_id,
 * as its sibling; left and right move it past its previous or next sibling, and past any the main
 * lists leave out, or for an AI card or thread any of another type; to_start and to_end make it the
 * first or last of its siblings; up_level makes it its grandparent's last child. */
typedef enum holder_card_move_intent {
  HOLDER_CARD_MOVE_INTENT_INTO = 1,
  HOLDER_CARD_MOVE_INTENT_BEFORE = 2,
  HOLDER_CARD_MOVE_INTENT_AFTER = 3,
  HOLDER_CARD_MOVE_INTENT_LEFT = 4,
  HOLDER_CARD_MOVE_INTENT_RIGHT = 5,
  HOLDER_CARD_MOVE_INTENT_TO_START = 6,
  HOLDER_CARD_MOVE_INTENT_TO_END = 7,
  HOLDER_CARD_MOVE_INTENT_UP_LEVEL = 8,
  HOLDER_CARD_MOVE_INTENT_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_card_move_intent;

/* Where to move a card, relative to another card or among its siblings. */
typedef struct holder_card_move {
  holder_card_move_intent
      intent; /* into makes the card target_card_id's last child; before and after place it beside
                 target_card_id, as its sibling; left and right move it past its previous or next
                 sibling, and past any the main lists leave out, or for an AI card or thread any of
                 another type; to_start and to_end make it the first or last of its siblings;
                 up_level makes it its grandparent's last child. */
  const char* target_card_id; /* The card to move into, before or after; required for those intents,
                                 and ignored by the others. NULL when absent. */
  holder_string_change
      parent_card_id; /* For left, right, to_start and to_end: the parent among whose children to
                         place it, null for the root cards; omit for its current parent. Ignored by
                         the other intents. Zero keeps it. */
} holder_card_move;

/* The project a card moves to, and where that project keeps the files attached to it. */
typedef struct holder_card_move_to_project {
  const char* project_id; /* The project to move the card to. */
  const char*
      location_id; /* The storage location, in that project, for the attached files. May be left out
                      when it has only one, or when nothing is attached. NULL when absent. */
} holder_card_move_to_project;

/* What the link points at. */
typedef enum holder_new_link_target_type {
  HOLDER_NEW_LINK_TARGET_TYPE_CARD = 1,
  HOLDER_NEW_LINK_TARGET_TYPE_AI_MESSAGE = 2,
  HOLDER_NEW_LINK_TARGET_TYPE_AI_THREAD = 3,
  HOLDER_NEW_LINK_TARGET_TYPE_RESOURCE = 4,
  HOLDER_NEW_LINK_TARGET_TYPE_IDENTITY = 5,
  HOLDER_NEW_LINK_TARGET_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_link_target_type;

/* A link to make from a card. Its source is the card it is made from. */
typedef struct holder_new_link {
  holder_new_link_target_type target_type; /* What the link points at. */
  const char* target_id; /* The ID of what the link points at. */
  const char*
      target_project_id; /* Omit for the source card's project. Only a card can be in another
                            project, which need not be on this device. NULL when absent. */
  const char* kind; /* What the link means. NULL for the default, ref. */
  const char* label; /* A note on the link; null or omitted for none. May be NULL. */
  const int64_t* created_at; /* When the link was made, for imports; omit for now. A link that
                                already exists keeps its own. NULL when absent. */
  const bool* if_absent; /* Make the link only if it doesn't exist yet, leaving one that does as it
                            is, label and all: for accepting a suggestion that may be out of date.
                            Omit for false. NULL when absent. */
} holder_new_link;

/* One of a milestone's dates: a role and exactly one of a day or an instant. */
typedef struct holder_milestone_date {
  const char* role; /* What the date is for. */
  const char* date; /* The calendar day; present when the date is a day. NULL when absent. */
  const char* datetime; /* The instant; present when the date is an instant. NULL when absent. */
} holder_milestone_date;

typedef struct holder_milestone_date_list {
  const holder_milestone_date* items;
  size_t count;
} holder_milestone_date_list;

/* A participant has no implied obligation. A responsible person owes the action to the person
 * promised_to. */
typedef enum holder_milestone_person_role {
  HOLDER_MILESTONE_PERSON_ROLE_PARTICIPANT = 1,
  HOLDER_MILESTONE_PERSON_ROLE_RESPONSIBLE = 2,
  HOLDER_MILESTONE_PERSON_ROLE_PROMISED_TO = 3,
  HOLDER_MILESTONE_PERSON_ROLE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_milestone_person_role;

/* One person's role on this particular milestone. */
typedef struct holder_milestone_person {
  const char* identity_id; /* A person in the card's project. A name alone cannot identify them. */
  holder_milestone_person_role role; /* A participant has no implied obligation. A responsible
                                        person owes the action to the person promised_to. */
} holder_milestone_person;

typedef struct holder_milestone_person_list {
  const holder_milestone_person* items;
  size_t count;
} holder_milestone_person_list;

/* Outstanding until explicitly completed, cancelled or skipped. Only outstanding milestones remain
 * open. */
typedef enum holder_milestone_resolution_outcome {
  HOLDER_MILESTONE_RESOLUTION_OUTCOME_OUTSTANDING = 1,
  HOLDER_MILESTONE_RESOLUTION_OUTCOME_COMPLETED = 2,
  HOLDER_MILESTONE_RESOLUTION_OUTCOME_CANCELLED = 3,
  HOLDER_MILESTONE_RESOLUTION_OUTCOME_SKIPPED = 4,
  HOLDER_MILESTONE_RESOLUTION_OUTCOME_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_milestone_resolution_outcome;

/* The current outcome recorded by the user. It neither requires nor supplies a date. */
typedef struct holder_milestone_resolution {
  holder_milestone_resolution_outcome
      outcome; /* Outstanding until explicitly completed, cancelled or skipped. Only outstanding
                  milestones remain open. */
} holder_milestone_resolution;

/* A milestone to put on a card. */
typedef struct holder_new_milestone {
  holder_milestone_date_list
      dates; /* The milestone's dates, in order; empty for a milestone without a date. */
  const char* kind; /* What kind of milestone it is; null or omitted for none. May be NULL. */
  const char* description; /* A note on the milestone; null or omitted for none. May be NULL. */
  const holder_milestone_person_list*
      people; /* People and their roles. Omit for none. NULL when absent. */
  const holder_milestone_resolution*
      resolution; /* Omit for an outstanding milestone. NULL when absent. */
} holder_new_milestone;

/* A change to a milestone. Each field left out keeps its value. */
typedef struct holder_milestone_update {
  const holder_milestone_date_list* dates; /* The milestone's new dates, replacing all of them;
                                              empty for none. NULL when absent. */
  holder_string_change kind; /* What kind of milestone it is; null for none. Zero keeps it. */
  holder_string_change description; /* A note on the milestone; null for none. Zero keeps it. */
  const holder_milestone_person_list* people; /* Replace the people and roles. An empty list clears
                                                 them. Omit to keep them. NULL when absent. */
  const holder_milestone_resolution* resolution; /* Record or correct the outcome. Set outstanding
                                                    to reopen. Omit to keep it. NULL when absent. */
} holder_milestone_update;

/* A local file to import into a project resource and attach to a card. */
typedef struct holder_asset_import_request {
  const char* project_id; /* The project that will own the asset. */
  const char* card_id; /* The card to attach the imported resource to. */
  const char* location_id; /* The storage location to receive the asset. */
  const char*
      source_path; /* A local readable regular file; its path is never saved in project metadata. */
} holder_asset_import_request;

/* A resource to make. */
typedef struct holder_new_resource {
  const char*
      resource_id; /* The resource's ID, for imports; omit for a new one. NULL when absent. */
  const char* type; /* What kind of thing the resource is. */
  const char* label; /* The resource's name. */
  const holder_resource_metadata* metadata; /* What is known about the resource; omit for nothing. A
                                               name without values is left out. NULL when absent. */
  const int64_t*
      created_at; /* When the resource was made, for imports; omit for now. NULL when absent. */
  const int64_t* updated_at; /* When the resource was last changed, for imports; omit for when it
                                was made. NULL when absent. */
} holder_new_resource;

/* A change to a resource. Each field left out keeps its value. */
typedef struct holder_resource_update {
  const char* type; /* What kind of thing the resource is. NULL when absent. */
  const char* label; /* The resource's name. NULL when absent. */
  const holder_resource_metadata*
      metadata; /* Names whose values change: each name's values replace its old ones, an empty list
                   removes the name, and names left out are kept. NULL when absent. */
  const int64_t*
      updated_at; /* When the resource was changed, for imports; omit for now. NULL when absent. */
} holder_resource_update;

/* A saved text resource at a particular revision of its project. */
typedef struct holder_document_revision {
  const char* resource_id; /* The ID of the saved source resource. */
  const char* revision_oid; /* The full lowercase hexadecimal Git commit ID containing the source
                               snapshot. */
} holder_document_revision;

/* Text translated from one page of the pinned extraction. */
typedef struct holder_translation_page {
  int32_t source_page_number; /* The one-based page number in the pinned extraction. */
  const char* text; /* The translated text for this page. It may be empty. */
  const bool* language_unclassified; /* True when automatic translation kept this page verbatim
                                        because its language was inconclusive. NULL when absent. */
} holder_translation_page;

typedef struct holder_translation_page_list {
  const holder_translation_page* items;
  size_t count;
} holder_translation_page_list;

/* How the translation was generated, with commit history recording later edits. */
typedef struct holder_translation_provenance {
  const char* processor; /* The tool or provider that generated the translation. */
  const char* processor_version; /* The tool or provider version used for the translation. */
  const char* model; /* The model used by the processor, when recorded. May be NULL. */
  const char* instructions; /* The instructions used to guide the translation, when recorded. May be
                               NULL. */
  const char*
      source_language; /* The source language tag used by the engine, when recorded. May be NULL. */
} holder_translation_provenance;

/* The text and provenance to save as a new translation. */
typedef struct holder_new_translation {
  holder_document_revision source; /* The exact Extraction snapshot in this project. */
  const char* target_language; /* The language tag for the translated text. */
  holder_translation_page_list
      pages; /* One entry per source page, in order, including pages with empty text. */
  holder_translation_provenance
      provenance; /* The recorded generation details for this translation. */
  const char*
      title; /* The translation of the original title identified by source_title. May be NULL. */
  const char* source_title; /* The original title translated by the caller, independently of the
                               page revision. May be NULL. */
} holder_new_translation;

/* The exact asset bytes from which text was extracted. */
typedef struct holder_extraction_source {
  const char* resource_id; /* The resource that owns the source asset. */
  const char* asset_id; /* The source asset's ID. */
  const char* plaintext_sha256; /* The SHA-256 of the source bytes in lower-case hex. */
} holder_extraction_source;

/* The operation, tool and settings that produced this revision. */
typedef struct holder_extraction_provenance {
  const char* operation; /* The operation performed, such as pdf_embedded_text or image_ocr. */
  const char* processor; /* The name of the tool that produced the text. */
  const char* processor_version; /* The tool's version when it processed the file. */
  const char* text_layout; /* The text ordering used by the processor. */
} holder_extraction_provenance;

/* Text on a PDF page or the single page of an image asset. */
typedef struct holder_extraction_page {
  int32_t page_number; /* The one-based position of the page in the source. */
  const char* text; /* The UTF-8 text extracted from the page. */
} holder_extraction_page;

typedef struct holder_extraction_page_list {
  const holder_extraction_page* items;
  size_t count;
} holder_extraction_page_list;

/* A source page whose text came from OCR. */
typedef struct holder_ocr_page {
  int32_t page_number; /* The one-based position of the recognized page. */
} holder_ocr_page;

typedef struct holder_ocr_page_list {
  const holder_ocr_page* items;
  size_t count;
} holder_ocr_page_list;

/* Tesseract settings and source pages with recognized text. */
typedef struct holder_ocr_provenance {
  const char* processor_version; /* The Tesseract version used to recognize the text. */
  const char* language; /* The Tesseract language configuration used for recognition. */
  holder_ocr_page_list pages; /* Source pages whose saved text came from OCR, in source order. */
} holder_ocr_provenance;

/* Text extracted locally from one attachment, before saving to the project. */
typedef struct holder_automatic_extraction {
  holder_extraction_source source; /* The exact asset bytes that were processed. */
  holder_extraction_provenance provenance; /* The operation, processor and layout used. */
  holder_extraction_page_list pages; /* All pages in order, including empty ones. */
  const holder_ocr_provenance*
      ocr; /* Recognition details when pages were read by OCR. May be NULL. */
  const bool* defer_blank_pdf_pages; /* Mark blank PDF pages as pending because recognition was
                                        disabled. May be NULL. */
  const char*
      base_revision; /* The revision to complete when filling deferred OCR pages. May be NULL. */
  const char* page_layout_title; /* A title candidate inferred from first-page PDF text bounds, when
                                    available. May be NULL. */
} holder_automatic_extraction;

/* How the project's files are stored. */
typedef enum holder_new_project_privacy_mode {
  HOLDER_NEW_PROJECT_PRIVACY_MODE_DEFAULT = 0, /* encrypted_git */
  HOLDER_NEW_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_NEW_PROJECT_PRIVACY_MODE_PLAIN = 2,
  HOLDER_NEW_PROJECT_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_project_privacy_mode;

/* How to generate the project's ID and new card IDs. UUIDv7 IDs sort by creation time. Choose
 * UUIDv4 for randomly ordered IDs that contain no timestamp. An explicitly supplied project ID
 * stays as given. */
typedef enum holder_new_project_id_scheme {
  HOLDER_NEW_PROJECT_ID_SCHEME_DEFAULT = 0, /* uuid7 */
  HOLDER_NEW_PROJECT_ID_SCHEME_UUID7 = 1,
  HOLDER_NEW_PROJECT_ID_SCHEME_UUID4 = 2,
  HOLDER_NEW_PROJECT_ID_SCHEME_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_project_id_scheme;

/* A project to make. */
typedef struct holder_new_project {
  const char* project_id; /* The project's ID, for imports; omit for a new one. NULL when absent. */
  const char* name; /* The project's name. */
  const char*
      root_path; /* The directory for the project's repository, an absolute path; omit for one under
                    this device's projects directory, named for the project. NULL when absent. */
  const char* git_remote_url; /* The Git remote to sync with; null or omitted for none. One Git does
                                 not accept is an invalid argument. May be NULL. */
  const char*
      git_provider; /* Who hosts the Git remote; null or omitted when unknown. May be NULL. */
  holder_new_project_privacy_mode
      privacy_mode; /* How the project's files are stored. Zero for the default, encrypted_git. */
  const int64_t* created_at; /* When the project was made, for imports, after the epoch; omit for
                                now. NULL when absent. */
  const int64_t* updated_at; /* When the project's settings last changed, for imports, after the
                                epoch; omit for when it was made. NULL when absent. */
  holder_new_project_id_scheme
      id_scheme; /* How to generate the project's ID and new card IDs. UUIDv7 IDs sort by creation
                    time. Choose UUIDv4 for randomly ordered IDs that contain no timestamp. An
                    explicitly supplied project ID stays as given. Zero for the default, uuid7. */
} holder_new_project;

/* A change to a project's settings. Each field left out keeps its value. */
typedef struct holder_project_update {
  const char* name; /* The project's name. NULL when absent. */
  holder_string_change
      git_remote_url; /* The Git remote to sync with; null for none. Zero keeps it. */
  holder_string_change
      git_provider; /* Who hosts the Git remote; null when unknown. Zero keeps it. */
} holder_project_update;

/* A change to a project's shared settings. Each field left out keeps its value. */
typedef struct holder_project_settings_update {
  const bool* card_titles_in_git_history; /* Whether Git's own history names cards, files and
                                             storage locations as people do. This only affects
                                             changes made from now on: what is in the history
                                             already stays as it is. NULL when absent. */
} holder_project_settings_update;

/* A device given access to a project's Git repository, such as a collaborator's phone added as a
 * deploy key.
 *
 * Kept in the project, one file per device, so every device of the project sees it after a sync.
 */
typedef struct holder_project_device {
  int64_t deploy_key_id; /* The access key's ID on the Git host. */
  const char* key_fingerprint; /* The fingerprint of the device's public key, such as SHA256:... */
  const char* repository; /* The repository the key was added to, such as owner/repo on the Git
                             host, since a project's remote can change; null when unknown, so taken
                             as the project's remote. May be NULL. */
  const char* device_name; /* The device's name as its request gave it; null when it gave none. May
                              be NULL. */
  const int64_t* host_user_id; /* The numeric ID of the account on the Git host that asked for the
                                  device, which never changes; null when the request came without
                                  one, such as a key pasted by hand. May be NULL. */
  const char* host_login; /* That account's login when the device was added; null with host_user_id.
                             May be NULL. */
  const int32_t* request_number; /* The number of the request on the Git host, such as an issue's;
                                    null when there was none. May be NULL. */
  int64_t added_at; /* When the device was added. */
  const char*
      added_by; /* The login of the account that added it; null when unknown. May be NULL. */
} holder_project_device;

typedef struct holder_project_device_list {
  const holder_project_device* items;
  size_t count;
} holder_project_device_list;

/* Ask for a repair plan, or apply it. */
typedef struct holder_hierarchy_repair_request {
  const bool* apply; /* Apply the repair. Without it, only report. NULL for the default, false. */
} holder_hierarchy_repair_request;

/* The project whose files should be read into the database. */
typedef struct holder_rebuild_request {
  const char* project_id; /* The project to rebuild. */
} holder_rebuild_request;

/* The new project's privacy mode. */
typedef enum holder_recovery_snapshot_restore_privacy_mode {
  HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_PLAIN = 2,
  HOLDER_RECOVERY_SNAPSHOT_RESTORE_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_snapshot_restore_privacy_mode;

/* A snapshot to restore into a new project. */
typedef struct holder_recovery_snapshot_restore {
  const char* project_name; /* The new project's name. */
  holder_recovery_snapshot_restore_privacy_mode privacy_mode; /* The new project's privacy mode. */
  const char* snapshot; /* All lines from read_recovery_snapshot, separated by newlines. */
  const char* commit_message; /* The message of the commit that adds the restored cards. */
} holder_recovery_snapshot_restore;

/* Its privacy mode. */
typedef enum holder_backup_restore_privacy_mode {
  HOLDER_BACKUP_RESTORE_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_BACKUP_RESTORE_PRIVACY_MODE_PLAIN = 2,
  HOLDER_BACKUP_RESTORE_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_backup_restore_privacy_mode;

/* A device's backup of one project, to bring back. */
typedef struct holder_backup_restore {
  const char* project_name; /* The project's name when the backup was made. */
  holder_backup_restore_privacy_mode privacy_mode; /* Its privacy mode. */
  bool is_home; /* Whether it was that device's Home. */
  const char* snapshot; /* All lines from read_recovery_snapshot, separated by newlines. It may have
                           been cut short. */
  const char* commit; /* The commit of the last page in the backup. May be NULL. */
  const char* synced_commit; /* The synced_commit of the first page in the backup. May be NULL. */
  const char* commit_message; /* The message of the commit that adds the restored cards. */
} holder_backup_restore;

/* Share for a file someone else will open, which a Home never has: a Conflict. Recover for one its
 * owner keeps, to open the project again on a device of their own. */
typedef enum holder_recovery_token_export_request_purpose {
  HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_DEFAULT = 0, /* share */
  HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_SHARE = 1,
  HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_RECOVER = 2,
  HOLDER_RECOVERY_TOKEN_EXPORT_REQUEST_PURPOSE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_token_export_request_purpose;

/* Password for the file, and who the file is for. */
typedef struct holder_recovery_token_export_request {
  const char* pin; /* Password that will open the file, as typed: Core ignores spaces, invisible
                      characters and the case of A to Z. At least 12 characters without those.
                      Ignored, and may be empty, for a plain project, whose file holds no key. */
  holder_recovery_token_export_request_purpose
      purpose; /* Share for a file someone else will open, which a Home never has: a Conflict.
                  Recover for one its owner keeps, to open the project again on a device of their
                  own. Zero for the default, share. */
} holder_recovery_token_export_request;

/* Password and recovery key message to restore. */
typedef struct holder_recovery_token_import_request {
  const char*
      pin; /* Password the file was made with, as typed; Core ignores the same differences as when
              exporting. Ignored, and may be empty, for a plain project, whose file holds no key. */
  const char* recovery_token; /* A Holder Message (.holder) of type recovery.key. */
} holder_recovery_token_import_request;

/* A message to read. */
typedef struct holder_holder_message_read {
  const char* message; /* The message as its file holds it. */
} holder_holder_message_read;

/* A device asking to be added to a project's repository with its own SSH key. */
typedef struct holder_device_request {
  const char* public_key; /* The device's OpenSSH public key line, without a comment. */
  const char* device_name; /* The device's name, as its owner would know it. NULL when absent. */
  const char*
      repository; /* The repository as owner/repo, when the device knows it. NULL when absent. */
} holder_device_request;

/* A device request to write as a message. */
typedef struct holder_device_request_message_request {
  holder_device_request request; /* What the device asks. */
  const char* project_id; /* The project the request is about. NULL when absent. */
  const char*
      project_name; /* The project's name, shown to whoever opens the message. NULL when absent. */
} holder_device_request_message_request;

/* Text that may hold a device request, such as a pasted message. */
typedef struct holder_device_request_text {
  const char* text; /* The text. */
} holder_device_request_text;

/* A device request's issue, as the Git host reports it now. */
typedef struct holder_device_request_issue {
  int64_t author_id; /* The numeric ID of the account that filed it, which never changes. */
  bool open; /* Whether it is open. */
  holder_string_list labels; /* Its labels' names. */
  const char* body; /* Its body. */
} holder_device_request_issue;

/* What a decision to add a device rests on. */
typedef struct holder_device_request_check {
  const char* repository; /* The repository the issue is on, as owner/repo. */
  int64_t shown_author_id; /* The account that filed the request, as the owner was shown it. */
  holder_device_request shown_request; /* The request, as the owner was shown it. */
  holder_device_request_issue issue; /* The issue, fetched again for this decision. */
  bool automatic; /* Whether the device would be added without the owner looking. An edited issue is
                     then left for them. */
  const bool* edited; /* Whether the issue was edited after it was filed; null when that couldn't be
                         confirmed. Only an automatic decision uses it. May be NULL. */
  const char* permission; /* The author's permission on the repository now, as the host names it;
                             null when it couldn't be confirmed. May be NULL. */
} holder_device_request_check;

/* An account on the Git host. */
typedef struct holder_git_host_account {
  int64_t account_id; /* Its numeric ID, which never changes. */
  const char* login; /* Its login now. */
} holder_git_host_account;

typedef struct holder_git_host_account_list {
  const holder_git_host_account* items;
  size_t count;
} holder_git_host_account_list;

/* A device's key to describe. */
typedef struct holder_device_key_description_request {
  holder_device_request request; /* The device's request. Its own repository is not used. */
  const char* repository; /* The repository the key is for, as owner/repo. */
  const holder_git_host_account*
      account; /* The account that asked, as the host reports it; null for a key that came without
                  one, such as in a file. May be NULL. */
} holder_device_key_description_request;

/* A deploy key as the Git host lists it. */
typedef struct holder_repository_device_key {
  int64_t deploy_key_id; /* Its ID on the host. */
  const char* title; /* Its title. */
} holder_repository_device_key;

typedef struct holder_repository_device_key_list {
  const holder_repository_device_key* items;
  size_t count;
} holder_repository_device_key_list;

/* A repository's deploy keys. */
typedef struct holder_repository_device_keys {
  holder_repository_device_key_list keys; /* The keys, as the host lists them. */
} holder_repository_device_keys;

/* What a search for leftover keys compares. */
typedef struct holder_leftover_device_key_search {
  holder_repository_device_key_list
      keys; /* The repository's deploy keys, as the host lists them. */
  holder_git_host_account_list members; /* The repository's direct collaborators, with its owner.
                                           Only their IDs are compared, as logins can change. */
} holder_leftover_device_key_search;

/* Title and body to keep on the original card. */
typedef struct holder_conflict_resolution {
  const char* review_token; /* The token returned with the reviewed comparison. */
  const char* title; /* The replacement title. */
  const char* content; /* The replacement card content, which can be empty. */
} holder_conflict_resolution;

/* The reviewed pair and the title the preserved copy keeps as a card of its own. */
typedef struct holder_separate_conflict_copy_request {
  const char* review_token; /* The token returned with the reviewed comparison. */
  const char* title; /* The copy's new title, usually without the "(conflicted copy)" suffix. */
} holder_separate_conflict_copy_request;

/* What the link points at. */
typedef enum holder_conflict_copy_link_target_target_type {
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_CARD = 1,
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_AI_MESSAGE = 2,
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_AI_THREAD = 3,
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_RESOURCE = 4,
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_IDENTITY = 5,
  HOLDER_CONFLICT_COPY_LINK_TARGET_TARGET_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_conflict_copy_link_target_target_type;

/* One of the copy's own links, as the cleanup review listed it in copy_links. */
typedef struct holder_conflict_copy_link_target {
  const char* target_project_id; /* The project of what the link points at. */
  holder_conflict_copy_link_target_target_type target_type; /* What the link points at. */
  const char* target_id; /* The ID of what the link points at. */
  const char* kind; /* What the link means. */
} holder_conflict_copy_link_target;

typedef struct holder_conflict_copy_link_target_list {
  const holder_conflict_copy_link_target* items;
  size_t count;
} holder_conflict_copy_link_target_list;

/* One milestone from the cleanup review's copy_milestones. */
typedef struct holder_conflict_copy_milestone_choice {
  const char* milestone_id; /* The milestone's ID on the copy. */
} holder_conflict_copy_milestone_choice;

typedef struct holder_conflict_copy_milestone_choice_list {
  const holder_conflict_copy_milestone_choice* items;
  size_t count;
} holder_conflict_copy_milestone_choice_list;

/* One tag from the cleanup review's copy_tags. */
typedef struct holder_conflict_copy_tag_choice {
  const char* tag; /* The tag, without its #. */
} holder_conflict_copy_tag_choice;

typedef struct holder_conflict_copy_tag_choice_list {
  const holder_conflict_copy_tag_choice* items;
  size_t count;
} holder_conflict_copy_tag_choice_list;

/* One card from the cleanup review's children. */
typedef struct holder_conflict_copy_child_choice {
  const char* card_id; /* The child's ID. */
} holder_conflict_copy_child_choice;

typedef struct holder_conflict_copy_child_choice_list {
  const holder_conflict_copy_child_choice* items;
  size_t count;
} holder_conflict_copy_child_choice_list;

/* A card's link to the copy, as the cleanup review listed it in backlinks. */
typedef struct holder_conflict_copy_backlink_source {
  const char* source_project_id; /* The project of the card the link is from. */
  const char* source_id; /* The card the link is from. */
  const char* kind; /* What the link means. */
} holder_conflict_copy_backlink_source;

typedef struct holder_conflict_copy_backlink_source_list {
  const holder_conflict_copy_backlink_source* items;
  size_t count;
} holder_conflict_copy_backlink_source_list;

/* Confirmation of the cleanup effects returned when the resolution was saved, and which of the
 * copy's own details to carry over to the original first. Everything named must be in the reviewed
 * cleanup; anything not carried over stays with the copy in Trash.
 */
typedef struct holder_trash_conflict_copy_request {
  const char* cleanup_token; /* The token returned with the cleanup review. */
  const holder_conflict_copy_link_target_list*
      carry_links; /* Links from copy_links to make on the original, with their labels. NULL when
                      absent. */
  const holder_conflict_copy_milestone_choice_list*
      carry_milestones; /* Milestones from copy_milestones to put on the original, as new milestones
                           with the same dates. NULL when absent. */
  const holder_conflict_copy_tag_choice_list*
      carry_tags; /* Tags from copy_tags to add to the original. NULL when absent. */
  const holder_conflict_copy_child_choice_list*
      adopt_children; /* Children of the copy to move under the original instead of up a level. NULL
                         when absent. */
  const holder_conflict_copy_backlink_source_list*
      retarget_backlinks; /* Card links from backlinks to point at the original instead of the copy.
                             NULL when absent. */
} holder_trash_conflict_copy_request;

/* How to push. */
typedef struct holder_push_options {
  const char* branch; /* The branch to push; omit for the repository's default. NULL when absent. */
  const bool* set_upstream; /* Whether the remote branch becomes the local branch's upstream. NULL
                               for the default, true. */
} holder_push_options;

/* A remote to test. */
typedef struct holder_remote_test {
  const char*
      remote_url; /* The Git remote to test; omit for the project's own. NULL when absent. */
} holder_remote_test;

/* Confirm, correct or clear the owner's choice without changing earlier claims. */
typedef struct holder_my_identity_choice {
  const char* expected_identity_id; /* The previous choice, or null if none was set. May be NULL. */
  const char* identity_id; /* An existing person in this project, or null to clear the choice. May
                              be NULL. */
} holder_my_identity_choice;

/* Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit. */
typedef enum holder_my_commit_author_choice_mode {
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_AUTOMATIC = 1,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_ANONYMOUS = 2,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_GIT = 3,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_GITHUB = 4,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_CUSTOM = 5,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_PSEUDONYM = 6,
  HOLDER_MY_COMMIT_AUTHOR_CHOICE_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_my_commit_author_choice_mode;

/* Confirm an exact preview or provide a custom pair. This never publishes an attribution claim. */
typedef struct holder_my_commit_author_choice {
  const char* expected_revision; /* Revision read before choosing. Null if no preference was saved.
                                    May be NULL. */
  holder_my_commit_author_choice_mode
      mode; /* Git and GitHub pin the previewed pair. Any later mismatch gives anonymous credit. */
  const char* name; /* Exact Git name to accept. */
  const char* email; /* Exact address to accept. Holder's fallback is reserved for anonymous or
                        automatic credit. */
} holder_my_commit_author_choice;

/* Select a display name only if the previous choice is still current. */
typedef struct holder_preferred_name {
  const char* expected_claim_id; /* The preferred claim ID last read, or null if none was chosen.
                                    May be NULL. */
  const char* claim_id; /* A live known_as claim about this person, or null to clear the choice. May
                           be NULL. */
} holder_preferred_name;

/* The kind of object being referenced. */
typedef enum holder_claim_reference_object_type {
  HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_IDENTITY = 1,
  HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CARD = 2,
  HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_RESOURCE = 3,
  HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_CLAIM = 4,
  HOLDER_CLAIM_REFERENCE_OBJECT_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_reference_object_type;

/* An object in the enclosing claim's project. Its kind and ID together identify it there. */
typedef struct holder_claim_reference {
  holder_claim_reference_object_type object_type; /* The kind of object being referenced. */
  const char* object_id; /* The object's ID within that kind, preserved even if the object becomes
                            unavailable. */
} holder_claim_reference;

/* Selects a text value. */
typedef enum holder_claim_text_kind {
  HOLDER_CLAIM_TEXT_KIND_TEXT = 1,
  HOLDER_CLAIM_TEXT_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_text_kind;

/* A literal spelling, such as a name or email address. */
typedef struct holder_claim_text {
  holder_claim_text_kind kind; /* Selects a text value. */
  const char* text; /* The text as recorded, retaining the original spelling. */
} holder_claim_text;

/* Selects an account value. */
typedef enum holder_claim_account_kind {
  HOLDER_CLAIM_ACCOUNT_KIND_ACCOUNT = 1,
  HOLDER_CLAIM_ACCOUNT_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_account_kind;

/* Whether the service assigned a stable account ID or only a login is known. */
typedef enum holder_claim_account_identifier_type {
  HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_ID = 1,
  HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_LOGIN = 2,
  HOLDER_CLAIM_ACCOUNT_IDENTIFIER_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_account_identifier_type;

/* An external account identifier scoped to a particular service and installation. */
typedef struct holder_claim_account {
  holder_claim_account_kind kind; /* Selects an account value. */
  const char* service; /* The service, such as github or gitlab. */
  const char* host; /* The service host, such as github.com or git.example.org. */
  holder_claim_account_identifier_type identifier_type; /* Whether the service assigned a stable
                                                           account ID or only a login is known. */
  const char* identifier; /* The account ID or login as text, scoped to this service and host. */
} holder_claim_account;

/* Selects a reference value. */
typedef enum holder_claim_relationship_kind {
  HOLDER_CLAIM_RELATIONSHIP_KIND_REFERENCE = 1,
  HOLDER_CLAIM_RELATIONSHIP_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_relationship_kind;

/* A relationship from the subject to another object. */
typedef struct holder_claim_relationship {
  holder_claim_relationship_kind kind; /* Selects a reference value. */
  holder_claim_reference target; /* The other end of the relationship. */
} holder_claim_relationship;

/* Selects a period with a known start. */
typedef enum holder_claim_from_kind {
  HOLDER_CLAIM_FROM_KIND_FROM = 1,
  HOLDER_CLAIM_FROM_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_from_kind;

/* A period with a known beginning and possibly a known length. */
typedef struct holder_claim_from {
  holder_claim_from_kind kind; /* Selects a period with a known start. */
  int64_t valid_from; /* The first second for which the assertion applies. */
  const int64_t* duration_seconds; /* The length of the period in seconds, or null if its end is
                                      unknown. May be NULL. */
} holder_claim_from;

/* Selects a period with only a known end. */
typedef enum holder_claim_until_kind {
  HOLDER_CLAIM_UNTIL_KIND_UNTIL = 1,
  HOLDER_CLAIM_UNTIL_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_claim_until_kind;

/* A period whose end alone is known. */
typedef struct holder_claim_until {
  holder_claim_until_kind kind; /* Selects a period with only a known end. */
  int64_t valid_until; /* The first second for which the assertion no longer applies. */
} holder_claim_until;

/* An assertion to record. Holder supplies the project, ID and recording time. */
typedef struct holder_new_claim {
  holder_claim_reference subject; /* Who or what the assertion concerns. */
  const char*
      property; /* Use known_as with a text value and an Identity subject for a name or alias. */
  holder_claim_value value; /* The asserted value or the other end of a relationship. */
  const holder_claim_validity* validity; /* When the assertion applies. A former name can have an
                                            end date and still be an alias. May be NULL. */
  const char* asserted_by; /* Who made this assertion, if known. May be NULL. */
  const holder_claim_reference*
      source; /* The evidence for this particular assertion, if known. May be NULL. */
  const char* corrects; /* An earlier assertion about this subject and property. It remains
                           available independently. May be NULL. */
} holder_new_claim;

/* One explicit association for an exact Git author name and address in this project. */
typedef struct holder_git_author_confirmation {
  const char* identity_id; /* The person the user identified. */
  const char* name; /* Author name exactly as recorded. */
  const char* email; /* Author address exactly as recorded. The Holder fallback is reserved. */
  const holder_claim_validity* validity; /* Optional period of authorship. A start is inclusive and
                                            an end exclusive. May be NULL. */
  const holder_claim_reference* source; /* Optional supporting evidence, such as a card or an
                                           independently verified account claim. May be NULL. */
  const char* asserted_by; /* Who confirmed this association, if known. May be NULL. */
} holder_git_author_confirmation;

/* One recorded author pair and all live claims seen during review, including other periods. */
typedef struct holder_reviewed_git_author {
  const char* name; /* Exact name from list_git_authors. */
  const char* email; /* Exact address from the same commit. */
  holder_string_list expected_claim_ids; /* All live git_author claim IDs for this pair in claim ID
                                            order, empty for an unlinked pair. */
} holder_reviewed_git_author;

typedef struct holder_reviewed_git_author_list {
  const holder_reviewed_git_author* items;
  size_t count;
} holder_reviewed_git_author_list;

/* Correct and withdraw operate on one pair and require previous_claim_id. */
typedef enum holder_git_author_review_action {
  HOLDER_GIT_AUTHOR_REVIEW_ACTION_LINK = 1,
  HOLDER_GIT_AUTHOR_REVIEW_ACTION_CORRECT = 2,
  HOLDER_GIT_AUTHOR_REVIEW_ACTION_WITHDRAW = 3,
  HOLDER_GIT_AUTHOR_REVIEW_ACTION_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_git_author_review_action;

/* One confirmed review. Apply all links, any new person and any withdrawal together. */
typedef struct holder_git_author_review {
  holder_git_author_review_action
      action; /* Correct and withdraw operate on one pair and require previous_claim_id. */
  const char* expected_head_oid; /* Project HEAD from list_git_contributors when the affected
                                    commits were reviewed. */
  holder_reviewed_git_author_list
      authors; /* Distinct author pairs. A link can credit several pairs to the same person. */
  const char* previous_claim_id; /* Withdraw this association. A replacement cites it in corrects
                                    and keeps the exact pair. May be NULL. */
  const char* identity_id; /* Credit this existing project person. For a new person supply new_name
                              instead. May be NULL. */
  const char* new_name; /* Create a person with this preferred name as part of the confirmed change.
                           May be NULL. */
  const holder_claim_validity* validity; /* Period for the new links, from an inclusive start to an
                                            exclusive end. May be NULL. */
  const char* asserted_by; /* Reviewer to cite on the new assertions, only with explicit consent.
                              May be NULL. */
  const holder_claim_reference*
      source; /* Optional evidence to cite on the new Git author claims. May be NULL. */
} holder_git_author_review;

/* Ask whether two existing records in this project describe the same person. */
typedef struct holder_identity_match_proposal {
  const char* other_id; /* The second Identity, distinct from the first. */
  const holder_claim_reference*
      source; /* Evidence for the proposal, such as a card or a letter. May be NULL. */
  const char* asserted_by; /* Who proposed the match, if known. May be NULL. */
} holder_identity_match_proposal;

/* Confirm or decline the proposed association. */
typedef enum holder_identity_match_review_decision {
  HOLDER_IDENTITY_MATCH_REVIEW_DECISION_CONFIRM = 1,
  HOLDER_IDENTITY_MATCH_REVIEW_DECISION_DECLINE = 2,
  HOLDER_IDENTITY_MATCH_REVIEW_DECISION_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_identity_match_review_decision;

/* One independent decision about a particular proposal. */
typedef struct holder_identity_match_review {
  holder_identity_match_review_decision decision; /* Confirm or decline the proposed association. */
  const holder_claim_reference* source; /* Evidence for this decision. May be NULL. */
  const char* asserted_by; /* Who made this decision, if known. May be NULL. */
} holder_identity_match_review;

/* A specific entry in the Resource metadata the caller inspected. */
typedef struct holder_resource_credit {
  const char* field; /* The metadata name, such as author. */
  int32_t index; /* Zero-based position in that field's ordered values. */
  const char*
      text; /* The exact spelling at this position. A change before saving causes a conflict. */
} holder_resource_credit;

/* This person's role on this Resource. */
typedef enum holder_new_resource_attribution_role {
  HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_CREATOR = 1,
  HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_SENDER = 2,
  HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_RECIPIENT = 3,
  HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_DEPICTED_PERSON = 4,
  HOLDER_NEW_RESOURCE_ATTRIBUTION_ROLE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_new_resource_attribution_role;

/* An explicit match between a Resource and one person in this project. */
typedef struct holder_new_resource_attribution {
  const char* identity_id; /* The person the caller has identified. */
  holder_new_resource_attribution_role role; /* This person's role on this Resource. */
  const holder_resource_credit* credit; /* Quote a metadata entry in a separate text claim cited by
                                           this attribution. May be NULL. */
  const holder_claim_reference* source; /* Supporting evidence. With a credit, the credit claim
                                           cites this source. May be NULL. */
  const char* asserted_by; /* Who made this assertion, if known. May be NULL. */
  const char* replaces; /* Withdraw this live attribution for the same Resource and role as part of
                           saving its correction. May be NULL. */
} holder_new_resource_attribution;

/* Terms to count across one project's cards, in one language. */
typedef struct holder_term_statistics_request {
  const char* project_id; /* The project whose cards to count. */
  const char* language; /* The language to tokenise the cards with, or null to tokenise them without
                           one. Counts are kept by the primary subtag, so en and en-GB share them.
                           Required: the caller chooses. May be NULL. */
  holder_string_list terms; /* At most 1,000 terms, together at most 64 KiB, as tokenize's stems
                               scheme normalises them: lookups are exact. */
  const int32_t*
      budget_ms; /* How long to spend counting cards that changed, in milliseconds. At least one
                    card is counted, and a call may pass its budget by one card's counting and one
                    save. A caller that must keep other writes waiting briefly, such as Android's
                    save lane, asks for short reads in turn. With 0, nothing is counted and nothing
                    is written, for a caller that may not write: counts that are behind, or were
                    never made, are incomplete. NULL for the default, 2000. */
} holder_term_statistics_request;

/* A card to find keyphrases in, weighed against its project. */
typedef struct holder_card_keyphrases_request {
  const char* project_id; /* The card's project. */
  const char* card_id; /* The card. */
  const char* language; /* The card's language, or null to read it without one. Required: the caller
                           chooses. May be NULL. */
  const int32_t* limit; /* The most phrases to return. NULL for the default, 10. */
  const int32_t* max_words; /* The most words in a phrase. NULL for the default, 3. */
  const int32_t*
      budget_ms; /* How long to spend counting the project's cards that changed, as
                    get_term_statistics does, in milliseconds. At least one card is counted, and a
                    call may pass its budget by one card's counting and one save. A caller that must
                    keep other writes waiting briefly, such as Android's save lane, asks for short
                    reads in turn. With 0, nothing is counted and nothing is written, for a caller
                    that may not write: counts that are behind, or were never made, are incomplete.
                    NULL for the default, 2000. */
} holder_card_keyphrases_request;

/* A card to find similar cards to, within its project. */
typedef struct holder_similar_cards_request {
  const char* project_id; /* The card's project. */
  const char* card_id; /* The card. */
  const char* language; /* The card's language, or null to read it without one. Required: the caller
                           chooses. May be NULL. */
  const int32_t* limit; /* The most cards to return. NULL for the default, 10. */
  const int32_t* budget_ms; /* How long to spend counting the project's changed cards, in
                               milliseconds, as get_card_keyphrases does: with 0, nothing is counted
                               and nothing is written. Comparing cards isn't budgeted, but stops
                               early while people's work is waiting. NULL for the default, 2000. */
} holder_similar_cards_request;

/* A card to suggest tags and links for, from its project's own vocabulary. */
typedef struct holder_card_connections_request {
  const char* project_id; /* The card's project. */
  const char* card_id; /* The card. */
  const char* language; /* The card's language, or null to read it without one. Required: the caller
                           chooses. May be NULL. */
  const int32_t*
      limit; /* The most tags, and the most links, to suggest. NULL for the default, 10. */
  const int32_t* budget_ms; /* How long to spend counting the project's changed cards, in
                               milliseconds, as get_card_keyphrases does: with 0, nothing is counted
                               and nothing is written. Matching isn't budgeted: it starts afresh
                               each call, so a budget would keep a large project from ever being
                               matched in full. It stops early, between batches of tags and titles,
                               only while people's work is waiting. NULL for the default, 2000. */
} holder_card_connections_request;

/* A run of the input text, by UTF-8 byte offsets. */
typedef struct holder_span {
  int32_t start; /* Offset of the run's first byte. */
  int32_t end; /* Offset just past the run's last byte. */
} holder_span;

typedef struct holder_span_list {
  const holder_span* items;
  size_t count;
} holder_span_list;

/* The tokens and sentences of one input text, in order. */
typedef struct holder_segmentation {
  const char* segmenter; /* What divided the text: the host's segmenter, such as ICU's, or core's
                            own fallback. */
  holder_span_list
      tokens; /* Every run of the text that isn't whitespace: each word, number, punctuation mark,
                 symbol and emoji, as the segmenter divides them. A keycap such as 1️⃣ within a token
                 becomes a token of its own, as does a punctuation mark beside it. Only whitespace
                 lies between them. Emoji and symbols beside a word are tokens of their own, as in
                 "shoes" and "❤️", or "#" and "hashtag": a card's tags come from its tag operations,
                 not from here. So are numbers words don't hold, such as ², ½ and ①. */
  holder_span_list sentences; /* Each sentence, without the spaces around it. */
} holder_segmentation;

/* The version of the core library loaded. */
typedef struct holder_core_version {
  const char* version; /* The whole version, such as 1.4.2. */
  int32_t major; /* Its major number. */
  int32_t minor; /* Its minor number. */
  int32_t patch; /* Its patch number. */
} holder_core_version;

/* What rebuilding a data directory's database from its project files found, or would find. */
typedef struct holder_database_rebuild_report {
  bool dry_run; /* Whether the database was left as it was and only counted. */
  const char* previous_health; /* The old database's state: healthy, missing, corrupt or stale. */
  int32_t projects; /* Projects read. */
  int32_t cards; /* Cards read. */
  int32_t ai_threads; /* AI threads read. */
  int32_t ai_messages; /* AI messages read. */
  int32_t resources; /* Resources read. */
  int32_t assets; /* Assets read. */
  int32_t placements; /* Asset placements read. */
  int32_t locations; /* Storage locations read. */
  int32_t quarantined_cards; /* Cards left out because their file is missing; each is logged beside
                                the database. */
  const char* backup_path; /* Where the old database was kept; null when there was none to keep, or
                              on a dry run. May be NULL. */
} holder_database_rebuild_report;

/* Outcome of the bounded search. */
typedef enum holder_plan_status {
  HOLDER_PLAN_STATUS_FOUND = 1,
  HOLDER_PLAN_STATUS_UNREACHABLE = 2,
  HOLDER_PLAN_STATUS_BUDGET_EXHAUSTED = 3,
  HOLDER_PLAN_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_plan_status;

/* The result of searching from the supplied State. */
typedef struct holder_plan {
  holder_plan_status status; /* Outcome of the bounded search. */
  holder_string_list
      action_ids; /* Ordered steps. Empty when the Goal already holds or no plan was found. */
} holder_plan;

/* What the token is, so callers can keep only the kinds they need. */
typedef enum holder_token_kind {
  HOLDER_TOKEN_KIND_WORD = 1,
  HOLDER_TOKEN_KIND_NUMBER = 2,
  HOLDER_TOKEN_KIND_PUNCTUATION = 3,
  HOLDER_TOKEN_KIND_SYMBOL = 4,
  HOLDER_TOKEN_KIND_EMOJI = 5,
  HOLDER_TOKEN_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_token_kind;

/* One token of the input text. */
typedef struct holder_token {
  int32_t start; /* Offset of the token's first byte in the UTF-8 input. */
  int32_t end; /* Offset just past the token's last byte. */
  const char* text; /* The token as it appears in the input. */
  holder_token_kind kind; /* What the token is, so callers can keep only the kinds they need. */
  const char*
      normalized; /* The token as the scheme compares it. index keeps at most the whole characters
                     within the first 32,768 bytes, the most of a term search stores. segments
                     case-folds words and numbers; stems case-folds them, then stems words when the
                     language has a stemmer. Other kinds keep their text as written. */
  bool stopword; /* Whether the token is a word on the language's stopword list, such as "the" or
                    "und", so callers can set aside words that carry little meaning. Only segments
                    and stems mark them, and only when the language has a list (Snowball's, in
                    contract/data/stopwords); false otherwise. */
} holder_token;

typedef struct holder_token_list {
  const holder_token* items;
  size_t count;
} holder_token_list;

/* The scheme that produced the tokens. */
typedef enum holder_tokenization_scheme {
  HOLDER_TOKENIZATION_SCHEME_INDEX = 1,
  HOLDER_TOKENIZATION_SCHEME_SEGMENTS = 2,
  HOLDER_TOKENIZATION_SCHEME_STEMS = 3,
  HOLDER_TOKENIZATION_SCHEME_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_tokenization_scheme;

/* The tokens of one input text, in order. */
typedef struct holder_tokenization {
  holder_tokenization_scheme scheme; /* The scheme that produced the tokens. */
  const char* language; /* The language the request gave, or null when it gave none and for index,
                           which uses none. May be NULL. */
  const char* stemmer; /* The code that chose the stemmer stems used, the language's primary subtag
                          such as en, or null when it had none: for segments and index, and for
                          stems without a language Snowball knows. May be NULL. */
  const char* stopwords; /* The ISO 639-1 code of the stopword list the scheme used, such as no for
                            nb, or null when it had none: for index, and without a language that has
                            a list. May be NULL. */
  const char* segmenter; /* What divided the text, as segment reports it, or null for index, which
                            divides it as search does. May be NULL. */
  int32_t version; /* Holder's version of its schemes, raised whenever their splitting, folding,
                      stemming or stopwords change, so stored results can tell they are stale. */
  const char*
      unicode_version; /* The Unicode version core's character data follows, such as 16.0.0. */
  holder_token_list
      tokens; /* Every token, in input order: for segments and stems, everything but spaces. */
  const holder_span_list*
      sentences; /* Each sentence, as segment finds them, or null for index. May be NULL. */
} holder_tokenization;

/* Two edits of one text, merged. */
typedef struct holder_merged_text {
  const char* text; /* The text with both edits; null when they clash, changing the same lines or
                       lines next to each other. May be NULL. */
} holder_merged_text;

/* One phrase that says what the text is about. */
typedef struct holder_keyphrase {
  const char* text; /* The phrase as written most often, its words joined by single spaces: what to
                       show people, never a stem. */
  const char* key; /* The phrase's words as tokenize's stems scheme normalises them, joined by
                      single spaces: the same for "Search indexes" and "search index", and
                      comparable with term statistics. */
  double score; /* How well the phrase describes the text, above 0 and below 1, higher being better.
                   Comparable within one result, not across texts. */
  holder_span_list occurrences; /* Where the phrase occurs, in text order, from its first word's
                                   start to its last word's end. */
} holder_keyphrase;

typedef struct holder_keyphrase_list {
  const holder_keyphrase* items;
  size_t count;
} holder_keyphrase_list;

/* The best phrases of one input text, best first. */
typedef struct holder_keyphrases {
  const char* language; /* The language the request gave. May be NULL. */
  const char* stemmer; /* The code that chose the stemmer keys use, as tokenize's stems scheme
                          reports it. May be NULL. */
  const char* stopwords; /* The stopword list phrases may not begin or end with, as tokenize's stems
                            scheme reports it. May be NULL. */
  const char* segmenter; /* What divided the text, as segment reports it. */
  int32_t version; /* Holder's version of keyphrase extraction, raised whenever its candidates,
                      scoring or merging change. */
  int32_t
      text_version; /* The version of the stems scheme keys come from, as tokenize reports it. */
  const char*
      unicode_version; /* The Unicode version core's character data follows, such as 16.0.0. */
  holder_keyphrase_list keyphrases; /* The phrases, best first; equal scores in text order. */
} holder_keyphrases;

/* Storage provider kind. */
typedef enum holder_project_storage_location_provider {
  HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_LOCAL_DIRECTORY = 1,
  HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_S3_COMPATIBLE = 2,
  HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_GOOGLE_DRIVE = 3,
  HOLDER_PROJECT_STORAGE_LOCATION_PROVIDER_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_project_storage_location_provider;

/* A portable declaration with this device's binding status. */
typedef struct holder_project_storage_location {
  const char* location_id; /* The location's ID. */
  const char* project_id; /* The owning project. */
  const char* name; /* Display name. */
  holder_project_storage_location_provider provider; /* Storage provider kind. */
  holder_location_configuration configuration; /* Portable non-secret provider configuration. */
  bool bound; /* Whether this device has a private binding. */
  const char* binding_preview; /* Safe binding display text, or null; credentials are never
                                  returned. May be NULL. */
  int64_t created_at; /* When the declaration was created. */
  int64_t updated_at; /* When the declaration was last updated. */
} holder_project_storage_location;

typedef struct holder_project_storage_location_list {
  const holder_project_storage_location* items;
  size_t count;
} holder_project_storage_location_list;

/* A project's storage locations, with this device's binding status, and this device's preferred
 * one. */
typedef struct holder_storage_location_list {
  holder_project_storage_location_list
      data; /* The project's locations, most recently updated first; none for a project with none,
               or one this device does not have. */
  const char* preferred_location_id; /* This device's preferred location for the project; null when
                                        it has none. May be NULL. */
} holder_storage_location_list;

/* The location affected by an action. */
typedef struct holder_location_delete_result {
  const char* location_id; /* The affected location ID. */
} holder_location_delete_result;

/* A tag written in a card's content. */
typedef struct holder_tag_occurrence {
  const char* tag; /* The normalized tag. */
  int64_t byte_start; /* Inclusive byte offset of the leading # in the content. */
  int64_t byte_end; /* Exclusive byte offset after the tag's name. */
} holder_tag_occurrence;

typedef struct holder_tag_occurrence_list {
  const holder_tag_occurrence* items;
  size_t count;
} holder_tag_occurrence_list;

/* What an AI card was asked, what answered, and how that ended. The answer is the card's content.
 */
typedef struct holder_card_prompt {
  const char* prompt; /* What was asked. */
  const char* provider; /* The service that answered, or null when it isn't known. May be NULL. */
  const char* model; /* The model that answered, or null when it isn't known. May be NULL. */
  const char* outcome; /* How the run ended: answered; length, filtered or other when the service
                          stopped before the reply was finished; declined when the reply is the
                          model's explanation for not answering; or failed. Null while it runs, or
                          if Holder stopped before it ended. May be NULL. */
  const char* failure; /* Why a failed run failed, in Holder's words. May be NULL. */
  const char* proposal; /* Holder's details, as JSON, of the changes the reply proposes for a person
                           to review; null when it proposes none. May be NULL. */
} holder_card_prompt;

/* A card, with its content and tags. */
typedef struct holder_card {
  const char* card_id; /* The card's ID. */
  const char* project_id; /* The project the card belongs to. */
  const char* title; /* The card's title. */
  const char* rel_path; /* The card's file, relative to the project's root. */
  const char* parent_card_id; /* The card's parent; null for a root card. May be NULL. */
  double sort_key; /* The card's place among its siblings; lower comes first. */
  int64_t created_at; /* When the card was created. */
  int64_t updated_at; /* When the card was last changed. */
  const int64_t* deleted_at; /* When the card was moved to the trash; null when it is not in the
                                trash. May be NULL. */
  const char* card_type; /* What kind of card this is: null for a plain card, ai for a prompt and
                            its reply, thread for the parent of a conversation's cards, and script
                            for a program. It is set when the card is made. A newer Holder may write
                            others: show such a card, but don't offer to edit it. May be NULL. */
  const char* content; /* The card's body. */
  const char* revision; /* Which saved state of the card this is. Send it as base_revision when
                           changing the title or content. */
  holder_string_list tags; /* The card's normalized tags: those Holder keeps with the card, and
                              those written in its content. Tags written in an AI card's or a
                              thread's content don't count, as nobody chose them. */
  holder_tag_occurrence_list
      tag_occurrences; /* Each tag written in the content that counts as the card's, in order. */
  holder_string_list
      removable_tags; /* The tags remove_card_tag would take off the card: those not written in its
                         content. A tag written in the content stays until the content is edited. */
  const holder_card_prompt* prompted; /* The prompt behind the card's content; null for a card with
                                         none, such as a plain one. May be NULL. */
  bool written_by_ai; /* Whether the title and body still match text credited to an assistant. An
                         attribution, never a permission. */
} holder_card;

/* Everything about a card except its content. */
typedef struct holder_card_metadata {
  const char* card_id; /* The card's ID. */
  const char* project_id; /* The project the card belongs to. */
  const char* title; /* The card's title. */
  const char* rel_path; /* The card's file, relative to the project's root. */
  const char* parent_card_id; /* The card's parent; null for a root card. May be NULL. */
  double sort_key; /* The card's place among its siblings; lower comes first. */
  int64_t created_at; /* When the card was created. */
  int64_t updated_at; /* When the card was last changed. */
  const int64_t* deleted_at; /* When the card was moved to the trash; null when it is not in the
                                trash. May be NULL. */
  const char* card_type; /* What kind of card this is: null for a plain card, ai for a prompt and
                            its reply, thread for the parent of a conversation's cards, and script
                            for a program. It is set when the card is made. A newer Holder may write
                            others: show such a card, but don't offer to edit it. May be NULL. */
} holder_card_metadata;

typedef struct holder_card_metadata_list {
  const holder_card_metadata* items;
  size_t count;
} holder_card_metadata_list;

/* Whether this step names the project or a card. */
typedef enum holder_card_breadcrumb_kind {
  HOLDER_CARD_BREADCRUMB_KIND_PROJECT = 1,
  HOLDER_CARD_BREADCRUMB_KIND_CARD = 2,
  HOLDER_CARD_BREADCRUMB_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_card_breadcrumb_kind;

/* One project or live card in a card's path from its project root. */
typedef struct holder_card_breadcrumb {
  holder_card_breadcrumb_kind kind; /* Whether this step names the project or a card. */
  const char* id; /* The project or card ID. */
  const char* title; /* The project or card title. */
} holder_card_breadcrumb;

typedef struct holder_card_breadcrumb_list {
  const holder_card_breadcrumb* items;
  size_t count;
} holder_card_breadcrumb_list;

/* Just enough to name a card, as in a reference or a backlink. */
typedef struct holder_card_summary {
  const char* card_id; /* The card's ID. */
  const char* title; /* The card's title. */
  const int64_t* deleted_at; /* When the card was moved to the trash; null when it is not in the
                                trash. May be NULL. */
} holder_card_summary;

typedef struct holder_card_summary_list {
  const holder_card_summary* items;
  size_t count;
} holder_card_summary_list;

/* The cards around a live card: edited just before and after it, and beside it among its siblings.
 */
typedef struct holder_card_neighbours {
  const holder_card_summary*
      newer; /* The live card in the project edited next after this one; null when this one was
                edited last. Cards edited in the same second are ordered by card ID. May be NULL. */
  const holder_card_summary* older; /* The live card in the project edited just before this one;
                                       null when this one was edited first. May be NULL. */
  const holder_card_summary* next_sibling; /* The live sibling after this one, in sibling order;
                                              null when it is the last. May be NULL. */
  const holder_card_summary* previous_sibling; /* The live sibling before this one, in sibling
                                                  order; null when it is the first. May be NULL. */
} holder_card_neighbours;

/* A card that matches a reference. */
typedef struct holder_card_reference_candidate {
  const char* card_id; /* The card's canonical full UUID. */
  const char* title; /* The card's title. */
  const int64_t* deleted_at; /* When the card entered Trash, or null while live. May be NULL. */
} holder_card_reference_candidate;

typedef struct holder_card_reference_candidate_list {
  const holder_card_reference_candidate* items;
  size_t count;
} holder_card_reference_candidate_list;

/* The resolution outcome. */
typedef enum holder_card_reference_resolve_data_status {
  HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_RESOLVED = 1,
  HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_AMBIGUOUS = 2,
  HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_NOT_FOUND = 3,
  HOLDER_CARD_REFERENCE_RESOLVE_DATA_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_card_reference_resolve_data_status;

/* A resolved, ambiguous, or absent card reference. */
typedef struct holder_card_reference_resolve_data {
  holder_card_reference_resolve_data_status status; /* The resolution outcome. */
  const char* match_kind; /* How a reference matched: full_id, id_prefix, exact_title or
                             title_ignoring_case. Absent when no card matched. NULL when absent. */
  const holder_card_reference_candidate*
      card; /* The matching card for a resolved reference. NULL when absent. */
  const holder_card_reference_candidate_list*
      candidates; /* Two candidate cards for an ambiguous reference. NULL when absent. */
} holder_card_reference_resolve_data;

/* Live candidates ordered by full card ID. */
typedef struct holder_card_reference_candidate_page {
  holder_card_reference_candidate_list candidates; /* The matching cards on this page. */
  const int32_t* next_offset; /* Offset for the next page, absent when there are no more matches.
                                 NULL when absent. */
} holder_card_reference_candidate_page;

/* A card in a listing. */
typedef struct holder_card_list_item {
  const char* card_id; /* The card's ID. */
  const char* project_id; /* The project the card belongs to. */
  const char* title; /* The card's title. */
  const char* rel_path; /* The card's file, relative to the project's root. */
  const char* parent_card_id; /* The card's parent; null for a root card. May be NULL. */
  double sort_key; /* The card's place among its siblings; lower comes first. */
  int64_t created_at; /* When the card was created. */
  int64_t updated_at; /* When the card was last changed. */
  const int64_t* deleted_at; /* When the card was moved to the trash; null when it is not in the
                                trash. May be NULL. */
  const char* card_type; /* What kind of card this is: null for a plain card, ai for a prompt and
                            its reply, thread for the parent of a conversation's cards, and script
                            for a program. It is set when the card is made. A newer Holder may write
                            others: show such a card, but don't offer to edit it. May be NULL. */
  const int32_t*
      child_count; /* The card's live children; present when asked for. NULL when absent. */
  const char* content; /* The card's body; present when asked for. NULL when absent. */
  const char* revision; /* The revision the content came from; present with it. NULL when absent. */
  const holder_card_prompt* prompted; /* What an AI card was asked and how that ended; present with
                                         the content, for AI cards only. NULL when absent. */
} holder_card_list_item;

typedef struct holder_card_list_item_list {
  const holder_card_list_item* items;
  size_t count;
} holder_card_list_item_list;

/* One page of a listing. */
typedef struct holder_card_list_item_page {
  holder_card_list_item_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_card_list_item_page;

/* A card's two versions, each now a card. */
typedef struct holder_kept_card_versions {
  holder_card card; /* The card, with the new text. */
  const holder_card* copy_card; /* A new card holding the version that was replaced; null when the
                                   new text is what the card already had. May be NULL. */
} holder_kept_card_versions;

/* The ID a card had, and the one it has in its new project. */
typedef struct holder_moved_card {
  const char*
      old_card_id; /* The card's ID in the project it came from, where it is in the trash. */
  const char* new_card_id; /* The card's ID in the project it moved to. */
} holder_moved_card;

typedef struct holder_moved_card_list {
  const holder_moved_card* items;
  size_t count;
} holder_moved_card_list;

/* A card in its new project, with what came along and what didn't. */
typedef struct holder_cards_moved {
  holder_card card; /* The card, in the project it moved to. */
  holder_moved_card_list
      moved; /* The card and every card below it, parents before their children. */
  holder_string_list
      people_left_behind; /* The IDs of people the cards were linked to, or who are credited on
                             their attached files. They are only known in the project the cards came
                             from, so those links stayed there. */
  int32_t text_links_left_behind; /* How many [[links]] in cards' text no longer find their card,
                                     because it is now in another project than the text, or because
                                     the other project had a card with that title already. The text
                                     is as it was. */
} holder_cards_moved;

/* A tag and how many of a project's live cards carry it. */
typedef struct holder_tag_count {
  const char* tag; /* The tag, normalized: in lower case. */
  int32_t card_count; /* The live cards in the project that carry the tag: at least one, or the tag
                         is not listed. */
} holder_tag_count;

typedef struct holder_tag_count_list {
  const holder_tag_count* items;
  size_t count;
} holder_tag_count_list;

/* One of the link kinds Holder knows, with how it reads from each end of a link. A link's kind is
 * free text; a kind Holder does not know has no labels of its own.
 */
typedef struct holder_link_kind_labels {
  const char* kind; /* The kind, as a link names it. */
  const char* forward_label; /* How the link reads from the card it is from, such as Depends on. */
  const char* reverse_label; /* How the link reads from what it points at, such as Required by. */
} holder_link_kind_labels;

typedef struct holder_link_kind_labels_list {
  const holder_link_kind_labels* items;
  size_t count;
} holder_link_kind_labels_list;

/* What the link is from. */
typedef enum holder_link_source_type {
  HOLDER_LINK_SOURCE_TYPE_CARD = 1,
  HOLDER_LINK_SOURCE_TYPE_AI_MESSAGE = 2,
  HOLDER_LINK_SOURCE_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_link_source_type;

/* What the link points at. */
typedef enum holder_link_target_type {
  HOLDER_LINK_TARGET_TYPE_CARD = 1,
  HOLDER_LINK_TARGET_TYPE_AI_MESSAGE = 2,
  HOLDER_LINK_TARGET_TYPE_AI_THREAD = 3,
  HOLDER_LINK_TARGET_TYPE_RESOURCE = 4,
  HOLDER_LINK_TARGET_TYPE_IDENTITY = 5,
  HOLDER_LINK_TARGET_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_link_target_type;

/* A link from a card, or from an AI message, to something in a project. A link names both of its
 * ends in full: each end's project, type and ID.
 */
typedef struct holder_link {
  const char* source_project_id; /* The project of the card or AI message the link is from. */
  holder_link_source_type source_type; /* What the link is from. */
  const char* source_id; /* The ID of the card or AI message the link is from. */
  const char* target_project_id; /* The project of what the link points at: the source's own
                                    project, or, for a card, another project, which need not be on
                                    this device. A link grants no access to its target. */
  holder_link_target_type target_type; /* What the link points at. */
  const char* target_id; /* The ID of what the link points at. */
  const char* kind; /* What the link means. */
  const char* label; /* A note on the link; null when it has none. May be NULL. */
  int64_t created_at; /* When the link was made. */
} holder_link;

typedef struct holder_link_list {
  const holder_link* items;
  size_t count;
} holder_link_list;

/* A milestone on a card: its dates, which may repeat a role or be none, and what it is. */
typedef struct holder_milestone {
  const char* milestone_id; /* The milestone's ID. */
  const char* project_id; /* The project of the card the milestone is on. */
  const char* card_id; /* The card the milestone is on. */
  holder_milestone_date_list dates; /* The milestone's dates, in the order they were given. */
  const char* kind; /* What kind of milestone it is; null when it has none. May be NULL. */
  const char* description; /* A note on the milestone; null when it has none. May be NULL. */
  int64_t created_at; /* When the milestone was made. */
  int64_t updated_at; /* When the milestone was last changed. */
  holder_milestone_person_list people; /* People in recorded order. Each person and role pair can
                                          appear once. Roles do not imply completion. */
  holder_milestone_resolution resolution; /* The recorded outcome, independent of every date,
                                             including occurred and resolved. */
} holder_milestone;

typedef struct holder_milestone_list {
  const holder_milestone* items;
  size_t count;
} holder_milestone_list;

/* One page of a listing. */
typedef struct holder_milestone_page {
  holder_milestone_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_milestone_page;

/* A milestone on a calendar, with the title of its card. */
typedef struct holder_calendar_milestone {
  const char* milestone_id; /* The milestone's ID. */
  const char* project_id; /* The project of the card the milestone is on. */
  const char* card_id; /* The card the milestone is on. */
  holder_milestone_date_list dates; /* The milestone's dates, in the order they were given. */
  const char* kind; /* What kind of milestone it is; null when it has none. May be NULL. */
  const char* description; /* A note on the milestone; null when it has none. May be NULL. */
  int64_t created_at; /* When the milestone was made. */
  int64_t updated_at; /* When the milestone was last changed. */
  holder_milestone_person_list people; /* People in recorded order. Each person and role pair can
                                          appear once. Roles do not imply completion. */
  holder_milestone_resolution resolution; /* The recorded outcome, independent of every date,
                                             including occurred and resolved. */
  const char* card_title; /* The title of the card the milestone is on. */
} holder_calendar_milestone;

typedef struct holder_calendar_milestone_list {
  const holder_calendar_milestone* items;
  size_t count;
} holder_calendar_milestone_list;

/* What happens in a project over a window of time: its milestones, and the cards made and changed.
 */
typedef struct holder_calendar {
  holder_calendar_milestone_list
      milestones; /* The milestones with a date in the window, as a day in its days or an instant in
                     its instants, each once, by when they were made and then by ID. */
  holder_card_metadata_list created_cards; /* The live cards made in the window, without AI cards
                                              and threads, by when they were made and then by ID. */
  holder_card_metadata_list
      updated_cards; /* The live cards last changed in the window, other than by being made, without
                        AI cards and threads, by when and then by ID. */
} holder_calendar;

/* What importing a local file made or reused. */
typedef struct holder_asset_import {
  const char* resource_id; /* The resource holding the file: a new one, or the one already holding
                              the same bytes. */
  const char* asset_id; /* The asset holding the file's bytes. */
  bool duplicate_reused; /* Whether the project already held the same bytes, so nothing new was
                            stored. */
  bool link_created; /* Whether an attachment link from the card was made; false when it already
                        existed. */
} holder_asset_import;

/* A file an asset's bytes were written to. */
typedef struct holder_asset_file {
  const char* path; /* The local file written. */
  const char* original_filename; /* The file's name when it was imported. */
  const char* media_type; /* The file's media type. */
  int64_t byte_size; /* The file's size in bytes. */
} holder_asset_file;

/* How the copy is stored: as the file is, or encrypted for the project. */
typedef enum holder_asset_placement_encoding {
  HOLDER_ASSET_PLACEMENT_ENCODING_PLAIN = 1,
  HOLDER_ASSET_PLACEMENT_ENCODING_HOLDER_ASSET_V1 = 2,
  HOLDER_ASSET_PLACEMENT_ENCODING_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_asset_placement_encoding;

/* One stored copy of an asset. */
typedef struct holder_asset_placement {
  const char* placement_id; /* The copy's ID. */
  const char* location_id; /* The storage location that holds the copy. */
  holder_asset_placement_encoding
      encoding; /* How the copy is stored: as the file is, or encrypted for the project. */
  int64_t stored_byte_size; /* The size of the stored copy, in bytes. */
  int64_t created_at; /* When the copy was stored. */
} holder_asset_placement;

typedef struct holder_asset_placement_list {
  const holder_asset_placement* items;
  size_t count;
} holder_asset_placement_list;

/* A file that belongs to a resource. */
typedef struct holder_resource_asset {
  const char* asset_id; /* The asset's ID. */
  const char* original_filename; /* The file's name when it was imported. */
  const char* media_type; /* The file's media type, such as application/pdf. */
  int64_t byte_size; /* The file's size, in bytes. */
  const char* plaintext_sha256; /* The SHA-256 of the file's content, in lower-case hex. */
  holder_asset_placement_list placements; /* The stored copies of the file. */
  int64_t created_at; /* When the asset was imported. */
  int64_t updated_at; /* When the asset was last changed. */
} holder_resource_asset;

typedef struct holder_resource_asset_list {
  const holder_resource_asset* items;
  size_t count;
} holder_resource_asset_list;

/* A resource in a project, with its files. */
typedef struct holder_resource {
  const char* resource_id; /* The resource's ID. */
  const char* project_id; /* The project the resource belongs to. */
  const char* type; /* What kind of thing the resource is. */
  const char* label; /* The resource's name. */
  holder_resource_metadata metadata; /* What is known about the resource, by name. */
  holder_resource_asset_list assets; /* The resource's files. */
  int64_t created_at; /* When the resource was made. */
  int64_t updated_at; /* When the resource was last changed. */
} holder_resource;

typedef struct holder_resource_list {
  const holder_resource* items;
  size_t count;
} holder_resource_list;

/* A saved translation of one PDF extraction into the requested language. */
typedef struct holder_translation {
  holder_document_revision source; /* The exact Extraction snapshot in this project. */
  const char* target_language; /* The language tag for the translated text. */
  holder_translation_page_list
      pages; /* One entry per source page, in order, including pages with empty text. */
  holder_translation_provenance
      provenance; /* The recorded generation details for this translation. */
  const char*
      title; /* The translation of the original title identified by source_title. May be NULL. */
  const char* source_title; /* The original title translated by the caller, independently of the
                               page revision. May be NULL. */
  const char* resource_id; /* The ID of the saved translation resource. */
  const char* project_id; /* The project that owns the translation and its source. */
  int64_t created_at; /* When the translation was first saved. */
  const char* current_source_title; /* The attachment's current original title. The translated title
                                       is shown only when its source matches. May be NULL. */
} holder_translation;

/* A saved translation linked to an extraction. */
typedef struct holder_translation_reference {
  const char* resource_id; /* The resource ID to pass to get_translation. */
  const char* label; /* The current label of the saved translation. */
  int64_t created_at; /* When the translation was first saved. */
  bool automatic; /* Whether Holder saved this translation automatically. */
  const bool* source_is_current; /* Whether the pinned extraction matches the current snapshot, if
                                    both are available. May be NULL. */
} holder_translation_reference;

typedef struct holder_translation_reference_list {
  const holder_translation_reference* items;
  size_t count;
} holder_translation_reference_list;

/* Whether an automatic extraction was added or completed. */
typedef struct holder_extraction_save_result {
  bool saved; /* True when a new extraction was saved or deferred pages were completed. */
} holder_extraction_save_result;

/* Pages still awaiting recognition in a saved PDF extraction. */
typedef struct holder_deferred_pdf_ocr {
  const char* revision; /* The pinned extraction revision, absent if there is no pending work. May
                           be NULL. */
  holder_ocr_page_list pages; /* The pages to recognize, in source order. */
} holder_deferred_pdf_ocr;

/* The current pages of a saved extraction and the commit that contains them. */
typedef struct holder_pinned_extraction {
  holder_document_revision source; /* The snapshot to pass to create_translation as the source. */
  holder_extraction_page_list
      pages; /* All pages in source order, including pages with empty text. */
  const char*
      title; /* The current original-language title of the attachment, when known. May be NULL. */
} holder_pinned_extraction;

/* Whether an extraction needs an automatic translation, and the text to translate. */
typedef struct holder_automatic_translation_source {
  const holder_pinned_extraction* pinned; /* The current text to translate, or none when no
                                             automatic translation is needed. May be NULL. */
} holder_automatic_translation_source;

/* The result of saving an automatic translation. */
typedef struct holder_automatic_translation_save {
  const holder_translation* saved; /* The saved translation, or none when the text changed or a
                                      translation already covers it. May be NULL. */
} holder_automatic_translation_save;

/* A saved translation of an attachment's text. */
typedef struct holder_attachment_translation {
  const char* resource_id; /* The ID to pass to get_translation. */
  const char* target_language; /* The language the text was translated into. */
  const char*
      source_language; /* The language the text was translated from, when recorded. May be NULL. */
  const char*
      title; /* The saved translated title, or a legacy text title when available. May be NULL. */
  const char* processor; /* The tool or provider that made the translation. */
  bool automatic; /* Whether Holder saved this translation automatically. */
  const bool* source_is_current; /* Whether it was made from the text in the summary's extraction_id
                                    as that text is now, if known. A translation of another saved
                                    text of the same file is never current. May be NULL. */
} holder_attachment_translation;

typedef struct holder_attachment_translation_list {
  const holder_attachment_translation* items;
  size_t count;
} holder_attachment_translation_list;

/* One file attached to a card, and what Holder has made from it. A resource with several
 * files has a summary for each, in the resource's order.
 */
typedef struct holder_attachment_summary {
  const char* resource_id; /* The attached resource. */
  const char* asset_id; /* The resource's file. */
  const char* file_name; /* The file's name when it was imported. */
  const char* media_type; /* The file's media type, such as application/pdf. */
  const char* title; /* The saved document title when available, with a fallback for older
                        documents. May be NULL. */
  const int32_t* page_count; /* The number of pages in the saved text, or none when there is no text
                                yet. May be NULL. */
  const char* extraction_id; /* The saved text's resource, or none when there is no text yet. May be
                                NULL. */
  holder_attachment_translation_list
      translations; /* Saved translations of the text, newest first. */
} holder_attachment_summary;

typedef struct holder_attachment_summary_list {
  const holder_attachment_summary* items;
  size_t count;
} holder_attachment_summary_list;

/* The accepted title of a document and where it came from. */
typedef struct holder_document_title {
  const char* text; /* The original-language title. */
  const char* method; /* The source, such as pdf_metadata, filename, page_layout, model or user. */
} holder_document_title;

/* A durable project resource containing extracted text and its source. */
typedef struct holder_extraction {
  const char* extraction_id; /* The ID of the saved Extraction resource. */
  const char* project_id; /* The project that owns the extraction. */
  holder_extraction_source source; /* The asset and bytes from which this text was derived. */
  holder_extraction_provenance provenance; /* How this text was produced. */
  holder_extraction_page_list
      pages; /* All pages in source order, including pages with empty text. */
  int64_t created_at; /* When the extraction was saved. */
  const holder_document_title*
      title; /* The title accepted for the source asset, when available. May be NULL. */
} holder_extraction;

typedef struct holder_extraction_list {
  const holder_extraction* items;
  size_t count;
} holder_extraction_list;

/* How the project's files are stored. */
typedef enum holder_project_privacy_mode {
  HOLDER_PROJECT_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_PROJECT_PRIVACY_MODE_PLAIN = 2,
  HOLDER_PROJECT_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_project_privacy_mode;

/* A project on this device. */
typedef struct holder_project {
  const char* project_id; /* The project's ID. */
  const char* name; /* The project's name. */
  const char* root_path; /* The directory that holds the project's repository on this device. */
  const char* git_remote_url; /* The Git remote the project syncs with; null when it has none. May
                                 be NULL. */
  const char*
      git_provider; /* Who hosts the Git remote, such as github; null when unknown. May be NULL. */
  holder_project_privacy_mode privacy_mode; /* How the project's files are stored. */
  const char* project_key_id; /* The ID of an encrypted project's key; null for a plain project. May
                                 be NULL. */
  int64_t created_at; /* When the project was made. */
  int64_t updated_at; /* When the project's settings last changed. */
  bool is_home; /* Whether this is this device's Home: the project that is private to one person.
                   Its name doesn't decide it. A device may have none. */
  bool can_be_shared; /* False for a Home, this device's or one that another device made: every way
                         of sharing it is refused. */
} holder_project;

/* What ensure_home_project did. */
typedef struct holder_home_project {
  const holder_project* project; /* The Home project it made; null when the device already had a
                                    project, which it left alone. May be NULL. */
} holder_home_project;

/* A project in a listing. */
typedef struct holder_project_list_item {
  const char* project_id; /* The project's ID. */
  const char* name; /* The project's name. */
  const char* root_path; /* The directory that holds the project's repository on this device. */
  const char* git_remote_url; /* The Git remote the project syncs with; null when it has none. May
                                 be NULL. */
  const char*
      git_provider; /* Who hosts the Git remote, such as github; null when unknown. May be NULL. */
  holder_project_privacy_mode privacy_mode; /* How the project's files are stored. */
  const char* project_key_id; /* The ID of an encrypted project's key; null for a plain project. May
                                 be NULL. */
  int64_t created_at; /* When the project was made. */
  int64_t updated_at; /* When the project's settings last changed. */
  bool is_home; /* Whether this is this device's Home: the project that is private to one person.
                   Its name doesn't decide it. A device may have none. */
  bool can_be_shared; /* False for a Home, this device's or one that another device made: every way
                         of sharing it is refused. */
  const int32_t* card_count; /* The project's live cards, without AI cards and threads; present when
                                asked for. NULL when absent. */
  const int32_t* root_card_count; /* The project's live root cards, without AI cards and threads;
                                     present when asked for. NULL when absent. */
} holder_project_list_item;

typedef struct holder_project_list_item_list {
  const holder_project_list_item* items;
  size_t count;
} holder_project_list_item_list;

/* How much a project holds and when it last changed, for showing projects in a list. */
typedef struct holder_project_card_activity {
  const char* project_id; /* The project's ID. */
  int32_t card_count; /* The project's live cards, without AI cards and threads. */
  const int64_t*
      last_card_change_at; /* When a card in the project last changed, moving one to the trash
                              included; absent when it has no cards. NULL when absent. */
} holder_project_card_activity;

typedef struct holder_project_card_activity_list {
  const holder_project_card_activity* items;
  size_t count;
} holder_project_card_activity_list;

/* Why its cards aren't here. removed_here: it was taken off this device. never_synced: only the
 * device that made it has its cards, and that device has to sync it first. not_fetched: it is among
 * this device's projects, but its first sync hasn't worked yet. cannot_open: Home lists it, but
 * this device couldn't open it. */
typedef enum holder_missing_project_reason {
  HOLDER_MISSING_PROJECT_REASON_REMOVED_HERE = 1,
  HOLDER_MISSING_PROJECT_REASON_NEVER_SYNCED = 2,
  HOLDER_MISSING_PROJECT_REASON_NOT_FETCHED = 3,
  HOLDER_MISSING_PROJECT_REASON_CANNOT_OPEN = 4,
  HOLDER_MISSING_PROJECT_REASON_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_missing_project_reason;

/* One of the person's projects whose cards aren't on this device. */
typedef struct holder_missing_project {
  const char* project_id; /* The project's ID. */
  const char*
      name; /* The project's name; null when Home's record of it can't be read. May be NULL. */
  holder_missing_project_reason
      reason; /* Why its cards aren't here. removed_here: it was taken off this device.
                 never_synced: only the device that made it has its cards, and that device has to
                 sync it first. not_fetched: it is among this device's projects, but its first sync
                 hasn't worked yet. cannot_open: Home lists it, but this device couldn't open it. */
  bool can_be_opened; /* Whether open_missing_project has what it needs. One that is not_fetched
                         needs a sync instead. */
  const char* error; /* What went wrong, for a not_fetched project when it was last synced; null
                        when nothing did. May be NULL. */
} holder_missing_project;

typedef struct holder_missing_project_list {
  const holder_missing_project* items;
  size_t count;
} holder_missing_project_list;

/* What a project's people chose for it. The choices are part of the project, so everyone who has it
 * shares them. Each is off until somebody turns it on.
 */
typedef struct holder_project_settings {
  bool card_titles_in_git_history; /* Whether Git's own history names cards, files and storage
                                      locations as people do, rather than by ID. A Git server can
                                      read those names, even in an encrypted project. A project that
                                      isn't encrypted always has them. */
} holder_project_settings;

/* Whether an encrypted project's card files are safe to push. */
typedef struct holder_encryption_safety_check {
  bool ok; /* Whether every checked file passed. */
  int32_t checked_files; /* Card files examined. */
  int32_t unsafe_files; /* Card files that failed the safety check. */
  holder_string_list unsafe_paths; /* Project-relative paths of unsafe files. */
  const char* message; /* A short explanation of the result. */
} holder_encryption_safety_check;

/* How the project's files are stored. */
typedef enum holder_project_encryption_check_privacy_mode {
  HOLDER_PROJECT_ENCRYPTION_CHECK_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_PROJECT_ENCRYPTION_CHECK_PRIVACY_MODE_PLAIN = 2,
  HOLDER_PROJECT_ENCRYPTION_CHECK_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_project_encryption_check_privacy_mode;

/* A project's privacy mode and the result of checking its files. */
typedef struct holder_project_encryption_check {
  const char* project_id; /* The project checked. */
  holder_project_encryption_check_privacy_mode
      privacy_mode; /* How the project's files are stored. */
  holder_encryption_safety_check check; /* The safety check's result. */
} holder_project_encryption_check;

/* A hidden branch's top card and its new parent. */
typedef struct holder_hierarchy_repair_move {
  const char* card_id; /* The hidden branch's top card. */
  const char* parent_card_id; /* Its new parent, or null for a project root. May be NULL. */
} holder_hierarchy_repair_move;

typedef struct holder_hierarchy_repair_move_list {
  const holder_hierarchy_repair_move* items;
  size_t count;
} holder_hierarchy_repair_move_list;

/* A plan to make hidden live cards reachable, and whether it was applied. */
typedef struct holder_hierarchy_repair {
  bool applied; /* Whether changes were written. */
  holder_hierarchy_repair_move_list moved; /* The hidden branches whose top cards move. */
  int32_t changed_card_count; /* Cards moved or re-spaced to make room. */
  holder_string_list cycle_card_ids; /* Cards in parent cycles; left for manual repair. */
} holder_hierarchy_repair;

/* The numbers of entities restored from a project's files. */
typedef struct holder_rebuild_result {
  const char* project_id; /* The project rebuilt. */
  int32_t cards; /* Cards restored. */
  int32_t ai_messages; /* AI messages restored. */
  int32_t ai_threads; /* AI threads restored. */
  int32_t links; /* Links restored. */
} holder_rebuild_result;

/* Completion of a full database search-index rebuild. */
typedef struct holder_reindex_result {
  const char* message; /* A short completion message. */
} holder_reindex_result;

/* Restore keeps links to cards, resources and people in the snapshot, and explicit external card
 * links. */
typedef enum holder_recovery_snapshot_link_target_type {
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_CARD = 1,
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_MESSAGE = 2,
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_AI_THREAD = 3,
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_RESOURCE = 4,
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_IDENTITY = 5,
  HOLDER_RECOVERY_SNAPSHOT_LINK_TARGET_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_snapshot_link_target_type;

/* A card's link, as a snapshot holds it. */
typedef struct holder_recovery_snapshot_link {
  holder_recovery_snapshot_link_target_type
      target_type; /* Restore keeps links to cards, resources and people in the snapshot, and
                      explicit external card links. */
  const char* target_id; /* What the link points at, by its ID when the snapshot was read. */
  const char* target_project_id; /* For a card in another project, that project; restore keeps such
                                    a link as it is. NULL when absent. */
  const char* kind; /* What the link means. */
  const char* label; /* The link's label; null when it has none. May be NULL. */
} holder_recovery_snapshot_link;

typedef struct holder_recovery_snapshot_link_list {
  const holder_recovery_snapshot_link* items;
  size_t count;
} holder_recovery_snapshot_link_list;

/* A card's milestone, as a snapshot holds it. */
typedef struct holder_recovery_snapshot_milestone {
  holder_milestone_date_list dates; /* The milestone's dates. */
  const char* kind; /* What the milestone is; null when unset. May be NULL. */
  const char* description; /* More about the milestone; null when unset. May be NULL. */
  holder_milestone_person_list people; /* People with roles on this milestone. Restore remaps them
                                          with the project's other identity references. */
  holder_milestone_resolution resolution; /* The recorded outcome. Milestones from snapshots before
                                             version 4 are outstanding. */
} holder_recovery_snapshot_milestone;

typedef struct holder_recovery_snapshot_milestone_list {
  const holder_recovery_snapshot_milestone* items;
  size_t count;
} holder_recovery_snapshot_milestone_list;

/* How the copy's bytes are stored. */
typedef enum holder_recovery_snapshot_placement_encoding {
  HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_PLAIN = 1,
  HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_HOLDER_ASSET_V1 = 2,
  HOLDER_RECOVERY_SNAPSHOT_PLACEMENT_ENCODING_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_snapshot_placement_encoding;

/* Where a stored copy of an asset's bytes is, so a restored resource can still be read. */
typedef struct holder_recovery_snapshot_placement {
  const char*
      placement_id; /* The placement's ID when the snapshot was read; restore gives it a new one. */
  const char* location_id; /* The storage location holding the copy, one of the snapshot card's
                              locations. */
  const char* object_key; /* The copy's key within its storage location. */
  holder_recovery_snapshot_placement_encoding encoding; /* How the copy's bytes are stored. */
  int64_t stored_byte_size; /* The stored copy's size in bytes. */
  const char* stored_sha256; /* The SHA-256 of the stored copy's bytes, as hex. */
  int64_t created_at; /* When the copy was stored. */
} holder_recovery_snapshot_placement;

typedef struct holder_recovery_snapshot_placement_list {
  const holder_recovery_snapshot_placement* items;
  size_t count;
} holder_recovery_snapshot_placement_list;

/* A file kept for a resource, as a snapshot holds it. */
typedef struct holder_recovery_snapshot_asset {
  const char* asset_id; /* The asset's ID when the snapshot was read; restore gives it a new one. */
  const char* original_filename; /* The file's name when it was imported. */
  const char* media_type; /* The file's media type. */
  int64_t byte_size; /* The file's size in bytes. */
  const char* plaintext_sha256; /* The SHA-256 of the file's bytes, as hex. */
  holder_recovery_snapshot_placement_list placements; /* Where stored copies of the file are. */
  int64_t created_at; /* When the asset was imported. */
  int64_t updated_at; /* When the asset last changed. */
} holder_recovery_snapshot_asset;

typedef struct holder_recovery_snapshot_asset_list {
  const holder_recovery_snapshot_asset* items;
  size_t count;
} holder_recovery_snapshot_asset_list;

/* A resource a card links to, as a snapshot holds it. */
typedef struct holder_recovery_snapshot_resource {
  const char*
      resource_id; /* The resource's ID when the snapshot was read; restore gives it a new one and
                      updates links and holder://resource/ references in content to it. */
  const char* type; /* What kind of thing the resource is. */
  const char* label; /* The resource's label. */
  holder_resource_metadata metadata; /* The resource's metadata. */
  holder_recovery_snapshot_asset_list assets; /* The files kept for the resource. */
  int64_t created_at; /* When the resource was made. */
  int64_t updated_at; /* When the resource last changed. */
} holder_recovery_snapshot_resource;

typedef struct holder_recovery_snapshot_resource_list {
  const holder_recovery_snapshot_resource* items;
  size_t count;
} holder_recovery_snapshot_resource_list;

/* Storage provider kind. */
typedef enum holder_recovery_snapshot_location_provider {
  HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_LOCAL_DIRECTORY = 1,
  HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_S3_COMPATIBLE = 2,
  HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_GOOGLE_DRIVE = 3,
  HOLDER_RECOVERY_SNAPSHOT_LOCATION_PROVIDER_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_snapshot_location_provider;

/* A storage location a card's resources use, as a snapshot holds it: its portable declaration only.
 */
typedef struct holder_recovery_snapshot_location {
  const char*
      location_id; /* The location's ID when the snapshot was read; restore gives it a new one. */
  const char* name; /* Display name. */
  holder_recovery_snapshot_location_provider provider; /* Storage provider kind. */
  holder_location_configuration configuration; /* Portable non-secret provider configuration. */
  int64_t created_at; /* When the declaration was made. */
  int64_t updated_at; /* When the declaration last changed. */
} holder_recovery_snapshot_location;

typedef struct holder_recovery_snapshot_location_list {
  const holder_recovery_snapshot_location* items;
  size_t count;
} holder_recovery_snapshot_location_list;

/* That project's privacy mode. */
typedef enum holder_recovery_snapshot_card_privacy_mode {
  HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_ENCRYPTED_GIT = 1,
  HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_PLAIN = 2,
  HOLDER_RECOVERY_SNAPSHOT_CARD_PRIVACY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_snapshot_card_privacy_mode;

/* A card, as a snapshot holds it. */
typedef struct holder_recovery_snapshot_card {
  const char* card_id; /* The card's ID when the snapshot was read. Restore gives every card a new
                          ID and uses this one only to keep links and the card tree between the
                          cards it restores. */
  const char* project_id; /* The project the card was read from. */
  const char* project_name; /* That project's name. */
  holder_recovery_snapshot_card_privacy_mode privacy_mode; /* That project's privacy mode. */
  const char* title; /* The card's title. */
  const char* content; /* The card's body. */
  holder_string_list tags; /* The tags kept with the card, normalized. Tags written in its content
                              are not listed. */
  const char* card_type; /* What kind of card this is, such as ai or thread; null for a plain card.
                            Snapshots before version 5 hold only plain cards. May be NULL. */
  const holder_card_prompt* prompted; /* What an AI card was asked and how that ended; null for
                                         other cards. May be NULL. */
  const char* parent_card_id; /* The card's parent; null for a root card. Restore keeps a parent it
                                 also restores, and otherwise makes the card a root. May be NULL. */
  double sort_key; /* The card's place among its siblings; lower comes first. */
  int64_t created_at; /* When the card was created. */
  int64_t updated_at; /* When the card was last changed. */
  holder_recovery_snapshot_link_list links; /* The card's outgoing links. */
  holder_recovery_snapshot_milestone_list milestones; /* The card's milestones. */
  holder_recovery_snapshot_resource_list resources; /* The resources the card links to. */
  holder_recovery_snapshot_location_list
      locations; /* The storage locations those resources' assets are placed in. */
  bool written_by_ai; /* Whether the saved title and body are credited to an assistant. */
} holder_recovery_snapshot_card;

typedef struct holder_recovery_snapshot_card_list {
  const holder_recovery_snapshot_card* items;
  size_t count;
} holder_recovery_snapshot_card_list;

/* One page of a project's recovery snapshot. */
typedef struct holder_recovery_snapshot_page {
  holder_recovery_snapshot_card_list cards; /* Card previews in this page, most recently updated
                                               first. A page may contain only people or claims. */
  holder_string_list lines; /* All records in Core's encoding. Store every line, including those
                               without a card preview. */
  const char*
      next_cursor; /* Pass back to read the next page; null on the last page. May be NULL. */
  const char* commit; /* The project's last commit when this page was read. Everything on this page
                         and the ones before it is in its history. Null if something wasn't
                         committed. May be NULL. */
  const char* synced_commit; /* The last commit of the project that its remote had too, when this
                                page was read. Null if it never synced. May be NULL. */
} holder_recovery_snapshot_page;

/* What restoring a backup did. */
typedef struct holder_restored_backup {
  holder_project project; /* Where the backup's cards are. */
  int32_t added_cards; /* How many cards were added. Zero if everything in the backup was here. */
} holder_restored_backup;

/* A password Core made up. */
typedef struct holder_generated_password {
  const char* password; /* Six ordinary words in lower case, with a space between each. Nothing
                           keeps a copy, so show it to the user. */
} holder_generated_password;

/* A portable encrypted project key. */
typedef struct holder_project_recovery_token_export_result {
  const char* project_id; /* The project whose key was exported. */
  const char* key_id; /* The encrypted project's key ID; empty for a plain project. */
  const char* recovery_token; /* A Holder Message (.holder) of type recovery.key. */
} holder_project_recovery_token_export_result;

/* The project whose key was restored. */
typedef struct holder_project_recovery_token_import_result {
  const char* project_id; /* The project whose key was restored. */
} holder_project_recovery_token_import_result;

/* Outcome of the attempted pull. */
typedef enum holder_recovery_token_global_import_result_pull_status {
  HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_NOT_ATTEMPTED = 1,
  HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_SUCCEEDED = 2,
  HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_FAILED = 3,
  HOLDER_RECOVERY_TOKEN_GLOBAL_IMPORT_RESULT_PULL_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_recovery_token_global_import_result_pull_status;

/* The result of restoring a token to this device. */
typedef struct holder_recovery_token_global_import_result {
  const char* project_id; /* The project whose key was restored. */
  bool project_created; /* Whether this device made the project from the token. */
  bool remote_hint_present; /* Whether the token names a Git remote. */
  bool remote_configured; /* Whether that remote was configured. */
  const char* remote_error; /* Why remote configuration failed, or null. May be NULL. */
  holder_recovery_token_global_import_result_pull_status
      pull_status; /* Outcome of the attempted pull. */
  const char* pull_error; /* Why pulling failed, or null. May be NULL. */
} holder_recovery_token_global_import_result;

/* What the message is. */
typedef enum holder_holder_message_summary_type {
  HOLDER_HOLDER_MESSAGE_SUMMARY_TYPE_RECOVERY_KEY = 1,
  HOLDER_HOLDER_MESSAGE_SUMMARY_TYPE_DEVICE_REQUEST = 2,
  HOLDER_HOLDER_MESSAGE_SUMMARY_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_holder_message_summary_type;

/* What a message is, read without acting on it. A recovery key's payload stays sealed: importing it
 * takes its password.
 */
typedef struct holder_holder_message_summary {
  const char* id; /* The message's ID. */
  holder_holder_message_summary_type type; /* What the message is. */
  int64_t created_at; /* When the message was made, as its sender's clock had it. */
  const char* project_id; /* The project the message is about. A recovery key names none: its
                             project stays inside its encryption. NULL when absent. */
  const char* project_name; /* That project's name, as the sender named it; absent for a recovery
                               key. NULL when absent. */
  const char* from_device; /* The device that sent it, as the sender named it. NULL when absent. */
  const holder_device_request*
      device_request; /* For a device request, what the device asks. NULL when absent. */
} holder_holder_message_summary;

/* A message written for sending. */
typedef struct holder_holder_message_file {
  const char* id; /* The message's ID. */
  const char* message; /* The message as its file holds it. */
  const char* file_name; /* A name for its file, ending .holder. */
} holder_holder_message_file;

/* What was found. */
typedef enum holder_device_request_reading_status {
  HOLDER_DEVICE_REQUEST_READING_STATUS_FOUND = 1,
  HOLDER_DEVICE_REQUEST_READING_STATUS_NO_KEY = 2,
  HOLDER_DEVICE_REQUEST_READING_STATUS_AMBIGUOUS = 3,
  HOLDER_DEVICE_REQUEST_READING_STATUS_INCOMPLETE = 4,
  HOLDER_DEVICE_REQUEST_READING_STATUS_INVALID_DETAILS = 5,
  HOLDER_DEVICE_REQUEST_READING_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_device_request_reading_status;

/* What a text holds. */
typedef struct holder_device_request_reading {
  holder_device_request_reading_status status; /* What was found. */
  const holder_device_request* request; /* The request, when status is found. NULL when absent. */
} holder_device_request_reading;

/* A device request written as text, and as the issue that carries it. */
typedef struct holder_device_request_issue_text {
  const char* text; /* The request as plain text, for sending by hand. */
  const char* title; /* The issue's title. */
  const char* body; /* The issue's body: the text, and an ID of its own. */
  const char* label; /* The label that marks the issue as a device request. It proves nothing about
                        who made it. */
} holder_device_request_issue_text;

/* The decision. Only approve means the device may be added. */
typedef enum holder_device_request_verdict_decision {
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_APPROVE = 1,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_UNREADABLE = 2,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_CHANGED = 3,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_EDITED = 4,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_NOT_ALLOWED = 5,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_UNCONFIRMED = 6,
  HOLDER_DEVICE_REQUEST_VERDICT_DECISION_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_device_request_verdict_decision;

/* Whether to add a device. */
typedef struct holder_device_request_verdict {
  holder_device_request_verdict_decision
      decision; /* The decision. Only approve means the device may be added. */
} holder_device_request_verdict;

/* What a collaborator's permission allows. */
typedef struct holder_push_permission {
  bool can_push; /* Whether it lets them push. */
} holder_push_permission;

/* How a device's key is named on the Git host and recognised. */
typedef struct holder_device_key_description {
  const char* title; /* The deploy key's title. It ends with the account's login and ID when there
                        is one: only the repository's admins can set a key's title, so that says
                        whose device it is. */
  const char*
      key_fingerprint; /* The key's fingerprint, SHA256:..., as ssh-keygen and GitHub show it. */
} holder_device_key_description;

/* Whose device a deploy key is for, from its title. */
typedef struct holder_device_key_owner {
  int64_t deploy_key_id; /* The key's ID on the host. */
  const int64_t* account_id; /* The account Holder added it for; null for a key Holder didn't title
                                for one, such as one added by hand. May be NULL. */
  const char*
      login; /* That account's login when the key was added; null with account_id. May be NULL. */
  const char* device_name; /* The device's name; null with account_id, or when its request gave
                              none. May be NULL. */
} holder_device_key_owner;

typedef struct holder_device_key_owner_list {
  const holder_device_key_owner* items;
  size_t count;
} holder_device_key_owner_list;

/* What the file holds. */
typedef enum holder_pull_clash_kind {
  HOLDER_PULL_CLASH_KIND_CARD = 1,
  HOLDER_PULL_CLASH_KIND_RESOURCE = 2,
  HOLDER_PULL_CLASH_KIND_LOCATION = 3,
  HOLDER_PULL_CLASH_KIND_AI_DATA = 4,
  HOLDER_PULL_CLASH_KIND_PROJECT_SETTINGS = 5,
  HOLDER_PULL_CLASH_KIND_UNKNOWN = 6,
  HOLDER_PULL_CLASH_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_pull_clash_kind;

/* Whose version was kept: the other device's, unless one device removed something the other had
 * changed or still used, which stays. */
typedef enum holder_pull_clash_kept {
  HOLDER_PULL_CLASH_KEPT_THIS_DEVICE = 1,
  HOLDER_PULL_CLASH_KEPT_ANOTHER_DEVICE = 2,
  HOLDER_PULL_CLASH_KEPT_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_pull_clash_kept;

/* A change to a project file other than a card that could not be combined with another device's
 * change to it. The version that was not kept is in project history.
 */
typedef struct holder_pull_clash {
  holder_pull_clash_kind kind; /* What the file holds. */
  const char* path; /* The file, relative to the project, as project history names it. */
  const char* label; /* What the file describes, such as a resource's label; null when it has no
                        name. May be NULL. */
  const char* field; /* The part both devices changed, such as "name"; null when it is the whole
                        file. May be NULL. */
  holder_pull_clash_kept
      kept; /* Whose version was kept: the other device's, unless one device removed something the
               other had changed or still used, which stays. */
  const char* dropped_text; /* The text that was not kept, so it can be shown or put back; null when
                               it was not short text. May be NULL. */
} holder_pull_clash;

typedef struct holder_pull_clash_list {
  const holder_pull_clash* items;
  size_t count;
} holder_pull_clash_list;

/* The most recent pull that changed anything, kept until a later pull changes something. This
 * device only; a rebuilt database starts without it.
 */
typedef struct holder_last_pull_changes {
  holder_string_list
      merged_card_ids; /* Cards changed on both devices in different parts (title, place, text,
                          links or milestones), now holding both changes. */
  holder_string_list
      kept_out_of_trash_card_ids; /* Cards moved to Trash on this device while the other device
                                     edited them. They stay out of Trash with that edit and can be
                                     moved to Trash again. */
  holder_string_list restored_from_trash_card_ids; /* Cards edited on this device while the other
                                                      device moved them to Trash. They are back out
                                                      of Trash with this device's edit. */
  holder_string_list conflict_copy_ids; /* New cards holding this device's version of a card whose
                                           changes clashed with the other device's. The original
                                           holds the other device's version. */
  int32_t hidden_cards_repaired; /* Live cards the pull left under a missing or trashed parent, made
                                    reachable again. */
  holder_pull_clash_list clashes; /* Project files other than cards that both devices changed in
                                     ways that could not all be kept. */
  int64_t pulled_at; /* When that pull happened. */
} holder_last_pull_changes;

/* A local card version preserved during a divergent pull. */
typedef struct holder_conflict_copy {
  const char*
      original_card_id; /* The original card's identity, even if the card no longer exists. */
  const holder_card_summary* original; /* The original's current title and Trash status, or null if
                                          it no longer exists. May be NULL. */
  holder_card_summary copy_card; /* The preserved card's current identity and title. */
} holder_conflict_copy;

typedef struct holder_conflict_copy_list {
  const holder_conflict_copy* items;
  size_t count;
} holder_conflict_copy_list;

/* What this device last recorded about a project's sync: its last pull and push, what is waiting to
 * go, and when it will retry.
 */
typedef struct holder_sync_state {
  const char* project_id; /* The project. */
  const int64_t* last_commit_at; /* When the project's repository last had a commit; null when
                                    unknown. May be NULL. */
  const int64_t* last_push_at; /* When the project was last pushed; null when never. May be NULL. */
  const int64_t* last_pull_at; /* When the project was last pulled; null when never. May be NULL. */
  int32_t uncommitted_changes_count; /* Files changed and not yet committed. */
  int32_t unpushed_commits_count; /* Commits not yet on the remote. */
  const char* last_push_status; /* How the last push ended, as a PushStatus; null when never. May be
                                   NULL. */
  const char* last_pull_status; /* How the last pull ended; null when never. May be NULL. */
  const char* last_sync_error; /* The last failure's message; null when the last sync succeeded. May
                                  be NULL. */
  const int64_t* last_sync_error_at; /* When the last failure happened; null when none is recorded.
                                        May be NULL. */
  int32_t retry_count; /* Failed pushes in a row. */
  const int64_t*
      next_retry_at; /* When a push will next be tried; null when none is waiting. May be NULL. */
  int32_t pull_retry_count; /* Failed pulls in a row. */
  const int64_t* next_pull_retry_at; /* When a pull will next be tried; null when none is waiting.
                                        May be NULL. */
  const int64_t*
      updated_at; /* When this state was last recorded; null when nothing has been. May be NULL. */
  const holder_last_pull_changes*
      last_pull_changes; /* What the most recent pull that changed anything did; null when no pull
                            has changed anything here. May be NULL. */
  const holder_conflict_copy_list*
      conflict_copies; /* Live copies with a durable original association, newest first. Omitted
                          when there are none. NULL when absent. */
} holder_sync_state;

/* A highlighted line in a conflict comparison. */
typedef struct holder_conflict_changed_line {
  int32_t line; /* The one-based line number within this card's content. */
} holder_conflict_changed_line;

typedef struct holder_conflict_changed_line_list {
  const holder_conflict_changed_line* items;
  size_t count;
} holder_conflict_changed_line_list;

/* Which device made the latest change to the original. */
typedef enum holder_conflict_comparison_original_edited_on {
  HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_THIS_DEVICE = 1,
  HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_ANOTHER_DEVICE = 2,
  HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_UNKNOWN = 3,
  HOLDER_CONFLICT_COMPARISON_ORIGINAL_EDITED_ON_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_conflict_comparison_original_edited_on;

/* Which device made the latest change to the preserved copy. */
typedef enum holder_conflict_comparison_copy_edited_on {
  HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_THIS_DEVICE = 1,
  HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_ANOTHER_DEVICE = 2,
  HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_UNKNOWN = 3,
  HOLDER_CONFLICT_COMPARISON_COPY_EDITED_ON_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_conflict_comparison_copy_edited_on;

/* The two live cards in a recorded conflict pair, read together for review. */
typedef struct holder_conflict_comparison {
  holder_card original; /* The current state of the original card. */
  holder_card copy_card; /* The current state of the preserved copy. */
  holder_conflict_changed_line_list original_changed_lines; /* One-based lines of the original's
                                                               content that differ from the copy. */
  holder_conflict_changed_line_list
      copy_changed_lines; /* One-based lines of the copy's content that differ from the original. */
  bool truncated; /* Whether the bounded diff could only highlight part of the change. */
  holder_conflict_comparison_original_edited_on
      original_edited_on; /* Which device made the latest change to the original. */
  holder_conflict_comparison_copy_edited_on
      copy_edited_on; /* Which device made the latest change to the preserved copy. */
  const char* review_token; /* An opaque token for both reviewed versions, required when saving a
                               resolution. */
} holder_conflict_comparison;

/* What stays on the preserved copy or is affected if the copy moves to Trash. */
typedef struct holder_conflict_copy_cleanup_review {
  const char* cleanup_token; /* An opaque token for the saved result, preserved copy, and the
                                reviewed cleanup effects. */
  holder_link_list
      copy_links; /* Outgoing links and attachments without an equivalent on the original. */
  holder_milestone_list copy_milestones; /* Milestones without an equivalent kind, description and
                                            dates on the original. */
  holder_link_list backlinks; /* Live links on this device that point to the copy itself. */
  holder_card_summary_list
      children; /* Live children that would move up a level using the normal Trash behavior. */
  const holder_card_summary* promotion_parent; /* Where children of the copy would move, or null for
                                                  the project root. May be NULL. */
  bool placement_differs; /* Whether the parent or position of the copy differs from that of the
                             original. */
  bool preserves_original; /* Whether moving the copy to Trash can leave the original's placement
                              untouched. */
  holder_string_list copy_tags; /* Tags present on the copy and absent from the saved original. */
} holder_conflict_copy_cleanup_review;

/* The durably saved original and a review for optional cleanup. */
typedef struct holder_conflict_resolution_result {
  holder_card card; /* The original after saving. */
  holder_conflict_copy_cleanup_review
      cleanup; /* The copy and effects to review before moving it to Trash. */
} holder_conflict_resolution_result;

/* What a pull changed on this device to bring two devices' versions of the same project together.
 * Each card change is its own commit, so card history can undo it.
 */
typedef struct holder_pull_changes {
  holder_string_list
      merged_card_ids; /* Cards changed on both devices in different parts (title, place, text,
                          links or milestones), now holding both changes. */
  holder_string_list
      kept_out_of_trash_card_ids; /* Cards moved to Trash on this device while the other device
                                     edited them. They stay out of Trash with that edit and can be
                                     moved to Trash again. */
  holder_string_list restored_from_trash_card_ids; /* Cards edited on this device while the other
                                                      device moved them to Trash. They are back out
                                                      of Trash with this device's edit. */
  holder_string_list conflict_copy_ids; /* New cards holding this device's version of a card whose
                                           changes clashed with the other device's. The original
                                           holds the other device's version. */
  int32_t hidden_cards_repaired; /* Live cards the pull left under a missing or trashed parent, made
                                    reachable again. */
  holder_pull_clash_list clashes; /* Project files other than cards that both devices changed in
                                     ways that could not all be kept. */
} holder_pull_changes;

/* How the pull ended. */
typedef enum holder_pull_phase_status {
  HOLDER_PULL_PHASE_STATUS_NOT_ATTEMPTED = 1,
  HOLDER_PULL_PHASE_STATUS_SUCCEEDED = 2,
  HOLDER_PULL_PHASE_STATUS_REMOTE_UNSET = 3,
  HOLDER_PULL_PHASE_STATUS_FAILED = 4,
  HOLDER_PULL_PHASE_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_pull_phase_status;

/* What a pull did. */
typedef struct holder_pull_phase {
  bool attempted; /* Whether a pull was tried. */
  holder_pull_phase_status status; /* How the pull ended. */
  int32_t
      conflicts_resolved; /* Local card versions actually preserved as new cards by this pull. */
  int32_t hidden_cards_repaired; /* Live cards the pull left under a missing or trashed parent, made
                                    reachable again. */
  holder_pull_changes changes; /* What the pull changed to bring the two devices' versions together;
                                  all empty when nothing, or when the pull failed. */
  const char* error_message; /* Why the pull failed; null when it did not. May be NULL. */
} holder_pull_phase;

/* How the push ended. */
typedef enum holder_push_phase_status {
  HOLDER_PUSH_PHASE_STATUS_NOT_ATTEMPTED = 1,
  HOLDER_PUSH_PHASE_STATUS_PUSHED = 2,
  HOLDER_PUSH_PHASE_STATUS_UP_TO_DATE = 3,
  HOLDER_PUSH_PHASE_STATUS_AUTH_FAILED = 4,
  HOLDER_PUSH_PHASE_STATUS_NOT_FOUND = 5,
  HOLDER_PUSH_PHASE_STATUS_NETWORK_ERROR = 6,
  HOLDER_PUSH_PHASE_STATUS_NON_FAST_FORWARD = 7,
  HOLDER_PUSH_PHASE_STATUS_REMOTE_UNSET = 8,
  HOLDER_PUSH_PHASE_STATUS_UNKNOWN_ERROR = 9,
  HOLDER_PUSH_PHASE_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_push_phase_status;

/* What a push did. */
typedef struct holder_push_phase {
  bool attempted; /* Whether a push was tried. */
  holder_push_phase_status status; /* How the push ended. */
  int32_t ahead_count; /* Commits here that the remote does not have. */
  int32_t behind_count; /* Commits on the remote that are not here. */
  const char* local_head_commit; /* The commit this device's branch is at; null when unknown. May be
                                    NULL. */
  const char* error_message; /* Why the push failed; null when it did not. May be NULL. */
} holder_push_phase;

/* Whether every phase tried succeeded. */
typedef enum holder_sync_result_status {
  HOLDER_SYNC_RESULT_STATUS_SUCCEEDED = 1,
  HOLDER_SYNC_RESULT_STATUS_FAILED = 2,
  HOLDER_SYNC_RESULT_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_sync_result_status;

/* What a pull, a push or a sync did, as recorded in the project's sync state. A Git failure is an
 * outcome here, not an error.
 */
typedef struct holder_sync_result {
  const char* project_id; /* The project. */
  holder_sync_result_status status; /* Whether every phase tried succeeded. */
  const char* remote_url; /* The Git remote used; null when the project has none. May be NULL. */
  holder_pull_phase pull; /* The pull; not attempted for a push. */
  holder_push_phase push; /* The push; not attempted for a pull, or after a pull that failed. */
} holder_sync_result;

/* A scheduled sync's pull and push outcomes. Both phases are not attempted when neither is due or
 * the project has no remote. A due push may still run after a failed pull so local changes get
 * another chance.
 */
typedef struct holder_due_sync_result {
  const char* project_id; /* The project. */
  const char* remote_url; /* The configured remote; null when there is none. May be NULL. */
  holder_pull_phase pull; /* The pull, or not attempted when it is not due. */
  holder_push_phase push; /* The push, or not attempted when it is not due. */
} holder_due_sync_result;

/* What clearing a project's Git lock files removed. */
typedef struct holder_cleared_git_locks {
  holder_string_list removed; /* The lock files removed, relative to the repository's Git directory.
                                 Empty when there were none. */
} holder_cleared_git_locks;

/* The SSH key a Git server says it is by. */
typedef struct holder_git_server_key {
  const char* host; /* The server's name or address. */
  int32_t port; /* The port it was reached on. */
  const char* key; /* The key, as OpenSSH writes one: its type and base64. */
  const char* fingerprint; /* The key's fingerprint, SHA256:..., as ssh and Git servers' own pages
                              show it. */
  bool trusted_elsewhere; /* Whether another of the person's devices already trusts this key for the
                             server, as Home has it. */
} holder_git_server_key;

/* What testing the remote found; remote_unset when there was none to test. unknown_server when this
 * device has no key for the SSH server, and server_changed when the server has a different key from
 * the one it knows. */
typedef enum holder_remote_test_result_status {
  HOLDER_REMOTE_TEST_RESULT_STATUS_REACHABLE = 1,
  HOLDER_REMOTE_TEST_RESULT_STATUS_AUTH_FAILED = 2,
  HOLDER_REMOTE_TEST_RESULT_STATUS_NOT_FOUND = 3,
  HOLDER_REMOTE_TEST_RESULT_STATUS_NETWORK_ERROR = 4,
  HOLDER_REMOTE_TEST_RESULT_STATUS_INVALID_REMOTE_URL = 5,
  HOLDER_REMOTE_TEST_RESULT_STATUS_REMOTE_UNSET = 6,
  HOLDER_REMOTE_TEST_RESULT_STATUS_UNKNOWN_ERROR = 7,
  HOLDER_REMOTE_TEST_RESULT_STATUS_UNKNOWN_SERVER = 8,
  HOLDER_REMOTE_TEST_RESULT_STATUS_SERVER_CHANGED = 9,
  HOLDER_REMOTE_TEST_RESULT_STATUS_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_remote_test_result_status;

/* Whether a Git remote can be reached with this device's credentials. */
typedef struct holder_remote_test_result {
  const char* project_id; /* The project. */
  holder_remote_test_result_status
      status; /* What testing the remote found; remote_unset when there was none to test.
                 unknown_server when this device has no key for the SSH server, and server_changed
                 when the server has a different key from the one it knows. */
  const char* remote_url; /* The remote tested; null when there was none. May be NULL. */
  bool remote_has_head; /* Whether the remote has any commits. */
  const char*
      error_message; /* Why the remote could not be reached; null when it could. May be NULL. */
  const holder_git_server_key*
      server; /* The key the server showed, for the person to check, with unknown_server and
                 server_changed; null otherwise. May be NULL. */
} holder_remote_test_result;

/* One matching person, competing people, no match, or different answers among grouped card saves.
 */
typedef enum holder_history_attribution_state {
  HOLDER_HISTORY_ATTRIBUTION_STATE_RESOLVED = 1,
  HOLDER_HISTORY_ATTRIBUTION_STATE_AMBIGUOUS = 2,
  HOLDER_HISTORY_ATTRIBUTION_STATE_UNKNOWN = 3,
  HOLDER_HISTORY_ATTRIBUTION_STATE_MIXED = 4,
  HOLDER_HISTORY_ATTRIBUTION_STATE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_history_attribution_state;

/* The project's current interpretation of a Git author. It confers no access or proof of
 * authorship. */
typedef struct holder_history_attribution {
  holder_history_attribution_state state; /* One matching person, competing people, no match, or
                                             different answers among grouped card saves. */
  const char*
      identity_id; /* The project Identity for a resolved author, otherwise null. May be NULL. */
  const char* display_name; /* The resolved person's current live preferred name, or null if none is
                               selected. May be NULL. */
} holder_history_attribution;

/* The author recorded on a Git commit. */
typedef struct holder_history_author {
  const char* name; /* The author's name. */
  const char* email; /* The author's email address. */
  const char* username; /* A username suggested by a recognised no-reply address, or null. This does
                           not establish account ownership. May be NULL. */
  const holder_history_attribution*
      attribution; /* Explicit project matches for the original name and email at author time.
                      Absent on older servers and when the evidence is unavailable. For mixed
                      autosaves inspect each save's attribution. NULL when absent. */
} holder_history_author;

/* A changed path with any display details found in its historical version. */
typedef struct holder_history_affected_path {
  const char* path; /* The path relative to the project root. */
  const char* title; /* A historical title, when available. NULL when absent. */
  const char* detail; /* A historical detail, when available. NULL when absent. */
} holder_history_affected_path;

typedef struct holder_history_affected_path_list {
  const holder_history_affected_path* items;
  size_t count;
} holder_history_affected_path_list;

/* What kind of object these paths belong to. */
typedef enum holder_history_affected_object_kind {
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_CARD = 1,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_RESOURCE = 2,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_LOCATION = 3,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_AI_DATA = 4,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_PROJECT_SETTINGS = 5,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_UNKNOWN = 6,
  HOLDER_HISTORY_AFFECTED_OBJECT_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_history_affected_object_kind;

/* Paths changed together in one commit, grouped by Holder object kind. */
typedef struct holder_history_affected_object {
  holder_history_affected_object_kind kind; /* What kind of object these paths belong to. */
  holder_string_list paths; /* The changed paths, retained for existing clients. */
  holder_history_affected_path_list items; /* The changed paths with historical display details. */
} holder_history_affected_object;

typedef struct holder_history_affected_object_list {
  const holder_history_affected_object* items;
  size_t count;
} holder_history_affected_object_list;

/* One Git commit affecting a project. */
typedef struct holder_project_activity {
  const char* oid; /* The full commit object ID. */
  holder_string_list parent_oids; /* The commit's parents. */
  holder_history_author author; /* The commit's author. */
  int64_t authored_at; /* When the commit was authored. */
  int64_t committed_at; /* When the commit was committed. */
  const char* message; /* The commit message. Where Git's history has only the ID of a card, file or
                          storage location, this has its name. */
  holder_history_affected_object_list
      affected_objects; /* Changed paths grouped by Holder object kind. */
  bool is_merge; /* Whether the commit has multiple parents. */
} holder_project_activity;

typedef struct holder_project_activity_list {
  const holder_project_activity* items;
  size_t count;
} holder_project_activity_list;

/* One bounded page of project activity, newest first. */
typedef struct holder_project_history_page {
  const char* head_oid; /* The project HEAD captured for this page; null for an empty repository.
                           May be NULL. */
  holder_project_activity_list activities; /* The activities on this page, newest first. */
  const char* next_cursor; /* The cursor for another page; null at the end. May be NULL. */
  bool scan_limited; /* Whether History reached its bounded scan before the end. */
} holder_project_history_page;

/* One exact commit saved for a card. */
typedef struct holder_card_history_save {
  const char* oid; /* The full commit ID. */
  holder_string_list parent_oids; /* The commit's parents. */
  int64_t authored_at; /* When the commit was authored. */
  int64_t committed_at; /* When the commit was committed. */
  const char* message; /* The commit message. Where Git's history has only the ID of a card, file or
                          storage location, this has its name. */
  const holder_history_attribution*
      attribution; /* The entry's recorded author resolved at this save's own authored_at, when
                      evidence is available. NULL when absent. */
} holder_card_history_save;

typedef struct holder_card_history_save_list {
  const holder_card_history_save* items;
  size_t count;
} holder_card_history_save_list;

/* One displayed card change, possibly grouping adjacent autosaves. */
typedef struct holder_card_history_entry {
  const char* first_oid; /* The first commit in the entry. */
  const char* last_oid; /* The last commit in the entry. */
  holder_string_list parent_oids; /* Parents of the first commit. */
  holder_string_list visible_parent_oids; /* Direct parents represented on this page; omitted
                                             connections must not be inferred. */
  holder_history_author author; /* The author's name and email. */
  int64_t started_at; /* When the first commit was authored. */
  int64_t ended_at; /* When the last commit was committed. */
  const char* kind; /* The kind of change shown: attached, detached, attachment_text and
                       attachment_translation are events of the card's attachments. */
  const char* summary; /* A short description of the change. */
  int32_t commit_count; /* The number of commits grouped in this entry. */
  bool is_merge; /* Whether this entry includes a merge commit. */
  holder_card_history_save_list saves; /* Exact saved commits in chronological order. */
  const char* resource_id; /* For an attachment event, the attached resource. NULL when absent. */
  const char* linked_resource_id; /* For a text or translation event, the saved text or translation
                                     to open. NULL when absent. */
  const char* resource_title; /* For an attachment event, the first line of the file's text, else
                                 its file name; for an attachment that no longer exists, its label.
                                 NULL when absent. */
  const char*
      language; /* For a translation event, the language translated into. NULL when absent. */
} holder_card_history_entry;

typedef struct holder_card_history_entry_list {
  const holder_card_history_entry* items;
  size_t count;
} holder_card_history_entry_list;

/* One bounded page of saved card changes, newest first. */
typedef struct holder_card_history_page {
  const char* head_oid; /* The project HEAD captured for this page; null for an empty repository.
                           May be NULL. */
  holder_card_history_entry_list entries; /* The card changes on this page. */
  const char* next_cursor; /* The cursor for another page; null at the end. May be NULL. */
  bool scan_limited; /* Whether History reached its bounded scan before the end. */
} holder_card_history_page;

/* A card's saved state at one commit, including an explicit absent state. */
typedef struct holder_card_history_version {
  bool exists; /* Whether the card existed in this snapshot. */
  const char* oid; /* The full commit ID. */
  const char* title; /* The card's saved title, empty when absent. */
  const char* body; /* The card's saved body, empty when absent. */
} holder_card_history_version;

/* One line in a card comparison. */
typedef struct holder_card_history_diff_line {
  const char* origin; /* Space for unchanged, plus for added, minus for removed. */
  const char* text; /* The line's text. */
  const int64_t* old_line; /* Its old line number; null for an addition. May be NULL. */
  const int64_t* new_line; /* Its new line number; null for a removal. May be NULL. */
} holder_card_history_diff_line;

typedef struct holder_card_history_diff_line_list {
  const holder_card_history_diff_line* items;
  size_t count;
} holder_card_history_diff_line_list;

/* A bounded line comparison of two saved card states. */
typedef struct holder_card_history_comparison {
  holder_card_history_version before; /* The earlier state. */
  holder_card_history_version after; /* The later state. */
  const char* summary; /* A short description of the difference. */
  holder_string_list added_tags; /* The tags Holder keeps for the card, outside its text, that it
                                    gained. Tags written in the text show in the lines. */
  holder_string_list
      removed_tags; /* The tags Holder keeps for the card, outside its text, that it lost. */
  holder_card_history_diff_line_list lines; /* The comparison's lines. */
  bool truncated; /* Whether the line comparison was cut short. */
} holder_card_history_comparison;

/* A card's state at a selected revision. */
typedef struct holder_card_history_snapshot {
  const char* card_id; /* The card being inspected. */
  holder_card_history_version snapshot; /* The state at the selected commit. */
} holder_card_history_snapshot;

/* A card restored from a saved state by creating a new commit. */
typedef struct holder_card_history_restore_result {
  const char* card_id; /* The restored card. */
  const char* restored_from_oid; /* The full commit ID of the selected historical snapshot. */
  const char* result_oid; /* The full commit ID created by restoring it. */
  const char* title; /* The card's title after restoration. */
  int64_t updated_at; /* When the restored card was updated. */
  const int64_t* deleted_at; /* When the restored card is in Trash; null when live. May be NULL. */
} holder_card_history_restore_result;

/* A commit that created, removed or changed resource metadata against its first parent. */
typedef struct holder_resource_history_revision {
  const char* oid; /* The full commit ID. */
  holder_history_author author; /* The recorded author. */
  int64_t committed_at; /* When the revision was committed. */
  const char* message; /* The commit message. Where Git's history has only the ID of a card, file or
                          storage location, this has its name. */
  const int64_t* authored_at; /* Git author time used for attribution. Older servers return
                                 committed_at only. NULL when absent. */
} holder_resource_history_revision;

typedef struct holder_resource_history_revision_list {
  const holder_resource_history_revision* items;
  size_t count;
} holder_resource_history_revision_list;

/* A page of resource metadata revisions, newest first. */
typedef struct holder_resource_history_page {
  const char* head_oid; /* The project HEAD captured for this page. May be NULL. */
  holder_resource_history_revision_list
      revisions; /* Revisions changing the resource's type, label or metadata, including creation
                    and deletion. */
  const char* next_cursor; /* A cursor for another page. A page may be empty while more history
                              remains. May be NULL. */
  bool scan_limited; /* Whether the Git walk reached its scan limit. */
} holder_resource_history_page;

/* A resource's saved descriptive metadata. */
typedef struct holder_resource_history_metadata {
  const char* type; /* The kind of resource at the selected commit. */
  const char* label; /* The saved name of the resource. */
  holder_resource_metadata metadata; /* Names and their ordered values at the selected commit. */
} holder_resource_history_metadata;

/* A resource's descriptive metadata at one saved revision. */
typedef struct holder_resource_history_snapshot {
  const char* resource_id; /* The resource being inspected. */
  const char* oid; /* The full commit ID. */
  const holder_resource_history_metadata*
      snapshot; /* The saved type, label and metadata, or null if the resource did not exist at the
                   commit. May be NULL. */
} holder_resource_history_snapshot;

/* A new commit restoring an existing resource's saved descriptive metadata. */
typedef struct holder_resource_history_restore_result {
  const char* resource_id; /* The resource whose metadata was restored. */
  const char* restored_from_oid; /* The full commit ID of the selected metadata snapshot. */
  const char* result_oid; /* The full commit ID created by restoring it. */
} holder_resource_history_restore_result;

/* The owner's private choice in this project. It grants no access and proves no authorship. */
typedef struct holder_my_identity {
  const char* project_id; /* The project in which the person was chosen. */
  const char* identity_id; /* The saved person, even before their record arrives on this device.
                              Null means no choice. May be NULL. */
  bool available; /* True when the chosen person is present here and can be cited in a claim. */
} holder_my_identity;

/* The selected or previewed policy. Automatic follows the host account then Git settings. */
typedef enum holder_my_commit_author_mode {
  HOLDER_MY_COMMIT_AUTHOR_MODE_AUTOMATIC = 1,
  HOLDER_MY_COMMIT_AUTHOR_MODE_ANONYMOUS = 2,
  HOLDER_MY_COMMIT_AUTHOR_MODE_GIT = 3,
  HOLDER_MY_COMMIT_AUTHOR_MODE_GITHUB = 4,
  HOLDER_MY_COMMIT_AUTHOR_MODE_CUSTOM = 5,
  HOLDER_MY_COMMIT_AUTHOR_MODE_PSEUDONYM = 6,
  HOLDER_MY_COMMIT_AUTHOR_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_my_commit_author_mode;

/* Why this pair was selected. Unavailable and invalid use Holder's anonymous fallback. */
typedef enum holder_my_commit_author_source {
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_HOST = 1,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_GIT = 2,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_GITHUB = 3,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_CUSTOM = 4,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_PSEUDONYM = 5,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_ANONYMOUS = 6,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_UNAVAILABLE = 7,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_INVALID = 8,
  HOLDER_MY_COMMIT_AUTHOR_SOURCE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_my_commit_author_source;

/* The Git author and committer for the next Holder save on this device, or a preview. */
typedef struct holder_my_commit_author {
  const char* project_id; /* The project whose local Git checkout supplied the settings. */
  const char* revision; /* Current private preference revision. Null until the first choice, even
                           for previews. May be NULL. */
  holder_my_commit_author_mode mode; /* The selected or previewed policy. Automatic follows the host
                                        account then Git settings. */
  holder_my_commit_author_source source; /* Why this pair was selected. Unavailable and invalid use
                                            Holder's anonymous fallback. */
  const char* name; /* Name visible to everyone with Git history, even for encrypted projects. */
  const char*
      email; /* Address visible alongside the name. A no-reply address can identify an account. */
} holder_my_commit_author;

/* A person a project refers to, whether or not they use Holder. */
typedef struct holder_identity {
  const char* project_id; /* The project that owns this Identity and scopes its references. */
  const char* identity_id; /* The person's ID, unchanged by a change of name, address or account. */
  int64_t created_at; /* When the project created this record. */
  const char* preferred_name_claim_id; /* The chosen known_as claim for this person, or null if none
                                          is chosen. Other names are aliases. May be NULL. */
} holder_identity;

typedef struct holder_identity_list {
  const holder_identity* items;
  size_t count;
} holder_identity_list;

/* One page of a listing. */
typedef struct holder_identity_page {
  holder_identity_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_identity_page;

/* The best matching live name or alias, with its original spelling. */
typedef struct holder_identity_name_match {
  const char* claim_id; /* Open this claim to see the evidence for the name. */
  const char* name; /* The spelling as recorded. */
  bool preferred; /* Whether this is the selected name claim. */
  bool spelling_variant; /* True if matching required ignoring Latin accents or treating straight
                            and curly apostrophes alike. */
} holder_identity_name_match;

/* One matching live card explicitly linked to this person. */
typedef struct holder_identity_card_match {
  const char* card_id; /* Open this card in the searched project. */
  const char* title; /* The card title. */
  const char*
      excerpt; /* Matching text from the title, body or tags, with matches in square brackets. */
  holder_string_list roles; /* Up to three recorded link kinds, in lexical order. A mention alone
                               says nothing about expertise. */
  int64_t role_count; /* How many roles the person has on this card, including any omitted above. */
  bool phrase_match; /* True for a phrase match. False when all the words occur on this card in any
                        order. */
} holder_identity_card_match;

typedef struct holder_identity_card_match_list {
  const holder_identity_card_match* items;
  size_t count;
} holder_identity_card_match_list;

/* One person and the reasons they matched, even when someone else shares their name. */
typedef struct holder_identity_search_hit {
  const char* identity_id; /* Use this ID for the person and their backlinks. */
  const char*
      preferred_name; /* The selected live spelling, or null if none is available. May be NULL. */
  const holder_identity_name_match*
      matched_name; /* The highest-ranked matching name, breaking ties by folded spelling then claim
                       ID, or null for a card-only match. May be NULL. */
  holder_identity_card_match_list
      cards; /* Up to three matching cards by relevance, breaking ties by card ID. */
  int64_t matching_card_count; /* The total number of distinct live cards matching this query for
                                  this person. */
} holder_identity_search_hit;

typedef struct holder_identity_search_hit_list {
  const holder_identity_search_hit* items;
  size_t count;
} holder_identity_search_hit_list;

/* One page of a listing. */
typedef struct holder_identity_search_hit_page {
  holder_identity_search_hit_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_identity_search_hit_page;

/* One live card link, including the recorded reason for showing the card. */
typedef struct holder_briefing_card {
  const char* card_id; /* Open this card in the briefing's project. */
  const char* title; /* The card title. */
  const char* role; /* The link kind as recorded, such as mentions or authored_by. */
  int64_t updated_at; /* When the card changed. This says nothing about when the people met. */
} holder_briefing_card;

typedef struct holder_briefing_card_list {
  const holder_briefing_card* items;
  size_t count;
} holder_briefing_card_list;

/* One unwithdrawn assertion about a person and a Resource, including correspondence. */
typedef struct holder_briefing_resource {
  const char* resource_id; /* Open this Resource in the briefing's project. */
  const char* label; /* The Resource label. */
  const char* claim_id; /* Open this claim to check its source, attribution and validity. */
  const char* role; /* The recorded relationship property, such as sender or recipient. */
  int64_t updated_at; /* When the Resource changed. Delivery and reading status are unknown. */
} holder_briefing_resource;

typedef struct holder_briefing_resource_list {
  const holder_briefing_resource* items;
  size_t count;
} holder_briefing_resource_list;

/* Evidence about a person, with independent limits for each section. */
typedef struct holder_identity_briefing {
  const char* project_id; /* The project in which every source ID must be opened. */
  const char* identity_id; /* The person the briefing concerns. */
  const char* viewer_id; /* The explicitly requested other person, or null for any counterpart. May
                            be NULL. */
  holder_briefing_card_list
      recent_cards; /* Live links by card update descending, then card ID and link kind. */
  holder_briefing_resource_list recent_resources; /* Resource claims by Resource update descending,
                                                     then Resource ID and claim ID. */
  holder_milestone_list
      recorded_days; /* Meetings with an occurred day, latest matching day first. */
  holder_milestone_list
      recorded_instants; /* Meetings with an occurred instant, latest matching instant first. */
  holder_milestone_list unconfirmed_days; /* Outstanding meetings with a start day before the as_of
                                             day, latest matching day first. */
  holder_milestone_list unconfirmed_instants; /* Outstanding meetings with a start instant before
                                                 as_of, latest matching instant first. */
  holder_milestone_list
      upcoming_days; /* Outstanding meetings with a start day, earliest matching day first. */
  holder_milestone_list upcoming_instants; /* Outstanding meetings with a start instant, earliest
                                              matching instant first. */
  holder_milestone_list responsible; /* Open work this person owes, newest creation first. The
                                        viewer, if supplied, is promised_to. */
  holder_milestone_list promised_to; /* Open work promised to this person, newest creation first.
                                        The viewer, if supplied, is responsible. */
  holder_string_list more; /* Names of sections with omitted results. Increase limit or use the
                              underlying reads to explore further. */
} holder_identity_briefing;

/* One assertion. Independent assertions keep distinct IDs even when their contents agree. */
typedef struct holder_claim {
  const char*
      project_id; /* The owning project. All Holder references in this record are local to it. */
  const char* claim_id; /* The stable ID used to cite, correct or challenge this assertion. */
  holder_claim_reference subject; /* Who or what the assertion concerns. */
  const char* property; /* What is asserted, such as known_as, email, account, worked_with or
                           attributed_to. */
  holder_claim_value value; /* The asserted value or the other end of a relationship. */
  const holder_claim_validity* validity; /* When this applied in the world, or null if neither
                                            boundary is known. May be NULL. */
  int64_t recorded_at; /* When Holder recorded the assertion. */
  const char* asserted_by; /* Who made the assertion, if known. Project history records who saved
                              it. May be NULL. */
  const holder_claim_reference* source; /* The cited evidence, such as a card or a particular
                                           edition of a work, if known. May be NULL. */
  const char* corrects; /* The earlier claim this one corrects, if any. Both remain independently
                           addressable. May be NULL. */
  bool withdrawn; /* Whether this assertion has been withdrawn. Its original content remains
                     available for citation. */
} holder_claim;

typedef struct holder_claim_list {
  const holder_claim* items;
  size_t count;
} holder_claim_list;

/* One page of a listing. */
typedef struct holder_claim_page {
  holder_claim_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_claim_page;

/* The original Git author on one commit reachable from this project's HEAD. */
typedef struct holder_git_author_observation {
  const char* oid; /* Full commit ID for checking the evidence. */
  const char* name; /* Name from the author field, preserving the recorded spelling. */
  const char* email; /* Address from the author field. A no-reply address does not establish a
                        service login. */
  int64_t
      authored_at; /* Author time in Unix seconds. Use this time when resolving this observation. */
} holder_git_author_observation;

typedef struct holder_git_author_observation_list {
  const holder_git_author_observation* items;
  size_t count;
} holder_git_author_observation_list;

/* One page of a listing. */
typedef struct holder_git_author_observation_page {
  holder_git_author_observation_list items; /* The page's items. */
  const char* next_cursor; /* Pass back to get the next page; null on the last page. May be NULL. */
} holder_git_author_observation_page;

/* One exact Git author pair in a contributor's share of this page. */
typedef struct holder_git_contributor_author {
  const char* name; /* Recorded Git name. */
  const char* email; /* Recorded Git address. */
  int64_t commit_count; /* Commits attributed to this group under this pair on this page. */
  const char* example_oid; /* First commit seen for the pair in this group, in Git walk order. */
  int64_t
      example_authored_at; /* Use this author time with resolve_git_author to check the example. */
} holder_git_contributor_author;

typedef struct holder_git_contributor_author_list {
  const holder_git_contributor_author* items;
  size_t count;
} holder_git_contributor_author_list;

/* Fallback and invalid authors are never assigned to people. Ambiguous means competing claims. */
typedef enum holder_git_contributor_state {
  HOLDER_GIT_CONTRIBUTOR_STATE_RESOLVED = 1,
  HOLDER_GIT_CONTRIBUTOR_STATE_AMBIGUOUS = 2,
  HOLDER_GIT_CONTRIBUTOR_STATE_UNKNOWN = 3,
  HOLDER_GIT_CONTRIBUTOR_STATE_FALLBACK = 4,
  HOLDER_GIT_CONTRIBUTOR_STATE_INVALID = 5,
  HOLDER_GIT_CONTRIBUTOR_STATE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_git_contributor_state;

/* One project person or one unresolved pair with a particular attribution state. */
typedef struct holder_git_contributor {
  holder_git_contributor_state state; /* Fallback and invalid authors are never assigned to people.
                                         Ambiguous means competing claims. */
  const char* identity_id; /* The project person for a resolved group. All other groups have no
                              person. May be NULL. */
  const char* display_name; /* Current preferred name, if available. Names are never grouping keys.
                               May be NULL. */
  int64_t commit_count; /* Number of commits in this group on this page, including merges. */
  int64_t first_authored_at; /* Earliest author time in this group on this page. */
  int64_t last_authored_at; /* Latest author time in this group on this page. */
  holder_git_contributor_author_list
      authors; /* Exact author pairs in order of first appearance in this group. */
} holder_git_contributor;

typedef struct holder_git_contributor_list {
  const holder_git_contributor* items;
  size_t count;
} holder_git_contributor_list;

/* A bounded portion of the contributor directory, grouped after resolving individual commits. */
typedef struct holder_git_contributor_page {
  const char* head_oid; /* Project HEAD for this walk, null for an empty repository. May be NULL. */
  holder_git_contributor_list
      items; /* Groups in order of first appearance. A group may continue on another page. */
  const char* next_cursor; /* Resume at the same HEAD. Restart from the first page if the project
                              changed. May be NULL. */
} holder_git_contributor_page;

/* The project records changed in the single review commit. */
typedef struct holder_git_author_review_result {
  holder_claim_list
      changes; /* Withdrawn original, new preferred name and new associations, as applicable. */
} holder_git_author_review_result;

/* Resolved only for exactly one distinct Identity with applicable claims. */
typedef enum holder_git_author_resolution_state {
  HOLDER_GIT_AUTHOR_RESOLUTION_STATE_RESOLVED = 1,
  HOLDER_GIT_AUTHOR_RESOLUTION_STATE_AMBIGUOUS = 2,
  HOLDER_GIT_AUTHOR_RESOLUTION_STATE_UNKNOWN = 3,
  HOLDER_GIT_AUTHOR_RESOLUTION_STATE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_git_author_resolution_state;

/* Why this author was resolved or left unresolved. */
typedef enum holder_git_author_resolution_reason {
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_EXACT_AUTHOR = 1,
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_COMPETING_IDENTITIES = 2,
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_NO_MATCHING_CLAIM = 3,
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_HOLDER_FALLBACK = 4,
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_INVALID_AUTHOR = 5,
  HOLDER_GIT_AUTHOR_RESOLUTION_REASON_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_git_author_resolution_reason;

/* Which project person, if any, the evidence identifies at the given author time. */
typedef struct holder_git_author_resolution {
  holder_git_author_resolution_state
      state; /* Resolved only for exactly one distinct Identity with applicable claims. */
  const char*
      identity_id; /* That Identity's ID, or null for ambiguous and unknown authors. May be NULL. */
  holder_git_author_resolution_reason reason; /* Why this author was resolved or left unresolved. */
  holder_string_list claim_ids; /* All applicable claims in ID order. Open each with get_claim to
                                   inspect its subject, source and dates. */
} holder_git_author_resolution;

/* Only a confirmed pair connects records. Active confirmations and declines together mean disputed.
 */
typedef enum holder_identity_match_state {
  HOLDER_IDENTITY_MATCH_STATE_PROPOSED = 1,
  HOLDER_IDENTITY_MATCH_STATE_CONFIRMED = 2,
  HOLDER_IDENTITY_MATCH_STATE_DECLINED = 3,
  HOLDER_IDENTITY_MATCH_STATE_DISPUTED = 4,
  HOLDER_IDENTITY_MATCH_STATE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_identity_match_state;

/* Live evidence for one unordered pair. Open each claim ID with get_claim. */
typedef struct holder_identity_match {
  const char* first_id; /* The smaller Identity ID in lexical order. */
  const char* second_id; /* The other Identity ID. */
  holder_identity_match_state state; /* Only a confirmed pair connects records. Active confirmations
                                        and declines together mean disputed. */
  holder_string_list
      proposal_ids; /* Unwithdrawn same_person_as claims in either direction, by ID. */
  holder_string_list confirmation_ids; /* Live confirmations of those proposals, by ID. Each
                                          decision's subject identifies its proposal. */
  holder_string_list decline_ids; /* Live declines of those proposals, by ID. */
} holder_identity_match;

typedef struct holder_identity_match_list {
  const holder_identity_match* items;
  size_t count;
} holder_identity_match_list;

/* The records connected by confirmed matches in one project snapshot. */
typedef struct holder_identity_group {
  const char* project_id; /* The project that owns all the records and evidence. */
  const char* identity_id; /* The starting record. */
  holder_string_list identity_ids; /* The starting record and everyone reachable through confirmed
                                      pairs, once each in ID order. */
  holder_identity_match_list matches; /* All pairs touching these records, including unresolved
                                         proposals, ordered by first and second ID. */
} holder_identity_group;

/* The kind of item. */
typedef enum holder_trash_item_type {
  HOLDER_TRASH_ITEM_TYPE_CARD = 1,
  HOLDER_TRASH_ITEM_TYPE_AI_MESSAGE = 2,
  HOLDER_TRASH_ITEM_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_trash_item_type;

/* A trashed card or AI message. */
typedef struct holder_trash_item {
  holder_trash_item_type type; /* The kind of item. */
  const char* project_id; /* The project that owns the item. */
  const char* card_id; /* The card ID, present for a card. May be NULL. */
  const char* message_id; /* The message ID, present for an AI message. May be NULL. */
  const char* thread_id; /* The AI thread containing a message. May be NULL. */
  const char* title; /* The card title, if this is a card. May be NULL. */
  const char* role; /* The AI message role, if this is a message. May be NULL. */
  int64_t deleted_at; /* When the item entered Trash. */
  const int64_t* created_at; /* When the AI message was created. May be NULL. */
  const char* rel_path; /* The card's relative file path. May be NULL. */
} holder_trash_item;

typedef struct holder_trash_item_list {
  const holder_trash_item* items;
  size_t count;
} holder_trash_item_list;

/* The project whose Trash was emptied. */
typedef struct holder_trash_empty_result {
  const char* project_id; /* The requested project, including when it had no trashed items. */
} holder_trash_empty_result;

/* The ID of a permanently removed item. */
typedef struct holder_trash_delete_result {
  const char* card_id; /* The removed card's ID, or null for a message. May be NULL. */
  const char* message_id; /* The removed AI message's ID, or null for a card. May be NULL. */
} holder_trash_delete_result;

/* A card matching a full-text query. */
typedef struct holder_search_card {
  const char* card_id; /* The matching card's ID. */
  const char* title; /* The card's current title. */
  int64_t updated_at; /* When the card was last updated. */
  int64_t created_at; /* When the card was created. */
  const char* snippet; /* A highlighted excerpt from the match. */
  double rank; /* The FTS relevance score; lower scores rank first. */
  const char* card_type; /* What kind of card this is, as on the card: null for a plain card. May be
                            NULL. */
} holder_search_card;

typedef struct holder_search_card_list {
  const holder_search_card* items;
  size_t count;
} holder_search_card_list;

/* An AI message matching a full-text query. */
typedef struct holder_search_message {
  const char* message_id; /* The matching message's ID. */
  int64_t created_at; /* When the message was created. */
  const char* snippet; /* A highlighted excerpt from the match. */
  double rank; /* The FTS relevance score; lower scores rank first. */
} holder_search_message;

typedef struct holder_search_message_list {
  const holder_search_message* items;
  size_t count;
} holder_search_message_list;

/* A resource matching a full-text query. */
typedef struct holder_search_resource {
  const char* resource_id; /* The matching resource's ID. */
  const char* label; /* The resource's current label. */
  const char* snippet; /* A highlighted excerpt from the match. */
  double rank; /* The FTS relevance score. Lower scores rank first. */
} holder_search_resource;

typedef struct holder_search_resource_list {
  const holder_search_resource* items;
  size_t count;
} holder_search_resource_list;

/* The location of a match in an attached PDF. */
typedef struct holder_search_pdf_page {
  const char* asset_id; /* The attached PDF's asset ID. */
  const char* filename; /* The original filename of the PDF. */
  int32_t page_number; /* The one-based page position in the PDF. */
} holder_search_pdf_page;

/* A matched range in plain UTF-8 text. */
typedef struct holder_search_text_range {
  int32_t start_byte; /* The inclusive byte offset of the match. */
  int32_t end_byte; /* The exclusive byte offset of the match. */
} holder_search_text_range;

typedef struct holder_search_text_range_list {
  const holder_search_text_range* items;
  size_t count;
} holder_search_text_range_list;

/* A page matching either saved extracted text or a saved translation. */
typedef struct holder_search_pdf_match {
  const char* resource_id; /* The resource carrying the PDF attachment. */
  const char* label; /* The resource's current label. */
  const char* snippet; /* A plain-text excerpt from the page. */
  double rank; /* The FTS relevance score. Lower scores rank first. */
  holder_search_pdf_page pdf_page; /* The attachment and page of the match. */
  const char* extraction_id; /* The saved extraction that matched or served as the source for the
                                translation. */
  const char* page_text_sha256; /* The SHA-256 of the exact matched page text encoded as UTF-8, in
                                   lower-case hex. */
  const char* translation_id; /* The saved translation that matched, if the query matched translated
                                 text. May be NULL. */
  const char* attachment_sha256; /* The plaintext hash of the PDF attachment at the time of the
                                    match. May be NULL. */
  holder_search_text_range_list
      snippet_ranges; /* The matched ranges in the excerpt, in order without overlaps. */
  holder_search_text_range_list
      page_match_ranges; /* The matched ranges in the full page identified by page_text_sha256, in
                            order without overlaps. */
} holder_search_pdf_match;

typedef struct holder_search_pdf_match_list {
  const holder_search_pdf_match* items;
  size_t count;
} holder_search_pdf_match_list;

/* How often one term occurs across the counted cards. */
typedef struct holder_term_statistic {
  const char* term; /* The term asked for. */
  int64_t cards; /* How many counted cards contain it, 0 when none do. */
  int64_t occurrences; /* How many times it occurs in them altogether. */
} holder_term_statistic;

typedef struct holder_term_statistic_list {
  const holder_term_statistic* items;
  size_t count;
} holder_term_statistic_list;

/* Word and number counts across a project's live cards, by their stems scheme forms. */
typedef struct holder_term_statistics {
  const char* language; /* The primary subtag the cards were tokenised with, or null for none. May
                           be NULL. */
  const char* segmenter; /* What divided the text, as tokenize reports it. */
  const char* stemmer; /* The stemmer used, as tokenize reports it, or null when there was none. May
                          be NULL. */
  int32_t version; /* Holder's version of its schemes, as tokenize reports it. */
  const char* unicode_version; /* The Unicode version core's character data follows. */
  int64_t live_cards; /* How many live cards the project has. */
  int64_t counted_cards; /* How many of them the totals describe. Every total covers exactly these
                            cards. */
  int64_t distinct_terms; /* How many different terms the counted cards hold. */
  int64_t occurrences; /* How many terms the counted cards hold altogether. */
  bool complete; /* Whether every live card was counted as it stands. False when counting ran out of
                    time or a card changed meanwhile: ask again to count the rest, and until then a
                    zero may only mean not counted yet. While cards that have left, such as trashed
                    ones, are still being removed, every count is zero: the counted cards are always
                    live ones. */
  holder_term_statistic_list terms; /* Each term asked for, in the same order. */
} holder_term_statistics;

/* One phrase that says what a card is about. */
typedef struct holder_card_keyphrase {
  const char* text; /* The phrase as written most often, its words joined by single spaces: what to
                       show people, never a stem. */
  const char* key; /* The phrase's words as tokenize's stems scheme normalises them, joined by
                      single spaces. */
  double score; /* How well the phrase describes the card, above 0 and below 1, higher being better.
                   Comparable within one result, not across cards. */
  holder_span_list title; /* Where the phrase occurs in the card's title, in order. */
  holder_span_list body; /* Where the phrase occurs in the card's body, in order. */
} holder_card_keyphrase;

typedef struct holder_card_keyphrase_list {
  const holder_card_keyphrase* items;
  size_t count;
} holder_card_keyphrase_list;

/* The best phrases of one card, best first. */
typedef struct holder_card_keyphrases {
  const char* language; /* The primary subtag the card and the project's cards were tokenised with,
                           or null for none. May be NULL. */
  const char* stemmer; /* The code that chose the stemmer keys use, as tokenize's stems scheme
                          reports it. May be NULL. */
  const char* stopwords; /* The stopword list phrases may not begin or end with, as tokenize's stems
                            scheme reports it. May be NULL. */
  const char* segmenter; /* What divided the text, as segment reports it. */
  int32_t version; /* Holder's version of keyphrase extraction, as extract_keyphrases reports it. */
  int32_t
      text_version; /* The version of the stems scheme keys come from, as tokenize reports it. */
  const char* unicode_version; /* The Unicode version core's character data follows. */
  int64_t live_cards; /* How many live cards the project has, as term statistics report it. */
  int64_t counted_cards; /* How many of them rarity was measured across, as term statistics report
                            it. */
  bool complete; /* Whether every live card was counted, as term statistics report it. When false,
                    ask again for rarity across more of the project. */
  holder_card_keyphrase_list keyphrases; /* The phrases, best first; equal scores in text order. */
} holder_card_keyphrases;

/* Another live card in the project that shares telling words with the card. */
typedef struct holder_similar_card {
  holder_card_summary card; /* The similar card. */
  double score; /* How similar the two cards' words are, above 0 and at most 1: the cosine of their
                   word counts, rarer words weighing more. The same whichever of the two is asked
                   about. */
  holder_string_list shared; /* Up to five words the two share, as the card asked about writes them,
                                those that counted most first. Never only stopwords. */
} holder_similar_card;

typedef struct holder_similar_card_list {
  const holder_similar_card* items;
  size_t count;
} holder_similar_card_list;

/* Cards similar to one card, best first. */
typedef struct holder_similar_cards {
  const char* language; /* The primary subtag the cards were tokenised with, or null for none. May
                           be NULL. */
  int32_t version; /* Holder's version of finding similar cards. Raised when the same cards may give
                      another answer. */
  int64_t live_cards; /* How many live cards the project has, as term statistics report it. */
  int64_t counted_cards; /* How many of them could be found, and rarity was measured across, as term
                            statistics report it. */
  bool complete; /* Whether every live card was counted and nothing stopped the comparison early.
                    When false, ask again. It doesn't promise that no closer card exists. */
  holder_similar_card_list
      cards; /* The similar cards, highest score first; equal scores by card ID. */
} holder_similar_cards;

/* How it was found: vocabulary, by matching the card's words against the project's tags; similar,
 * only because similar cards carry it. */
typedef enum holder_suggested_tag_found_by {
  HOLDER_SUGGESTED_TAG_FOUND_BY_VOCABULARY = 1,
  HOLDER_SUGGESTED_TAG_FOUND_BY_SIMILAR = 2,
  HOLDER_SUGGESTED_TAG_FOUND_BY_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_suggested_tag_found_by;

/* A tag the project already uses that the card's text mentions, or that similar cards carry. */
typedef struct holder_suggested_tag {
  const char* tag; /* The tag, in full, such as garden/roses. */
  holder_suggested_tag_found_by
      found_by; /* How it was found: vocabulary, by matching the card's words against the project's
                   tags; similar, only because similar cards carry it. */
  bool exact; /* Whether the words matched as written, ignoring case; false when only their stems
                 did, or the card doesn't mention it. */
  double score; /* How strongly the card mentions it, below 1; 0 when it doesn't. */
  holder_span_list title; /* Where the card's title mentions it, in order. */
  holder_span_list body; /* Where the card's body mentions it, in order. */
  holder_card_summary_list
      similar_cards; /* The similar cards that carry it, most similar first, when enough do to count
                        for the tag; otherwise empty. Never empty when found_by is similar. */
} holder_suggested_tag;

typedef struct holder_suggested_tag_list {
  const holder_suggested_tag* items;
  size_t count;
} holder_suggested_tag_list;

/* How it was found: vocabulary, by matching the card's words against the project's titles. */
typedef enum holder_suggested_link_found_by {
  HOLDER_SUGGESTED_LINK_FOUND_BY_VOCABULARY = 1,
  HOLDER_SUGGESTED_LINK_FOUND_BY_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_suggested_link_found_by;

/* Another live card in the project whose title the card's text mentions. */
typedef struct holder_suggested_link {
  holder_card_summary card; /* The card to link to. */
  bool ambiguous; /* Whether another live card in the project has the same title, ignoring case:
                     show where each one is before linking. */
  holder_suggested_link_found_by found_by; /* How it was found: vocabulary, by matching the card's
                                              words against the project's titles. */
  bool exact; /* Whether the words matched as written, ignoring case; false when only their stems
                 did. */
  double score; /* How strongly the card mentions it, above 0 and below 1. For ordering within one
                   result: exact matches come first, then by score. */
  holder_span_list title; /* Where the card's title mentions it, in order. */
  holder_span_list body; /* Where the card's body mentions it, in order. */
} holder_suggested_link;

typedef struct holder_suggested_link_list {
  const holder_suggested_link* items;
  size_t count;
} holder_suggested_link_list;

/* Tags and links to suggest for a card, best first. Suggestions are never stored. */
typedef struct holder_card_connections {
  const char* language; /* The primary subtag the card and its project's vocabulary were tokenised
                           with, or null. May be NULL. */
  int32_t version; /* Holder's version of suggesting connections. Raised when the same cards may
                      give another answer. */
  int64_t live_cards; /* How many live cards the project has, as term statistics report it. */
  int64_t counted_cards; /* How many of them rarity was measured across, as term statistics report
                            it. */
  bool complete; /* Whether the card was checked against every tag and title, and rarity and similar
                    cards cover every live card. When false, ask again: once people's work is done,
                    or for more cards. */
  holder_suggested_tag_list
      tags; /* Tags the card doesn't carry yet, best first: those the card mentions and similar
               cards carry, then those its title mentions exactly, then the rest similar cards
               carry, then the rest it mentions. */
  holder_suggested_link_list links; /* Cards it doesn't link to yet, best first. */
} holder_card_connections;

/* A device that uses the person's Home. */
typedef struct holder_home_device {
  const char* device_id; /* Its ID in Home. */
  const char* name; /* What it calls itself. It can be empty. */
  int64_t added_at; /* When it was added, in seconds since the Unix epoch. */
  const int64_t* joined_at; /* When it first had Home's cards; null for one that never finished,
                               which may still be able to open Home. May be NULL. */
  const char* ssh_key; /* The fingerprint of its own SSH key, as in SHA256:…, to find it by on a Git
                          server; null when it has none. May be NULL. */
  bool this_device; /* Whether it's the one asked. */
} holder_home_device;

typedef struct holder_home_device_list {
  const holder_home_device* items;
  size_t count;
} holder_home_device_list;

/* Where a code would have a device join a Home. Show it on both devices, for the person to compare.
 * That helps against a mistake, not against somebody else's code, which can say anything.
 */
typedef struct holder_home_to_join {
  const char* address; /* Home's Git address. */
  const char* server; /* The server in that address, with any port. Show it by itself: the rest can
                         be made to look like another's. */
  const char* account; /* Whose it is on GitHub; null for another server. May be NULL. */
  const char* computer; /* What the device that shows the code calls itself; null when it hasn't
                           said. May be NULL. */
  const char* home_code; /* The end of Home's ID, in groups of four; null when the code doesn't say.
                            May be NULL. */
} holder_home_to_join;

/* How joining a Home stands. Without a number, the other device hasn't answered yet. */
typedef struct holder_home_join_progress {
  const char* number; /* Six digits to show, for the person to type on the other device; null until
                         it has answered. May be NULL. */
  bool needs_confirming; /* The number was typed, but this device has cards or projects of its own,
                            which would go to that Home. So ask the person whether their other
                            device says that this one can open Home now. A code from somebody else
                            can look right in every other way. Nothing is here yet, and stopping
                            leaves it so. */
  const holder_project* project; /* Home, once the number was typed, and confirmed if needed. Its
                                    cards come with its first sync. May be NULL. */
} holder_home_join_progress;

/* The version of the core library loaded. */
int holder_version(
    holder_arena* arena,
    const holder_core_version** out_core_version,
    holder_error** out_error
);

/* Install this device's time-zone provider for the process.
 * Registration takes ownership of the provider even when validation fails. A replacement
 * releases the previous provider after active callbacks finish. Callbacks may run on any
 * thread. Null offset means an unknown zone; a callback failure is an unexpected error.
 */
int holder_register_time_zone_provider(
    const holder_time_zone_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* Install this process's view of people's work, so derived work gives way to it.
 * Term statistics and card keyphrases ask it between cards and saves, and stop early when
 * work is waiting, as when their budget runs out: the work done is kept, at least one card
 * is counted, and the result says it is incomplete. Without one, derived work never stops
 * early for it. Registration takes ownership even when validation fails; a replacement
 * releases the previous one after active callbacks finish. A callback failure counts as no
 * work waiting.
 */
int holder_register_user_work(
    const holder_user_work_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* Install a process-wide secure store for secrets.
 * Registration takes ownership even on failure. Replacement releases the previous provider
 * after active callbacks finish. Callbacks may run on any thread. A null lookup result means
 * no secret; callback failure remains distinct from a miss.
 */
int holder_register_keyring_provider(
    const holder_keyring_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* Install a context's SSH identity, replacing its previous signer.
 * public_key_blob is the raw SSH wire-format ecdsa-sha2-nistp256 key. Registration
 * takes ownership of the signer even when validation fails; replacement or context
 * destruction releases it after active signing calls finish. Callbacks may run on any thread.
 */
int holder_register_ssh_signer(
    holder_context* context,
    const char* username,
    const unsigned char* public_key_blob,
    size_t public_key_blob_len,
    const holder_ssh_signer_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* Install this process's GitHub sign-in, so projects on GitHub sync as that person.
 * Git connects to repositories on github.com over HTTPS with the account's token, and with
 * the context's SSH signer when there is no token or GitHub refuses it. Changes to those
 * projects, and to ones without a remote, name the account as their author. Other hosts
 * never see the sign-in. Registration takes ownership even when validation fails; a
 * replacement releases the previous provider after active callbacks finish. Callbacks may
 * run on any thread.
 */
int holder_register_git_sign_in(
    const holder_git_sign_in_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

typedef enum holder_register_storage_provider_kind {
  HOLDER_REGISTER_STORAGE_PROVIDER_KIND_S3_COMPATIBLE = 1,
  HOLDER_REGISTER_STORAGE_PROVIDER_KIND_GOOGLE_DRIVE = 2,
  HOLDER_REGISTER_STORAGE_PROVIDER_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_register_storage_provider_kind;

/* Install or replace the process-wide storage provider for one location provider kind.
 * local_directory is built into core and cannot be registered. Registration takes
 * ownership even on failure; replacement releases the old provider after active asset
 * operations finish. Callbacks may run on any thread. Storage callback failures carry
 * one of StorageProvider's declared error codes and a message.
 */
int holder_register_storage_provider(
    holder_register_storage_provider_kind kind,
    const holder_storage_provider_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* Set libgit2's process-wide home directory before Git operations.
 * On Android, pass a writable app-private directory so SSH can find its known_hosts file.
 * Call once before Git work starts; desktop hosts with a normal home directory need no override.
 */
int holder_configure_git_home(const char* path, holder_error** out_error);

/* Trust the certificate authorities in a PEM file when Git connects over HTTPS.
 * For a system whose own list Git can't find, as on Android; without it Git refuses every HTTPS
 * server there. Call once before Git work starts. Desktop systems need no override, and macOS and
 * Windows, which check with the system itself, refuse one.
 */
int holder_configure_git_certificates(const char* path, holder_error** out_error);

/* Trust an SSH server's key from now on, as RemoteTestResult's server gives it.
 * Call it only after the person has seen the key's fingerprint and said so. It replaces any other
 * key this device has for that host and port, in the known_hosts file SSH uses. Holder never does
 * either by itself.
 */
int holder_trust_git_server(
    const char* host,
    int32_t port,
    const char* key,
    holder_error** out_error
);

/* Open a context on a data directory: the handle every other operation works through.
 * Opening makes the directory's database, or rebuilds it from the project files when it is
 * missing, damaged or from an older schema; that needs schema_sql. A context holds one database
 * connection and must not run two calls at once: open one per thread or serial worker, the first
 * before the others since it may rebuild. The platform keyring must be registered first when
 * encrypted projects may need rebuilding. Release the context with context_destroy.
 * schema_sql: May be NULL.
 */
int holder_context_open(
    const char* data_dir,
    const char* schema_sql,
    holder_context** out_context,
    holder_error** out_error
);

/* Release a context. No call on it may still be running, and it must not be used again. */
void holder_context_destroy(holder_context* context);

/* Rebuild a data directory's database from its project files, keeping the old one aside.
 * No context on the directory may be open while this runs: close them all first and open them
 * again after. The platform keyring must be registered first when encrypted projects are present.
 * A dry run only counts what a rebuild would read.
 */
int holder_database_rebuild(
    const char* data_dir,
    const char* schema_sql,
    bool dry_run,
    holder_arena* arena,
    const holder_database_rebuild_report** out_database_rebuild_report,
    holder_error** out_error
);

/* The message of an error core returned, as UTF-8 text.
 * The text belongs to the error and lasts until error_destroy releases it. An error that is null
 * has the empty message.
 */
const char* holder_error_message(const holder_error* error);

/* Release an error core returned. Releasing null does nothing; an error must not be used again. */
void holder_error_destroy(holder_error* error);

/* Find a lowest-cost sequence of Actions that projects the Goal.
 * Equal-cost choices follow discovery order using the supplied Action order.
 * Exactly one form is required per condition and effect. An observation
 * can support a presence condition during search, but cannot establish
 * equality to a concrete value. Projected facts are never observations.
 * The operation does not execute Actions or mutate the input State.
 */
int holder_plan_actions(
    const holder_planning_request* request,
    holder_arena* arena,
    const holder_plan** out_plan,
    holder_error** out_error
);

/* Split text into tokens with a named scheme.
 * The caller chooses the language. Null asks for processing without one; core never
 * substitutes a device setting such as the primary language. index splits and normalises
 * text as Holder's search index does, so its normalised tokens are the terms search
 * matches. It does not depend on language and reports none. segments takes every token segment
 * finds for the language, with its kind, and case-folds words and numbers. stems also reduces
 * words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
 * stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
 * they used. Results carry a version, so stored ones can tell when they are stale.
 */
int holder_tokenize(
    const holder_tokenize_request* request,
    holder_arena* arena,
    const holder_tokenization** out_tokenization,
    holder_error** out_error
);

/* Divide text into tokens and sentences.
 * The caller chooses the language; null asks for division without one. A registered
 * TextSegmenter does the work, so languages written without spaces are divided properly;
 * without one, core divides by Unicode's character properties, and segmenter says which did
 * it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
 * one's kind.
 */
int holder_segment(
    const holder_segment_request* request,
    holder_arena* arena,
    const holder_segmentation** out_segmentation,
    holder_error** out_error
);

/* Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.
 * For an editor whose text changed while a save was under way: base is the text it sent, mine the
 * text it holds now, and theirs the content update_card returned. Text holding a NUL is an
 * InvalidArgument.
 */
int holder_merge_text(
    const holder_merge_text_request* request,
    holder_arena* arena,
    const holder_merged_text** out_merged_text,
    holder_error** out_error
);

/* Find the phrases that best say what a text is about.
 * Reads the text alone: nothing about other texts or a project. Candidates are runs of up
 * to max_words words and numbers within a sentence, beginning and ending with a word that
 * is not a stopword, so "bank of England" can be one. Each word is scored from the text
 * itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
 * how early, how often capitalised, how many sentences hold it and how varied its
 * neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
 * same key are one; a phrase that only occurs within a longer one, which occurs at least
 * twice, gives way to it; one that shares at least 80% of its character trigrams with a
 * better phrase, or occurs once and contains one, is left out.
 */
int holder_extract_keyphrases(
    const holder_keyphrase_request* request,
    holder_arena* arena,
    const holder_keyphrases** out_keyphrases,
    holder_error** out_error
);

/* Install this device's text segmenter for the process.
 * Registration takes ownership of the segmenter even when validation fails. A replacement
 * releases the previous one after active callbacks finish. Callbacks may run on any
 * thread. A callback failure, or spans outside the text or out of order, is an unexpected
 * error.
 */
int holder_register_text_segmenter(
    const holder_text_segmenter_callbacks* callbacks,
    void* user_data,
    holder_destroy_fn destroy_user_data,
    holder_error** out_error
);

/* List a project's storage declarations, with this device's binding status and preferred location.
 * Locations are most recently updated first. A project with none, or one this device does not have,
 * lists none. The daemon serves this as GET /locations. Errors: HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_storage_locations(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_storage_location_list** out_storage_location_list,
    holder_error** out_error
);

/* Get a storage declaration and this device's binding status.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_storage_location(
    holder_context* context,
    const char* location_id,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
);

/* Create a project's portable storage declaration.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_create_storage_location(
    holder_context* context,
    const holder_new_storage_location* request,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
);

/* Change a storage declaration; configuration replaces the whole map.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_storage_location(
    holder_context* context,
    const char* location_id,
    const holder_storage_location_update* request,
    holder_arena* arena,
    const holder_project_storage_location** out_project_storage_location,
    holder_error** out_error
);

/* Delete an unused declaration, its binding and its preferred setting on this device.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_delete_storage_location(
    holder_context* context,
    const char* location_id,
    holder_arena* arena,
    const holder_location_delete_result** out_location_delete_result,
    holder_error** out_error
);

/* Fetch a card.
 * A card in the trash or in another project is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Fetch a live card's metadata without reading its content.
 * A card in the trash or in another project is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_card_metadata(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
);

/* Read a card's metadata in its owning project, including a card in Trash.
 * Embedders use this to keep a card handle usable for restore and purge. It does
 * not read the card's content or expose a cross-project lookup.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_card_any_state(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
);

/* Read a live card's path from its project root.
 * The project comes first, then live ancestor cards and the requested card. A missing or trashed
 * card is not found; a broken or cyclic ancestor chain is invalid.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_HIERARCHY_INVALID.
 */
int holder_get_card_breadcrumbs(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_breadcrumb_list** out_card_breadcrumb_list,
    holder_error** out_error
);

/* Read the cards around a live card: edited just before and after it, and beside it among its
 * siblings. Lets a client offer next and previous cards without listing the project. For a card the
 * main views show, these are other cards they show; for an AI card or a thread, others of its type.
 * A missing or trashed card is not found. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_card_neighbours(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card_neighbours** out_card_neighbours,
    holder_error** out_error
);

/* Resolve a card reference within a project and deletion scope.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_resolve_card_reference(
    holder_context* context,
    const holder_card_reference_resolve_request* request,
    holder_arena* arena,
    const holder_card_reference_resolve_data** out_card_reference_resolve_data,
    holder_error** out_error
);

/* List live card candidates for a reference, preserving the resolver's winning match kind.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_card_reference_candidates(
    holder_context* context,
    const holder_card_reference_candidates_request* request,
    holder_arena* arena,
    const holder_card_reference_candidate_page** out_card_reference_candidate_page,
    holder_error** out_error
);

typedef enum holder_list_cards_parent_kind {
  HOLDER_LIST_CARDS_PARENT_NONE = 0,
  HOLDER_LIST_CARDS_PARENT_ROOTS,
  HOLDER_LIST_CARDS_PARENT_CARD_ID,
  HOLDER_LIST_CARDS_PARENT_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_cards_parent_kind;

typedef struct holder_list_cards_parent {
  holder_list_cards_parent_kind kind;
  const char* card_id; /* Set when kind is HOLDER_LIST_CARDS_PARENT_CARD_ID. */
} holder_list_cards_parent;

typedef enum holder_list_cards_order {
  HOLDER_LIST_CARDS_ORDER_DEFAULT = 0, /* card_id_asc */
  HOLDER_LIST_CARDS_ORDER_CARD_ID_ASC = 1,
  HOLDER_LIST_CARDS_ORDER_UPDATED_DESC = 2,
  HOLDER_LIST_CARDS_ORDER_SORT_KEY_ASC = 3,
  HOLDER_LIST_CARDS_ORDER_CREATED_DESC = 4,
  HOLDER_LIST_CARDS_ORDER_TITLE_ASC = 5,
  HOLDER_LIST_CARDS_ORDER_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_cards_order;

typedef enum holder_list_cards_card_type {
  HOLDER_LIST_CARDS_CARD_TYPE_NONE = 0, /* null */
  HOLDER_LIST_CARDS_CARD_TYPE_ANY = 1,
  HOLDER_LIST_CARDS_CARD_TYPE_AI = 2,
  HOLDER_LIST_CARDS_CARD_TYPE_THREAD = 3,
  HOLDER_LIST_CARDS_CARD_TYPE_SCRIPT = 4,
  HOLDER_LIST_CARDS_CARD_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_cards_card_type;

/* Page through a project's live cards.
 * By default this is what the main views show: plain cards, and with tag also the AI cards and
 * threads someone gave that tag. Pass card_type for the others, such as a conversation's cards with
 * its ID as parent.
 *
 * Tag result views use updated_desc, which puts the latest card update first and breaks ties by
 * descending card ID. Rebuilding the projection from the same card files preserves this order.
 *
 * Filters combine. Each page reads current data; iterating is not a snapshot.
 * parent: Omit for every level; roots selects root cards; a card ID selects its children. The zero
 * value is null. tag: Only cards with this tag. May be NULL. order: updated_desc and created_desc
 * put the latest first and break ties by descending card ID; sort_key_asc follows sibling order;
 * title_asc orders titles ignoring case (full Unicode case folding with canonical normalisation,
 * compared on the first 1,024 bytes) and breaks ties by card ID. limit: At most 1000 when
 * include_content is true. NULL for 200. cursor: The previous page's next_cursor. Keep the project,
 * filters and order unchanged. May be NULL. include_content: Include each card's body, and an AI
 * card's prompt. include_child_count: Include each card's count of live children: those the main
 * views show, or every one when card_type is given. card_type: Omit for the cards the main views
 * show; any selects every card, including types this Holder doesn't know; ai, thread and script
 * select only that type. The zero value is null. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_cards(
    holder_context* context,
    const char* project_id,
    holder_list_cards_parent parent,
    const char* tag,
    holder_list_cards_order order,
    const int32_t* limit,
    const char* cursor,
    bool include_content,
    bool include_child_count,
    holder_list_cards_card_type card_type,
    holder_arena* arena,
    const holder_card_list_item_page** out_page,
    holder_error** out_error
);

/* Create a card.
 * Fails with NotFound when the project or the parent does not exist. A parent that is a
 * conversation, an AI card or a script is an InvalidArgument: the main views don't show those, so
 * they wouldn't show the card either. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_create_card(
    holder_context* context,
    const char* project_id,
    const holder_new_card* card,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Change a card.
 * Each field left out keeps its value, and an update that leaves every field out changes nothing.
 * The title and content are written first, then the parent and place, each as its own change in the
 * project's history. A card in the trash or in another project is not found, and neither is a new
 * parent that does not exist or is in the trash; a parent under the card itself, or a conversation,
 * AI card or script as the parent of a plain card, is an InvalidMove.
 *
 * A new title or content needs base_revision, the revision it was written from. When the card has
 * changed since, both changes are merged as Git merges a file, so the card returned may hold more
 * than was sent. Changes to the same lines or lines next to each other, two different new titles,
 * and a revision Holder can't find are a Conflict, and nothing is saved: read the card again and
 * redo the change. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_INVALID_MOVE, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_update* update,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Save a card's new text and keep the version it replaces as a separate card.
 * For an editor whose text clashes with a change made elsewhere: update_card refuses it with
 * Conflict, and this saves it without losing the other version. The version replaced becomes a new
 * card, the last of the card's siblings, titled "<title> (conflicted copy)", with that version's
 * text, tags, links and milestones. It is a conflict copy like those a sync makes, so
 * compare_conflict_copy and the operations beside it work on it.
 *
 * Both cards are written as one change in the project's history. When the card is no longer at
 * replaced_revision nothing is written and the error is Conflict: get the card again to see which
 * version would now be replaced. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_keep_both_card_versions(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_version_to_keep* version,
    holder_arena* arena,
    const holder_kept_card_versions** out_kept_card_versions,
    holder_error** out_error
);

typedef enum holder_trash_card_children {
  HOLDER_TRASH_CARD_CHILDREN_DEFAULT = 0, /* promote */
  HOLDER_TRASH_CARD_CHILDREN_PROMOTE = 1,
  HOLDER_TRASH_CARD_CHILDREN_TRASH_SUBTREE = 2,
  HOLDER_TRASH_CARD_CHILDREN_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_trash_card_children;

/* Move a card to the trash.
 * The card and every card that changes with it are written as one change in the project's history.
 * A card already in the trash, or in another project, is not found. A conversation always takes its
 * cards with it, whatever children says. Returns the card as it is in the trash. children: promote
 * moves the card's live children into its place among its siblings, keeping their own descendants;
 * trash_subtree moves every live descendant to the trash with it. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_trash_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_trash_card_children children,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Restore a card from the trash.
 * Restores this card only, except that a conversation brings back the cards trashed with it, and a
 * reply brings back its conversation when that is in the trash too. It returns to its parent when
 * that parent is live and reachable, otherwise to its nearest live, reachable ancestor or the top
 * level. Children promoted when it was trashed stay where they are;
 * descendants trashed with it stay in the trash, and come back under it when restored. A card in
 * another project is not found, and one that is not in the trash is a Conflict. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Move a card in its project's hierarchy.
 * When the card's new neighbours leave no room between their places, nearby siblings are re-spaced
 * in the same change, keeping their order; other cards' sort_key values a caller holds may then be
 * out of date. A card in the trash or in another project is not found, and neither is a target or
 * parent that does not exist or is in the trash. A plain card can't go in a conversation or under
 * an AI card, which the main views don't show: that is an InvalidMove. A move that changes nothing
 * writes nothing. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_INVALID_MOVE,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_move_card(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_move* move,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Move a card, and the cards below it, to another project.
 * They go to the end of that project's top level, with their text, tags, milestones and attached
 * files. Each gets a new ID, and its history there starts now. The originals go to the trash of the
 * project they came from, whose history still has them, so anyone who shares that project can still
 * read them.
 *
 * Links between these cards and others keep working, in both directions. [[Links]] in the text only
 * do so between cards that move together, as they can't lead to another project. Links to people
 * and to conversations with the Assistant stay behind, and so does text read from an attached file,
 * which can be read again.
 *
 * Nothing moves, and the error is a Conflict, when an attached file can't be fetched, when the
 * project has nowhere to keep it or several places and location_id doesn't say which, or when a
 * script or a conversation with the Assistant is among the cards. Moving a card to the project it
 * is in is an InvalidMove. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_INVALID_MOVE, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_move_card_to_project(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_card_move_to_project* destination,
    holder_arena* arena,
    const holder_cards_moved** out_cards_moved,
    holder_error** out_error
);

/* Tag a card.
 * The tag is kept with the card, apart from its content, which is not changed. A card that already
 * carries the tag, kept with it or written in its content, is left as it is. A card in the trash or
 * in another project is not found. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_add_card_tag(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* tag,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Take a tag off a card.
 * A card that does not carry the tag is left as it is. Holder does not rewrite a card's content, so
 * a tag that is written there is a Conflict, and the card is left as it is. A card in the trash or
 * in another project is not found. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_card_tag(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* tag,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* List a project's tags.
 * Each tag carried by a live card in the project, with how many carry it, by descending count and
 * then by tag. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_project_tags(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_tag_count_list** out_tag_count_list,
    holder_error** out_error
);

/* List the link kinds Holder knows, with their labels.
 * The list is the same for every project and device. A link may have any other kind.
 */
int holder_list_link_kinds(
    holder_context* context,
    holder_arena* arena,
    const holder_link_kind_labels_list** out_link_kind_labels_list,
    holder_error** out_error
);

/* List a card's links.
 * The links the card makes, newest first. A link to a missing Identity stays listed by ID so it can
 * be corrected or removed. A card in the trash or in another project is not found. include_deleted:
 * Include links to targets in the trash. A link to a card in another project is listed whether or
 * not that card can be found here. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_card_links(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
);

typedef enum holder_list_card_backlinks_scope {
  HOLDER_LIST_CARD_BACKLINKS_SCOPE_DEFAULT = 0, /* local */
  HOLDER_LIST_CARD_BACKLINKS_SCOPE_LOCAL = 1,
  HOLDER_LIST_CARD_BACKLINKS_SCOPE_EXTERNAL = 2,
  HOLDER_LIST_CARD_BACKLINKS_SCOPE_ALL_AVAILABLE = 3,
  HOLDER_LIST_CARD_BACKLINKS_SCOPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_card_backlinks_scope;

/* List the links to a card.
 * Links from cards and AI messages, newest first. External links come only from projects on this
 * device, so they are never all there may be. A card in the trash or in another project is not
 * found. scope: local lists links from the card's own project; external, links from the other
 * projects on this device; all_available, both. include_deleted: Include links from cards and AI
 * messages in the trash. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_card_backlinks(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_list_card_backlinks_scope scope,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
);

/* Link a card to something.
 * Use target_type identity with a person in this project and a kind such as about, mentions or
 * authored_by. A link is one target, of one type in one project, with one kind. Making a link that
 * already exists sets its label and keeps when it was made, unless if_absent asks to leave it as it
 * is. A target in the card's project must exist and not be in the trash; a card in another project
 * may be one this device does not have. A card in the trash or in another project is not found, and
 * neither is a target that does not exist or is in the trash. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_add_card_link(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_new_link* link,
    holder_arena* arena,
    const holder_link** out_link,
    holder_error** out_error
);

typedef enum holder_remove_card_link_target_type {
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_CARD = 1,
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_MESSAGE = 2,
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_AI_THREAD = 3,
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_RESOURCE = 4,
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_IDENTITY = 5,
  HOLDER_REMOVE_CARD_LINK_TARGET_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_remove_card_link_target_type;

/* Remove a link from a card.
 * Removes the one link to that target, of that type in that project, with that kind, and returns
 * the card's remaining links as list_card_links lists them by default. A card without that link is
 * left as it is. A card in the trash or in another project is not found. kind: NULL for ref.
 * target_project_id: Omit for the card's own project. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_card_link(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_remove_card_link_target_type target_type,
    const char* target_id,
    const char* kind,
    const char* target_project_id,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
);

/* List a card's milestones.
 * By when they were made, then by ID. A card in the trash or in another project is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_card_milestones(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
);

/* Put a milestone on a card.
 * The milestone gets a new ID. Each date must be a real day or instant. Use a person from the
 * card's project for each role. Repeating a person and role pair is invalid. A card in the trash or
 * a card or person in another project is not found. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_add_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const holder_new_milestone* milestone,
    holder_arena* arena,
    const holder_milestone** out_milestone,
    holder_error** out_error
);

/* Change a milestone.
 * Each field left out keeps its value, and an update that changes nothing writes nothing. Each date
 * must be a real day or instant. Supplied people must exist in the card's project. Supply the full
 * list of roles to correct them. A card in the trash or in another project is not found, and
 * neither is a milestone that is not on the card. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* milestone_id,
    const holder_milestone_update* update,
    holder_arena* arena,
    const holder_milestone** out_milestone,
    holder_error** out_error
);

/* Take a milestone off a card.
 * Returns the card's remaining milestones, as list_card_milestones lists them. A card without the
 * milestone is left as it is. A card in the trash or in another project is not found. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_card_milestone(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* milestone_id,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
);

typedef enum holder_list_identity_milestones_role {
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_DEFAULT = 0, /* any */
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_ANY = 1,
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PARTICIPANT = 2,
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_RESPONSIBLE = 3,
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_PROMISED_TO = 4,
  HOLDER_LIST_IDENTITY_MILESTONES_ROLE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_identity_milestones_role;

typedef enum holder_list_identity_milestones_outcome {
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_DEFAULT = 0, /* any */
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_ANY = 1,
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_OUTSTANDING = 2,
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_COMPLETED = 3,
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_CANCELLED = 4,
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_SKIPPED = 5,
  HOLDER_LIST_IDENTITY_MILESTONES_OUTCOME_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_identity_milestones_outcome;

/* List a person's milestones on live cards in this project, including undated commitments.
 * Use responsible for what this person owes and promised_to for what they are waiting for.
 * A counterpart must have the opposite role, or also be a participant for a participant search.
 * Participation alone implies no promise. Both people must exist in the project.
 *
 * A date filter requires a matching date. Use day or instant bounds, never both. Either end may be
 * open. A search by day leaves out dates with a time, and a search by instant leaves out dates
 * without one. To find the latest of all, such as when two people last met, do both searches and
 * compare. With bounds, order by the latest matching value first, otherwise by newest creation
 * first. Break ties by milestone ID ascending. Each milestone appears once with all dates, roles
 * and source IDs. Use occurred for recorded events. Neither a planned date nor a resolution proves
 * an event happened. role: This person's role on the milestone. counterpart_id: Another person on
 * the same milestone. Requires a specific role. May be NULL. outcome: The recorded outcome,
 * independent of dates. kind: Exact milestone kind. May be NULL. date_role: Require this date role,
 * such as due or occurred. May be NULL. first_day: Earliest calendar day, inclusive. May be NULL.
 * last_day: Latest calendar day, inclusive. May be NULL.
 * first_instant: Earliest Unix second, inclusive. May be NULL.
 * last_instant: Latest Unix second, inclusive. May be NULL.
 * limit: NULL for 100.
 * cursor: Continue with the same people and filters. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_identity_milestones(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_list_identity_milestones_role role,
    const char* counterpart_id,
    holder_list_identity_milestones_outcome outcome,
    const char* kind,
    const char* date_role,
    const char* first_day,
    const char* last_day,
    const int64_t* first_instant,
    const int64_t* last_instant,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_milestone_page** out_page,
    holder_error** out_error
);

/* List a project's milestones with a day in a range.
 * The range holds first_day, last_day and the days between; it is empty when first_day is after
 * last_day. A milestone is listed once, by its first day in the range and then by ID. Milestones on
 * cards in the trash are left out. role: Only dates with this role; omit for any. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_milestones_by_day(
    holder_context* context,
    const char* project_id,
    const char* first_day,
    const char* last_day,
    const char* role,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
);

/* List a project's milestones with an instant in a range.
 * The range holds first_instant, last_instant and the instants between; it is empty when
 * first_instant is after last_instant. A milestone is listed once, by its first instant in the
 * range and then by ID. Milestones on cards in the trash are left out. role: Only dates with this
 * role; omit for any. May be NULL. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_milestones_by_instant(
    holder_context* context,
    const char* project_id,
    int64_t first_instant,
    int64_t last_instant,
    const char* role,
    holder_arena* arena,
    const holder_milestone_list** out_milestone_list,
    holder_error** out_error
);

/* What happens in a project over a window of days in a time zone.
 * The window runs from the start of first_day to the end of last_day in the zone, so it is empty
 * when first_day is after last_day. A milestone is in it when one of its days is in the days, or
 * one of its instants falls in the window; a day has no time zone, so it is compared with the days,
 * never turned into an instant. Cards are made and changed at instants. Core works out the window's
 * instants from the zone, across daylight-saving changes, so every client gets the same answer. An
 * unknown zone is an invalid argument. With include_cards false, created_cards and updated_cards
 * are empty, for a client that wants only the milestones over a long window. time_zone: The zone
 * the days are in, such as Europe/London; omit for this device's zone. May be NULL. include_cards:
 * Whether to list the cards made and changed in the window; false for milestones only. NULL for
 * true. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_calendar(
    holder_context* context,
    const char* project_id,
    const char* first_day,
    const char* last_day,
    const char* time_zone,
    const bool* include_cards,
    holder_arena* arena,
    const holder_calendar** out_calendar,
    holder_error** out_error
);

/* Import a local file into a project and attach it to a card.
 * The file is hashed, stored in the storage location through this device's provider for it,
 * encrypted first in an encrypted project, and recorded as a resource and asset with a placement.
 * Bytes the project already holds reuse their resource. The card gets an attachment link to the
 * resource; its content is not changed. The source path is never saved. The source must be a
 * readable regular file. The daemon does not serve this: its asset imports run as jobs.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_import_asset_file(
    holder_context* context,
    const holder_asset_import_request* request,
    holder_arena* arena,
    const holder_asset_import** out_asset_import,
    holder_error** out_error
);

/* Write an asset's bytes from one of its placements to a local file.
 * The stored copy is fetched through this device's provider for its storage location, checked
 * against the asset's size and hash, and decrypted in an encrypted project. Bytes that fail the
 * check are data corrupted, and any existing destination is preserved. Without a placement ID,
 * this uses the first stored placement. The daemon streams asset content over HTTP.
 * placement_id: May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_retrieve_asset_file(
    holder_context* context,
    const char* resource_id,
    const char* asset_id,
    const char* placement_id,
    const char* destination_path,
    holder_arena* arena,
    const holder_asset_file** out_asset_file,
    holder_error** out_error
);

/* List a project's resources.
 * By when they last changed, latest first, then by ID.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_resources(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
);

/* Fetch a resource.
 * A resource in another project is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
);

/* Make a resource.
 * A project that does not exist is not found. Resource IDs are unique on this device, so an ID
 * already in use, in this project or another, is a Conflict. Use the translation operation to
 * create a translation resource. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_create_resource(
    holder_context* context,
    const char* project_id,
    const holder_new_resource* resource,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
);

/* Change a resource.
 * Each field left out keeps its value. A resource in another project is not found.
 * A resource update can rename a translation. Its type and metadata are protected.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const holder_resource_update* update,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
);

/* Delete a resource.
 * The resource goes, and so do the links to it from cards. Its files' stored copies are left where
 * they are. Returns the resource as it was. A resource in another project is not found. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_delete_resource(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource** out_resource,
    holder_error** out_error
);

/* List the links to a resource.
 * Links of every kind, attachments among them, from cards and AI messages in the resource's
 * project, newest first. A resource in another project is not found. include_deleted: Include links
 * from cards and AI messages in the trash. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_resource_backlinks(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
);

/* List the resources attached to a card.
 * By when they last changed, latest first, then by ID. A card in the trash or in another project is
 * not found. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_card_resources(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
);

/* Attach a resource to a card.
 * An attachment is the card's link of kind attachment to the resource. A card that has it already
 * is left as it is. Returns the card's attached resources, as list_card_resources lists them. A
 * card in the trash or in another project is not found, and neither is a resource that is not in
 * the card's project. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_attach_card_resource(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
);

/* Detach a resource from a card.
 * The resource itself is kept. A card without the attachment is left as it is, and a resource that
 * no longer exists can still be detached. Returns the card's attached resources, as
 * list_card_resources lists them. A card in the trash or in another project is not found. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_detach_card_resource(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_resource_list** out_resource_list,
    holder_error** out_error
);

/* Save supplied translated pages as a new project resource.
 * The source must identify a saved PDF extraction at a commit reachable from this project's HEAD.
 * A missing or foreign source is not found. Submitted page numbers must exactly match the source
 * pages, in order, including pages with empty text. Each successful call creates a separate
 * resource. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_create_translation(
    holder_context* context,
    const char* project_id,
    const holder_new_translation* translation,
    holder_arena* arena,
    const holder_translation** out_translation,
    holder_error** out_error
);

/* Read saved translated pages, even if the PDF or the source commit is unavailable.
 * The source reference can be passed to the resource history snapshot operation to read the
 * original page text and PDF hash when project history is available.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_get_translation(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_translation** out_translation,
    holder_error** out_error
);

/* List saved translations for an extraction and target language.
 * List translations of the current extraction revision first when it is available.
 * Within each group, reviewed translations precede automatic translations, and
 * newer saves come first. Each result remains readable without the PDF or its source history.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_extraction_translations(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    const char* target_language,
    holder_arena* arena,
    const holder_translation_reference_list** out_translation_reference_list,
    holder_error** out_error
);

/* Save the first automatic extraction for these exact asset bytes.
 * Pages must be contiguous from one. Images use image_ocr and a single page.
 * PDFs use pdf_embedded_text, with OCR provenance for recognized pages.
 * A base revision enables completion of deferred PDF pages only. The saved
 * embedded text is preserved. Stale, deleted or suppressed sources are skipped.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_save_automatic_extraction(
    holder_context* context,
    const char* project_id,
    const holder_automatic_extraction* request,
    holder_arena* arena,
    const holder_extraction_save_result** out_extraction_save_result,
    holder_error** out_error
);

/* Read the PDF pages skipped by automatic extraction and their pinned revision. */
int holder_get_deferred_pdf_ocr(
    holder_context* context,
    const char* project_id,
    const holder_extraction_source* source,
    holder_arena* arena,
    const holder_deferred_pdf_ocr** out_deferred_pdf_ocr,
    holder_error** out_error
);

/* Read the current pages of a saved extraction with the commit that contains them.
 * Translate these pages and pass the source to create_translation, so the saved
 * translation records exactly the text that was translated.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_pin_extraction(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    holder_arena* arena,
    const holder_pinned_extraction** out_pinned_extraction,
    holder_error** out_error
);

/* Pin an extraction's current text if it should be translated automatically.
 * Returns no text when the extraction is not a PDF's, when its OCR is unfinished, when any
 * translation into the target language already covers the current text, or when the user
 * deleted an earlier automatic translation of it.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_pending_automatic_translation(
    holder_context* context,
    const char* project_id,
    const char* extraction_id,
    const char* target_language,
    holder_arena* arena,
    const holder_automatic_translation_source** out_automatic_translation_source,
    holder_error** out_error
);

/* Save the automatic translation of text pinned by pending_automatic_translation.
 * Saves nothing if the text has changed since it was pinned or another translation now covers
 * it. Every device derives the same ID for an extraction and language, so devices don't
 * duplicate each other's work.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_save_automatic_translation(
    holder_context* context,
    const char* project_id,
    const holder_new_translation* translation,
    holder_arena* arena,
    const holder_automatic_translation_save** out_automatic_translation_save,
    holder_error** out_error
);

/* Summarise the files attached to a card, in the order list_card_resources gives.
 * Resources without a file are left out. A translation that can't be read is left out rather
 * than hiding the rest. A card in the trash or in another project is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_list_card_attachments(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    holder_arena* arena,
    const holder_attachment_summary_list** out_attachment_summary_list,
    holder_error** out_error
);

/* List saved translations of the selected asset bytes in all languages, newest first.
 * The pinned extraction must identify the selected resource, asset and content hash.
 * Its current resource need not exist, and the original asset bytes need not be available.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_asset_translations(
    holder_context* context,
    const char* project_id,
    const holder_extraction_source* source,
    holder_arena* arena,
    const holder_translation_reference_list** out_translation_reference_list,
    holder_error** out_error
);

/* Read saved extractions for an asset, most recently updated first.
 * Uses the project's saved documents, so the asset bytes need not be available on this device.
 * An asset with no saved results returns an empty list. A project that does not exist is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_list_asset_extractions(
    holder_context* context,
    const char* project_id,
    const char* asset_id,
    holder_arena* arena,
    const holder_extraction_list** out_extraction_list,
    holder_error** out_error
);

/* Read the saved recognition settings and OCR page numbers for an extraction.
 * An extraction without recognized text, or one outside the requested project, is not found.
 * The original PDF or image need not be available on this device.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_get_extraction_ocr(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_arena* arena,
    const holder_ocr_provenance** out_ocr_provenance,
    holder_error** out_error
);

/* Make Home, with its welcome card, on a device that has no project; otherwise make sure the device
 * knows its Home. Home is named HOME_PROJECT_NAME, is encrypted_git, and holds one card with
 * WELCOME_CARD as its content. The check and the making happen together, so calling this again, or
 * from a second context, never makes a second Home. Projects that already exist keep their privacy
 * mode. The app decides when to call it: the daemon calls it when it starts, and does not serve it
 * over HTTP.
 *
 * On a device from before Homes were marked, the encrypted project called HOME_PROJECT_NAME becomes
 * Home, unless somebody else could have it: it has synced, has other devices, or was opened from a
 * file. Then it stays an ordinary project and the device has no Home yet. Errors:
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_ensure_home_project(
    holder_context* context,
    holder_arena* arena,
    const holder_home_project** out_home_project,
    holder_error** out_error
);

/* Register a durable plain project in an empty context database.
 * The project must be an immediate child of the context's projects directory and
 * contain independent ordinary files. This preserves project and card identities,
 * rebuilds indexes, and leaves the durable files untouched. Encrypted projects are
 * not supported. No other operation may use this context during import.
 * Errors: HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_import_project(
    holder_context* context,
    const char* project_root,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

typedef enum holder_list_projects_order {
  HOLDER_LIST_PROJECTS_ORDER_NONE = 0, /* null */
  HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_DESC = 1,
  HOLDER_LIST_PROJECTS_ORDER_UPDATED_AT_ASC = 2,
  HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_DESC = 3,
  HOLDER_LIST_PROJECTS_ORDER_CREATED_AT_ASC = 4,
  HOLDER_LIST_PROJECTS_ORDER_NAME_DESC = 5,
  HOLDER_LIST_PROJECTS_ORDER_NAME_ASC = 6,
  HOLDER_LIST_PROJECTS_ORDER_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_projects_order;

/* List the projects on this device.
 * Filters combine. Projects that tie in the order keep the order they were stored in.
 * name: Only projects whose name contains this text. May be NULL.
 * updated_after: Only projects last changed at or after this instant. May be NULL.
 * updated_before: Only projects last changed at or before this instant. May be NULL.
 * order: Omit for Home first, then the latest changed. Without a Home, a project of that name is
 * first. The zero value is null. limit: NULL for 100. offset: How many of the ordered projects to
 * skip. include_card_counts: Include each project's counts of live cards.
 */
int holder_list_projects(
    holder_context* context,
    const char* name,
    const int64_t* updated_after,
    const int64_t* updated_before,
    holder_list_projects_order order,
    const int32_t* limit,
    int32_t offset,
    bool include_card_counts,
    holder_arena* arena,
    const holder_project_list_item_list** out_project_list_item_list,
    holder_error** out_error
);

/* List each project's activity.
 * For every project on this device: how many live cards it has, and when a card in it last changed.
 * One call for a whole project list, so showing the list doesn't ask once per project.
 */
int holder_list_project_activity(
    holder_context* context,
    holder_arena* arena,
    const holder_project_card_activity_list** out_project_card_activity_list,
    holder_error** out_error
);

/* List the person's projects whose cards aren't on this device, by name, and why.
 * Home lists every project its person has. A device that has a Home opens the ones that have synced
 * by itself, so what is left here needs someone to know about it. On a device without a Home, only
 * projects waiting for their first sync are listed. removed: List the projects the person removed
 * from their list instead. Errors: HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_list_missing_projects(
    holder_context* context,
    bool removed,
    holder_arena* arena,
    const holder_missing_project_list** out_missing_project_list,
    holder_error** out_error
);

/* Open a project from Home's list on this device, such as one that was taken off it.
 * A project whose folder is still here comes back with the cards in it, those that never synced
 * included. Otherwise its cards come with its next sync. A project that isn't in Home's list is
 * NotFound. One that is here already, that only another device has, or whose record can't be used,
 * is a Conflict. One that was removed from the list is in it again. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_open_missing_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Remove a project from Home's list, on all of the person's devices.
 * For a project they are finished with, that isn't on this device. No device lists it or opens it
 * by itself any more; one that has its cards keeps them. Nothing is deleted from a server. Home
 * keeps the project's key, so open_missing_project can still bring it back.
 *
 * A project that isn't in Home's list is NotFound. One that is on this device, or whose record
 * can't be read, is a Conflict. Doing it again changes nothing. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_missing_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_missing_project** out_missing_project,
    holder_error** out_error
);

/* Make the Home a person already has, from another device, this device's Home too.
 * Open its recovery file and let its cards arrive first. Only for someone who says it is theirs:
 * this Home is then given every project on this device, with its key. The person's other projects
 * follow from its list.
 *
 * The Home this device made when it first started goes. Anything the person put in it moves into
 * the other first, and keeps its IDs. If that Home has files Holder doesn't know, that is a
 * Conflict and nothing changes. So is a Home that hasn't been fetched yet. A project that isn't a
 * Home is InvalidArgument.
 *
 * If the Home this device made syncs, the person's other devices have it too. Both Homes sync
 * first, which uses the network. If they can't, it fails without being a Conflict, and can be tried
 * again. The other devices then follow at their next sync, and bring what they hadn't sent. That
 * Home's repository stays on its server.
 *
 * If the key of the Home this device made is gone, what this device's database can still tell
 * moves: cards, conversations, people, and what is known about attachments. The attachments
 * themselves stay locked, and cards in the Trash stay behind. All but the people get new IDs if
 * that Home synced, as other devices may still have it. Its folder stays, in case the key turns up.
 * A keyring that is locked or can't be reached may still have the key, so that is
 * KeyringUnavailable and nothing changes.
 *
 * Doing it again changes nothing.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_use_project_as_home(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Fetch a project.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Make a project.
 * Its repository is made, with its settings, and an encrypted project's key. An ID a project on
 * this device has is a Conflict. Making a project that was removed from this device makes it known
 * here again. Errors: HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_create_project(
    holder_context* context,
    const holder_new_project* project,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Change a project's settings.
 * Each field left out keeps its value, and an update that changes nothing writes nothing. The
 * settings are committed to the project's repository; a Git remote is set there before it is
 * stored, and one Git does not accept is an invalid argument.
 *
 * A Home can't be given another name than HOME_PROJECT_NAME: a Conflict. Apps show their own word
 * for it, in the person's language. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_project(
    holder_context* context,
    const char* project_id,
    const holder_project_update* update,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* What a project's people chose for it.
 * A project that waits for its first sync doesn't have its settings yet, which is a Conflict.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_get_project_settings(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_settings** out_project_settings,
    holder_error** out_error
);

/* Change what a project's people chose for it.
 * The choice is committed to the project's repository, so it reaches everyone who syncs it. An
 * update that changes nothing writes nothing. A project that waits for its first sync can't be
 * changed yet, which is a Conflict. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_update_project_settings(
    holder_context* context,
    const char* project_id,
    const holder_project_settings_update* update,
    holder_arena* arena,
    const holder_project_settings** out_project_settings,
    holder_error** out_error
);

/* Remove a project from this device.
 * The project's files and keys are kept, and its removal is remembered, so that looking for
 * projects does not bring it back; making it again does. Returns the project as it was.
 *
 * This device's Home can't be removed: a Conflict. It holds what opens the person's other projects.
 * Nor can a Home that it is becoming part of, once the person's other devices may have been told.
 * For a Home, that takes the keyring. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE.
 */
int holder_delete_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Record a device given access to the project's Git repository.
 * Writes it to the project, encrypted for an encrypted project, and commits it under a fixed
 * subject, so the next sync shares it. A device recorded again with the same deploy_key_id is
 * updated: fields the new record leaves empty keep their earlier values, and added_at keeps the
 * earlier time. Returns the record as stored. A recovered project that has not pulled yet is a
 * Conflict: a commit there would start a history unrelated to its remote's. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_record_project_device(
    holder_context* context,
    const char* project_id,
    const holder_project_device* device,
    holder_arena* arena,
    const holder_project_device** out_project_device,
    holder_error** out_error
);

/* List the devices recorded in the project, oldest first.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_list_project_devices(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_device_list** out_project_device_list,
    holder_error** out_error
);

/* Remove a device's record from the project, and commit that.
 * Only the record: removing the access on the Git host is the caller's. A device not recorded is
 * NotFound. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_project_device(
    holder_context* context,
    const char* project_id,
    int64_t deploy_key_id,
    holder_error** out_error
);

/* Check whether an encrypted project's card files are safe to push.
 * A plain project needs no check and reports a successful result with zero files.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_check_project_encryption(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_project_encryption_check** out_project_encryption_check,
    holder_error** out_error
);

/* Find hidden live card branches, and optionally move them into the reachable tree.
 * An empty body plans without writing. Applying moves each hidden branch to its nearest reachable
 * ancestor in one commit; a second apply changes nothing. Parent cycles are reported and left
 * alone. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_repair_project_hierarchy(
    holder_context* context,
    const char* project_id,
    const holder_hierarchy_repair_request* request,
    holder_arena* arena,
    const holder_hierarchy_repair** out_hierarchy_repair,
    holder_error** out_error
);

/* Rebuild a project's database state from its files.
 * A missing project is NotFound. Files that cannot be read back give RebuildFailed.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REBUILD_FAILED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_rebuild_project(
    holder_context* context,
    const holder_rebuild_request* request,
    holder_arena* arena,
    const holder_rebuild_result** out_rebuild_result,
    holder_error** out_error
);

/* Rebuild all search indexes from database state. */
int holder_reindex_search(
    holder_context* context,
    holder_arena* arena,
    const holder_reindex_result** out_reindex_result,
    holder_error** out_error
);

/* Read up to limit records of a project's recovery snapshot.
 * Store every line until next_cursor is null. People and claims have their own lines without
 * card previews. The daemon serves the complete snapshot separately.
 *
 * The project can change between two pages. For the whole snapshot, use the last page's commit and
 * the first page's synced_commit. cursor: May be NULL. limit: NULL for 500. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_read_recovery_snapshot(
    holder_context* context,
    const char* project_id,
    const char* cursor,
    const int32_t* limit,
    holder_arena* arena,
    const holder_recovery_snapshot_page** out_recovery_snapshot_page,
    holder_error** out_error
);

/* Make a new project from a recovery snapshot's lines and commit the restored cards to it.
 * Cards, resources, assets, placements, locations, people and claims get new IDs. Links, evidence,
 * milestone roles, relationships, holder://resource/ references and the card tree follow them.
 * Supply lines of one version (1, 2 or 3) in any order. Claims and roles can outlive their
 * targets. Each absent target gets one fresh ID without creating a record. Invalid records
 * or missing required storage locations leave no project.
 * The daemon does not serve this.
 * Errors: HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_recovery_snapshot(
    holder_context* context,
    const holder_recovery_snapshot_restore* request,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Bring back a project from a device's backup, as that device had it.
 * The project and its cards, resources, people and claims keep their IDs, unless something else
 * here has one of them. The cards of a Home go into this device's Home. Restoring a backup again
 * only adds cards that are no longer here, not even in the Trash.
 *
 * A project that is here already is never changed. If its history has the backup's commit, it has
 * had everything in the backup, so nothing is added. Otherwise, the cards that don't read the same
 * there go into a new project. Nothing is decided by dates.
 * The daemon does not serve this.
 * Errors: HOLDER_ERROR_CONFLICT, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_backup(
    holder_context* context,
    const holder_backup_restore* request,
    holder_arena* arena,
    const holder_restored_backup** out_restored_backup,
    holder_error** out_error
);

/* Restore a plain project with verified local copies of its assets.
 * The caller extracts each plaintext payload as a file named by its SHA-256 in
 * asset_directory. Core checks the bytes, copies them into the private workspace,
 * and replaces source placements with local ones. A failed restore leaves no project.
 * Errors: HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_recovery_bundle(
    holder_context* context,
    const holder_recovery_snapshot_restore* request,
    const char* asset_directory,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Restore a local recovery JSON Lines file into a new unencrypted project.
 * Uses the same ID remapping as restore_recovery_snapshot. The caller keeps the
 * file unchanged for the duration of the call and owns its cleanup. Supply an
 * asset directory with SHA-256-named plaintext files to verify and restore
 * local copies of the assets in a private workspace.
 * asset_directory: May be NULL.
 * Errors: HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_recovery_snapshot_file(
    holder_context* context,
    const char* snapshot_path,
    const char* project_name,
    const char* asset_directory,
    holder_arena* arena,
    const holder_project** out_project,
    holder_error** out_error
);

/* Make up a password for a recovery file or an invitation.
 * Six words chosen at random, which is too many to guess and few enough to write down. Each call
 * gives another. It is not logged or stored.
 */
int holder_generate_password(
    holder_arena* arena,
    const holder_generated_password** out_generated_password,
    holder_error** out_error
);

/* Wrap an encrypted project's key in a portable token protected by a password. An http(s) remote
 * travels without any user or password in it. A plain project's token holds no key and needs no
 * password: it names the project and its Git remote, so another device with access to that remote
 * can add the project. A plain project without a remote is InvalidArgument, as is an encrypted
 * project with a password under 12 characters. A Home can only be exported to recover it: otherwise
 * it is a Conflict. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_export_project_recovery_token(
    holder_context* context,
    const char* project_id,
    const holder_recovery_token_export_request* request,
    holder_arena* arena,
    const holder_project_recovery_token_export_result** out_project_recovery_token_export_result,
    holder_error** out_error
);

/* Restore an encrypted project's key from a token for that project. A plain project's token holds
 * no key, so it's RecoveryTokenInvalid. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_RECOVERY_TOKEN_INVALID, HOLDER_ERROR_RECOVERY_TOKEN_FROM_ANOTHER_VERSION,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_import_project_recovery_token(
    holder_context* context,
    const char* project_id,
    const holder_recovery_token_import_request* request,
    holder_arena* arena,
    const holder_project_recovery_token_import_result** out_project_recovery_token_import_result,
    holder_error** out_error
);

/* Restore a token, finding its project here or making one from the token's metadata.
 * If the token names a Git remote, configure it and attempt a pull. A project this device already
 * has keeps its own remote: the token's only fills in a missing one. Remote and pull failures are
 * reported in the result. Returns 201 when the project was created, otherwise 200. A plain
 * project's token needs no password; one for a project this device holds in the other privacy mode
 * is RecoveryTokenInvalid. A project removed from this device while the import waited is NotFound.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_RECOVERY_TOKEN_INVALID,
 * HOLDER_ERROR_RECOVERY_TOKEN_FROM_ANOTHER_VERSION, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_import_recovery_token_global(
    holder_context* context,
    const holder_recovery_token_import_request* request,
    holder_arena* arena,
    const holder_recovery_token_global_import_result** out_recovery_token_global_import_result,
    holder_error** out_error
);

/* Say what a Holder Message is without acting on it. A message that isn't one, is damaged, is too
 * big, or has a format version or type this Holder doesn't know is InvalidArgument.
 */
int holder_read_holder_message(
    holder_context* context,
    const holder_holder_message_read* request,
    holder_arena* arena,
    const holder_holder_message_summary** out_holder_message_summary,
    holder_error** out_error
);

/* Write a device request as a Holder Message for its sender to deliver. A public key that isn't a
 * complete OpenSSH key is InvalidArgument; its comment is dropped.
 */
int holder_write_device_request_message(
    holder_context* context,
    const holder_device_request_message_request* request,
    holder_arena* arena,
    const holder_holder_message_file** out_holder_message_file,
    holder_error** out_error
);

/* Find the device request in a text, such as an issue's body or a pasted message.
 * A bare public key is a request without details. Quoting and line wrapping by a mail client are
 * undone, and a key's comment is dropped. Only a complete key counts, and every key in the text
 * must be the same one, so the details can only belong to it.
 */
int holder_read_device_request_text(
    const holder_device_request_text* request,
    holder_arena* arena,
    const holder_device_request_reading** out_device_request_reading,
    holder_error** out_error
);

/* Write a device request as text, and as an issue for the repository's owner to find.
 * read_device_request_text reads either back. A key that isn't complete, a repository that isn't
 * owner/repo or a name that is too long is InvalidArgument.
 */
int holder_write_device_request_issue(
    const holder_device_request* request,
    holder_arena* arena,
    const holder_device_request_issue_text** out_device_request_issue_text,
    holder_error** out_error
);

/* Decide whether a device that asked through an issue may be added.
 * The issue must still be the request the owner was shown: open, labelled, from the same account
 * and asking for the same thing, for this repository. Its author must be able to push now. An
 * automatic decision also needs the issue never to have been edited. Anything unconfirmed is never
 * approved.
 */
int holder_check_device_request(
    const holder_device_request_check* check,
    holder_arena* arena,
    const holder_device_request_verdict** out_device_request_verdict,
    holder_error** out_error
);

/* Whether a collaborator's permission, as GitHub names it (admin, write, read or none), lets them
 * push. */
int holder_read_push_permission(
    const char* permission,
    holder_arena* arena,
    const holder_push_permission** out_push_permission,
    holder_error** out_error
);

/* Give the title to add a device's key under, and its fingerprint. */
int holder_describe_device_key(
    const holder_device_key_description_request* request,
    holder_arena* arena,
    const holder_device_key_description** out_device_key_description,
    holder_error** out_error
);

/* Say whose device each of a repository's deploy keys is for, in the order given.
 * Only the end of a title that describe_device_key wrote counts: the device's name before it is the
 * requester's.
 */
int holder_read_device_key_owners(
    const holder_repository_device_keys* request,
    holder_arena* arena,
    const holder_device_key_owner_list** out_device_key_owner_list,
    holder_error** out_error
);

/* Find the keys Holder added for accounts that are not among a repository's direct collaborators.
 * These are only candidates: an organization's team can give access too, so check each account's
 * permission before removing its key. Keys added by hand are left out.
 */
int holder_find_leftover_device_keys(
    const holder_leftover_device_key_search* request,
    holder_arena* arena,
    const holder_device_key_owner_list** out_device_key_owner_list,
    holder_error** out_error
);

/* What this device last recorded about a project's sync.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_project_sync_state(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_sync_state** out_sync_state,
    holder_error** out_error
);

/* Compare a preserved copy with its recorded original.
 * Reads both saved cards together. A missing association, an original or copy in Trash, or a card
 * that no longer exists is NotFound. A pair changed during the read is Conflict. The operation does
 * not change either card. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_compare_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    holder_arena* arena,
    const holder_conflict_comparison** out_conflict_comparison,
    holder_error** out_error
);

/* Save reviewed text to the original card without changing the preserved copy.
 * Holder verifies the token against both live cards before changing anything. A stale token is
 * Conflict. A missing association or a card that is missing or in Trash is NotFound. Changes
 * to the title and content make a new Git commit. The original's identity, hierarchy, links and
 * milestones are retained. Saving the existing title and content makes no commit. The result
 * includes a review for optional cleanup of the preserved copy.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_resolve_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_conflict_resolution* resolution,
    holder_arena* arena,
    const holder_conflict_resolution_result** out_conflict_resolution_result,
    holder_error** out_error
);

/* Keep a preserved copy as an ordinary card instead of resolving it into the original.
 * Holder verifies the token against both live cards before changing anything. A stale token is
 * Conflict. A missing association or a card that is missing or in Trash is NotFound. The copy takes
 * the new title and loses its recorded association with the original, in one Git commit, so it is
 * no longer listed as a conflict copy. Both cards keep their content, place, links and milestones.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_separate_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_separate_conflict_copy_request* request,
    holder_arena* arena,
    const holder_card** out_card,
    holder_error** out_error
);

/* Move a reviewed conflict copy to Trash after choosing a result.
 * Holder verifies the cleanup token against both live cards and the reviewed effects.
 * A stale token, cleanup that would move the original, or a detail to carry over that the review
 * did not list is Conflict. A missing association or a card missing or in Trash is NotFound.
 * Holder first carries the chosen details over to the original: links, milestones and tags are
 * added to it, chosen children move under it, and chosen card links to the copy point at it
 * instead. Each is its own change. The original is otherwise untouched. The copy can be restored,
 * and its other live children move up a level.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_trash_conflict_copy(
    holder_context* context,
    const char* project_id,
    const char* copy_id,
    const holder_trash_conflict_copy_request* confirmation,
    holder_arena* arena,
    const holder_card_metadata** out_card_metadata,
    holder_error** out_error
);

/* Pull a project's checked-out branch from its Git remote.
 * Changes fast-forward, or merge card by card where both sides changed, and the project's index is
 * updated before the result returns. A Git failure is an outcome in the result, recorded in the
 * sync state. Git work on one project runs one at a time. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_pull_project(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
);

/* Push a project to its Git remote.
 * An encrypted project is checked first, so no plaintext card leaves the device: one whose files
 * are not safe to push is DataCorrupted, and nothing is pushed. A Git failure is an outcome in the
 * result, recorded in the sync state. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_push_project(
    holder_context* context,
    const char* project_id,
    const holder_push_options* options,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
);

/* Pull a project, then push it.
 * The push is tried only when the pull succeeds. Otherwise as pull_project and push_project.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_sync_project(
    holder_context* context,
    const char* project_id,
    const holder_push_options* options,
    holder_arena* arena,
    const holder_sync_result** out_sync_result,
    holder_error** out_error
);

/* Try the project's pull and push phases only when their cadence and retry policy say they are due.
 * Zero uses the built-in intervals (20 minutes for push, 5 minutes for pull). A project without a
 * remote and a project with nothing due return both phases as not attempted without changing sync
 * state. A due push can run after a failed pull; this keeps scheduled pushes independent from the
 * pull retry schedule. Git failures are phase outcomes and are recorded in the project's sync
 * state. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_sync_project_if_due(
    holder_context* context,
    const char* project_id,
    int32_t push_interval_seconds,
    int32_t pull_interval_seconds,
    holder_arena* arena,
    const holder_due_sync_result** out_due_sync_result,
    holder_error** out_error
);

/* Remove the lock files Git left in a project's repository, for RepositoryLocked.
 * Holder clears old leftovers itself, so call this only when the user asks for it: they know
 * whether another program, such as a Git client, is still working on the project. Cards, history
 * and settings stay as they are. A lock file that can't be removed is RepositoryLocked. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_clear_git_locks(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_cleared_git_locks** out_cleared_git_locks,
    holder_error** out_error
);

/* Test whether a Git remote can be reached, with this device's credentials.
 * Lists the remote's refs and nothing more: nothing is fetched, and neither the project nor its
 * repository changes. Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_test_project_remote(
    holder_context* context,
    const char* project_id,
    const holder_remote_test* remote,
    holder_arena* arena,
    const holder_remote_test_result** out_remote_test_result,
    holder_error** out_error
);

typedef enum holder_list_project_history_kind {
  HOLDER_LIST_PROJECT_HISTORY_KIND_NONE = 0, /* null */
  HOLDER_LIST_PROJECT_HISTORY_KIND_CARD = 1,
  HOLDER_LIST_PROJECT_HISTORY_KIND_RESOURCE = 2,
  HOLDER_LIST_PROJECT_HISTORY_KIND_LOCATION = 3,
  HOLDER_LIST_PROJECT_HISTORY_KIND_AI_DATA = 4,
  HOLDER_LIST_PROJECT_HISTORY_KIND_PROJECT_SETTINGS = 5,
  HOLDER_LIST_PROJECT_HISTORY_KIND_UNKNOWN = 6,
  HOLDER_LIST_PROJECT_HISTORY_KIND_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_project_history_kind;

/* Return bounded, cursor-paginated Git activities for a project.
 * Each commit groups its changed paths by Holder object kind. Unrecognised paths remain visible as
 * unknown. A missing decryption key is HistoryKeyUnavailable; other history read failures are
 * HistoryUnavailable. limit: NULL for 50. cursor: A full commit OID from next_cursor. May be NULL.
 * kind: Only activities affecting this object kind. The zero value is null.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE,
 * HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE, HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_list_project_history(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_list_project_history_kind kind,
    holder_arena* arena,
    const holder_project_history_page** out_project_history_page,
    holder_error** out_error
);

/* List saved history for a card.
 * Returns commits reachable from the captured project HEAD that changed the card. Adjacent
 * autosaves may be grouped into one displayed entry. limit: NULL for 50. cursor: A full commit ID
 * from next_cursor. May be NULL. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_list_card_history(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_card_history_page** out_card_history_page,
    holder_error** out_error
);

typedef enum holder_compare_card_history_mode {
  HOLDER_COMPARE_CARD_HISTORY_MODE_DEFAULT = 0, /* since */
  HOLDER_COMPARE_CARD_HISTORY_MODE_SINCE = 1,
  HOLDER_COMPARE_CARD_HISTORY_MODE_CHANGE = 2,
  HOLDER_COMPARE_CARD_HISTORY_MODE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_compare_card_history_mode;

/* Compare saved card versions or one revision's change.
 * In since mode, compares the selected before and after snapshots. In change mode, compares the
 * first parent of to_oid with to_oid. A root commit has a previously nonexistent card as its before
 * state; a merge uses only its first parent. to_oid: The ending revision, or the change to inspect.
 * from_oid: Required in since mode; ignored in change mode. May be NULL.
 * mode: Compare two snapshots or one introduced change.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REVISION_AMBIGUOUS,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_compare_card_history(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* to_oid,
    const char* from_oid,
    holder_compare_card_history_mode mode,
    holder_arena* arena,
    const holder_card_history_comparison** out_card_history_comparison,
    holder_error** out_error
);

/* Read a card snapshot at a selected revision, including an explicit absent state.
 * oid: The revision containing the card snapshot.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REVISION_AMBIGUOUS,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_get_card_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* oid,
    holder_arena* arena,
    const holder_card_history_snapshot** out_card_history_snapshot,
    holder_error** out_error
);

/* Restore a card to a saved snapshot.
 * Restores the complete snapshot as a new commit, preserving the old history. Lifecycle rules still
 * apply: restoring a trashed snapshot promotes live children, and restoring a live snapshot places
 * the card under a reachable parent. oid: The revision containing the snapshot to restore. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REVISION_AMBIGUOUS, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_UNAVAILABLE,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_card_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* card_id,
    const char* oid,
    holder_arena* arena,
    const holder_card_history_restore_result** out_card_history_restore_result,
    holder_error** out_error
);

/* List saved metadata revisions for a resource.
 * Returns commits reachable from project HEAD whose first-parent change created or removed the
 * resource or changed its type, label or metadata, as well as explicit metadata restores. Asset and
 * placement changes alone do not make a metadata revision. The resource need not be present at
 * HEAD. A page can be empty with a continuation cursor. limit: NULL for 50. cursor: A full commit
 * ID from next_cursor. May be NULL. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_list_resource_history(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_resource_history_page** out_resource_history_page,
    holder_error** out_error
);

/* Read a resource snapshot at a selected revision, including an explicit absent state.
 * oid: The revision containing the resource snapshot.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REVISION_AMBIGUOUS,
 * HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE, HOLDER_ERROR_HISTORY_RESPONSE_TOO_LARGE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_get_resource_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const char* oid,
    holder_arena* arena,
    const holder_resource_history_snapshot** out_resource_history_snapshot,
    holder_error** out_error
);

/* Restore saved metadata to an existing resource.
 * Replaces the resource's type, label and complete metadata as a new commit, preserving previous
 * revisions. Keeps the resource's current assets, placements and links. The resource must exist
 * both now and at the selected revision. A successful restore is recorded even when the selected
 * metadata already matches. oid: The revision containing the snapshot to restore. Errors:
 * HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_REVISION_AMBIGUOUS, HOLDER_ERROR_HISTORY_KEY_UNAVAILABLE,
 * HOLDER_ERROR_HISTORY_UNAVAILABLE, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_resource_history_snapshot(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const char* oid,
    holder_arena* arena,
    const holder_resource_history_restore_result** out_resource_history_restore_result,
    holder_error** out_error
);

/* Read the private choice of who I am in this project.
 * If unset, offer existing people or create one on request. Never infer a choice from a name.
 * Wait for a saved person to sync before using their ID as asserted_by.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_my_identity(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_my_identity** out_my_identity,
    holder_error** out_error
);

/* Remember who I am in this project privately in Home, or on this device until Home is ready.
 * A stale choice is a conflict. This never changes the person, any claims or Git author details.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_CONFLICT.
 */
int holder_set_my_identity(
    holder_context* context,
    const char* project_id,
    const holder_my_identity_choice* choice,
    holder_arena* arena,
    const holder_my_identity** out_my_identity,
    holder_error** out_error
);

typedef enum holder_get_my_commit_author_preview {
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_DEFAULT = 0, /* current */
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_CURRENT = 1,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_AUTOMATIC = 2,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_ANONYMOUS = 3,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_GIT = 4,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_GITHUB = 5,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_PSEUDONYM = 6,
  HOLDER_GET_MY_COMMIT_AUTHOR_PREVIEW_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_get_my_commit_author_preview;

/* Show the next save's public Git fields privately, without changing any settings.
 * Preview a different policy before choosing it. A pseudonym preview proposes a random
 * address if this checkout has none. A custom choice supplies both fields directly.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_get_my_commit_author(
    holder_context* context,
    const char* project_id,
    holder_get_my_commit_author_preview preview,
    holder_arena* arena,
    const holder_my_commit_author** out_my_commit_author,
    holder_error** out_error
);

/* Choose future Git credit in this checkout only. No commit, shared claim or access change.
 * A stale revision or changed preview is a conflict. Automatic may disclose a different
 * name or address as accounts, remotes or Git configuration change.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_HISTORY_UNAVAILABLE,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_set_my_commit_author(
    holder_context* context,
    const char* project_id,
    const holder_my_commit_author_choice* choice,
    holder_arena* arena,
    const holder_my_commit_author** out_my_commit_author,
    holder_error** out_error
);

/* Create an unnamed person in this project.
 * Record names as known_as claims. People can share names and need no account.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_CONFLICT.
 */
int holder_create_identity(
    holder_context* context,
    const char* project_id,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
);

/* List people by ID, optionally matching a whole name.
 * Each person appears once. Omit the filter to include unnamed people. A blank filter is invalid.
 * name: Match a name or alias, ignoring case and surrounding whitespace. May be NULL.
 * limit: NULL for 100.
 * cursor: Continue this project's same listing. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_identities(
    holder_context* context,
    const char* project_id,
    const char* name,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_identity_page** out_page,
    holder_error** out_error
);

/* Find people by name, alias or the subject of a linked card.
 * Ignore case and surrounding whitespace for names. Whole names come first, then prefixes at
 * the start of a name, then prefixes starting at later words. Repeat that order for spelling
 * variants ignoring Latin accents and matching straight and curly apostrophes.
 *
 * Search titles, bodies and tags for the phrase. If no live card linked to a person in
 * this project matches it, try all the words in any order on one card. Quotes and words
 * like OR never act as operators. People found only through cards follow by best card
 * relevance. Ties use identity ID. A mention does not establish expertise.
 * project_id: The project to search.
 * q: The start of any word in a name or alias, or words remembered from a linked card.
 * limit: NULL for 20.
 * cursor: Continue the same project and query. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_search_identities(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_identity_search_hit_page** out_page,
    holder_error** out_error
);

/* Catch up on one person from explicit project records.
 * Give ordered RFC 3339 seconds with offsets. Calendar days use the written dates of the bounds.
 * Recent card links and Resource claims use source updates. Meeting participants need kind meeting
 * and a matching occurred or start date. Neither participation nor a scheduled start proves
 * attendance. For outstanding meetings without any occurred date, starts from since up to but
 * excluding as_of are unconfirmed. Starts from as_of through until are upcoming. A start today
 * without a time stays upcoming all day. Check both recorded_days and recorded_instants for the
 * latest recorded meeting. Compare matching dates in the caller's time zone. A calendar day has no
 * time of day. Open responsibilities and promises include overdue and undated work outside the
 * window. Milestone ties use ascending milestone ID. The more list identifies truncated sections.
 *
 * Supply viewer_id to narrow meetings and promises to two people. Without it, never assume the
 * caller is the other party. Open the returned cards, Resources and claims to check the evidence.
 * since: Start of recent activity, inclusive.
 * as_of: End of recent activity and start of upcoming meetings, inclusive.
 * until: End of upcoming meetings, inclusive.
 * viewer_id: Require this co-participant or opposite promise role. May be NULL.
 * limit: Maximum items in each section. NULL for 5.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_identity_briefing(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const char* since,
    const char* as_of,
    const char* until,
    const char* viewer_id,
    const int32_t* limit,
    holder_arena* arena,
    const holder_identity_briefing** out_identity_briefing,
    holder_error** out_error
);

/* Read one person. A withdrawn preferred name keeps its ID but no longer supplies a display name.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_identity(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
);

/* List the cards that refer to a person in this project, newest link first.
 * Group by kind to distinguish authorship, mentions and subject matter. Open each card by
 * source_id. Purged cards never appear. An Identity missing from this project is not found.
 * include_deleted: Include links from cards in the trash.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_identity_backlinks(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    bool include_deleted,
    holder_arena* arena,
    const holder_link_list** out_link_list,
    holder_error** out_error
);

/* Choose or clear a person's display name, keeping all their aliases.
 * A stale choice is a conflict. The new name must be a live text claim about this person.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_CONFLICT.
 */
int holder_set_preferred_name(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const holder_preferred_name* choice,
    holder_arena* arena,
    const holder_identity** out_identity,
    holder_error** out_error
);

/* Record a name, fact, relationship or correction with its own ID.
 * Names must contain a non-whitespace character. Holder keeps the original spelling.
 * References must be in this project. A correction cites the original without withdrawing it.
 * Record independent accounts separately, even when they agree.
 * Use confirm_git_author for git_author claims. The exact text is Name <email> on an Identity.
 * Use propose_identity_match and decide_identity_match for same_person_as and same_person_decision.
 * These two properties require undated claims without corrects. Withdraw a mistaken one by ID.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_CONFLICT.
 */
int holder_add_claim(
    holder_context* context,
    const char* project_id,
    const holder_new_claim* claim,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

/* Read a claim by ID, including a withdrawn claim or one whose evidence is no longer available.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_claim(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

typedef enum holder_list_claims_object_type {
  HOLDER_LIST_CLAIMS_OBJECT_TYPE_IDENTITY = 1,
  HOLDER_LIST_CLAIMS_OBJECT_TYPE_CARD = 2,
  HOLDER_LIST_CLAIMS_OBJECT_TYPE_RESOURCE = 3,
  HOLDER_LIST_CLAIMS_OBJECT_TYPE_CLAIM = 4,
  HOLDER_LIST_CLAIMS_OBJECT_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_claims_object_type;

typedef enum holder_list_claims_scope {
  HOLDER_LIST_CLAIMS_SCOPE_DEFAULT = 0, /* about */
  HOLDER_LIST_CLAIMS_SCOPE_ABOUT = 1,
  HOLDER_LIST_CLAIMS_SCOPE_INCOMING = 2,
  HOLDER_LIST_CLAIMS_SCOPE_RELATIONSHIPS = 3,
  HOLDER_LIST_CLAIMS_SCOPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_claims_scope;

/* Read claims about an object, incoming relationships or relationships in either direction.
 * Pages are ordered by claim ID, including withdrawn assertions and references to unavailable
 * objects. A relationship to the same object appears once. limit: NULL for 100. cursor: Continue
 * for the same project, object and scope. May be NULL. Errors: HOLDER_ERROR_NOT_FOUND,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_claims(
    holder_context* context,
    const char* project_id,
    holder_list_claims_object_type object_type,
    const char* object_id,
    holder_list_claims_scope scope,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
);

/* Review recorded Git authors, one observation per commit, newest first in project history order.
 * Repeated authors retain their individual commit IDs and author times. No host lookup is made.
 * limit: NULL for 50.
 * cursor: Continue the same project's commit walk. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_list_git_authors(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_git_author_observation_page** out_page,
    holder_error** out_error
);

/* Group a page of local commits by contributor, resolving every pair at its own author time.
 * Walk from HEAD in the same order as list_git_authors. Combine pages by identity_id for resolved
 * people and by state, name and email otherwise. Counts and date ranges cover this page only.
 * limit: Commits to examine before grouping. NULL for 200.
 * cursor: Resume this project's contributor walk. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_HISTORY_UNAVAILABLE.
 */
int holder_list_git_contributors(
    holder_context* context,
    const char* project_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_git_contributor_page** out_git_contributor_page,
    holder_error** out_error
);

/* Record the user's explicit Git author association. This creates a git_author text claim on the
 * person. Use the exact name and email from list_git_authors. Both must be nonblank with no angle
 * brackets or line breaks. Never infer consent or account ownership from an address. Use
 * withdraw_claim to undo. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_confirm_git_author(
    holder_context* context,
    const char* project_id,
    const holder_git_author_confirmation* confirmation,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

/* Apply a confirmed contributor review after checking HEAD and each pair's live evidence.
 * Review commits with list_git_authors, resolve_git_author and list_git_author_claims.
 * On conflict preview again. A correction can change the person or dates for the same pair.
 * A withdrawal alone takes no new person, period, reviewer or source. No private choice changes.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_HISTORY_UNAVAILABLE,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_apply_git_author_review(
    holder_context* context,
    const char* project_id,
    const holder_git_author_review* review,
    holder_arena* arena,
    const holder_git_author_review_result** out_git_author_review_result,
    holder_error** out_error
);

/* Inspect unwithdrawn Git author associations in claim ID order, including past and future periods.
 * identity_id: Only this person's associations. May be NULL.
 * limit: NULL for 100.
 * cursor: Continue the same listing. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_git_author_claims(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
);

/* List explicit account claims about people in this project, in claim ID order.
 * Only unwithdrawn account values applicable at as_of. These associations confer no access and
 * establish no authorship. Compare account IDs only within their service and host.
 * as_of: When the association must apply, in Unix seconds.
 * limit: NULL for 100.
 * cursor: Continue the same project and time. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_contributor_accounts(
    holder_context* context,
    const char* project_id,
    int64_t as_of,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
);

/* Resolve the exact author pair at the commit's author time using only explicit project claims.
 * Competing people remain ambiguous. The fallback holder@localhost always stays unknown.
 * Contact details, host logins, the current remote and same-person links never assign commits.
 * name: Exact Git author name.
 * email: Exact Git author email.
 * authored_at: Author time in Unix seconds.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_resolve_git_author(
    holder_context* context,
    const char* project_id,
    const char* name,
    const char* email,
    int64_t authored_at,
    holder_arena* arena,
    const holder_git_author_resolution** out_git_author_resolution,
    holder_error** out_error
);

/* Propose that two project records describe one person. This records a same_person_as claim.
 * A proposal alone never joins the records. Keep the returned claim_id to confirm, decline or
 * withdraw it. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_propose_identity_match(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    const holder_identity_match_proposal* proposal,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

/* Record an explicit confirmation or decline of a live same_person_as proposal.
 * Never infer a decision from a name, email address or account. Conflicting decisions stay
 * disputed. Use withdraw_claim on a decision to undo it or on its proposal to retire all its
 * decisions. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_decide_identity_match(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    const holder_identity_match_review* review,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

/* Find the records currently treated as one person and the evidence for each link.
 * Follow confirmed pairs in either direction, including chains and cycles. A decline blocks that
 * direct pair, even with a confirmation. Other confirmed paths can still connect its endpoints. Use
 * get_claim to inspect sources. Read each member separately for its original cards and commitments.
 * Grouping changes no IDs, private choices, attribution or permissions.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_get_identity_group(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_arena* arena,
    const holder_identity_group** out_identity_group,
    holder_error** out_error
);

/* Record one person's role on a Resource without editing the Resource.
 * Only link a person explicitly identified by the caller. A spelling alone cannot identify someone.
 * A cited credit must match the current metadata. Open the returned source claim for its exact
 * text. For disputed authorship add independent claims. Supply replaces only to correct a specific
 * match. The new claim cites the withdrawn original in corrects. Use withdraw_claim to retract
 * without replacing. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED,
 * HOLDER_ERROR_CONFLICT.
 */
int holder_add_resource_attribution(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    const holder_new_resource_attribution* attribution,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

typedef enum holder_list_resource_attributions_role {
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_NONE = 0, /* null */
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_CREATOR = 1,
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_SENDER = 2,
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_RECIPIENT = 3,
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_DEPICTED_PERSON = 4,
  HOLDER_LIST_RESOURCE_ATTRIBUTIONS_ROLE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_resource_attributions_role;

/* List active attributions on this Resource in claim ID order, one per assertion.
 * Open each target Identity and follow source for evidence. Independent assertions may disagree.
 * Read the Resource itself for the original credit order.
 * role: Only this role. The zero value is null.
 * limit: NULL for 100.
 * cursor: Continue for the same Resource and role. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_resource_attributions(
    holder_context* context,
    const char* project_id,
    const char* resource_id,
    holder_list_resource_attributions_role role,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
);

typedef enum holder_list_identity_attributions_role {
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_NONE = 0, /* null */
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_CREATOR = 1,
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_SENDER = 2,
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_RECIPIENT = 3,
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_DEPICTED_PERSON = 4,
  HOLDER_LIST_IDENTITY_ATTRIBUTIONS_ROLE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_list_identity_attributions_role;

/* List this person's active Resource attributions in claim ID order, one per assertion.
 * Open the subject Resource for the work and follow source for evidence. Withdrawn claims and
 * unavailable Resources are absent. Use list_claims for the full history.
 * role: Only this role. The zero value is null.
 * limit: NULL for 100.
 * cursor: Continue for the same person and role. May be NULL.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_identity_attributions(
    holder_context* context,
    const char* project_id,
    const char* identity_id,
    holder_list_identity_attributions_role role,
    const int32_t* limit,
    const char* cursor,
    holder_arena* arena,
    const holder_claim_page** out_page,
    holder_error** out_error
);

/* Withdraw one assertion without deleting it or changing any other assertions.
 * Repeating this operation returns the same record. A withdrawn name stops matching name searches.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED, HOLDER_ERROR_CONFLICT.
 */
int holder_withdraw_claim(
    holder_context* context,
    const char* project_id,
    const char* claim_id,
    holder_arena* arena,
    const holder_claim** out_claim,
    holder_error** out_error
);

/* List a project's trashed cards and AI messages.
 * A project that is not registered has an empty Trash.
 * project_id: The project whose Trash is listed.
 * type: card, ai_message, or all; an unknown type lists nothing. May be NULL.
 * Errors: HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_list_trash(
    holder_context* context,
    const char* project_id,
    const char* type,
    holder_arena* arena,
    const holder_trash_item_list** out_trash_item_list,
    holder_error** out_error
);

typedef enum holder_empty_trash_type {
  HOLDER_EMPTY_TRASH_TYPE_DEFAULT = 0, /* all */
  HOLDER_EMPTY_TRASH_TYPE_CARD = 1,
  HOLDER_EMPTY_TRASH_TYPE_AI_MESSAGE = 2,
  HOLDER_EMPTY_TRASH_TYPE_ALL = 3,
  HOLDER_EMPTY_TRASH_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_empty_trash_type;

/* Permanently remove a project's trashed items.
 * An empty or unregistered project succeeds without changes. Old Git revisions of cards remain
 * available. project_id: The project whose Trash is emptied. type: Which item kinds to remove.
 * Errors: HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_empty_trash(
    holder_context* context,
    const char* project_id,
    holder_empty_trash_type type,
    holder_arena* arena,
    const holder_trash_empty_result** out_trash_empty_result,
    holder_error** out_error
);

typedef enum holder_delete_trash_item_type {
  HOLDER_DELETE_TRASH_ITEM_TYPE_CARD = 1,
  HOLDER_DELETE_TRASH_ITEM_TYPE_AI_MESSAGE = 2,
  HOLDER_DELETE_TRASH_ITEM_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_delete_trash_item_type;

/* Permanently remove a trashed item by its global ID (legacy route).
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_NOT_TRASHED, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_delete_trash_item(
    holder_context* context,
    holder_delete_trash_item_type type,
    const char* id,
    holder_arena* arena,
    const holder_trash_delete_result** out_trash_delete_result,
    holder_error** out_error
);

typedef enum holder_delete_project_trash_item_type {
  HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_CARD = 1,
  HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_AI_MESSAGE = 2,
  HOLDER_DELETE_PROJECT_TRASH_ITEM_TYPE_MAX_ENUM =
      0x7FFFFFFF /* Makes every int a valid value, so bad ones can be rejected. */
} holder_delete_project_trash_item_type;

/* Permanently remove a trashed item from the named project.
 * Old Git revisions of cards remain available.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_NOT_TRASHED, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_delete_project_trash_item(
    holder_context* context,
    const char* project_id,
    holder_delete_project_trash_item_type type,
    const char* id,
    holder_arena* arena,
    const holder_trash_delete_result** out_trash_delete_result,
    holder_error** out_error
);

/* Search a project's cards, ordered by relevance, best first.
 * project_id: The project to search.
 * q: An SQLite FTS5 query for card titles and bodies.
 * limit: NULL for 20.
 */
int holder_search_cards(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_card_list** out_search_card_list,
    holder_error** out_error
);

/* Find live cards by their attached image and PDF text, once per card, best match first.
 * q: An SQLite FTS5 query for attachment text.
 * limit: NULL for 20.
 */
int holder_search_attachment_cards(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_card_list** out_search_card_list,
    holder_error** out_error
);

/* Find live cards with exactly this title, ordered by card ID.
 * title: The literal, case-sensitive card title.
 * limit: NULL for 20.
 */
int holder_search_cards_by_exact_title(
    holder_context* context,
    const char* project_id,
    const char* title,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_card_summary_list** out_card_summary_list,
    holder_error** out_error
);

/* Search a project's AI messages, ordered by relevance, best first.
 * project_id: The project to search.
 * q: An SQLite FTS5 query for AI message content.
 * limit: NULL for 20.
 */
int holder_search_ai_messages(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_message_list** out_search_message_list,
    holder_error** out_error
);

/* Search a project's resources, ordered by relevance, best first.
 * project_id: The project to search.
 * q: An SQLite FTS5 query for resource labels, types, and metadata.
 * limit: NULL for 20.
 */
int holder_search_resources(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_resource_list** out_search_resource_list,
    holder_error** out_error
);

/* Search extracted and translated PDF pages in a project, ordered by relevance, best first.
 * project_id: The project to search.
 * q: An SQLite FTS5 query applied to each PDF page.
 * limit: NULL for 20.
 */
int holder_search_pdf_pages(
    holder_context* context,
    const char* project_id,
    const char* q,
    const int32_t* limit,
    int32_t offset,
    holder_arena* arena,
    const holder_search_pdf_match_list** out_search_pdf_match_list,
    holder_error** out_error
);

/* Count how often terms occur across a project's live cards.
 * Counts words and numbers in each card's title and body, as search indexes them, by the
 * forms tokenize's stems scheme gives them in the language; stopwords are counted too.
 * Counts are kept on this device, never in project files, and brought up to date as they
 * are read, so a read may take a while after many changes. It stops counting when its
 * budget runs out, two seconds unless asked for less, and says so; the work done is kept.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_term_statistics(
    holder_context* context,
    const holder_term_statistics_request* request,
    holder_arena* arena,
    const holder_term_statistics** out_term_statistics,
    holder_error** out_error
);

/* Find the phrases that best say what a card is about, among its project's cards.
 * Reads the card's title and body as search indexes them, the body as Markdown and the title
 * weighed as a top heading, and finds phrases as extract_keyphrases does. Each word then
 * counts for more the rarer it is across the project's cards, by term statistics: a word
 * on every card says little about this one. Rarity covers the cards counted so far, as
 * get_term_statistics counts them. A missing or trashed card is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_get_card_keyphrases(
    holder_context* context,
    const holder_card_keyphrases_request* request,
    holder_arena* arena,
    const holder_card_keyphrases** out_card_keyphrases,
    holder_error** out_error
);

/* Find cards similar to a card among its project's cards.
 * Compares the words and numbers in cards' titles and bodies, as get_term_statistics counts
 * them, words rarer in the project weighing more. Tags listed in a card's front matter don't
 * count. Every card returned shares a telling word with this one, but they are not promised
 * to be the most similar in the project: in a large one, a closer card may be missed. How
 * cards are found may change between versions. AI cards and threads are not returned, as in the
 * main lists, but this card may be one. A missing or trashed card is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_find_similar_cards(
    holder_context* context,
    const holder_similar_cards_request* request,
    holder_arena* arena,
    const holder_similar_cards** out_similar_cards,
    holder_error** out_error
);

/* Suggest tags and links for a card from its project's own tags and card titles.
 * Reads the card as get_card_keyphrases does and finds where its words, by tokenize's stems
 * scheme, run as a project tag's words or another live card's title does, next to each
 * other within a sentence. AI cards and threads are not suggested as links. A tag's words are its
 * last part, split at - and _; a title has at most eight words. Words within the card's own tags
 * are left out, as are tags it carries, itself, and cards it already links to. A title of one word
 * matches only as written, ignoring case. Exact matches come first, then those whose words are
 * rarer across the project, by term statistics, and that occur more often and earlier, the title
 * counting three times.
 *
 * Tags that similar cards carry are suggested too, whether or not the card mentions them.
 * Of the ten cards find_similar_cards gives, at least two must carry the tag, and theirs
 * must be at least 30% of the ten's scores added up, or 40% when fewer than 1,000 cards are
 * counted. A missing or trashed card is not found.
 * Errors: HOLDER_ERROR_NOT_FOUND.
 */
int holder_suggest_card_connections(
    holder_context* context,
    const holder_card_connections_request* request,
    holder_arena* arena,
    const holder_card_connections** out_card_connections,
    holder_error** out_error
);

/* List the devices that use the person's Home, oldest first.
 * Each lists itself when Home syncs, so there are none before that, or without a Home. Those that
 * were taken off the list aren't here. Errors: HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED.
 */
int holder_list_home_devices(
    holder_context* context,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
);

/* Take a device off the list, on all of the person's devices once Home has synced. Returns those
 * that are left. That doesn't lock it out, and it keeps what it has. To keep a lost one from
 * getting more, the person has to block it on the Git server. The device this is asked on is a
 * Conflict. Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED,
 * HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_remove_home_device(
    holder_context* context,
    const char* device_id,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
);

/* Put a device back on the list, when it was taken off by mistake. Returns the whole list.
 * Errors: HOLDER_ERROR_NOT_FOUND, HOLDER_ERROR_KEYRING_UNAVAILABLE, HOLDER_ERROR_KEY_MISSING,
 * HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_restore_home_device(
    holder_context* context,
    const char* device_id,
    holder_arena* arena,
    const holder_home_device_list** out_home_device_list,
    holder_error** out_error
);

/* Say what this device calls itself, for the list of devices in Home.
 * Call it whenever the app starts. Core then lists the device at Home's next sync. ssh_key is the
 * fingerprint of the device's own SSH key, if it has one. ssh_key: May be NULL.
 */
int holder_name_this_device(
    holder_context* context,
    const char* name,
    const char* ssh_key,
    holder_error** out_error
);

/* Read where a code scanned from another device leads, without the network.
 * Ask the person whether that is their own Home before joining it: what is on this device would
 * move into it. A Conflict if this device already has this Home. Its own may sync somewhere else:
 * use_project_as_home says what happens to it then. What isn't one of these codes is
 * InvalidArgument. Errors: HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE.
 */
int holder_read_home_code(
    holder_context* context,
    const char* code,
    holder_arena* arena,
    const holder_home_to_join** out_home_to_join,
    holder_error** out_error
);

/* Ask the device that showed the code to let this one join, and wait for the network.
 * Not ready to use: the fixes for its security review haven't been checked yet. After an error,
 * asking again with the same code is safe. A new code ends the earlier attempt. The attempt is this
 * context's, and goes with it. A Git server that shows another key than the code has is a Conflict.
 * AccessDenied means that the server is the right one, but the person has to let this device in
 * there first. Errors: HOLDER_ERROR_ACCESS_DENIED, HOLDER_ERROR_CONFLICT,
 * HOLDER_ERROR_KEYRING_UNAVAILABLE.
 */
int holder_ask_to_join_home(
    holder_context* context,
    const char* code,
    const char* device_name,
    holder_error** out_error
);

/* Look for the other device's answer, and wait for the network. Call it every few seconds.
 * confirmed is whether the person has said that their other device says this one can open Home now.
 * Pass false until the progress has needs_confirming.
 *
 * Once it returns the project, the attempt is over: sync that project, then call
 * use_project_as_home. If the app is stopped in between, ensure_home_project does the last step
 * when the cards are here. A Conflict when this context isn't joining a Home, when somebody else
 * answered the code too, or when what came isn't a Home this device can take: it never replaces a
 * key that is here. Errors: HOLDER_ERROR_CONFLICT, HOLDER_ERROR_KEYRING_UNAVAILABLE,
 * HOLDER_ERROR_KEY_MISSING, HOLDER_ERROR_DATA_CORRUPTED, HOLDER_ERROR_REPOSITORY_LOCKED.
 */
int holder_check_joining_home(
    holder_context* context,
    bool confirmed,
    holder_arena* arena,
    const holder_home_join_progress** out_home_join_progress,
    holder_error** out_error
);

/* Forget the attempt to join a Home, if there is one. The other device's code stays until it's
 * closed. */
int holder_stop_joining_home(holder_context* context, holder_error** out_error);

#ifdef __cplusplus
}
#endif

#endif
