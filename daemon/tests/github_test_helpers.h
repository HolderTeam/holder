#pragma once

#include "github/GitHubClient.h"

#include <deque>
#include <string>
#include <utility>
#include <vector>

namespace holder::test {

// Answers a GitHubClient's requests in order, and keeps them.
struct FakeGitHub {
  std::deque<holder::github::HttpResponse> answers;
  std::vector<holder::github::HttpRequest> requests;
  std::vector<std::string> tokens;

  void answer(int status, std::string body = "") {
    holder::github::HttpResponse response;
    response.status = status;
    response.body = std::move(body);
    answers.push_back(std::move(response));
  }

  holder::github::GitHubClient client() {
    return {
        [this](const holder::github::HttpRequest& request, const std::string& token) {
          requests.push_back(request);
          tokens.push_back(token);
          if (answers.empty()) throw holder::github::TransportError("no connection");
          auto response = std::move(answers.front());
          answers.pop_front();
          return response;
        },
        [this] {
          return "token-" + std::to_string(tokens.size() + 1);
        },
    };
  }
};

} // namespace holder::test
