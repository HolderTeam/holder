#pragma once

#include "model/CardLink.h"

#include <optional>

namespace holder::platform {
class Db;
}

namespace holder::card {

// Whether a link stays listed when deleted items are hidden. A link to a card in another project
// is always listed, since its source owns it even when the target cannot be loaded; a link to a
// missing or trashed local card or AI message is not. Other target types are always listed.
bool link_target_visible(holder::platform::Db& db, const holder::model::CardLink& link);

enum class BacklinkSourceScope { LinkProject, AnyProject };

struct BacklinkSource {
  enum class Type { Card, AiMessage };
  Type type;
  bool deleted;
};

// Resolve card IDs first. A project-bound lookup verifies the card's project or the message's
// thread project before accepting the source.
std::optional<BacklinkSource> resolve_backlink_source(
    holder::platform::Db& db,
    const holder::model::CardLink& link,
    BacklinkSourceScope scope
);

// Whether a backlink's source, a card or an AI message, exists and is not trashed.
bool backlink_source_visible(holder::platform::Db& db, const holder::model::CardLink& link);

} // namespace holder::card
