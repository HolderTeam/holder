// Importing local files into a project and writing assets back out, through the built-in local
// directory provider, on a context a host makes from its own services.
#if __has_include(<catch2/catch_test_macros.hpp>)
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#else
#include <catch2/catch.hpp>
#endif

#include "api/Contract.h"
#include "capi/Context.h"
#include "core_test_helpers.h"
#include "git/GitOps.h"
#include "git/GitRepo.h"
#include "history/FirstPush.h"
#include "project/ProjectRepo.h"
#include "project/Rebuilder.h"
#include "resource/DocumentTitle.h"
#include "resource/LocalDirectoryProvider.h"
#include "resource/ResourceRepo.h"
#include "resource/TranslationStore.h"
#include "sync/ProjectSyncOperation.h"

#include <git2.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

namespace {

namespace contract = holder::contract;

class RejectingProvider final : public contract::StorageProvider {
 public:
  explicit RejectingProvider(const std::filesystem::path& root)
      : files(root) {}
  holder::resource::LocalDirectoryProvider files;
  bool reject_put = false;
  bool reject_get = false;
  void put(
      const std::string& key,
      const std::string& source,
      long long size,
      const std::string& hash
  ) override {
    if (reject_put) throw std::invalid_argument("provider rejected upload configuration");
    files.put(key, source, size, hash);
  }
  void get(const std::string& key, const std::string& destination) override {
    if (reject_get) throw std::invalid_argument("provider rejected download configuration");
    files.get(key, destination);
  }
  bool exists(const std::string& key) override { return files.exists(key); }
  void remove(const std::string& key) override { files.remove(key); }
};

struct Host {
  std::filesystem::path dir = holder::test::make_temp_dir();
  holder::test::EnvGuard keys{"HOLDER_TEST_KEYSTORE_DIR", (dir / "keys").string()};
  holder::platform::Db db = holder::test::open_db_with_schema(dir / "holder.db");
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};
  std::string project_id;
  std::string card_id;
  std::string location_id;

  explicit Host(bool encrypted = false) {
    std::filesystem::create_directories(dir / "keys");
    context.data_dir = dir / "data";
    context.projects_root = dir / "projects";
    contract::NewProject project;
    project.name = "Photos";
    project.privacy_mode = encrypted ? contract::NewProjectPrivacyMode::EncryptedGit
                                     : contract::NewProjectPrivacyMode::Plain;
    project_id = contract::create_project(context, project).project_id;
    contract::NewCard card;
    card.title = "Trip";
    card_id = contract::create_card(context, project_id, card).card_id;
    contract::NewStorageLocation location;
    location.project_id = project_id;
    location.name = "Local";
    location.provider = contract::NewStorageLocationProvider::LocalDirectory;
    location_id = contract::create_storage_location(context, location).location_id;
  }

  std::string file(const std::string& name, const std::string& content) {
    const auto path = dir / "source" / name;
    std::filesystem::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << content;
    return path.string();
  }

  contract::AssetImport import(const std::string& source, std::string card = "") {
    return contract::import_asset_file(
        context,
        {project_id, card.empty() ? card_id : card, location_id, source}
    );
  }

  std::string placement(const contract::AssetImport& imported) {
    return contract::get_resource(context, project_id, imported.resource_id)
        .assets.at(0)
        .placements.at(0)
        .placement_id;
  }
};

