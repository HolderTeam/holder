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

std::optional<std::string> automatic_translation_suppression_id(
    const holder::model::Resource& translation
);

std::optional<holder::model::ResourceBundle> automatic_translation_deletion_record(
    const holder::model::Resource& translation,
    long long now
);

} // namespace holder::resource
