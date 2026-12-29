"""Core's table of card types and their traits, generated from the contract's resource types."""

from __future__ import annotations

import json

from compiler.ir import ContractView
from generators.clang_format import clang_format
from generators.common import header_lines

PATH = "core/src/card/CardTypes.h"


def generate_card_types(contract: ContractView) -> str:
    types = [view for view in contract.resource_types if view.resource == "Card"]
    traits = [trait for view in types[:1] for trait in [*view.traits, *view.without]]
    lines = ["#pragma once", "",
             *header_lines(["interface/cards"], "The types of card, and the traits each has.", "cpp"),
             "#include <array>", "#include <optional>", "#include <string>", "#include <string_view>", "",
             "namespace holder::card {", "", f"enum class CardTrait {{ {', '.join(traits)} }};", "",
             "struct CardType {", "  std::string_view name; // Empty for a plain card.", "  unsigned traits;", "};", "",
             "constexpr unsigned trait_bit(CardTrait trait) { return 1U << static_cast<unsigned>(trait); }", ""]
    for view in types:
        if view.name is not None:
            lines.append(f"inline constexpr std::string_view k{view.name.title().replace('_', '')}CardType = "
                         f"{json.dumps(view.name)};")
    lines += ["", f"inline constexpr std::array<CardType, {len(types)}> kCardTypes{{{{"]
    for view in types:
        bits = " | ".join(f"trait_bit(CardTrait::{trait})" for trait in view.traits)
        lines += [f"    // {view.doc}", *(f"    // Not {trait}: {reason}" for trait, reason in view.without.items()),
                  f"    {{{json.dumps(view.name or '')}, {bits}}},"]
    lines += ["}};", "",
              "/// Whether cards of [type], none for a plain card, have [trait]. A type this version doesn't know",
              "/// has only the traits every type has.",
              "inline bool has_trait(const std::optional<std::string>& type, CardTrait trait) {",
              "  auto shared = ~0U;", "  for (const auto& known : kCardTypes) {",
              "    if (known.name == (type ? std::string_view(*type) : std::string_view()))",
              "      return (known.traits & trait_bit(trait)) != 0;", "    shared &= known.traits;", "  }",
              "  return (shared & trait_bit(trait)) != 0;", "}", "", "} // namespace holder::card", ""]
    return clang_format("\n".join(lines), PATH)
