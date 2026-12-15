from hashlib import sha256
import json
from pathlib import Path
from shutil import copyfile
import subprocess
from tempfile import TemporaryDirectory
from time import monotonic, sleep
from urllib.parse import urlencode
from uuid import uuid4

from behave import given, then, when

from holder_frontend_tests.fixture_http import fixture_request

DAEMON = Path(__file__).resolve().parents[7] / "daemon"
SCAN = DAEMON / "tests/fixtures/ocr/fiche-par-idee.pdf"
LIBRARY_SCAN = Path(__file__).resolve().parents[2] / "fixtures/bibliotheque.pdf"
OTHER_SCAN_FILENAME = "separate-project-fiche-par-idee.pdf"
LOCKE = DAEMON / "docs/pdf-demonstrations/locke-commonplace-books-1706.pdf"
PHRASE = '"une fiche par"'


def import_pdf(project_id, card_id, location_id, path):
    job = fixture_request("POST", "/imports", {
        "project_id": project_id, "card_id": card_id, "location_id": location_id, "source_path": str(path),
    })
    deadline = monotonic() + 30
    while monotonic() < deadline:
        result = fixture_request("GET", f"/imports/{job['job_id']}")
        if result["status"] == "completed":
            return result
        assert result["status"] != "failed", result
        sleep(0.1)
    raise AssertionError(f"Timed out importing {path.name}")


def seed_project(name):
    project = fixture_request("POST", "/projects", {"name": name, "privacy_mode": "plain"})
    project_id = project["project_id"]
    card = fixture_request("POST", f"/projects/{project_id}/cards", {"title": "PDF sources"})
    location = fixture_request("POST", "/locations", {
        "project_id": project_id, "name": "PDF fixtures", "provider": "local_directory", "configuration": {},
    })
    location_id = location["location_id"]
    fixture_request("PUT", f"/locations/{location_id}/binding", {
        "values": {"root_path": str(Path(project["root_path"]).parent / f"{project_id}-assets")},
        "preview": "PDF fixtures",
    })
    return project, card, location_id


def find_scan(project, scan, filename):
    query = urlencode({"project_id": project["project_id"], "q": PHRASE})
    deadline = monotonic() + 30
    while monotonic() < deadline:
        hits = fixture_request("GET", f"/search/pdf-pages?{query}")
        if hits:
            hit, = hits
            assert hit["resource_id"] == scan["resource_id"], hit
            assert hit["pdf_page"] == {
                "asset_id": scan["asset_id"], "filename": filename, "page_number": 2,
            }, hit
            return hit
        sleep(0.1)
    raise AssertionError(f"No search result for the scanned page in {project['name']}")


def seed_pdf_source(context, name):
    context.pdf_project, context.pdf_card, location_id = seed_project(name)
    fixture_request("PUT", "/locations/preferred", {
        "project_id": context.pdf_project["project_id"], "location_id": location_id,
    })


@given("a PDF source card for automatic translation")
def seed_automatic_pdf(context):
    seed_pdf_source(context, "Automatic PDF translation")


@given("a PDF source card and a separate project with a French scan")
def seed_pdf_projects(context):
    seed_pdf_source(context, "French PDF workflow")
    other, other_card, other_location = seed_project("Separate French PDF")
    with TemporaryDirectory() as temporary:
        other_path = Path(temporary) / OTHER_SCAN_FILENAME
        copyfile(SCAN, other_path)
        other_scan = import_pdf(other["project_id"], other_card["card_id"], other_location, other_path)
    find_scan(other, other_scan, OTHER_SCAN_FILENAME)


@when("I open the PDF source card")
def open_pdf_card(context):
    context.driver.select_project(context.pdf_project["name"])
    context.driver.open_sidebar_card(context.pdf_card["title"])


