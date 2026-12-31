-- schema.sql (schema version 27)
-- Local-first Holder schema: projects, identities, claims, cards, links, milestones, resources, AI and FTS5.
-- The app/server is responsible for keeping FTS tables in sync (no triggers in v0.1).

PRAGMA foreign_keys = ON;

-- ----------------------------
-- Projects
-- ----------------------------
CREATE TABLE IF NOT EXISTS projects (
  project_id  TEXT PRIMARY KEY,          -- UUID
  name        TEXT NOT NULL,
  root_path   TEXT NOT NULL,             -- absolute path on disk
  git_remote_url TEXT NULL,              -- optional git remote (origin)
  git_provider   TEXT NULL,              -- optional provider label
  privacy_mode   TEXT NOT NULL DEFAULT 'encrypted_git', -- 'encrypted_git' | 'plain'
  project_key_id TEXT NULL,              -- keyring identifier (no secret bytes in DB)
  id_scheme      TEXT NOT NULL DEFAULT 'uuid4', -- 'uuid4' | 'uuid7'
  created_at  INTEGER NOT NULL,          -- unix epoch seconds (or ms, but be consistent)
  updated_at  INTEGER NOT NULL,
  CHECK(privacy_mode IN ('encrypted_git', 'plain')),
  CHECK(id_scheme IN ('uuid4', 'uuid7'))
);

CREATE INDEX IF NOT EXISTS idx_projects_updated
  ON projects(updated_at);

-- Project-scoped people and assertions. Only live names have a folded lookup key.
CREATE TABLE IF NOT EXISTS identities (
  project_id   TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
  identity_id  TEXT NOT NULL,
  record_json  TEXT NOT NULL,
  PRIMARY KEY(project_id, identity_id)
) WITHOUT ROWID;

CREATE TABLE IF NOT EXISTS claims (
  project_id    TEXT NOT NULL REFERENCES projects(project_id) ON DELETE CASCADE,
  claim_id      TEXT NOT NULL,
  subject_type  TEXT NOT NULL,
  subject_id    TEXT NOT NULL,
  property      TEXT NOT NULL,
  target_type   TEXT,
  target_id     TEXT,
  name_key      TEXT,
  record_json   TEXT NOT NULL,
  PRIMARY KEY(project_id, claim_id)
) WITHOUT ROWID;

CREATE INDEX IF NOT EXISTS idx_claims_subject
  ON claims(project_id, subject_type, subject_id, property);
CREATE INDEX IF NOT EXISTS idx_claims_target
  ON claims(project_id, target_type, target_id, property) WHERE target_id IS NOT NULL;
CREATE INDEX IF NOT EXISTS idx_claims_name
  ON claims(project_id, name_key, subject_id) WHERE name_key IS NOT NULL;
CREATE INDEX IF NOT EXISTS idx_claims_git_author
  ON claims(project_id, json_extract(record_json, '$.value.text'), claim_id)
  WHERE subject_type = 'identity' AND property = 'git_author';
CREATE INDEX IF NOT EXISTS idx_claims_git_listing
  ON claims(project_id, claim_id)
  WHERE subject_type = 'identity' AND property = 'git_author';

-- At offset zero store the whole name search key. Later rows hold its words.
-- Byte offsets are in claims.name_key and the search key respectively.
CREATE TABLE IF NOT EXISTS claim_name_words (
  project_id TEXT NOT NULL,
  claim_id   TEXT NOT NULL,
  start_byte INTEGER NOT NULL,
  search_byte INTEGER NOT NULL,
  word_key   TEXT NOT NULL,
  PRIMARY KEY(project_id, claim_id, start_byte),
  FOREIGN KEY(project_id, claim_id) REFERENCES claims(project_id, claim_id) ON DELETE CASCADE
) WITHOUT ROWID;
CREATE INDEX IF NOT EXISTS idx_claim_name_words_prefix
  ON claim_name_words(project_id, word_key);