std::string read(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST_CASE(
    "Host provider argument failures preserve asset metadata and allow retry",
    "[assets][provider-argument-failures]"
) {
  Host host;
  const auto backend = std::make_shared<RejectingProvider>(host.dir / "provider");
  contract::register_storage_provider(contract::RegisterStorageProviderKind::S3Compatible, backend);
  contract::NewStorageLocation location;
  location.project_id = host.project_id;
  location.name = "Host storage";
  location.provider = contract::NewStorageLocationProvider::S3Compatible;
  host.location_id = contract::create_storage_location(host.context, location).location_id;
  const auto source = host.file("notes.txt", "source bytes remain intact");
  const auto project = contract::get_project(host.context, host.project_id);
  holder::git::GitRepo git;
  git.open_existing(project.root_path);
  bool downloading = false;
  SECTION("upload rejects provider configuration") {}
  SECTION("download rejects provider configuration") { downloading = true; }
  if (!downloading) {
    const auto head = git.head_oid();
    backend->reject_put = true;
    REQUIRE_THROWS_AS(host.import(source), contract::InvalidArgument);
    CHECK(holder::resource::ResourceRepo(host.db).list(host.project_id).empty());
    CHECK(contract::list_card_links(host.context, host.project_id, host.card_id, false).empty());
    CHECK(git.head_oid() == head);
    CHECK(read(source) == "source bytes remain intact");
    backend->reject_put = false;
  }
  const auto imported = host.import(source);
  const auto placement = host.placement(imported);
  const auto destination = (host.dir / "download.txt").string();
  if (downloading) {
    const auto head = git.head_oid();
    std::ofstream(destination, std::ios::binary) << "keep existing destination";
    backend->reject_get = true;
    REQUIRE_THROWS_AS(
        contract::retrieve_asset_file(
            host.context,
            imported.resource_id,
            imported.asset_id,
            placement,
            destination
        ),
        contract::InvalidArgument
    );
    CHECK(read(destination) == "keep existing destination");
    CHECK(holder::resource::ResourceRepo(host.db).list(host.project_id).size() == 1);
    CHECK(git.head_oid() == head);
    backend->reject_get = false;
  }
  const auto retrieved = contract::retrieve_asset_file(
      host.context,
      imported.resource_id,
      imported.asset_id,
      placement,
      destination
  );
  CHECK(retrieved.path == destination);
  CHECK(read(destination) == "source bytes remain intact");
  CHECK(read(source) == "source bytes remain intact");
}

TEST_CASE("An imported file is attached to its card and written back out unchanged", "[assets]") {
  Host host;
  const std::u8string filename = u8"caf\u00e9-\u89b3\u5bdf.jpg";
  const auto source_path = host.dir / std::filesystem::path(filename);
  std::ofstream(source_path, std::ios::binary) << "jpeg bytes";
  const auto source = source_path.u8string();
  const auto imported = host.import(std::string(source.begin(), source.end()));
  REQUIRE_FALSE(imported.duplicate_reused);
  REQUIRE(imported.link_created);
  const auto links = contract::list_card_links(host.context, host.project_id, host.card_id, false);
  REQUIRE(links.size() == 1);
  REQUIRE(links[0].target_id == imported.resource_id);
  REQUIRE(links[0].label == std::string(filename.begin(), filename.end()));

  // The same bytes again reuse the resource, and the card already links to it.
  const auto again = host.import(host.file("copy.jpg", "jpeg bytes"));
  REQUIRE(again.duplicate_reused);
  REQUIRE_FALSE(again.link_created);
  REQUIRE(again.resource_id == imported.resource_id);
  const auto matches = contract::search_resources(host.context, host.project_id, "cafe", 20, 0);
  REQUIRE(matches.size() == 1);
  CHECK(matches.front().resource_id == imported.resource_id);
  CHECK(matches.front().label == std::string(filename.begin(), filename.end()));

  const auto destination = (host.dir / "out" / "photo.jpg").string();
  std::filesystem::create_directories(host.dir / "out");
  std::optional<std::string> placement_id;
  SECTION("explicit placement") { placement_id = host.placement(imported); }
  SECTION("default placement") {}
  const auto file = contract::retrieve_asset_file(
      host.context,
      imported.resource_id,
      imported.asset_id,
      placement_id,
      destination
  );
  REQUIRE(file.path == destination);
  REQUIRE(file.original_filename == std::string(filename.begin(), filename.end()));
  REQUIRE(file.byte_size == 10);
  REQUIRE(read(destination) == "jpeg bytes");
}

TEST_CASE("Asset file operations report what is missing or wrong", "[assets]") {
  Host host;
  const auto source = host.file("photo.jpg", "jpeg bytes");
  REQUIRE_THROWS_AS(
      contract::import_asset_file(
          host.context,
          {"missing", host.card_id, host.location_id, source}
      ),
      contract::NotFound
  );
  REQUIRE_THROWS_AS(host.import(source, "missing-card"), contract::NotFound);
  REQUIRE_THROWS_AS(
      contract::import_asset_file(host.context, {host.project_id, host.card_id, "missing", source}),
      contract::NotFound
  );
  REQUIRE_THROWS_AS(host.import((host.dir / "absent").string()), contract::InvalidArgument);
  REQUIRE_THROWS_AS(host.import((host.dir / "source").string()), contract::InvalidArgument);
  REQUIRE_THROWS_AS(
      contract::import_asset_file(host.context, {host.project_id, "", host.location_id, source}),
      contract::InvalidArgument
  );

  const auto imported = host.import(source);
  const auto placement = host.placement(imported);
  const auto other = host.import(host.file("another.jpg", "different bytes"));
  const auto other_placement = host.placement(other);
  const auto destination = (host.dir / "out.jpg").string();
  REQUIRE_THROWS_AS(
      contract::retrieve_asset_file(
          host.context,
          "missing",
          imported.asset_id,
          placement,
          destination
      ),
      contract::NotFound
  );
  REQUIRE_THROWS_AS(
      contract::retrieve_asset_file(
          host.context,
          imported.resource_id,
          other.asset_id,
          placement,
          destination
      ),
      contract::NotFound
  );
  REQUIRE_THROWS_AS(
      contract::retrieve_asset_file(
          host.context,
          imported.resource_id,
          imported.asset_id,
          other_placement,
          destination
      ),
      contract::NotFound
  );
  CHECK_FALSE(std::filesystem::exists(destination));
}

TEST_CASE("Asset retrieval requires the placement location to belong to its project", "[assets]") {
  Host host;
  const auto imported = host.import(host.file("photo.jpg", "jpeg bytes"));
  contract::NewProject project;
  project.name = "Other project";
  project.privacy_mode = contract::NewProjectPrivacyMode::Plain;
  contract::NewStorageLocation location;
  location.project_id = contract::create_project(host.context, project).project_id;
  location.name = "Other location";
  location.provider = contract::NewStorageLocationProvider::LocalDirectory;
  const auto foreign_location = contract::create_storage_location(host.context, location);

  // Simulate a placement pointing at a real storage location from the wrong project.
  holder::resource::ResourceRepo resources(host.db);
  auto bundle = resources.get_bundle(imported.resource_id).value();
  auto& placement = bundle.assets.at(0).placements.at(0);
  placement.location_id = foreign_location.location_id;
  resources.put_bundle(bundle);

  const auto destination = (host.dir / "out.jpg").string();
  REQUIRE_THROWS_AS(
      contract::retrieve_asset_file(
          host.context,
          imported.resource_id,
          imported.asset_id,
          placement.placement_id,
          destination
      ),
      contract::NotFound
  );
  CHECK_FALSE(std::filesystem::exists(destination));
}

TEST_CASE(
    "Failed integrity checks preserve existing destinations and leave no partial new file",
    "[assets]"
) {
  Host host;
  const auto imported = host.import(host.file("photo.jpg", "jpeg bytes"));
  const auto plaintext_hash =
      contract::get_resource(host.context, host.project_id, imported.resource_id)
          .assets.at(0)
          .plaintext_sha256;
  SECTION("stored bytes fail their integrity check before decoding") {
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(host.context.data_dir / "resource-store"))
      if (entry.is_regular_file()) std::ofstream(entry.path(), std::ios::binary) << "tampered!!";
  }
  SECTION("decoded bytes fail their plaintext check after writing") {
    host.db.exec("UPDATE assets SET plaintext_sha256='" + std::string(64, '0') + "';");
  }
  for (bool existing : {false, true}) {
    const auto destination = (host.dir / (existing ? "existing.jpg" : "new.jpg")).string();
    if (existing) std::ofstream(destination, std::ios::binary) << "existing user bytes";
    REQUIRE_THROWS_AS(
        contract::retrieve_asset_file(
            host.context,
            imported.resource_id,
            imported.asset_id,
            host.placement(imported),
            destination
        ),
        contract::DataCorrupted
    );
    if (existing)
      CHECK(read(destination) == "existing user bytes");
    else
      CHECK_FALSE(std::filesystem::exists(destination));
    for (const auto& entry : std::filesystem::directory_iterator(host.dir))
      CHECK(entry.path().filename().string().find(".holder-retrieve-") == std::string::npos);
  }
  // Repair either form of corruption and retry both paths, including replacement
  // of the existing user file now that validated bytes are available.
  for (const auto& entry :
       std::filesystem::recursive_directory_iterator(host.context.data_dir / "resource-store"))
    if (entry.is_regular_file()) std::ofstream(entry.path(), std::ios::binary) << "jpeg bytes";
  host.db.exec("UPDATE assets SET plaintext_sha256='" + plaintext_hash + "';");
  for (const auto* name : {"existing.jpg", "new.jpg"}) {
    const auto destination = (host.dir / name).string();
    contract::retrieve_asset_file(
        host.context,
        imported.resource_id,
        imported.asset_id,
        host.placement(imported),
        destination
    );
    CHECK(read(destination) == "jpeg bytes");
  }
}

TEST_CASE(
    "A failed asset publish preserves a destination directory and cleans temporary files",
    "[assets][retrieve-publish-failure]"
) {
  Host host;
  const auto imported = host.import(host.file("notes.txt", "notes"));
  const auto destination = host.dir / "existing-directory";
  std::filesystem::create_directories(destination);
  std::ofstream(destination / "keep.txt") << "keep directory contents";
  REQUIRE_THROWS_AS(
      contract::retrieve_asset_file(
          host.context,
          imported.resource_id,
          imported.asset_id,
          host.placement(imported),
          destination.string()
      ),
      std::filesystem::filesystem_error
  );
  CHECK(read((destination / "keep.txt").string()) == "keep directory contents");
  for (const auto& entry : std::filesystem::directory_iterator(host.dir))
    CHECK(entry.path().filename().string().find(".holder-retrieve-") == std::string::npos);
  const auto output = (host.dir / "valid.txt").string();
  contract::retrieve_asset_file(
      host.context,
      imported.resource_id,
      imported.asset_id,
      host.placement(imported),
      output
  );
  CHECK(read(output) == "notes");
}