def find_card_asset(project_id, card_id, path):
    digest = sha256(path.read_bytes()).hexdigest()
    deadline = monotonic() + 30
    while monotonic() < deadline:
        resources = fixture_request("GET", f"/projects/{project_id}/cards/{card_id}/resources")
        for resource in resources:
            for asset in resource["assets"]:
                if asset["original_filename"] == path.name and asset["plaintext_sha256"] == digest:
                    return {"resource_id": resource["resource_id"], "asset_id": asset["asset_id"]}
        sleep(0.1)
    raise AssertionError(f"{path.name} was not attached to the PDF source card")


@when('I attach the PDF fixture "{name}"')
def attach_pdf_fixture(context, name):
    path = {"Locke": LOCKE, "French scan": SCAN, "French library scan": LIBRARY_SCAN}[name]
    context.driver.attach_pdf(str(path))
    project_id = context.pdf_project["project_id"]
    attached = find_card_asset(project_id, context.pdf_card["card_id"], path)
    if path != LOCKE:
        context.pdf_scan = attached
        context.pdf_hit = find_scan(context.pdf_project, attached, path.name)
    else:
        context.pdf_book = attached
        deadline = monotonic() + 30
        while monotonic() < deadline:
            if fixture_request("GET", f"/projects/{project_id}/extractions?asset_id={attached['asset_id']}"):
                return
            sleep(0.1)
        raise AssertionError(f"No extraction was saved for {path.name}")


def manifest_path(root, resource_id):
    return root / "resources" / resource_id[:2] / resource_id[2:4] / f"{resource_id}.json"


