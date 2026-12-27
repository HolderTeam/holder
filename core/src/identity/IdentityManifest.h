#pragma once

#include "model/Identity.h"

#include <string>

namespace holder::identity {

std::string identity_rel_path(const std::string& id);
std::string claim_rel_path(const std::string& id);
bool is_identity_record_path(const std::string& path);

std::string render_identity(const model::Identity& person);
std::string render_claim(const model::Claim& claim);
model::Identity parse_identity(const std::string& bytes);
model::Claim parse_claim(const std::string& bytes);

} // namespace holder::identity