TEST_CASE(
    "Asset translation discovery checks the pinned identity without returning extraction pages",
    "[asset-translation]"
) {
  Host host;
  const auto pdf = host.import(host.file("sample.pdf", "%PDF-1.4\nfirst fixture\n"));
  const auto other = host.import(host.file("other.pdf", "%PDF-1.4\ndifferent fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const auto other_asset =
      contract::get_resource(host.context, host.project_id, other.resource_id).assets.at(0);

  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = "Long document";
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {pdf.resource_id}},
      {"extraction.source.asset_id", {pdf.asset_id}},
      {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
      {"extraction.operation", {"pdf_embedded_text"}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", {std::string(2 * 1024 * 1024 + 1, 'x')}},
  };
  const auto saved = contract::create_resource(host.context, host.project_id, extraction);
  const auto revision = contract::list_resource_history(
                            host.context,
                            host.project_id,
                            saved.resource_id,
                            10,
                            std::nullopt
  )
                            .revisions.at(0)
                            .oid;
  contract::NewTranslation translation{
      {saved.resource_id, revision},
      "fr",
      {{1, "Le texte", std::nullopt}},
      {"test", "1", std::nullopt, std::nullopt, std::nullopt},
  };
  // A translation that doesn't name its file isn't listed.
  const auto unnamed = contract::create_translation(host.context, host.project_id, translation);
  holder::resource::ResourceRepo resources(host.db);
  auto unnamed_metadata = resources.get(unnamed.resource_id).value();
  REQUIRE(unnamed_metadata.metadata.erase("translation.source.asset_id") == 1);
  resources.replace_metadata(unnamed_metadata);

  translation.target_language = "de";
  const auto indexed = contract::create_translation(host.context, host.project_id, translation);
  REQUIRE_THROWS_AS(
      contract::get_resource_history_snapshot(
          host.context,
          host.project_id,
          saved.resource_id,
          revision
      ),
      contract::HistoryResponseTooLarge
  );

  // Another translation pins a different hash for the same asset and must stay out.
  contract::ResourceUpdate change;
  change.metadata = holder::model::ResourceMetadata{
      {"extraction.source.plaintext_sha256", {std::string(64, '0')}},
      {"extraction.pages", {"Replacement source"}},
  };
  contract::update_resource(host.context, host.project_id, saved.resource_id, change);
  translation.source.revision_oid = contract::list_resource_history(
                                        host.context,
                                        host.project_id,
                                        saved.resource_id,
                                        10,
                                        std::nullopt
  )
                                        .revisions.at(0)
                                        .oid;
  contract::create_translation(host.context, host.project_id, translation);
  contract::delete_resource(host.context, host.project_id, saved.resource_id);

  const auto matches = contract::list_asset_translations(
      host.context,
      host.project_id,
      {pdf.resource_id, pdf.asset_id, asset.plaintext_sha256}
  );
  REQUIRE(matches.size() == 1);
  CHECK(matches[0].resource_id == indexed.resource_id);
  CHECK(matches[0].label == "PDF translation");
  CHECK(matches[0].created_at == indexed.created_at);
  CHECK_FALSE(matches[0].automatic);
  CHECK_FALSE(matches[0].source_is_current.has_value());
  CHECK(contract::list_asset_translations(
            host.context,
            host.project_id,
            {other.resource_id, other.asset_id, other_asset.plaintext_sha256}
  )
            .empty());
  CHECK_THROWS_AS(
      contract::list_asset_translations(
          host.context,
          host.project_id,
          {other.resource_id, pdf.asset_id, asset.plaintext_sha256}
      ),
      contract::NotFound
  );
}

TEST_CASE(
    "Pinning an extraction returns its current pages with the commit that holds them",
    "[asset-translation]"
) {
  Host host;
  const auto pdf = host.import(host.file("notice.pdf", "%PDF-1.4\nnotice fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = "Notice";
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {pdf.resource_id}},
      {"extraction.source.asset_id", {pdf.asset_id}},
      {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
      {"extraction.operation", {"pdf_embedded_text"}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", {"Bonjour", "", "Au revoir"}},
  };
  const auto saved = contract::create_resource(host.context, host.project_id, extraction);
  const auto latest = [&] {
    return contract::list_resource_history(
               host.context,
               host.project_id,
               saved.resource_id,
               10,
               std::nullopt
    )
        .revisions.at(0)
        .oid;
  };

  const auto first = contract::pin_extraction(host.context, host.project_id, saved.resource_id);
  CHECK(first.source.resource_id == saved.resource_id);
  CHECK(first.source.revision_oid == latest());
  REQUIRE(first.pages.size() == 3);
  CHECK(first.pages[0].page_number == 1);
  CHECK(first.pages[0].text == "Bonjour");
  CHECK(first.pages[1].text.empty());
  CHECK(first.pages[2].page_number == 3);

  // A correction after pinning moves the current revision, but the first pin still saves.
  contract::ResourceUpdate change;
  change.metadata = holder::model::ResourceMetadata{
      {"extraction.pages", {"Bonjour !", "", "Au revoir"}},
  };
  contract::update_resource(host.context, host.project_id, saved.resource_id, change);
  const auto second = contract::pin_extraction(host.context, host.project_id, saved.resource_id);
  CHECK(second.source.revision_oid == latest());
  CHECK(second.source.revision_oid != first.source.revision_oid);
  CHECK(second.pages[0].text == "Bonjour !");

  const auto translation = contract::create_translation(
      host.context,
      host.project_id,
      {first.source,
       "en",
       {{1, "Hello"}, {2, ""}, {3, "Goodbye"}},
       {"test", "1", std::nullopt, std::nullopt, "fr"}}
  );
  CHECK(translation.source.revision_oid == first.source.revision_oid);

  CHECK_THROWS_AS(
      contract::pin_extraction(host.context, host.project_id, "missing-extraction"),
      contract::NotFound
  );
  CHECK_THROWS_AS(
      contract::pin_extraction(host.context, "missing-project", saved.resource_id),
      contract::NotFound
  );

  // A NUL would cut the page short for C clients, so pinning refuses it.
  contract::ResourceUpdate nul;
  nul.metadata = holder::model::ResourceMetadata{
      {"extraction.pages", {std::string("Bonjour\0Au revoir", 17), "", "Au revoir"}},
  };
  contract::update_resource(host.context, host.project_id, saved.resource_id, nul);
  CHECK_THROWS_AS(
      contract::pin_extraction(host.context, host.project_id, saved.resource_id),
      contract::DataCorrupted
  );
}

static std::string save_pdf_extraction(
    Host& host,
    const std::string& operation,
    std::vector<std::string> pages
) {
  const auto pdf = host.import(host.file("avis.pdf", "%PDF-1.4\navis fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = "Avis";
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {pdf.resource_id}},
      {"extraction.source.asset_id", {pdf.asset_id}},
      {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
      {"extraction.operation", {operation}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", std::move(pages)},
  };
  return contract::create_resource(host.context, host.project_id, extraction).resource_id;
}

static contract::NewTranslation translated(
    const contract::PinnedExtraction& pinned,
    std::string target
) {
  contract::NewTranslation translation{
      pinned.source,
      std::move(target),
      {},
      {"test", "1", std::nullopt, std::nullopt, "fr"}
  };
  for (const auto& page : pinned.pages)
    translation.pages.push_back(
        {page.page_number, page.text.empty() ? "" : "translated", std::nullopt}
    );
  return translation;
}

TEST_CASE("An automatic translation is made once per text and language", "[asset-translation]") {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour", "", "Au revoir"});

  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(pending.pinned);
  CHECK(pending.pinned->pages.size() == 3);
  const auto saved = contract::save_automatic_translation(
      host.context,
      host.project_id,
      translated(*pending.pinned, "en")
  );
  REQUIRE(saved.saved);
  CHECK(saved.saved->target_language == "en");

  // Done for English, so nothing more to do; another device's save of the same text is a no-op.
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "en").pinned
  );
  CHECK_FALSE(contract::save_automatic_translation(
                  host.context,
                  host.project_id,
                  translated(*pending.pinned, "en")
  )
                  .saved);

  // Another language is separate, with its own ID.
  const auto german =
      contract::pending_automatic_translation(host.context, host.project_id, id, "de");
  REQUIRE(german.pinned);
  const auto saved_german = contract::save_automatic_translation(
      host.context,
      host.project_id,
      translated(*german.pinned, "de")
  );
  REQUIRE(saved_german.saved);
  CHECK(saved_german.saved->resource_id != saved.saved->resource_id);
}

TEST_CASE(
    "Any translation of the current text means no automatic one is needed",
    "[asset-translation]"
) {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto pinned = contract::pin_extraction(host.context, host.project_id, id);
  contract::create_translation(host.context, host.project_id, translated(pinned, "en"));

  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "en").pinned
  );
  CHECK_FALSE(
      contract::save_automatic_translation(host.context, host.project_id, translated(pinned, "en"))
          .saved
  );
}

TEST_CASE(
    "Corrected text is translated again, and a save of the old text is dropped",
    "[asset-translation]"
) {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto first =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(first.pinned);
  REQUIRE(contract::save_automatic_translation(
              host.context,
              host.project_id,
              translated(*first.pinned, "en")
  )
              .saved);

  contract::ResourceUpdate change;
  change.metadata = holder::model::ResourceMetadata{{"extraction.pages", {"Bonjour !"}}};
  contract::update_resource(host.context, host.project_id, id, change);

  const auto second =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(second.pinned);
  CHECK(second.pinned->source.revision_oid != first.pinned->source.revision_oid);
  CHECK(second.pinned->pages.at(0).text == "Bonjour !");
  CHECK_FALSE(contract::save_automatic_translation(
                  host.context,
                  host.project_id,
                  translated(*first.pinned, "en")
  )
                  .saved);
  REQUIRE(contract::save_automatic_translation(
              host.context,
              host.project_id,
              translated(*second.pinned, "en")
  )
              .saved);
}

TEST_CASE("A deleted automatic translation is not made again", "[asset-translation]") {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "fr");
  REQUIRE(pending.pinned);
  const auto saved = contract::save_automatic_translation(
      host.context,
      host.project_id,
      translated(*pending.pinned, "fr")
  );
  REQUIRE(saved.saved);

  contract::delete_resource(host.context, host.project_id, saved.saved->resource_id);
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "fr").pinned
  );
}