-- ----------------------------
-- cards
-- ----------------------------
CREATE TABLE IF NOT EXISTS cards (
  card_id        TEXT PRIMARY KEY,       -- UUID
  project_id     TEXT NOT NULL,
  title          TEXT NOT NULL,
  title_key      TEXT NOT NULL DEFAULT '', -- the title folded for caseless order and lookup (core's caseless_key)
  rel_path       TEXT NOT NULL,          -- path relative to project root (e.g. cards/ab/cd/<uuid>.md)
  parent_card_id TEXT NULL,              -- folder-like nesting (optional)
  sort_key       REAL NOT NULL DEFAULT 0.0, -- manual ordering within a parent scope
  created_at     INTEGER NOT NULL,
  updated_at     INTEGER NOT NULL,
  deleted_at     INTEGER NULL,
  card_type      TEXT NULL,              -- as in the card's file; NULL for a plain card

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(parent_card_id) REFERENCES cards(card_id) ON DELETE SET NULL
);

-- card_id breaks updated_at ties for keyset pagination, so pages need no sort step.
CREATE INDEX IF NOT EXISTS idx_cards_project_updated
  ON cards(project_id, updated_at, card_id);

-- The cards made in a window of time, as the calendar lists them, with card_id for ties.
CREATE INDEX IF NOT EXISTS idx_cards_project_created
  ON cards(project_id, created_at, card_id);

-- card_id breaks sort_key ties, so a level's pages and a card's sibling neighbours need no
-- sort step.
CREATE INDEX IF NOT EXISTS idx_cards_project_parent_sort
  ON cards(project_id, parent_card_id, sort_key, card_id);

-- Root and children collection pages, in card_id and updated order, without scanning the
-- whole project for a parent's cards.
CREATE INDEX IF NOT EXISTS idx_cards_project_parent_card_id
  ON cards(project_id, parent_card_id, card_id);

CREATE INDEX IF NOT EXISTS idx_cards_project_parent_updated
  ON cards(project_id, parent_card_id, updated_at, card_id);

CREATE INDEX IF NOT EXISTS idx_cards_project_title
  ON cards(project_id, title);

-- Titles ignoring case: title order, and a reference that matches only ignoring case.
CREATE INDEX IF NOT EXISTS idx_cards_project_title_key
  ON cards(project_id, title_key, card_id);

CREATE INDEX IF NOT EXISTS idx_cards_project_card_id
  ON cards(project_id, card_id);

-- Ensure rel_path uniqueness within a project (so file mapping stays sane)
CREATE UNIQUE INDEX IF NOT EXISTS uq_cards_project_relpath
  ON cards(project_id, rel_path);

-- ----------------------------
-- card links
-- ----------------------------
-- Stores explicit directed edges between items. Used for:
-- - wiki-style links
-- - backlinks
-- - arbitrary relationships
CREATE TABLE IF NOT EXISTS card_links (
  project_id    TEXT NOT NULL,
  from_card_id  TEXT NOT NULL,
  to_card_id    TEXT NOT NULL,
  to_type       TEXT NOT NULL,           -- 'card' | 'ai_message' | 'ai_thread' | 'resource'
  kind          TEXT NOT NULL,           -- e.g. 'wiki', 'ref', 'tag', 'related'
  label         TEXT NULL,
  created_at    INTEGER NOT NULL,
  target_project_id TEXT NULL,          -- null means the source project

  FOREIGN KEY(project_id)   REFERENCES projects(project_id) ON DELETE CASCADE
);

-- A null target_project_id means project_id. An expression index makes the
-- effective target project part of link identity without changing that contract.
CREATE UNIQUE INDEX IF NOT EXISTS idx_card_links_identity
  ON card_links(project_id, from_card_id, to_card_id, to_type, kind,
                COALESCE(target_project_id, project_id));

CREATE INDEX IF NOT EXISTS idx_card_links_from
  ON card_links(project_id, from_card_id);

CREATE INDEX IF NOT EXISTS idx_card_links_to
  ON card_links(project_id, to_card_id);

CREATE INDEX IF NOT EXISTS idx_card_links_external_target
  ON card_links(target_project_id, to_card_id, to_type, project_id);

-- ----------------------------
-- Card tags: a disposable index over the tags listed in card front matter and the
-- #tags written in card bodies. Card files are the source of truth; it is rebuilt from them,
-- same as cards_fts and card_links.
-- ----------------------------
CREATE TABLE IF NOT EXISTS card_tags (
  project_id  TEXT NOT NULL,
  card_id     TEXT NOT NULL,
  tag         TEXT NOT NULL,             -- normalized lowercase
  created_at  INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id)       ON DELETE CASCADE,

  PRIMARY KEY(project_id, card_id, tag)
);

