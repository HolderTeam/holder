#pragma once

#include "model/Card.h"
#include "platform/Db.h"

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace holder::card {

enum class CardPageOrder { CardIdAsc, UpdatedDesc, SortKeyAsc, CreatedDesc, TitleAsc };

struct CardPageCursor {
  std::string card_id;
  std::optional<long long> updated_at;
  std::optional<double> sort_key = std::nullopt;
  std::optional<long long> created_at = std::nullopt;
  std::optional<std::string> title_key = std::nullopt;
};

/// The most a stored title key holds: 1024 bytes of the folded title, at least 256 characters.
inline constexpr std::size_t kTitleKeyBytes = 1024;

/// The title key stored for [title]: its caseless_key, at most kTitleKeyBytes long. Titles that
/// agree that far share a key, and their order falls back to card ID.
std::string title_key(std::string_view title);

/// Where the page after [last] starts, in any order.
CardPageCursor page_cursor_after(const holder::model::Card& last);

/// The live cards around one: by when they were last edited, and among its siblings.
struct CardNeighbourCards {
  std::optional<holder::model::Card> newer;
  std::optional<holder::model::Card> older;
  std::optional<holder::model::Card> next_sibling;
  std::optional<holder::model::Card> previous_sibling;
};

struct CardPageAll {};
struct CardPageRoots {};
struct CardPageChildrenOf {
  std::string card_id;
};

// The SQL condition for the types the main views show, on a card_type column. The names in it are
// the contract's own.
std::string listed_types(const std::string& column);

struct CardPageAnyType {};
struct CardPageListed {}; // The types the main views show.
struct CardPageOfType {
  std::string card_type;
};

struct CardPageQuery {
  std::optional<std::string> tag;
  std::variant<CardPageAll, CardPageRoots, CardPageChildrenOf> parent = CardPageAll{};
  std::variant<CardPageAnyType, CardPageListed, CardPageOfType> type = CardPageAnyType{};
  CardPageOrder order = CardPageOrder::CardIdAsc;
  std::optional<CardPageCursor> cursor;
};

class CardRepo {
 public:
  explicit CardRepo(holder::platform::Db& db);

  void create(const holder::model::Card& card);
  std::optional<holder::model::Card> get(const std::string& card_id) const;
  std::optional<holder::model::Card> find_by_id(
      const std::string& project_id,
      const std::string& card_id,
      holder::model::CardScope scope
  ) const;
  std::vector<holder::model::Card> find_by_id_prefix(
      const std::string& project_id,
      const std::string& prefix,
      holder::model::CardScope scope,
      int limit,
      int offset = 0
  ) const;
  std::vector<holder::model::Card> find_by_exact_title(
      const std::string& project_id,
      const std::string& title,
      holder::model::CardScope scope,
      int limit,
      int offset = 0
  ) const;
  /// Cards whose title equals [title] ignoring case (holder::text::caseless_key), in card ID
  /// order. Checks full titles for candidates that share the indexed title key.
  std::vector<holder::model::Card> find_by_title_ignoring_case(
      const std::string& project_id,
      const std::string& title,
      holder::model::CardScope scope,
      int limit,
      int offset = 0
  ) const;

  std::vector<holder::model::Card> list_roots(const std::string& project_id) const;
  std::vector<holder::model::Card> list_children(
      const std::string& project_id,
      const std::string& parent_card_id
  ) const;
  std::vector<holder::model::Card> list_all(const std::string& project_id) const;
  // Live cards only. Filters apply before keyset pagination; each page reads current state.
  std::vector<holder::model::Card> list_collection_page(
      const std::string& project_id,
      const CardPageQuery& query,
      int limit
  ) const;
  // Stable card_id-ordered page for bulk extraction. after_card_id is an exclusive cursor;
  // nullopt selects the first page. Never includes soft-deleted cards.
  std::vector<holder::model::Card> list_page_by_card_id(
      const std::string& project_id,
      const std::optional<std::string>& after_card_id,
      int limit
  ) const;

  // Cursor-paginated, most-recently-updated first (ties broken by card_id descending, for
  // stable pagination across calls) -- distinct from list_all's sort_key-then-updated_at
  // ordering, which is for normal card-listing UI, not this. Pass std::nullopt for both
  // cursor fields to get the first page; for subsequent pages, pass the last row's own
  // updated_at/card_id back in. Never includes a soft-deleted card. See
  // BACKUP_RESTORE_IMPLEMENTATION_PLAN.md step 1 -- the Android backup snapshot's query.
  std::vector<holder::model::Card> list_recent_page(
      const std::string& project_id,
      const std::optional<long long>& before_updated_at,
      const std::optional<std::string>& before_card_id,
      int limit
  ) const;
  // Live cards of the types the main views show.
  int count_listed(const std::string& project_id) const;
  int count_listed_roots(const std::string& project_id) const;
  // Whether any card outside the trash has a type, so isn't a plain card.
  bool has_types(const std::string& project_id) const;
  /// When a card in the project last changed, its move to the trash included; none without cards.
  std::optional<long long> last_change_at(const std::string& project_id) const;
  int count_listed_children(const std::string& project_id, const std::string& parent_card_id) const;
  int count_children_not_deleted(const std::string& project_id, const std::string& parent_card_id)
      const;
  /// Live cards made from [first] to [last] (inclusive), by when and then by card ID.
  std::vector<holder::model::Card> list_created_between(
      const std::string& project_id,
      long long first,
      long long last
  ) const;
  /// Live cards last changed from [first] to [last], other than by being made, by when and then
  /// by card ID.
  std::vector<holder::model::Card> list_updated_between(
      const std::string& project_id,
      long long first,
      long long last
  ) const;
  /// [card]'s live neighbours in its project. Edit order is updated_at, then card_id, as in
  /// UpdatedDesc pages; sibling order is sort_key, then card_id.
  CardNeighbourCards find_neighbours(const holder::model::Card& card) const;
  // Empty when adding 1.0 cannot produce a finite key strictly after the last sibling.
  std::optional<double> next_sort_key(
      const std::string& project_id,
      const std::optional<std::string>& parent_card_id
  ) const;

  void update_title(const std::string& card_id, const std::string& title, long long updated_at);
  void touch_updated(const std::string& card_id, long long updated_at);
  void soft_delete(const std::string& card_id, long long deleted_at, long long updated_at);
  void restore(const std::string& card_id, long long updated_at);
  void restore_snapshot(const holder::model::Card& card);
  void remove(const std::string& card_id);
  void move(
      const std::string& card_id,
      const std::optional<std::string>& parent_card_id,
      double sort_key,
      long long updated_at
  );

 private:
  holder::platform::Db& db_;
};

} // namespace holder::card