TEST_CASE(
    "Text read from a scanned PDF is translated automatically and listed with the PDF",
    "[asset-translation]"
) {
  Host host;
  // Saved the way the PDF workers save it: embedded text, with OCR provenance for the page read.
  const auto pdf = host.import(host.file("scan.pdf", "%PDF-1.4\nscan fixture\n"));
  const auto stored =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const contract::ExtractionSource asset{pdf.resource_id, pdf.asset_id, stored.plaintext_sha256};
  REQUIRE(contract::save_automatic_extraction(
              host.context,
              host.project_id,
              {asset,
               {"pdf_embedded_text", "PdfRenderer", "Android API 36", "reading_order"},
               {{1, "Bonjour"}},
               contract::OcrProvenance{"ML Kit 16", "Latin", {{1}}},
               std::nullopt,
               std::nullopt}
  )
              .saved);
  const auto extractions =
      contract::list_asset_extractions(host.context, host.project_id, pdf.asset_id);
  REQUIRE(extractions.size() == 1);
  const auto id = extractions.at(0).extraction_id;
  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(pending.pinned);
  const auto saved = contract::save_automatic_translation(
      host.context,
      host.project_id,
      translated(*pending.pinned, "en")
  );
  REQUIRE(saved.saved);

  const auto listed = contract::list_asset_translations(host.context, host.project_id, asset);
  REQUIRE(listed.size() == 1);
  CHECK(listed.at(0).resource_id == saved.saved->resource_id);
}

TEST_CASE("Pending automatic translation needs a known project", "[asset-translation]") {
  Host host;
  CHECK_THROWS_AS(
      contract::pending_automatic_translation(host.context, "missing-project", "x", "en"),
      contract::NotFound
  );
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, "missing", "en").pinned
  );
}

TEST_CASE("Language tags that differ only in case are the same language", "[asset-translation]") {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(pending.pinned);
  const auto saved = contract::save_automatic_translation(
      host.context,
      host.project_id,
      translated(*pending.pinned, "en")
  );
  REQUIRE(saved.saved);
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "EN").pinned
  );
  CHECK_FALSE(contract::save_automatic_translation(
                  host.context,
                  host.project_id,
                  translated(*pending.pinned, "EN")
  )
                  .saved);

  contract::delete_resource(host.context, host.project_id, saved.saved->resource_id);
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "En").pinned
  );
}

TEST_CASE("A translation's language tags are saved in their usual case", "[asset-translation]") {
  Host host;
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour le monde"});
  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "EN");
  REQUIRE(pending.pinned);
  auto translation = translated(*pending.pinned, "EN");
  translation.pages.at(0).text = "Hello zanzibar";
  translation.provenance.source_language = "FR";
  const auto saved =
      contract::save_automatic_translation(host.context, host.project_id, translation);
  REQUIRE(saved.saved);
  CHECK(saved.saved->target_language == "en");
  CHECK(saved.saved->provenance.source_language == "fr");
  CHECK_FALSE(
      contract::pending_automatic_translation(host.context, host.project_id, id, "en").pinned
  );
  const auto matches = contract::search_pdf_pages(host.context, host.project_id, "zanzibar", 10, 0);
  CHECK(matches.size() == 1);

  auto regional = translated(*pending.pinned, "PT-br");
  regional.provenance.source_language = "zh-HANT-tw";
  const auto manual = contract::create_translation(host.context, host.project_id, regional);
  CHECK(manual.target_language == "pt-BR");
  CHECK(manual.provenance.source_language == "zh-Hant-TW");
}