-- Tag-filtered collection pages walk this in card_id order.
CREATE INDEX IF NOT EXISTS idx_card_tags_tag
  ON card_tags(project_id, tag, card_id);

CREATE INDEX IF NOT EXISTS idx_card_tags_card
  ON card_tags(project_id, card_id);

-- ----------------------------
-- Milestones: a user-defined point or span of time significant to a Card.
-- Serialized into the card's own front matter, same as card_links; this table is a
-- rebuildable index over that, same as card_tags and card_links.
-- ----------------------------
CREATE TABLE IF NOT EXISTS milestones (
  milestone_id  TEXT PRIMARY KEY,         -- UUID
  project_id    TEXT NOT NULL,
  card_id       TEXT NOT NULL,
  kind          TEXT NULL,                -- e.g. 'Deadline', 'Appointment', 'Birthday' -- vocabulary, not schema
  description   TEXT NULL,
  created_at    INTEGER NOT NULL,
  updated_at    INTEGER NOT NULL,
  outcome TEXT NOT NULL DEFAULT 'outstanding'
    CHECK(outcome IN ('outstanding', 'completed', 'cancelled', 'skipped')),

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id)       ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_milestones_project_card
  ON milestones(project_id, card_id);
CREATE INDEX IF NOT EXISTS idx_milestones_resolved
  ON milestones(project_id, card_id) WHERE outcome <> 'outstanding';

-- Roles may repeat. Position preserves the card front matter's sequence order.
-- A date has no timezone; a datetime is RFC 3339 with an offset and has an indexed UTC epoch.
CREATE TABLE IF NOT EXISTS milestone_dates (
  milestone_id       TEXT NOT NULL,
  position           INTEGER NOT NULL,
  role               TEXT NOT NULL CHECK(length(role) > 0),
  date_value         TEXT NULL,
  datetime_value     TEXT NULL,
  at_epoch           INTEGER NULL,
  PRIMARY KEY(milestone_id, position),
  FOREIGN KEY(milestone_id) REFERENCES milestones(milestone_id) ON DELETE CASCADE,
  CHECK ((date_value IS NOT NULL) + (datetime_value IS NOT NULL) = 1),
  CHECK ((date_value IS NOT NULL AND at_epoch IS NULL) OR
         (date_value IS NULL AND at_epoch IS NOT NULL))
);
CREATE INDEX IF NOT EXISTS idx_milestone_dates_day
  ON milestone_dates(role, date_value, milestone_id);
CREATE INDEX IF NOT EXISTS idx_milestone_dates_instant
  ON milestone_dates(role, at_epoch, milestone_id);

-- People can arrive after the card during sync. Resolve their IDs within the
-- owning milestone's project without losing a temporarily unavailable reference.
CREATE TABLE IF NOT EXISTS milestone_people (
  milestone_id TEXT NOT NULL,
  position     INTEGER NOT NULL,
  identity_id  TEXT NOT NULL,
  role         TEXT NOT NULL CHECK(role IN ('participant', 'responsible', 'promised_to')),
  PRIMARY KEY(milestone_id, position),
  UNIQUE(milestone_id, identity_id, role),
  FOREIGN KEY(milestone_id) REFERENCES milestones(milestone_id) ON DELETE CASCADE
);
CREATE INDEX IF NOT EXISTS idx_milestone_people_identity
  ON milestone_people(identity_id, role, milestone_id);

