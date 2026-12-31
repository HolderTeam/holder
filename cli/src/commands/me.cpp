#include "commands/Commands.h"

#include "commands/Support.h"

#include <iostream>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace holder::cli {
namespace {

using Json = nlohmann::json;
using Verb = boost::beast::http::verb;

constexpr const char* usage =
    "Usage:\n"
    "  holderctl me [--json]   Show your private choice for this project\n"
    "  holderctl me choose     Choose an existing person or create one\n"
    "  holderctl me clear      Forget the private choice\n"
    "  holderctl me link       Link a recorded Git author to your person\n"
    "  holderctl me unlink     Withdraw one of your own Git author links\n"
    "Linking shares a claim with the project. It never changes Git settings or commits.\n";

std::string ask(const std::string& prompt) {
  std::cout << prompt << std::flush;
  std::string answer;
  if (!std::getline(std::cin, answer)) return {};
  return trim_ascii_whitespace(answer);
}

bool confirm(const std::string& prompt) {
  return ask(prompt + " Type yes to confirm, or press Return to cancel. ") == "yes";
}

std::string pair_text(const Json& author) {
  return author.at("name").get<std::string>() + " <" + author.at("email").get<std::string>() + ">";
}

enum class List { People, Authors, Links };

struct Project {
  const holder::core::Paths& paths;
  std::string base;

  Json request(Verb method, const std::string& path, const Json& body = Json::object()) const {
    return card_api_request(paths, method, base + path, body).at("data");
  }

  std::string label(const Json& person) const {
    const auto claim_id = json_string(person, "preferred_name_claim_id");
    std::string name;
    if (!claim_id.empty()) {
      const auto claim = request(Verb::get, "/claims/" + url_encode_component(claim_id));
      if (!claim.at("withdrawn").get<bool>()) name = json_string(claim.at("value"), "text");
    }
    return (name.empty() ? "(unnamed)" : printable(name)) + "  " +
           printable(json_string(person, "identity_id"));
  }

  std::optional<Json> create_person() const {
    const auto name = ask("Name to share with this project (Return to cancel): ");
    if (name.empty() || !confirm("Create a shared person named " + printable(name) + "?"))
      return {};
    auto person = request(Verb::post, "/identities");
    const auto id = json_string(person, "identity_id");
    // Creation, naming and the private choice are independent writes. Keep the ID
    // visible so a failed later step can be retried without creating a duplicate.
    std::cout << "Created person " << id << '\n';
    const auto claim = request(
        Verb::post,
        "/claims",
        {{"subject", {{"object_type", "identity"}, {"object_id", id}}},
         {"property", "known_as"},
         {"value", {{"kind", "text"}, {"text", name}}}}
    );
    return std::make_optional(request(
        Verb::put,
        "/identities/" + url_encode_component(id) + "/preferred-name",
        {{"expected_claim_id", nullptr}, {"claim_id", claim.at("claim_id")}}
    ));
  }

  // Numbers apply to this page only. Never resolve a choice by a possibly shared name.
  std::optional<Json> select(List list, const std::string& id) const {
    const std::string path = list == List::People    ? "/identities?limit=10"
                             : list == List::Authors ? "/git-authors?limit=100"
                                                     : "/git-authors/claims?limit=20&identity_id=" +
                                                           url_encode_component(id);
    std::set<std::string> shown;
    std::string cursor;
    for (;;) {
      const auto page = request(Verb::get, path + cursor);
      std::vector<Json> choices;
      for (const auto& item : page.at("items")) {
        std::string text;
        if (list == List::People) {
          text = label(item);
        } else if (list == List::Authors) {
          const auto pair = pair_text(item);
          if (!shown.insert(pair).second) continue;
          text = printable(pair) + "  " + json_string(item, "oid");
        } else {
          // Offer only the sort of self-attributed, all-time link made below.
          if (item.at("asserted_by") != id || !item.at("validity").is_null()) continue;
          text = printable(json_string(item.at("value"), "text")) + "  " +
                 json_string(item, "claim_id");
        }
        choices.push_back(item);
        std::cout << choices.size() << "  " << text << '\n';
      }

      const auto next = json_string(page, "next_cursor");
      if (choices.empty() && list != List::People) {
        // A page of repeated saves or other people's claims needs no decision.
        if (!next.empty()) {
          cursor = "&cursor=" + url_encode_component(next);
          continue;
        }
        std::cout
            << (list == List::Links ? "No more links to withdraw.\n" : "No more Git authors.\n");
        return {};
      }
      std::string prompt = choices.empty() ? "" : "Enter a number, ";
      if (list == List::People) prompt += "'new' to create a person, ";
      if (!next.empty()) prompt += "'more' for the next page, ";
      for (;;) {
        const auto answer = ask(prompt + "or Return to cancel: ");
        if (answer.empty()) return {};
        if (list == List::People && answer == "new") return create_person();
        if (!next.empty() && answer == "more") break;
        for (std::size_t i = 0; i < choices.size(); ++i)
          if (answer == std::to_string(i + 1)) return std::make_optional(choices[i]);
        std::cout << "Please choose from this page.\n";
      }
      cursor = "&cursor=" + url_encode_component(next);
    }
  }

  void check_choice(const std::string& id) const {
    const auto now = request(Verb::get, "/my-identity");
    if (now.at("identity_id") != id || !now.at("available").get<bool>())
      throw CliError(
          "conflict",
          "Your project identity changed or is unavailable. Run holderctl me again."
      );
  }