TEST_CASE(
    "A card's attachments are summarised with their text and translations",
    "[asset-translation]"
) {
  Host host;
  const auto pdf = host.import(host.file("bibliotheque.pdf", "%PDF-1.4\nbibliotheque fixture\n"));
  host.import(host.file("notes.txt", "plain notes"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);

  auto summaries = contract::list_card_attachments(host.context, host.project_id, host.card_id);
  REQUIRE(summaries.size() == 2);
  const auto find = [&](const std::string& name) {
    for (const auto& summary :
         contract::list_card_attachments(host.context, host.project_id, host.card_id))
      if (summary.file_name == name) return summary;
    FAIL("No summary for " << name);
    return contract::AttachmentSummary{};
  };
  // Before any text, only the file is known.
  const auto bare = find("bibliotheque.pdf");
  CHECK(bare.media_type == "application/pdf");
  CHECK_FALSE(bare.title);
  CHECK_FALSE(bare.page_count);
  CHECK(bare.translations.empty());

  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = "Bibliothèque";
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {pdf.resource_id}},
      {"extraction.source.asset_id", {pdf.asset_id}},
      {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
      {"extraction.operation", {"pdf_embedded_text"}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", {"\n  \r\n  Horaires de la bibliothèque  \nLundi", "Mardi"}},
  };
  const auto saved = contract::create_resource(host.context, host.project_id, extraction);
  const auto pinned = contract::pin_extraction(host.context, host.project_id, saved.resource_id);
  contract::create_translation(
      host.context,
      host.project_id,
      {pinned.source,
       "en",
       {{1, "Library opening hours\nMonday"}, {2, "Tuesday"}},
       {"ML Kit Translation", "17", std::nullopt, std::nullopt, "fr"}}
  );

  const auto full = find("bibliotheque.pdf");
  CHECK(full.title == "Horaires de la bibliothèque");
  CHECK(full.page_count == 2);
  CHECK(full.extraction_id == saved.resource_id);
  REQUIRE(full.translations.size() == 1);
  const auto& english = full.translations.at(0);
  CHECK(english.target_language == "en");
  CHECK(english.source_language == "fr");
  CHECK(english.title == "Library opening hours");
  CHECK(english.processor == "ML Kit Translation");
  CHECK_FALSE(english.automatic);
  CHECK(english.source_is_current == true);

  // A newer saved text of the same file is shown; the translation of the older text stays
  // listed but is not current.
  (*extraction.metadata)["extraction.pages"] = {"Ouvert mardi"};
  (*extraction.metadata)["extraction.processor"] = {"other"};
  const auto newer = contract::create_resource(host.context, host.project_id, extraction);
  // Saved texts are ordered by second; make this one unambiguously the newest.
  host.context.db.exec(
      "UPDATE resources SET updated_at = updated_at + 10 WHERE resource_id = '" +
      newer.resource_id + "';"
  );
  const auto shown = find("bibliotheque.pdf");
  CHECK(shown.extraction_id == newer.resource_id);
  CHECK(shown.title == "Ouvert mardi");
  REQUIRE(shown.translations.size() == 1);
  CHECK(shown.translations.at(0).source_is_current == false);

  CHECK_THROWS_AS(
      contract::list_card_attachments(host.context, host.project_id, "missing-card"),
      contract::NotFound
  );
}

TEST_CASE(
    "Attachment summaries use the saved PDF title and its own translation",
    "[asset-translation][pdf-title]"
) {
  Host host;
  const auto pdf = host.import(host.file("scan_001.pdf", "%PDF-1.4\nfixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const contract::AutomaticExtraction request{
      {pdf.resource_id, pdf.asset_id, asset.plaintext_sha256},
      {"pdf_embedded_text", "test", "1", "reading_order"},
      {{1, "Page one begins here."}},
      std::nullopt,
      std::nullopt,
      std::nullopt,
      "Horaires de la bibliothèque"
  };
  REQUIRE(contract::save_automatic_extraction(host.context, host.project_id, request).saved);
  const auto extraction =
      contract::list_asset_extractions(host.context, host.project_id, pdf.asset_id).at(0);
  REQUIRE(extraction.title);
  CHECK(extraction.title->method == "page_layout");
  const auto pinned =
      contract::pin_extraction(host.context, host.project_id, extraction.extraction_id);
  CHECK(pinned.title == "Horaires de la bibliothèque");
  const auto saved_translation = contract::create_translation(
      host.context,
      host.project_id,
      {pinned.source,
       "en",
       {{1, "The translated page begins here."}},
       {"test", "1", std::nullopt, std::nullopt, "fr"},
       "Library opening hours",
       pinned.title}
  );
  const auto summary =
      contract::list_card_attachments(host.context, host.project_id, host.card_id).at(0);
  CHECK(summary.title == pinned.title);
  REQUIRE(summary.translations.size() == 1);
  CHECK(summary.translations.front().title == "Library opening hours");
  holder::git::RealGitOps git;
  REQUIRE(holder::resource::save_document_title_evidence(
      host.context.db,
      git,
      host.project_id,
      request.source,
      contract::DocumentTitle{"Guide de la bibliothèque", "pdf_metadata"},
      true
  ));
  CHECK_FALSE(holder::resource::save_document_title_evidence(
      host.context.db,
      git,
      host.project_id,
      request.source,
      contract::DocumentTitle{"Scan", "filename"},
      true
  ));
  const auto upgraded =
      contract::pin_extraction(host.context, host.project_id, extraction.extraction_id);
  CHECK(upgraded.source.revision_oid == pinned.source.revision_oid);
  CHECK(upgraded.title == "Guide de la bibliothèque");
  const auto current =
      contract::list_card_attachments(host.context, host.project_id, host.card_id).at(0);
  CHECK(current.title == upgraded.title);
  REQUIRE(current.translations.size() == 1);
  CHECK(current.translations.front().source_is_current == true);
  CHECK_FALSE(current.translations.front().title);
  const auto viewed =
      contract::get_translation(host.context, host.project_id, saved_translation.resource_id);
  CHECK_FALSE(viewed.title);
  CHECK(viewed.current_source_title == upgraded.title);
  REQUIRE(viewed.pages.size() == 1);
  CHECK(viewed.pages.front().text == "The translated page begins here.");
  const auto pending = holder::resource::pending_translation_titles(
      host.context.db,
      host.project_id,
      extraction.extraction_id
  );
  REQUIRE(pending.size() == 1);
  CHECK(pending.front().source_title == upgraded.title);
  CHECK(pending.front().target_language == "en");
  auto stale = pending.front();
  stale.source_title = *pinned.title;
  CHECK_FALSE(
      holder::resource::save_translation_title(host.context, host.project_id, stale, "Old title")
  );
  REQUIRE(holder::resource::save_translation_title(
      host.context,
      host.project_id,
      pending.front(),
      "Library guide"
  ));
  CHECK_FALSE(holder::resource::save_translation_title(
      host.context,
      host.project_id,
      pending.front(),
      "Duplicate title"
  ));
  const auto refreshed =
      contract::get_translation(host.context, host.project_id, saved_translation.resource_id);
  CHECK(refreshed.title == "Library guide");
  CHECK(refreshed.source_title == upgraded.title);
  CHECK(refreshed.source.revision_oid == saved_translation.source.revision_oid);
  CHECK(refreshed.pages.front().text == viewed.pages.front().text);
  CHECK(holder::resource::pending_translation_titles(
            host.context.db,
            host.project_id,
            extraction.extraction_id
  )
            .empty());
}

TEST_CASE("Every file of an attached resource is summarised", "[asset-translation]") {
  Host host;
  const auto pdf = host.import(host.file("first.pdf", "%PDF-1.4\nfirst fixture\n"));
  holder::resource::ResourceRepo resources(host.context.db);
  auto bundle = resources.get_bundle(pdf.resource_id).value();
  auto second = bundle.assets.at(0);
  second.asset_id = "second-asset";
  second.original_filename = "second.pdf";
  second.plaintext_sha256 = std::string(64, 'c');
  second.placements.clear();
  bundle.assets.push_back(second);
  resources.put_bundle(bundle);

  const auto summaries =
      contract::list_card_attachments(host.context, host.project_id, host.card_id);
  REQUIRE(summaries.size() == 2);
  CHECK(summaries.at(0).file_name == "first.pdf");
  CHECK(summaries.at(1).file_name == "second.pdf");
  CHECK(summaries.at(1).asset_id == "second-asset");
  CHECK(summaries.at(1).resource_id == pdf.resource_id);
}

TEST_CASE(
    "A card's history includes attaching a file, reading its text and translating it",
    "[asset-translation][history]"
) {
  Host host;
  const auto pdf = host.import(host.file("bibliotheque.pdf", "%PDF-1.4\nhistory fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = "Bibliothèque";
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {pdf.resource_id}},
      {"extraction.source.asset_id", {pdf.asset_id}},
      {"extraction.source.plaintext_sha256", {asset.plaintext_sha256}},
      {"extraction.operation", {"pdf_embedded_text"}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", {"Horaires de la bibliothèque"}},
  };
  const auto text = contract::create_resource(host.context, host.project_id, extraction);
  contract::ResourceUpdate correction;
  correction.metadata = holder::model::ResourceMetadata{
      {"extraction.pages", {"Horaires de la bibliothèque\nLundi"}}
  };
  contract::update_resource(host.context, host.project_id, text.resource_id, correction);
  const auto pinned = contract::pin_extraction(host.context, host.project_id, text.resource_id);
  const auto translation = contract::create_translation(
      host.context,
      host.project_id,
      {pinned.source,
       "en",
       {{1, "Library opening hours\nMonday"}},
       {"test", "1", std::nullopt, std::nullopt, "fr"}}
  );

  const auto history =
      contract::list_card_history(host.context, host.project_id, host.card_id, 50, std::nullopt);
  std::vector<contract::CardHistoryEntry> events;
  for (const auto& entry : history.entries)
    if (entry.resource_id) events.push_back(entry);
  REQUIRE(events.size() == 4);
  // Newest first.
  CHECK(events[0].kind == "attachment_translation");
  CHECK(events[0].linked_resource_id == translation.resource_id);
  CHECK(events[0].language == "en");
  CHECK(events[0].summary == "Translated “Horaires de la bibliothèque” (en)");
  CHECK(events[1].kind == "attachment_text");
  CHECK(events[1].summary == "Corrected the text of “Horaires de la bibliothèque”");
  CHECK(events[2].kind == "attachment_text");
  CHECK(events[2].linked_resource_id == text.resource_id);
  CHECK(events[2].summary == "Read the text of “Horaires de la bibliothèque”");
  CHECK(events[3].kind == "attached");
  CHECK(events[3].summary == "Attached “Horaires de la bibliothèque”");
  for (const auto& event : events)
    CHECK(event.resource_id == pdf.resource_id);
}

static contract::Resource save_history_text(
    Host& host,
    const std::string& resource_id,
    const std::string& asset_id,
    const std::string& sha256,
    const std::string& page
) {
  contract::NewResource extraction;
  extraction.type = "extraction";
  extraction.label = page;
  extraction.metadata = holder::model::ResourceMetadata{
      {"extraction.source.resource_id", {resource_id}},
      {"extraction.source.asset_id", {asset_id}},
      {"extraction.source.plaintext_sha256", {sha256}},
      {"extraction.operation", {"pdf_embedded_text"}},
      {"extraction.processor", {"test"}},
      {"extraction.processor_version", {"1"}},
      {"extraction.text_layout", {"reading_order"}},
      {"extraction.pages", {page}},
  };
  return contract::create_resource(host.context, host.project_id, extraction);
}

static contract::Translation translate_history_text(
    Host& host,
    const contract::Resource& text,
    const std::string& language
) {
  const auto pinned = contract::pin_extraction(host.context, host.project_id, text.resource_id);
  return contract::create_translation(
      host.context,
      host.project_id,
      {pinned.source, language, {{1, "Translated"}}, {"test", "1", std::nullopt, std::nullopt, "fr"}
      }
  );
}

static std::vector<contract::CardHistoryEntry> attachment_events(
    Host& host,
    const std::string& card_id
) {
  std::vector<contract::CardHistoryEntry> events;
  for (const auto& entry :
       contract::list_card_history(host.context, host.project_id, card_id, 50, std::nullopt)
           .entries)
    if (entry.resource_id) events.push_back(entry);
  return events;
}

TEST_CASE("A card's history keeps a deleted translation", "[asset-translation][history]") {
  Host host;
  const auto pdf = host.import(host.file("avis.pdf", "%PDF-1.4\ndeleted fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const auto text =
      save_history_text(host, pdf.resource_id, pdf.asset_id, asset.plaintext_sha256, "Avis");
  const auto translation = translate_history_text(host, text, "en");
  contract::delete_resource(host.context, host.project_id, translation.resource_id);

  const auto events = attachment_events(host, host.card_id);
  REQUIRE(events.size() == 4);
  CHECK(events[0].kind == "attachment_translation");
  CHECK(events[0].summary == "Deleted a translation of “Avis” (en)");
  CHECK(events[0].linked_resource_id == translation.resource_id);
  CHECK(events[1].summary == "Translated “Avis” (en)");
  CHECK(events[2].summary == "Read the text of “Avis”");
  CHECK(events[3].summary == "Attached “Avis”");
  for (const auto& event : events)
    CHECK(event.resource_id == pdf.resource_id);
}

TEST_CASE(
    "Attaching a file to a second card, and removing it, shows in that card's history",
    "[asset-translation][history]"
) {
  Host host;
  const auto pdf = host.import(host.file("avis.pdf", "%PDF-1.4\nshared fixture\n"));
  contract::NewCard card;
  card.title = "Second";
  const auto second = contract::create_card(host.context, host.project_id, card).card_id;
  contract::attach_card_resource(host.context, host.project_id, second, pdf.resource_id);

  auto events = attachment_events(host, second);
  REQUIRE(events.size() == 1);
  CHECK(events[0].kind == "attached");
  CHECK(events[0].resource_id == pdf.resource_id);
  CHECK(events[0].summary == "Attached “avis.pdf”");

  contract::detach_card_resource(host.context, host.project_id, second, pdf.resource_id);
  const auto label = contract::get_resource(host.context, host.project_id, pdf.resource_id).label;
  events = attachment_events(host, second);
  REQUIRE(events.size() == 2);
  CHECK(events[0].kind == "detached");
  CHECK(events[0].resource_id == pdf.resource_id);
  CHECK(events[0].summary == "Removed “" + label + "”");
  CHECK(events[1].kind == "attached");
  REQUIRE(attachment_events(host, host.card_id).size() == 1);
}

TEST_CASE(
    "A card's history includes the text and translations of every file of an attachment",
    "[asset-translation][history]"
) {
  Host host;
  const auto pdf = host.import(host.file("first.pdf", "%PDF-1.4\nfirst history fixture\n"));
  holder::resource::ResourceRepo resources(host.context.db);
  auto bundle = resources.get_bundle(pdf.resource_id).value();
  auto second = bundle.assets.at(0);
  second.asset_id = "second-asset";
  second.original_filename = "second.pdf";
  second.plaintext_sha256 = std::string(64, 'c');
  second.placements.clear();
  bundle.assets.push_back(second);
  resources.put_bundle(bundle);

  const auto first_text = save_history_text(
      host,
      pdf.resource_id,
      pdf.asset_id,
      bundle.assets.at(0).plaintext_sha256,
      "Premier"
  );
  translate_history_text(host, first_text, "en");
  const auto second_text =
      save_history_text(host, pdf.resource_id, second.asset_id, second.plaintext_sha256, "Second");
  const auto second_translation = translate_history_text(host, second_text, "de");

  const auto events = attachment_events(host, host.card_id);
  REQUIRE(events.size() == 5);
  CHECK(events[0].kind == "attachment_translation");
  CHECK(events[0].linked_resource_id == second_translation.resource_id);
  CHECK(events[0].language == "de");
  // Each event is named after its own file.
  CHECK(events[0].summary == "Translated “Second” (de)");
  CHECK(events[1].kind == "attachment_text");
  CHECK(events[1].linked_resource_id == second_text.resource_id);
  CHECK(events[1].summary == "Read the text of “Second”");
  CHECK(events[2].kind == "attachment_translation");
  CHECK(events[2].summary == "Translated “Premier” (en)");
  CHECK(events[3].kind == "attachment_text");
  CHECK(events[3].linked_resource_id == first_text.resource_id);
  CHECK(events[3].summary == "Read the text of “Premier”");
  CHECK(events[4].kind == "attached");
  CHECK(events[4].summary == "Attached “Premier”");
}

TEST_CASE(
    "A card's history keeps work on an attachment after it is removed",
    "[asset-translation][history]"
) {
  Host host;
  const auto pdf = host.import(host.file("avis.pdf", "%PDF-1.4\ndetached fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const auto text =
      save_history_text(host, pdf.resource_id, pdf.asset_id, asset.plaintext_sha256, "Avis");
  translate_history_text(host, text, "en");
  contract::detach_card_resource(host.context, host.project_id, host.card_id, pdf.resource_id);

  const auto events = attachment_events(host, host.card_id);
  REQUIRE(events.size() == 4);
  CHECK(events[0].kind == "detached");
  CHECK(events[0].summary == "Removed “Avis”");
  CHECK(events[1].summary == "Translated “Avis” (en)");
  CHECK(events[2].summary == "Read the text of “Avis”");
  CHECK(events[3].summary == "Attached “Avis”");
}

TEST_CASE(
    "A card's history starts with attaching a file that was already read",
    "[asset-translation][history]"
) {
  Host host;
  const auto pdf = host.import(host.file("avis.pdf", "%PDF-1.4\nread fixture\n"));
  const auto asset =
      contract::get_resource(host.context, host.project_id, pdf.resource_id).assets.at(0);
  const auto text =
      save_history_text(host, pdf.resource_id, pdf.asset_id, asset.plaintext_sha256, "Avis");
  translate_history_text(host, text, "en");
  contract::NewCard card;
  card.title = "Later";
  const auto later = contract::create_card(host.context, host.project_id, card).card_id;
  contract::attach_card_resource(host.context, host.project_id, later, pdf.resource_id);

  auto events = attachment_events(host, later);
  REQUIRE(events.size() == 1);
  CHECK(events[0].summary == "Attached “Avis”");

  // Work done once it is attached shows on both cards.
  translate_history_text(host, text, "de");
  events = attachment_events(host, later);
  REQUIRE(events.size() == 2);
  CHECK(events[0].summary == "Translated “Avis” (de)");
  CHECK(attachment_events(host, host.card_id).size() == 4);
}

TEST_CASE("A document title needs a letter in some script", "[asset-translation]") {
  using holder::resource::resolve_document_title;
  for (const auto* symbols : {"★★★", "\xF0\x9F\x93\x84", "——", "①②", "٢٠٢٣"}) {
    const auto title = resolve_document_title({symbols, "Library_Hours.pdf", {}, {}});
    REQUIRE(title);
    CHECK(title->method == "filename");
  }
  // A user's own title needs no letter: "２０２３" from metadata falls back, a rename to it stays.
  const auto metadata = resolve_document_title({"２０２３", "Library_Hours.pdf", {}, {}});
  REQUIRE(metadata);
  CHECK(metadata->method == "filename");
  const auto renamed = resolve_document_title({{}, "Library_Hours.pdf", {}, "２０２３"});
  REQUIRE(renamed);
  CHECK(renamed->method == "user");
  CHECK(renamed->text == "２０２３");
  for (const auto* words : {"報告書", "Résumé", "हिन्दी"}) {
    const auto title = resolve_document_title({words, "Library_Hours.pdf", {}, {}});
    REQUIRE(title);
    CHECK(title->method == "pdf_metadata");
    CHECK(title->text == words);
  }
}

namespace {

// A project on one device: the test's own, or another with the same keys.
struct Synced {
  holder_context& context;
  std::string project_id;

  void sync(long long now) {
    const auto result = holder::sync::run_project_sync(
        context.db,
        &context.fts,
        *context.git,
        project_id,
        {.pull = true, .push = true, .branch = "", .now = now}
    );
    INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  }

  holder::model::Project project() {
    return *holder::project::ProjectRepo(context.db).get(project_id);
  }

  // Both translations are listed for the PDF, belong to its current text, and none is missing.
  void check_translations(const std::string& extraction_id) {
    const auto extraction = contract::get_resource(context, project_id, extraction_id);
    const auto of = [&](const char* key) {
      return extraction.metadata.at(key).at(0);
    };
    CHECK(
        contract::list_asset_translations(
            context,
            project_id,
            {of("extraction.source.resource_id"),
             of("extraction.source.asset_id"),
             of("extraction.source.plaintext_sha256")}
        )
            .size() == 2
    );
    for (const auto* language : {"en", "de"}) {
      const auto found =
          contract::list_extraction_translations(context, project_id, extraction_id, language);
      REQUIRE(found.size() == 1);
      CHECK(found.front().source_is_current == true);
    }
    CHECK_FALSE(
        contract::pending_automatic_translation(context, project_id, extraction_id, "en").pinned
    );
  }
};

// The database of a device that has only the project's folder.
struct OtherDevice {
  holder::platform::Db db;
  holder::index::FtsIndexer fts{db};
  holder::git::RealGitOps git;
  holder_context context{db, fts, &git};

  OtherDevice(const std::filesystem::path& file, const holder::model::Project& project)
      : db(holder::test::open_db_with_schema(file)) {
    holder::project::ProjectRepo(db).create(project);
    holder::store::Rebuilder(db, &fts).rebuild_project(project);
  }
};

} // namespace

TEST_CASE(
    "Translations still belong to their PDF once older commits were replaced",
    "[asset-translation][first-push]"
) {
  Host host(true);
  Synced here{host.context, host.project_id};
  const auto names_in_history = [&](bool on) {
    contract::update_project_settings(host.context, host.project_id, {on});
  };
  const auto add = [&](const std::string& title) {
    contract::NewCard card;
    card.title = title;
    contract::create_card(host.context, host.project_id, card);
  };
  names_in_history(true);
  add("Rhubarb");
  names_in_history(false);
  // An old AI message is encrypted differently on each device, so their commits differ too.
  const bool with_message = GENERATE(false, true);
  if (with_message) {
    const auto root = here.project().root_path;
    const std::string message = "ai_messages/44/44/44444444-4444-4444-8444-444444444444.md";
    auto operation = host.git.lock_operation(root);
    host.git.open_for_writing(root);
    host.git.write_file(message, "How do I stew it?");
    host.git.stage_path(message);
    host.git.commit("Add ai message");
    host.git.remove_path(message);
    host.git.commit("Delete ai message");
    std::filesystem::remove(std::filesystem::path(root) / message);
  }
  // One made by Holder, and one by hand, which nothing would ever make again.
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto pinned = contract::pin_extraction(host.context, host.project_id, id);
  REQUIRE(
      contract::save_automatic_translation(host.context, host.project_id, translated(pinned, "en"))
          .saved
  );
  contract::create_translation(host.context, host.project_id, translated(pinned, "de"));
  here.check_translations(id);

  // Somebody copied the folder to another device before either had synced.
  const auto copy = host.dir / "copy";
  std::filesystem::copy(here.project().root_path, copy, std::filesystem::copy_options::recursive);
  const int stopped = GENERATE(0, 1, 2);
  if (stopped > 0) REQUIRE(holder::history::clean_before_first_push(here.project()) > 0);
  if (stopped > 1) {
    // Holder stopped before the translations were updated, and there is more to replace since.
    names_in_history(true);
    add("Rhubarb crumble");
    names_in_history(false);
  }

  const auto server = (host.dir / "server.git").string();
  git_repository* repo = nullptr;
  REQUIRE(git_repository_init(&repo, server.c_str(), 1) == 0);
  git_repository_free(repo);
  contract::ProjectUpdate update;
  update.git_remote_url = server;
  contract::update_project(host.context, host.project_id, update);
  here.sync(100);
  here.check_translations(id);
  CHECK_FALSE(std::filesystem::exists(
      std::filesystem::path(here.project().root_path) / ".git" / "holder-new-commit-ids"
  ));

  // Another device has only what the server has.
  auto project = here.project();
  project.root_path = (host.dir / "clone").string();
  REQUIRE(git_clone(&repo, server.c_str(), project.root_path.c_str(), nullptr) == 0);
  git_repository_free(repo);
  OtherDevice clone(host.dir / "clone.db", project);
  Synced{clone.context, host.project_id}.check_translations(id);

  // The copy cleans its own commits.
  project.root_path = copy.string();
  OtherDevice copied(host.dir / "copy.db", project);
  Synced there{copied.context, host.project_id};
  there.sync(200);
  there.check_translations(id);
  here.sync(300);
  here.check_translations(id);
  holder::git::GitRepo mine;
  mine.open_existing(here.project().root_path);
  holder::git::GitRepo theirs;
  theirs.open_existing(copy);
  CHECK(mine.head_oid() == theirs.head_oid());
}

TEST_CASE(
    "Updating translations after older commits were replaced can be stopped",
    "[first-push]"
) {
  Host host(true);
  const auto project = [&] {
    return *holder::project::ProjectRepo(host.db).get(host.project_id);
  };
  const auto names = [&](bool on) {
    contract::update_project_settings(host.context, host.project_id, {on});
  };
  names(true);
  contract::NewCard card;
  card.title = "Rhubarb";
  contract::create_card(host.context, host.project_id, card);
  names(false);
  const auto id = save_pdf_extraction(host, "pdf_embedded_text", {"Bonjour"});
  const auto pending =
      contract::pending_automatic_translation(host.context, host.project_id, id, "en");
  REQUIRE(pending.pinned);
  REQUIRE(contract::save_automatic_translation(
              host.context,
              host.project_id,
              translated(*pending.pinned, "en")
  )
              .saved);
  const auto extraction = contract::get_resource(host.context, host.project_id, id);
  const auto of = [&](const char* key) {
    return extraction.metadata.at(key).at(0);
  };
  const contract::ExtractionSource pdf{
      of("extraction.source.resource_id"),
      of("extraction.source.asset_id"),
      of("extraction.source.plaintext_sha256")
  };
  const auto is_found = [&](holder_context& context) {
    CHECK(contract::list_asset_translations(context, host.project_id, pdf).size() == 1);
    const auto of_text = contract::list_extraction_translations(context, host.project_id, id, "en");
    REQUIRE(of_text.size() == 1);
    CHECK(of_text[0].source_is_current == true);
    CHECK_FALSE(contract::pending_automatic_translation(context, host.project_id, id, "en").pinned);
  };
  is_found(host.context);

  const auto server = (host.dir / "server.git").string();
  git_repository* made = nullptr;
  REQUIRE(git_repository_init(&made, server.c_str(), 1) == 0);
  git_repository_free(made);
  const std::filesystem::path root = project().root_path;
  auto copied = project();
  copied.root_path = (host.dir / "copy").string();
  copied.git_remote_url = server;
  const auto note = root / ".git" / "holder-new-commit-ids";

  SECTION("In one go") {}
  SECTION("Stopped before the translations were updated") {
    REQUIRE(holder::history::clean_before_first_push(project()) > 0);
    CHECK(std::filesystem::exists(note));
  }
  SECTION("Stopped before the branch moved") {
    // The note names commits that aren't in the history.
    std::ofstream(note) << "{\"" + pending.pinned->source.revision_oid + "\":\"" +
                               std::string(40, 'a') + "\"}";
  }
  SECTION("Stopped before the updated translations were committed") {
    REQUIRE(holder::history::clean_before_first_push(project()) > 0);
    holder::git::GitRepo repo;
    repo.open_existing(root);
    const auto before = *repo.head_oid();
    REQUIRE(holder::history::point_translations_at_new_commits(host.git, project()));
    REQUIRE(*repo.head_oid() != before);
    git_repository* raw = nullptr;
    REQUIRE(git_repository_open(&raw, root.string().c_str()) == 0);
    git_object* commit = nullptr;
    REQUIRE(git_revparse_single(&commit, raw, before.c_str()) == 0);
    CHECK(git_reset(raw, commit, GIT_RESET_MIXED, nullptr) == 0);
    git_object_free(commit);
    git_repository_free(raw);
  }
  SECTION("Stopped, and then the key can't be read for a while") {
    REQUIRE(holder::history::clean_before_first_push(project()) > 0);
    std::filesystem::rename(host.dir / "keys", host.dir / "keys-away");
    CHECK_THROWS(holder::history::point_translations_at_new_commits(host.git, project()));
    CHECK(std::filesystem::exists(note));
    std::filesystem::remove_all(host.dir / "keys");
    std::filesystem::rename(host.dir / "keys-away", host.dir / "keys");
  }
  contract::ProjectUpdate update;
  update.git_remote_url = server;
  contract::update_project(host.context, host.project_id, update);
  const auto sync = [&] {
    const auto result = holder::sync::run_project_sync(
        host.db,
        &host.fts,
        host.git,
        host.project_id,
        {.pull = true, .push = true, .branch = "", .now = 100}
    );
    INFO(result.pull.error_message.value_or("") + result.push.error_message.value_or(""));
    REQUIRE(result.succeeded());
  };
  sync();
  is_found(host.context);
  CHECK_FALSE(std::filesystem::exists(note));
  holder::git::GitRepo repo;
  repo.open_existing(root);
  int updates = 0;
  for (const auto& commit : repo.history_all(200, std::nullopt).commits) {
    CHECK(commit.message.find("Rhubarb") == std::string::npos);
    if (commit.message.starts_with("Update translations")) ++updates;
    for (const auto& path : commit.changed_paths) {
      INFO(path);
      CHECK(repo.path_is_clean(path));
    }
  }
  CHECK(updates == 1);

  // Another device has only what the server has.
  REQUIRE(git_clone(&made, server.c_str(), copied.root_path.c_str(), nullptr) == 0);
  git_repository_free(made);
  OtherDevice other(host.dir / "other.db", copied);
  Synced{other.context, host.project_id}.sync(200);
  is_found(other.context);
  sync();
  is_found(host.context);
}
