#pragma once

#include <yaml-cpp/yaml.h>

#include <string>

namespace holder::text {

/// Writes [text] to [out] as a value that reads back the same. On its own yaml-cpp turns Unicode's
/// noncharacters, such as U+FFFE, into U+FFFD when it quotes a value; here they are escaped. [text]
/// must be valid UTF-8.
void write_yaml_text(YAML::Emitter& out, const std::string& text);

} // namespace holder::text