  // An unmatched commit can still use an address that belonged to a different
  // person at another time. Do not add an all-time claim across a handover.
  bool has_link(const std::string& pair) const {
    std::string cursor;
    for (;;) {
      const auto page = request(Verb::get, "/git-authors/claims?limit=100" + cursor);
      for (const auto& claim : page.at("items"))
        if (claim.at("value").at("text") == pair) return true;
      const auto next = json_string(page, "next_cursor");
      if (next.empty()) return false;
      cursor = "&cursor=" + url_encode_component(next);
    }
  }

  void link(const std::string& id) const {
    std::cout << "Choose a name and address only you used. Each pair shows one commit ID.\n";
    const auto selected = select(List::Authors, id);
    if (!selected) return;
    const auto pair = pair_text(*selected);
    if (printable(pair) != pair)
      throw CliError("invalid_author", "This Git author contains control characters.");
    const auto name = json_string(*selected, "name");
    const auto email = json_string(*selected, "email");
    const auto result = request(
        Verb::get,
        "/git-authors/resolve?name=" + url_encode_component(name) + "&email=" +
            url_encode_component(email) + "&authored_at=" + selected->at("authored_at").dump()
    );
    if (result.at("reason") == "holder_fallback" || result.at("reason") == "invalid_author")
      throw CliError(
          "invalid_author",
          "Holder's fallback and incomplete Git authors cannot be linked."
      );
    if (result.at("state") == "ambiguous")
      throw CliError(
          "ambiguous_author",
          "Several people match this author. Review the claims first."
      );
    if (result.at("identity_id") == id) {
      std::cout << "This commit is already linked to you.\n";
      return;
    }
    if (result.at("reason") != "no_matching_claim")
      throw CliError("existing_author", "This commit is already linked to someone else.");

    if (!confirm("Share a claim in your name for all past and future commits by " + pair + "?"))
      return;
    // Check again after the prompt, including claims outside this commit's date.
    if (has_link(pair))
      throw CliError(
          "existing_author",
          "This author has an existing claim. Review the person and dates first."
      );
    check_choice(id);
    const auto claim = request(
        Verb::post,
        "/git-authors/claims",
        {{"identity_id", id}, {"name", name}, {"email", email}, {"asserted_by", id}}
    );
    std::cout << "Shared Git author claim " << json_string(claim, "claim_id")
              << ". Use holderctl me unlink to withdraw it.\n";
  }

  void unlink(const std::string& id) const {
    const auto selected = select(List::Links, id);
    if (!selected) return;
    const auto pair = printable(json_string(selected->at("value"), "text"));
    if (!confirm("Withdraw the shared Git author claim for " + pair + "?")) return;
    check_choice(id);
    request(
        Verb::post,
        "/claims/" + url_encode_component(json_string(*selected, "claim_id")) + "/withdraw"
    );
    std::cout << "Withdrew the claim. Your private choice is unchanged.\n";
  }
};

} // namespace

int command_me(const holder::core::Paths& paths, int argc, char* argv[]) {
  const std::string action = argc > 2 ? argv[2] : "";
  if (action == "--help" || action == "-h") {
    std::cout << usage;
    return 0;
  }
  if (argc > 3 || (!action.empty() && action != "--json" && action != "choose" &&
                   action != "clear" && action != "link" && action != "unlink"))
    throw CliError("invalid_usage", usage, {}, "", 2);

  const auto project_id = read_current_project_id(paths);
  const Project project{paths, "/projects/" + url_encode_component(project_id)};
  const auto response = card_api_request(paths, Verb::get, project.base + "/my-identity");
  if (action == "--json") {
    std::cout << response.dump() << '\n';
    return 0;
  }
  const auto& me = response.at("data");
  const auto& old = me.at("identity_id");
  const auto id = json_string(me, "identity_id");
  const bool available = me.at("available").get<bool>();
  const auto title = json_string(project.request(Verb::get, ""), "name");
  std::cout << "Project " << printable(title) << "  " << printable(project_id) << '\n';
  if (id.empty())
    std::cout << "No private choice yet.\n";
  else if (!available)
    std::cout << "Waiting for person " << printable(id) << " to sync.\n";
  else
    std::cout << "You are "
              << project.label(project.request(Verb::get, "/identities/" + url_encode_component(id))
                 )
              << '\n';

  if (action.empty()) {
    if (id.empty()) std::cout << "Use holderctl me choose to pick a person.\n";
    return 0;
  }
  if (action == "clear") {
    if (!id.empty() && confirm("Clear your private choice? Shared claims will stay in place.")) {
      project.request(
          Verb::put,
          "/my-identity",
          {{"expected_identity_id", old}, {"identity_id", nullptr}}
      );
      std::cout << "Cleared your private choice.\n";
    }
  } else if (action == "choose") {
    if (!id.empty() && !available && !confirm("Replace your choice before it has synced?"))
      return 0;
    std::cout << "Who are you in this project?\n";
    const auto person = project.select(List::People, id);
    if (!person) return 0;
    project.request(
        Verb::put,
        "/my-identity",
        {{"expected_identity_id", old}, {"identity_id", person->at("identity_id")}}
    );
    std::cout
        << "Remembered privately. To review and share Git author details, use holderctl me link.\n";
  } else {
    if (!available)
      throw CliError("identity_unavailable", "Choose a person or wait for sync first.");
    if (action == "link")
      project.link(id);
    else
      project.unlink(id);
  }
  return 0;
}

} // namespace holder::cli