-- ----------------------------
-- Project Resources: rebuildable projection of Git manifests
-- ----------------------------
CREATE TABLE IF NOT EXISTS resources (
  resource_id  TEXT PRIMARY KEY,
  project_id   TEXT NOT NULL,
  type         TEXT NOT NULL,
  label        TEXT NOT NULL,
  created_at   INTEGER NOT NULL,
  updated_at   INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_resources_project
  ON resources(project_id);

CREATE INDEX IF NOT EXISTS idx_resources_project_type
  ON resources(project_id, type);

CREATE TABLE IF NOT EXISTS resource_metadata (
  resource_id  TEXT NOT NULL,
  property     TEXT NOT NULL,
  value_index  INTEGER NOT NULL,
  value        TEXT NOT NULL,

  FOREIGN KEY(resource_id) REFERENCES resources(resource_id) ON DELETE CASCADE,
  PRIMARY KEY(resource_id, property, value_index)
);

CREATE INDEX IF NOT EXISTS idx_resource_metadata_property
  ON resource_metadata(property, value);

CREATE TABLE IF NOT EXISTS storage_locations (
  location_id  TEXT PRIMARY KEY,
  project_id   TEXT NOT NULL,
  name         TEXT NOT NULL,
  provider     TEXT NOT NULL,
  config_json  TEXT NOT NULL,
  created_at   INTEGER NOT NULL,
  updated_at   INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_storage_locations_project
  ON storage_locations(project_id, updated_at DESC);

CREATE TABLE IF NOT EXISTS assets (
  asset_id          TEXT PRIMARY KEY,
  resource_id       TEXT NOT NULL,
  project_id        TEXT NOT NULL,
  original_filename TEXT NOT NULL,
  media_type        TEXT NOT NULL,
  byte_size         INTEGER NOT NULL,
  plaintext_sha256  TEXT NOT NULL,
  created_at        INTEGER NOT NULL,
  updated_at        INTEGER NOT NULL,

  FOREIGN KEY(resource_id) REFERENCES resources(resource_id) ON DELETE CASCADE,
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  CHECK(byte_size >= 0)
);

CREATE INDEX IF NOT EXISTS idx_assets_resource
  ON assets(resource_id, updated_at DESC);

CREATE INDEX IF NOT EXISTS idx_assets_project_hash
  ON assets(project_id, plaintext_sha256);

CREATE TABLE IF NOT EXISTS asset_placements (
  placement_id     TEXT PRIMARY KEY,
  asset_id         TEXT NOT NULL,
  location_id      TEXT NOT NULL,
  object_key       TEXT NOT NULL,
  encoding         TEXT NOT NULL,
  stored_byte_size INTEGER NOT NULL,
  stored_sha256    TEXT NOT NULL,
  created_at       INTEGER NOT NULL,

  FOREIGN KEY(asset_id) REFERENCES assets(asset_id) ON DELETE CASCADE,
  FOREIGN KEY(location_id) REFERENCES storage_locations(location_id) ON DELETE RESTRICT,
  UNIQUE(location_id, object_key),
  CHECK(stored_byte_size >= 0)
);

CREATE INDEX IF NOT EXISTS idx_asset_placements_asset
  ON asset_placements(asset_id);

CREATE INDEX IF NOT EXISTS idx_asset_placements_location
  ON asset_placements(location_id);

-- ----------------------------
-- AI threads + messages
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_threads (
  thread_id   TEXT PRIMARY KEY,          -- UUID
  project_id  TEXT NOT NULL,
  card_id     TEXT NULL,                 -- optional attachment to a card/card
  title       TEXT NOT NULL,
  created_at  INTEGER NOT NULL,
  updated_at  INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id)       ON DELETE SET NULL
);

CREATE INDEX IF NOT EXISTS idx_ai_threads_project_updated
  ON ai_threads(project_id, updated_at);

CREATE INDEX IF NOT EXISTS idx_ai_threads_card
  ON ai_threads(card_id);

CREATE TABLE IF NOT EXISTS ai_messages (
  message_id  TEXT PRIMARY KEY,          -- UUID
  thread_id   TEXT NOT NULL,
  role        TEXT NOT NULL,             -- 'user' | 'assistant'
  source      TEXT NOT NULL,             -- 'local' | 'manual_paste' | 'other'
  provider    TEXT NULL,                 -- e.g. 'Ollama', 'ChatGPT', 'Claude', 'Gemini', 'Perplexity'
  model       TEXT NULL,                 -- free-text model id/name
  content     TEXT NOT NULL,             -- markdown
  created_at  INTEGER NOT NULL,
  deleted_at  INTEGER NULL,
  prompt_hash TEXT NULL,                 -- used to correlate "export prompt" -> "paste response"
  meta_json   TEXT NULL,                 -- future-proof (citations, token counts, etc.)

  FOREIGN KEY(thread_id) REFERENCES ai_threads(thread_id) ON DELETE CASCADE
);

CREATE INDEX IF NOT EXISTS idx_ai_messages_thread_time
  ON ai_messages(thread_id, created_at);

CREATE INDEX IF NOT EXISTS idx_ai_messages_deleted
  ON ai_messages(deleted_at);

CREATE INDEX IF NOT EXISTS idx_ai_messages_prompt_hash
  ON ai_messages(prompt_hash);

-- ----------------------------
-- AI runs (routing/execution metadata)
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_runs (
  run_id       TEXT PRIMARY KEY,         -- UUID
  project_id   TEXT NULL,
  thread_id    TEXT NULL,
  message_id   TEXT NULL,                -- assistant message created by the run
  mode         TEXT NOT NULL,            -- 'auto' | 'model'
  prompt       TEXT NOT NULL,
  context_json TEXT NULL,                -- serialized context snapshot
  router_model TEXT NULL,
  ranked_json  TEXT NULL,                -- ranked candidates + scores
  policy_trace_json TEXT NULL,           -- structured routing/degradation trace
  chosen_model TEXT NULL,
  status       TEXT NOT NULL,            -- 'started' | 'completed' | 'failed'
  error        TEXT NULL,
  created_at   INTEGER NOT NULL,
  updated_at   INTEGER NOT NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE SET NULL,
  FOREIGN KEY(thread_id)  REFERENCES ai_threads(thread_id) ON DELETE SET NULL,
  FOREIGN KEY(message_id) REFERENCES ai_messages(message_id) ON DELETE SET NULL
);

CREATE INDEX IF NOT EXISTS idx_ai_runs_project_time
  ON ai_runs(project_id, created_at);

CREATE INDEX IF NOT EXISTS idx_ai_runs_thread_time
  ON ai_runs(thread_id, created_at);

-- ----------------------------
-- AI local model configuration (global)
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_local_model_config (
  key          TEXT PRIMARY KEY,         -- always 'global'
  fast_model   TEXT NULL,
  strong_model TEXT NULL,
  deep_model   TEXT NULL,
  updated_at   INTEGER NOT NULL
);

-- ----------------------------
-- AI runner configuration
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_runners (
  runner_id   TEXT PRIMARY KEY,
  name        TEXT NOT NULL,
  kind        TEXT NOT NULL,
  base_url    TEXT NULL,
  source      TEXT NOT NULL,
  enabled     INTEGER NOT NULL,
  created_at  INTEGER NOT NULL,
  updated_at  INTEGER NOT NULL
);

-- ----------------------------
-- Cloud provider credentials
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_provider_credentials (
  provider   TEXT PRIMARY KEY,          -- provider key, e.g. chocolatefactory
  api_key_preview TEXT NOT NULL,        -- masked preview only; raw secret lives in SecretStore
  created_at INTEGER NOT NULL,
  updated_at INTEGER NOT NULL
);

-- ----------------------------
-- Cloud provider runtime settings
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_provider_settings (
  provider   TEXT PRIMARY KEY,          -- provider key, e.g. chocolatefactory
  enabled    INTEGER NOT NULL,          -- 0/1 runtime toggle for provider availability
  updated_at INTEGER NOT NULL
);

-- ----------------------------
-- Cloud quota usage events
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_cloud_usage_events (
  event_id         TEXT PRIMARY KEY,     -- UUID
  provider         TEXT NOT NULL,
  model_id         TEXT NOT NULL,
  prompt_tokens    INTEGER NOT NULL,
  response_tokens  INTEGER NOT NULL,
  total_tokens     INTEGER NOT NULL,
  created_at       INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_ai_cloud_usage_provider_model_time
  ON ai_cloud_usage_events(provider, model_id, created_at);

CREATE INDEX IF NOT EXISTS idx_ai_cloud_usage_time
  ON ai_cloud_usage_events(created_at);

-- ----------------------------
-- Cloud model cooldown/error state
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_cloud_model_cooldowns (
  provider       TEXT NOT NULL,
  model_id       TEXT NOT NULL,
  failure_count  INTEGER NOT NULL,
  cooldown_until INTEGER NOT NULL,
  last_error     TEXT NULL,
  updated_at     INTEGER NOT NULL,
  PRIMARY KEY(provider, model_id)
);

CREATE INDEX IF NOT EXISTS idx_ai_cloud_cooldowns_until
  ON ai_cloud_model_cooldowns(cooldown_until);

-- ----------------------------
-- Thread compaction state (rolling summary + pinned facts)
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_thread_compaction_state (
  thread_id                  TEXT PRIMARY KEY,
  rolling_summary            TEXT NULL,
  pinned_facts_json          TEXT NULL,  -- JSON array of short strings
  last_compacted_message_id  TEXT NULL,
  updated_at                 INTEGER NOT NULL,

  FOREIGN KEY(thread_id) REFERENCES ai_threads(thread_id) ON DELETE CASCADE
);

-- ----------------------------
-- AI nudges
-- ----------------------------
CREATE TABLE IF NOT EXISTS ai_nudges (
  nudge_id           TEXT PRIMARY KEY,
  kind               TEXT NOT NULL,
  project_id         TEXT NOT NULL,
  card_id            TEXT NULL,
  title              TEXT NOT NULL,
  body               TEXT NOT NULL,
  meta_json          TEXT NOT NULL DEFAULT '{}',
  basis_fingerprint  TEXT NULL,
  basis_commit       TEXT NULL,
  created_at         INTEGER NOT NULL,
  dismissed_at       INTEGER NULL,

  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE,
  FOREIGN KEY(card_id)    REFERENCES cards(card_id) ON DELETE SET NULL
);

CREATE INDEX IF NOT EXISTS idx_ai_nudges_project_created
  ON ai_nudges(project_id, created_at);

CREATE INDEX IF NOT EXISTS idx_ai_nudges_project_card_created
  ON ai_nudges(project_id, card_id, created_at);

-- ----------------------------
-- Full-text search (FTS5)
-- ----------------------------
-- Contentless FTS: server maintains rows explicitly.
-- Store IDs as UNINDEXED columns for join-back.
--
-- cards: index title + body, and tags listed in the front matter, separated by spaces
CREATE VIRTUAL TABLE IF NOT EXISTS cards_fts USING fts5(
  card_id    UNINDEXED,
  project_id UNINDEXED,
  title,
  body,
  tags,
  tokenize = 'unicode61'
);

-- AI messages: index content
-- We include project_id for easy scoping without extra joins.
CREATE VIRTUAL TABLE IF NOT EXISTS ai_fts USING fts5(
  message_id UNINDEXED,
  thread_id  UNINDEXED,
  project_id UNINDEXED,
  content,
  tokenize = 'unicode61'
);

-- Resources: index descriptive metadata, including saved extraction text.
CREATE VIRTUAL TABLE IF NOT EXISTS resources_fts USING fts5(
  resource_id UNINDEXED,
  project_id  UNINDEXED,
  label,
  type,
  metadata,
  tokenize = 'unicode61'
);

-- Saved PDF passages, one row per page.
CREATE VIRTUAL TABLE IF NOT EXISTS pdf_pages_fts USING fts5(
  resource_id UNINDEXED,
  project_id UNINDEXED,
  metadata,
  source_resource_id UNINDEXED,
  asset_id UNINDEXED,
  source_hash UNINDEXED,
  page_number UNINDEXED,
  tokenize = 'unicode61'
);

-- ----------------------------
-- Card text revisions (derived; never in project files)
-- ----------------------------
-- How many times each card's search text changed: FtsIndexer raises it on every card upsert and
-- delete, so a reindex can tell a card saved meanwhile. Rows outlive their cards, so a revision
-- never repeats. search_row is the card's rowid in cards_fts, which can't look one up by card.
-- body_start is the bytes that row's body has above the card's own: its prompt, if it has one.
CREATE TABLE IF NOT EXISTS card_text_revisions (
  card_id    TEXT PRIMARY KEY,
  revision   INTEGER NOT NULL,
  search_row INTEGER, -- NULL without a row there.
  body_start INTEGER NOT NULL DEFAULT 0
) WITHOUT ROWID;

-- ----------------------------
-- Term statistics (derived; never in project files)
-- ----------------------------
-- One set of counts per project and tokeniser: segmenter, language's primary subtag ('' for
-- none), scheme version and Unicode version. Totals describe exactly the cards in term_set_cards.
CREATE TABLE IF NOT EXISTS term_sets (
  set_id          INTEGER PRIMARY KEY AUTOINCREMENT, -- Never reused: a lookup holds it.
  project_id      TEXT NOT NULL,
  segmenter       TEXT NOT NULL,
  language        TEXT NOT NULL,
  version         INTEGER NOT NULL,
  unicode_version TEXT NOT NULL,
  card_count      INTEGER NOT NULL DEFAULT 0,
  term_count      INTEGER NOT NULL DEFAULT 0,
  occurrences     INTEGER NOT NULL DEFAULT 0,
  used            INTEGER NOT NULL,
  UNIQUE(project_id, segmenter, language, version, unicode_version),
  FOREIGN KEY(project_id) REFERENCES projects(project_id) ON DELETE CASCADE
);

-- The cards a set has counted, each at the text revision it counted.
CREATE TABLE IF NOT EXISTS term_set_cards (
  set_id   INTEGER NOT NULL,
  card_id  TEXT NOT NULL,
  revision INTEGER NOT NULL,
  terms    INTEGER NOT NULL, -- Its rows in term_card_counts, so saves can be sized.
  PRIMARY KEY(set_id, card_id),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;

-- Each counted card's terms.
CREATE TABLE IF NOT EXISTS term_card_counts (
  set_id      INTEGER NOT NULL,
  card_id     TEXT NOT NULL,
  term        TEXT NOT NULL,
  occurrences INTEGER NOT NULL,
  PRIMARY KEY(set_id, card_id, term),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;

-- Each term's totals over a set's counted cards.
CREATE TABLE IF NOT EXISTS term_totals (
  set_id      INTEGER NOT NULL,
  term        TEXT NOT NULL,
  cards       INTEGER NOT NULL,
  occurrences INTEGER NOT NULL,
  PRIMARY KEY(set_id, term),
  FOREIGN KEY(set_id) REFERENCES term_sets(set_id) ON DELETE CASCADE
) WITHOUT ROWID;

-- ----------------------------
-- A tiny schema version table (handy for migrations)
-- ----------------------------
CREATE TABLE IF NOT EXISTS schema_version (
  version INTEGER NOT NULL
);

-- Initialize schema version to 27 if empty
INSERT INTO schema_version(version)
SELECT 27
WHERE NOT EXISTS (SELECT 1 FROM schema_version);
