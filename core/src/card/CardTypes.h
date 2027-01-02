#pragma once

// Generated from contract/interface (cards) by compiler.
// Do not edit; change the contract, then run make -C contract update.
//
// The types of card, and the traits each has.
#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace holder::card {

enum class CardTrait {
  Versioned,
  Searchable,
  Linkable,
  Trashable,
  Tree,
  Editable,
  Listed,
  Taggable,
  Prompted,
  Runnable
};

struct CardType {
  std::string_view name; // Empty for a plain card.
  unsigned traits;
};

constexpr unsigned trait_bit(CardTrait trait) { return 1U << static_cast<unsigned>(trait); }

inline constexpr std::string_view kAiCardType = "ai";
inline constexpr std::string_view kThreadCardType = "thread";
inline constexpr std::string_view kScriptCardType = "script";

inline constexpr std::array<CardType, 4> kCardTypes{{
    // A plain card, which a person writes.
    // Not Prompted: No prompt produced it.
    // Not Runnable: Python in a card is often only an example. A script is made on purpose.
    {"",
     trait_bit(CardTrait::Versioned) | trait_bit(CardTrait::Searchable) |
         trait_bit(CardTrait::Linkable) | trait_bit(CardTrait::Trashable) |
         trait_bit(CardTrait::Tree) | trait_bit(CardTrait::Editable) |
         trait_bit(CardTrait::Listed) | trait_bit(CardTrait::Taggable)},
    // A prompt and its reply.
    // Not Editable: It records what the model wrote. Copying it to a plain card is how to build on
    // it.
    // Not Listed: It shows in its conversation, so the bot can't fill the main lists.
    // Not Taggable: The tags in a reply are the model's, not the person's.
    // Not Runnable: Code in a reply can be copied to a script.
    {"ai",
     trait_bit(CardTrait::Versioned) | trait_bit(CardTrait::Searchable) |
         trait_bit(CardTrait::Linkable) | trait_bit(CardTrait::Trashable) |
         trait_bit(CardTrait::Tree) | trait_bit(CardTrait::Prompted)},
    // A conversation, whose AI cards are its children.
    // Not Editable: Only its title is meant to be changed.
    // Not Listed: The Assistant lists conversations.
    // Not Taggable: It has no text of its own.
    // Not Prompted: Each of its cards has its own prompt.
    // Not Runnable: It has no text of its own.
    {"thread",
     trait_bit(CardTrait::Versioned) | trait_bit(CardTrait::Searchable) |
         trait_bit(CardTrait::Linkable) | trait_bit(CardTrait::Trashable) |
         trait_bit(CardTrait::Tree)},
    // A small program: a description, and a block of Python.
    // Not Listed: The project's Scripts list it, apart from what the person writes.
    // Not Prompted: A person is responsible for it, whoever wrote it.
    {"script",
     trait_bit(CardTrait::Versioned) | trait_bit(CardTrait::Searchable) |
         trait_bit(CardTrait::Linkable) | trait_bit(CardTrait::Trashable) |
         trait_bit(CardTrait::Tree) | trait_bit(CardTrait::Editable) |
         trait_bit(CardTrait::Taggable) | trait_bit(CardTrait::Runnable)},
}};

/// Whether cards of [type], none for a plain card, have [trait]. A type this version doesn't know
/// has only the traits every type has.
inline bool has_trait(const std::optional<std::string>& type, CardTrait trait) {
  auto shared = ~0U;
  for (const auto& known : kCardTypes) {
    if (known.name == (type ? std::string_view(*type) : std::string_view()))
      return (known.traits & trait_bit(trait)) != 0;
    shared &= known.traits;
  }
  return (shared & trait_bit(trait)) != 0;
}

} // namespace holder::card
