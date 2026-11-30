// Independent stand-in runtime. Its only JSON behavior comes from generated code.
#include "api/generated/DaemonRoutes.h"
#include <cassert>

namespace holder::api {
StorageLocationListResponse get_locations(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string project_id
) {
  ++db.calls;
  if (project_id == "empty") return {true, {}, std::nullopt};
  holder::contract::ProjectStorageLocation location{};
  location.location_id = "local";
  location.project_id = std::move(project_id);
  location.provider = holder::contract::ProjectStorageLocationProvider::LocalDirectory;
  location.bound = true;
  return {true, {std::move(location)}, std::string("local")};
}

LocationActionResponse put_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string id,
    LocationBindingRequest request
) {
  ++db.calls;
  if (id == "missing") throw LocationNotFound{};
  if (id == "unavailable") throw SecretStoreUnavailable{};
  if (id == "broken") throw std::runtime_error("runtime failure");
  LocationActionResponse result{
      true,
      {id, false, std::optional<std::string>(request.preview.value_or("Configured")), request.proof}
  };
  if (id == "null") result.data.binding_preview.emplace();
  if (id == "omitted") result.data.binding_preview.reset();
  return result;
}

LocationActionResponse put_locations_preferred(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    PreferredLocationRequest request
) {
  ++db.calls;
  if (request.project_id == "unavailable") throw SecretStoreUnavailable{};
  if (request.project_id != "p" || request.location_id != "local") throw LocationNotFound{};
  return {true, {std::move(request.location_id), std::nullopt, std::nullopt, std::nullopt}};
}

LocationActionResponse delete_locations_location_id_binding(
    holder::platform::Db& db,
    holder::privacy::SecretStore*,
    std::string location_id
) {
  ++db.calls;
  if (location_id == "unavailable") throw SecretStoreUnavailable{};
  if (location_id == "missing") throw LocationNotFound{};
  return {true, {std::move(location_id), std::nullopt, std::nullopt, std::nullopt}};
}
} // namespace holder::api

int main() {
  struct Context {
    holder::platform::Db db;
    holder::privacy::SecretStore* secret_store = nullptr;
  } context;
  const auto call = [&](std::string id, std::string body) {
    const auto result =
        daemon_http::dispatch("PUT", "/locations/" + id + "/binding", body, context);
    assert(result);
    return *result;
  };
  const auto result = call("location", R"({"values":{},"proof":true})");
  assert(result.status == 200);
  assert(result.body.at("data").at("proof") == true);
  assert(result.body.at("data").at("bound") == false);
  assert(result.body.at("data").at("binding_preview") == "Configured");
  assert(call("location", R"({"values":{}})").body.at("data").at("proof") == true);
  assert(call("location", R"({"values":{},"proof":false})").body.at("data").at("proof") == false);
  assert(!call("location", R"({"values":{},"proof":null})").body.at("data").contains("proof"));
  assert(
      call("location", R"({"values":{},"preview":""})").body.at("data").at("binding_preview") == ""
  );
  assert(call("null", R"({"values":{}})").body.at("data").at("binding_preview").is_null());
  assert(!call("omitted", R"({"values":{}})").body.at("data").contains("binding_preview"));
  assert(call("missing", R"({"values":{}})").status == 404);
  const auto unavailable = call("unavailable", R"({"values":{}})");
  assert(unavailable.status == 503);
  assert(unavailable.body.at("error").at("code") == "secret_store_unavailable");
  const auto broken = call("broken", R"({"values":{}})");
  assert(broken.status == 500 && broken.body.at("error").at("code") == "internal_error");
  const auto previous_calls = context.db.calls;
  for (const auto* body :
       {R"({})",
        R"({"values":[]})",
        R"({"values":{"secret":42}})",
        R"({"values":{},"preview":null})",
        R"({"values":{},"unexpected":true})",
        R"({"values":{"secret":"bad\u0000text"}})"}) {
    const auto bad = call("location", body);
    assert(bad.status == 400 && bad.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == previous_calls);
  assert(!daemon_http::dispatch("PATCH", "/locations/location/binding", "{}", context));
  assert(!daemon_http::dispatch("PUT", "/unrelated", "{}", context));

  const auto list = [&](const char* target) {
    const auto result = daemon_http::dispatch("GET", target, "", context);
    assert(result);
    return *result;
  };
  const auto locations = list("/locations?project_id=a%2Bb");
  assert(locations.status == 200 && locations.body.at("ok") == true);
  assert(locations.body.at("preferred_location_id") == "local");
  const auto& location = locations.body.at("data").at(0);
  assert(location.at("project_id") == "a+b");
  assert(location.at("provider") == "local_directory" && location.at("bound") == true);
  const auto empty = list("/locations?project_id=empty");
  assert(empty.body.at("preferred_location_id").is_null());
  assert(empty.body.at("data") == nlohmann::json::array());

  const auto valid_calls = context.db.calls;
  const auto missing = list("/locations");
  assert(missing.status == 400);
  assert(missing.body.at("error").at("message") == "missing query parameter: project_id");
  for (const auto* path :
       {"/locations?project_id=",
        "/locations?project_id=p&project_id=q",
        "/locations?project_id=p&extra=q",
        "/locations?project_id=%ZZ"}) {
    const auto bad = list(path);
    assert(bad.status == 400 && bad.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == valid_calls);

  const auto prefer = [&](const char* body) {
    const auto result = daemon_http::dispatch("PUT", "/locations/preferred", body, context);
    assert(result);
    return *result;
  };
  const auto preferred = prefer(R"({"project_id":"p","location_id":"local"})");
  assert(preferred.status == 200 && preferred.body.at("ok") == true);
  assert(preferred.body.at("data") == nlohmann::json({{"location_id", "local"}}));
  const auto wrong_project = prefer(R"({"project_id":"other","location_id":"local"})");
  assert(wrong_project.status == 404 && wrong_project.body.at("error").at("code") == "not_found");
  const auto unavailable_preference = prefer(R"({"project_id":"unavailable","location_id":"local"})"
  );
  assert(unavailable_preference.status == 503);
  assert(unavailable_preference.body.at("error").at("code") == "secret_store_unavailable");

  const auto preference_calls = context.db.calls;
  for (const auto* body :
       {R"({})",
        R"({"project_id":"p","location_id":null})",
        R"({"project_id":"p","location_id":"local","extra":true})"}) {
    const auto invalid = prefer(body);
    assert(invalid.status == 400 && invalid.body.at("error").at("code") == "invalid_argument");
  }
  assert(context.db.calls == preference_calls);

  const auto unbind = [&](const char* path) {
    const auto result = daemon_http::dispatch("DELETE", path, "", context);
    assert(result);
    return *result;
  };
  const auto unbound = unbind("/locations/local%20files/binding");
  assert(unbound.status == 200 && unbound.body.at("ok") == true);
  assert(unbound.body.at("data") == nlohmann::json({{"location_id", "local files"}}));
  const auto unknown_location = unbind("/locations/missing/binding");
  assert(
      unknown_location.status == 404 && unknown_location.body.at("error").at("code") == "not_found"
  );
  const auto unavailable_binding = unbind("/locations/unavailable/binding");
  assert(unavailable_binding.status == 503);
  assert(unavailable_binding.body.at("error").at("code") == "secret_store_unavailable");
  const auto binding_calls = context.db.calls;
  assert(unbind("/locations/local/binding?extra=true").status == 400);
  assert(unbind("/locations/%ZZ/binding").status == 400);
  assert(unbind("/locations/%FF/binding").status == 400);
  assert(unbind("/locations/%00/binding").status == 400);
  assert(context.db.calls == binding_calls);
}