@when("I load a project revision with both PDFs in one Resource")
def load_multi_asset_revision(context):
    project_id = context.pdf_project["project_id"]
    root = Path(context.pdf_project["root_path"])
    book_path = manifest_path(root, context.pdf_book["resource_id"])
    scan_path = manifest_path(root, context.pdf_scan["resource_id"])
    book = json.loads(book_path.read_text(encoding="utf-8"))
    scan = json.loads(scan_path.read_text(encoding="utf-8"))
    book_asset, = book["assets"]
    scan_asset, = scan["assets"]
    assert scan_asset["asset_id"] == context.pdf_scan["asset_id"]
    # Give the scan in the incoming revision its own identity so the daemon
    # indexes it independently. Keep it second to catch selection of the first asset.
    scan_asset["asset_id"] = str(uuid4())
    scan_asset["created_at"] = max(scan_asset["created_at"], book_asset["created_at"] + 1)
    scan_asset["updated_at"] = max(scan_asset["updated_at"], scan_asset["created_at"])
    for placement in scan_asset["placements"]:
        placement["placement_id"] = str(uuid4())
    book["assets"].append(scan_asset)
    scan["assets"] = []
    for path, manifest in ((book_path, book), (scan_path, scan)):
        path.write_text(json.dumps(manifest, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    subprocess.run(
        ["git", "-c", "user.name=Holder test", "-c", "user.email=test@example.invalid",
         "commit", "-m", "Group PDF fixtures under one resource", "--",
         str(book_path.relative_to(root)), str(scan_path.relative_to(root))],
        cwd=root, check=True, capture_output=True, timeout=10,
    )
    previous_extraction = context.pdf_hit["extraction_id"]
    fixture_request("POST", "/rebuild", {"project_id": project_id})

    resource_id = context.pdf_book["resource_id"]
    resource = fixture_request("GET", f"/projects/{project_id}/resources/{resource_id}")
    assert [asset["asset_id"] for asset in resource["assets"]] == [
        context.pdf_book["asset_id"], scan_asset["asset_id"],
    ]
    context.pdf_scan = {"resource_id": resource_id, "asset_id": scan_asset["asset_id"]}
    context.pdf_hit = find_scan(context.pdf_project, context.pdf_scan, SCAN.name)
    assert context.pdf_hit["extraction_id"] != previous_extraction


@when("I open the scanned page from project search")
def open_scan(context):
    context.driver.select_project(context.pdf_project["name"])
    context.driver.search_cards(PHRASE)
    title = f"{SCAN.name} · Page 2"
    context.driver.assert_only_search_result(PHRASE, title, f"{OTHER_SCAN_FILENAME} · Page 2")
    context.driver.open_search_result(title)


@when('I open the English PDF result for "{query}" from project search')
def open_english_result(context, query):
    context.driver.select_project(context.pdf_project["name"])
    context.driver.search_cards(query)
    filename = context.pdf_hit["pdf_page"]["filename"]
    context.driver.open_search_result(f"{filename} · Page 2 · English")


@then('the PDF preview should show "{text}"')
def check_preview_label(context, text):
    context.driver.wait_for_pdf_label(text)


@when('I click the PDF control "{name}"')
def click_pdf_control(context, name):
    context.driver.click_pdf_control(name)


@then('the PDF text should contain "{text}"')
def check_pdf_text(context, text):
    context.driver.wait_for_pdf_text(text)


@when("I preview an English translation of the PDF")
def preview_translation(context):
    context.driver.preview_french_pdf_translation()


def english_translations(context):
    project_id = context.pdf_project["project_id"]
    extraction_id = context.pdf_hit["extraction_id"]
    params = urlencode({"extraction_id": extraction_id, "target_language": "en"})
    return fixture_request("GET", f"/projects/{project_id}/translations?{params}")


@then("Holder should automatically save an English translation of the scan")
def wait_for_automatic_translation(context):
    project_id = context.pdf_project["project_id"]
    extraction_id = context.pdf_hit["extraction_id"]
    ocr = fixture_request("GET", f"/projects/{project_id}/extractions/{extraction_id}/ocr")
    assert ocr["language"] == "fra" and {"page_number": 2} in ocr["pages"], ocr
    deadline = monotonic() + 60
    while monotonic() < deadline:
        translations = english_translations(context)
        if translations:
            reference, = translations
            assert reference["automatic"] and reference["source_is_current"], reference
            context.automatic_translation = fixture_request(
                "GET", f"/projects/{project_id}/translations/{reference['resource_id']}",
            )
            assert context.automatic_translation["provenance"]["source_language"] == "fr"
            return
        sleep(0.25)
    raise AssertionError(f"No automatic English translation for extraction {extraction_id}")


@then("the PDF preview should show the saved English translation and its review notice")
def check_automatic_translation_label(context):
    pages = [str(page["source_page_number"]) for page in context.automatic_translation["pages"]
             if page.get("language_unclassified")]
    label = "Saved English translation"
    if pages:
        name = "page" if len(pages) == 1 else "pages"
        label += f" · Review unchanged {name} {', '.join(pages)}"
    context.driver.wait_for_pdf_label(label)


@then('the saved translation should highlight "{word}"')
def check_translation_highlight(context, word):
    page = context.automatic_translation["pages"][1]
    assert page["source_page_number"] == 2
    context.driver.wait_for_pdf_highlight(page["text"], word)


@when("I reopen Holder after rebuilding the PDF project")
def reopen_after_rebuild(context):
    project_id = context.pdf_project["project_id"]
    extraction_id = context.pdf_hit["extraction_id"]
    reference, = english_translations(context)
    translation_path = f"/projects/{project_id}/translations/{reference['resource_id']}"
    saved = fixture_request("GET", translation_path)
    assert saved["source"]["resource_id"] == extraction_id
    assert len(saved["source"]["revision_oid"]) == 40
    assert [page["source_page_number"] for page in saved["pages"]] == [1, 2]
    assert saved["provenance"]["model"].startswith("argos:fr-en@")

    context.driver.shutdown()
    fixture_request("POST", "/rebuild", {"project_id": project_id})
    rebuilt_hit = find_scan(context.pdf_project, context.pdf_scan, context.pdf_hit["pdf_page"]["filename"])
    assert rebuilt_hit["extraction_id"] == extraction_id
    assert rebuilt_hit["page_text_sha256"] == context.pdf_hit["page_text_sha256"]
    assert fixture_request("GET", translation_path) == saved
    context.driver.launch()
