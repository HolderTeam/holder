#pragma once

#include "api/Contract.h"
#include "model/Resource.h"
#include "platform/Db.h"

namespace holder::resource {

inline constexpr auto translation_suppression_type = "translation_suppression";

// The PDF a translation was made from, for search; nullopt for other translations.
std::optional<holder::contract::ExtractionSource> pdf_translation_attachment(
    const holder::model::Resource& translation
);

/// Whether text from this extraction operation can be translated automatically.
bool translatable_operation(const std::string& operation);

std::optional<holder::contract::DocumentRevision> automatic_translation_source(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id,
    const std::string& target_language = "en"
);

void save_automatic_translation(
    holder_context& context,
    const std::string& project_id,
    const holder::contract::NewTranslation& translation
);

struct TranslationTitleRefresh {
  std::string translation_id;
  holder::contract::DocumentRevision source;
  std::string source_title;
  std::string target_language;
};

std::vector<TranslationTitleRefresh> pending_translation_titles(
    holder::platform::Db& db,
    const std::string& project_id,
    const std::string& extraction_id
);

bool save_translation_title(
    holder_context& context,
    const std::string& project_id,
    const TranslationTitleRefresh& refresh,
    const std::string& title
);

// For an extraction whose record moves to another project: the IDs of its automatic translation,
// and of the note that nobody wants it, before and after.
std::vector<std::pair<std::string, std::string>> translation_ids_after_move(
    const std::string& from_project,
    const std::string& from_extraction,
    const std::string& to_project,
    const std::string& to_extraction,
    const std::string& language
);
std::optional<std::string> translation_language(const holder::model::Resource& translation);
// The version of the text a translation was made from; nullopt for anything else.
std::optional<holder::contract::DocumentRevision> translation_source(
    const holder::model::Resource& translation
);
void set_translation_revision(holder::model::Resource& translation, const std::string& revision);

std::optional<std::string> automatic_translation_suppression_id(
    const holder::model::Resource& translation
);

std::optional<holder::model::ResourceBundle> automatic_translation_deletion_record(
    const holder::model::Resource& translation,
    long long now
);

} // namespace holder::resource
