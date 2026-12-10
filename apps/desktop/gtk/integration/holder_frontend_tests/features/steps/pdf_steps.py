from hashlib import sha256
from pathlib import Path
from time import monotonic, sleep
from urllib.parse import urlencode

from behave import given, then, when

from holder_frontend_tests.fixture_http import fixture_request

DAEMON = Path(__file__).resolve().parents[7] / "daemon"
SCAN = DAEMON / "tests/fixtures/ocr/fiche-par-idee.pdf"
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


def find_scan(project, scan):
    query = urlencode({"project_id": project["project_id"], "q": PHRASE})
    deadline = monotonic() + 30
    while monotonic() < deadline:
        hits = fixture_request("GET", f"/search/pdf-pages?{query}")
        if hits:
            hit, = hits
            assert hit["resource_id"] == scan["resource_id"], hit
            assert hit["pdf_page"] == {
                "asset_id": scan["asset_id"], "filename": SCAN.name, "page_number": 2,
            }, hit
            return hit
        sleep(0.1)
    raise AssertionError(f"No search result for the scanned page in {project['name']}")


@given("a PDF source card and a separate project with a French scan")
def seed_pdf_projects(context):
    context.pdf_project, context.pdf_card, location_id = seed_project("French PDF workflow")
    fixture_request("PUT", "/locations/preferred", {
        "project_id": context.pdf_project["project_id"], "location_id": location_id,
    })
    other, other_card, other_location = seed_project("Separate French PDF")
    other_scan = import_pdf(other["project_id"], other_card["card_id"], other_location, SCAN)
    find_scan(other, other_scan)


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
    path = {"Locke": LOCKE, "French scan": SCAN}[name]
    context.driver.attach_pdf(str(path))
    project_id = context.pdf_project["project_id"]
    attached = find_card_asset(project_id, context.pdf_card["card_id"], path)
    if path == SCAN:
        context.pdf_scan = attached
        context.pdf_hit = find_scan(context.pdf_project, attached)
    else:
        deadline = monotonic() + 30
        while monotonic() < deadline:
            if fixture_request("GET", f"/projects/{project_id}/extractions?asset_id={attached['asset_id']}"):
                return
            sleep(0.1)
        raise AssertionError(f"No extraction was saved for {path.name}")


@when("I open the scanned page from project search")
def open_scan(context):
    context.driver.select_project(context.pdf_project["name"])
    context.driver.search_cards(PHRASE)
    context.driver.open_search_result(f"{SCAN.name} · Page 2")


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


@when("I reopen Holder after rebuilding the PDF project")
def reopen_after_rebuild(context):
    project_id = context.pdf_project["project_id"]
    extraction_id = context.pdf_hit["extraction_id"]
    params = urlencode({"extraction_id": extraction_id, "target_language": "en"})
    reference, = fixture_request("GET", f"/projects/{project_id}/translations?{params}")
    translation_path = f"/projects/{project_id}/translations/{reference['resource_id']}"
    saved = fixture_request("GET", translation_path)
    assert saved["source"]["resource_id"] == extraction_id
    assert len(saved["source"]["revision_oid"]) == 40
    assert [page["source_page_number"] for page in saved["pages"]] == [1, 2]
    assert saved["provenance"]["model"].startswith("argos:fr-en@")

    context.driver.shutdown()
    fixture_request("POST", "/rebuild", {"project_id": project_id})
    rebuilt_hit = find_scan(context.pdf_project, context.pdf_scan)
    assert rebuilt_hit["extraction_id"] == extraction_id
    assert rebuilt_hit["page_text_sha256"] == context.pdf_hit["page_text_sha256"]
    assert fixture_request("GET", translation_path) == saved
    context.driver.launch()
