#pragma once

#include "api/Contract.h"
#include "index/FtsIndexer.h"
#include "model/Card.h"
#include "platform/Db.h"

#include <optional>
#include <string>
#include <vector>

namespace holder::ai {

// A prompt and its reply, which is empty until the run ends and when it fails.
struct Exchange {
  holder::model::Card card;
  holder::contract::CardPrompt prompted;
  std::string reply;
};

// The conversation with this ID, unless it is in the trash.
std::optional<holder::model::Card> find_conversation(
    holder::platform::Db& db,
    const std::string& thread_id
);

// A project's conversations, the last changed first.
std::vector<holder::model::Card> list_conversations(
    holder::platform::Db& db,
    const std::string& project_id
);

// Starts an empty conversation under [card_id], or at the top level. Without [thread_id] it gets a
// new ID. Returns the ID.
std::string start_conversation(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& project_id,
    const std::optional<std::string>& card_id,
    const std::string& title,
    long long now,
    const std::string& thread_id = {}
);

// Renames a conversation that is still called [from]. Anything else leaves it alone.
void rename_conversation(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const std::string& thread_id,
    const std::string& from,
    const std::string& title,
    long long now
);

// A conversation's live AI cards, in order.
std::vector<Exchange> list_exchanges(holder::platform::Db& db, const std::string& thread_id);

// An AI card and its text, unless it is in the trash.
std::optional<Exchange> find_exchange(holder::platform::Db& db, const std::string& card_id);

// A new AI card for [prompted], to go last in a conversation.
Exchange new_exchange(
    holder::platform::Db& db,
    const std::string& thread_id,
    holder::contract::CardPrompt prompted,
    long long now
);
void save_exchange(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const Exchange& exchange
);

// Saves how the run ended on the card its prompt was saved as. False when the card is gone.
bool finish_exchange(
    holder::platform::Db& db,
    holder::index::FtsIndexer* fts,
    const Exchange& exchange,
    long long now
);

} // namespace holder::ai
