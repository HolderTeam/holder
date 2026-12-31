"""Read a saved extraction through the daemon contract."""

import hashlib
import json
import os
import shutil
import subprocess
import sys
import time
from pathlib import Path

import pytest

from holder_capi import OperationError
from holder_http import Daemon, Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]


def test_extraction_reads_saved_pages_in_project():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), shared_daemon(binary))
    project = api.create_project("PDF extraction")
    other = api.create_project("Other PDF project")
    source = {"resource_id": "source-pdf", "asset_id": "source-asset", "plaintext_sha256": "a" * 64}
    provenance = {
        "operation": "pdf_embedded_text", "processor": "poppler-cpp", "processor_version": "26.07.0",
        "text_layout": "reading_order",
    }
    pages = ["Résumé", "Phrase on page two", "", "Page four"]
    resource = api.call("create_resource", project_id=project, resource={
        "type": "extraction",
        "label": "Saved PDF",
        "metadata": {
            **{f"extraction.source.{key}": [value] for key, value in source.items()},
            **{f"extraction.{key}": [value] for key, value in provenance.items()},
            "extraction.pages": pages,
        },
    })
    assert api.call("list_asset_extractions", project_id=project, asset_id=source["asset_id"]) == [{
        "project_id": project, "extraction_id": resource["resource_id"], "source": source,
        "provenance": provenance, "created_at": resource["created_at"],
        "title": None,
        "pages": [{"page_number": number, "text": text} for number, text in enumerate(pages, 1)],
    }]
    assert api.call("list_asset_extractions", project_id=other, asset_id=source["asset_id"]) == []
    with pytest.raises(OperationError) as missing:
        api.call("list_asset_extractions", project_id="missing-project", asset_id=source["asset_id"])
    assert missing.value.kind == "NotFound"


def test_translation_preview_requires_a_ready_model_and_existing_extraction():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = shared_daemon(binary)
    api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
    has_model = any(pack["status"] == "installed" for pack in api.call("list_translation_packs")["packs"])
    project = api.create_project("Translation preview availability")
    path = f"/projects/{project}/translation-previews"
    status, body = daemon.request(
        "POST", path, b'{"extraction_id":"sampo-extraction","source_language":"fi","target_language":"en"}',
    )
    assert status == (404 if has_model else 503)
    assert body["error"]["code"] == ("not_found" if has_model else "translation_preview_unavailable")
    status, body = daemon.request("GET", f"{path}/missing-job")
    assert status == 404
    assert body["error"]["code"] == "not_found"
    assert api.call("discard_translation_preview", project_id=project, job_id="missing-job") == {
        "discarded": False,
    }


# All sentences refer to a book. Check meaning without pinning punctuation or word order.
BOOK_SAMPLES = {
    "ar": "هذا كتاب جيد.",
    "az": "Bu yaxşı bir kitabdır.",
    "bg": "Това е добра книга.",
    "bn": "এটি একটি ভালো বই।",
    "ca": "Aquest és un bon llibre.",
    "cs": "To je dobrá kniha.",
    "da": "Dette er en god bog.",
    "de": "Das ist ein gutes Buch.",
    "el": "Αυτό είναι ένα καλό βιβλίο.",
    "eo": "Ĉi tio estas bona libro.",
    "es": "Este es un buen libro.",
    "et": "See on hea raamat.",
    "eu": "Hau liburu ona da.",
    "fa": "این کتاب خوبی است.",
    "fi": "Tämä on hyvä kirja.",
    "fr": "C’est un bon livre.",
    "ga": "Is leabhar maith é seo.",
    "gl": "Este é un bo libro.",
    "he": "זה ספר טוב.",
    "hi": "यह एक अच्छी किताब है।",
    "hu": "Ez egy jó könyv.",
    "id": "Ini adalah buku yang bagus.",
    "it": "Questo è un buon libro.",
    "ja": "これは良い本です。",
    "ko": "이것은 좋은 책입니다.",
    "ky": "Бул жакшы китеп.",
    "lt": "Tai gera knyga.",
    "lv": "Šī ir laba grāmata.",
    "ms": "Ini buku yang bagus.",
    "nb": "Dette er en god bok.",
    "nl": "Dit is een goed boek.",
    "pl": "To jest dobra książka.",
    "pt": "Este é um bom livro.",
    "pt-BR": "Este livro é muito bom.",
    "pt-PT": "O livro está na mesa.",
    "ro": "Aceasta este o carte bună.",
    "ru": "Это хорошая книга.",
    "sk": "Toto je dobrá kniha.",
    "sl": "To je dobra knjiga.",
    "sq": "Ky është një libër i mirë.",
    "sv": "Det här är en bra bok.",
    "sw": "Hiki ni kitabu kizuri.",
    "th": "นี่คือหนังสือที่ดี",
    "tl": "Maganda ang aklat na ito.",
    "tr": "Bu iyi bir kitap.",
    "uk": "Це хороша книга.",
    "ur": "یہ ایک اچھی کتاب ہے۔",
    "vi": "Đây là một cuốn sách hay.",
    "zh": "这是一本好书。",
    "zh-Hant": "這是一本好書。",
}


@pytest.fixture(scope="module")
def catalog_api():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or not os.environ.get("HOLDER_TEST_TRANSLATION_CATALOG"):
        pytest.skip("set HOLDER_TEST_TRANSLATION_CATALOG to download and exercise all supported models")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        yield api, api.create_project("Translation catalog")
    finally:
        daemon.close()


@pytest.mark.parametrize("language", BOOK_SAMPLES if os.environ.get("HOLDER_TEST_TRANSLATION_CATALOG") else [None])
def test_translation_catalog_inference(catalog_api, language):
    api, project = catalog_api

    source = "pt" if language in ("pt-BR", "pt-PT") else language

    def pack():
        model, = (item for item in api.call("list_translation_packs")["packs"]
                  if item["source_language"] == source and item["target_language"] == "en")
        return model

    model = pack()
    api.call("install_translation_pack", pack_id=model["pack_id"])
    ready = eventually(pack, lambda item: item["status"] in ("installed", "failed"), timeout=240)
    assert ready["status"] == "installed", ready
    pages = [BOOK_SAMPLES[language]]
    if language == "es":
        pages.extend(["", "La Dra. Pérez pagó 12,50 euros el 7 de septiembre de 2026.\n\n¿Cuánto cuesta el libro?"])
    elif language == "fi":
        verse = CONTRACT.parent / "daemon/tests/fixtures/translation/forging_of_the_sampo.fi.txt"
        pages.extend(["", verse.read_text(encoding="utf-8")])
    extraction = api.call("create_resource", project_id=project, resource={
        "type": "extraction", "label": model["source_name"],
        "metadata": {
            "extraction.source.resource_id": ["pdf-" + language],
            "extraction.source.asset_id": ["asset-" + language],
            "extraction.source.plaintext_sha256": ["a" * 64],
            "extraction.operation": ["pdf_embedded_text"],
            "extraction.processor": ["poppler-cpp"],
            "extraction.processor_version": ["1"],
            "extraction.text_layout": ["reading_order"],
            "extraction.pages": pages,
        },
    })
    job = api.call("start_translation_preview", project_id=project, request={
        "extraction_id": extraction["resource_id"], "source_language": language, "target_language": "en",
    })
    try:
        preview = eventually(
            lambda: api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"]),
            lambda state: state["status"] in ("completed", "failed"),
        )
        assert preview["status"] == "completed", preview
        result = preview["result"]
        assert "book" in result["pages"][0]["text"].lower()
        for number, (original, translated) in enumerate(zip(pages, result["pages"], strict=True), 1):
            assert translated["source_page_number"] == number
            assert [bool(line.strip()) for line in translated["text"].split("\n")] == [
                bool(line.strip()) for line in original.split("\n")
            ]
        if language == "es":
            text = result["pages"][2]["text"]
            assert "Pérez" in text and "2026" in text and ("12.50" in text or "12,50" in text), text
        assert result["provenance"]["source_language"] == language
        expected = f"argos:{model['pack_id']}@{model['version']}#sha256={model['sha256']}"
        assert result["provenance"]["model"] == expected
        saved = api.call("create_translation", project_id=project, translation=result)
        reopened = api.call("get_translation", project_id=project, resource_id=saved["resource_id"])
        assert reopened["provenance"] == result["provenance"]
        assert reopened["pages"] == result["pages"]
    finally:
        api.call("discard_translation_preview", project_id=project, job_id=job["job_id"])


def test_translation_pack_catalog_and_unknown_id():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = shared_daemon(binary)
    api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
    packs = api.call("list_translation_packs")["packs"]
    if packs:
        ids = [pack["pack_id"] for pack in packs]
        assert ids == sorted(ids)
        languages = BOOK_SAMPLES.keys() - {"pt-BR", "pt-PT"}
        assert len(packs) == len(set(ids))
        assert {item["source_language"] for item in packs if item["target_language"] == "en"} == languages
        reverse, = (item for item in packs if item["target_language"] != "en")
        assert (reverse["pack_id"], reverse["source_language"], reverse["target_language"]) == ("en-fr", "en", "fr")
        assert all(item["source_name"] for item in packs)
        pack, = (pack for pack in packs if pack["pack_id"] == "de-en")
        assert (pack["source_language"], pack["target_language"]) == ("de", "en")
        assert pack["download_bytes"] > 0
        assert pack["status"] == "available"
    status, _ = daemon.request("POST", "/translation-packs/unknown/install")
    assert status == (404 if packs else 503)


def test_ocr_pack_catalog_and_unknown_id(tmp_path, monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    monkeypatch.setenv("TESSDATA_PREFIX", str(tmp_path))
    (tmp_path / "deu.traineddata").write_bytes(b"not a usable model")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        pack, = api.call("list_ocr_packs")["packs"]
        assert pack["pack_id"] == pack["language"] == "deu"
        assert pack["download_bytes"] > 0
        assert pack["status"] == "available"
        assert daemon.request("POST", "/ocr-packs/unknown/install")[0] == 404
    finally:
        daemon.close()


def test_holderctl_primary_translation_language():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or not (cli := Path(binary).resolve().with_stem("holderctl")).is_file():
        pytest.skip("set HOLDER_DAEMON to run with its sibling holderctl")
    daemon = Daemon(binary)
    try:
        cli_env = {
            **os.environ,
            "XDG_DATA_HOME": str(daemon.directory / "data"),
            "XDG_CONFIG_HOME": str(daemon.directory / "config"),
        }
        if library_path := cli_env.get("HOLDER_DAEMON_LIBRARY_PATH"):
            cli_env["LD_LIBRARY_PATH"] = library_path

        def run(*args):
            return subprocess.run(
                [str(cli), "translation", *args], env=cli_env, capture_output=True,
                text=True, timeout=10, check=False,
            )

        read = run("primary-language")
        assert read.returncode == 0, read.stderr
        assert read.stdout.startswith("Primary language: en\nSupported languages: en")
        initial = json.loads(run("primary-language", "--json").stdout)
        assert initial["language"] == "en"
        supported = initial["supported_languages"]
        target = "fr" if "fr" in supported else "en"
        written = run("primary-language", "--json", target, "--if-unset")
        assert written.returncode == 0, written.stderr
        expected = {"language": target, "supported_languages": supported, "project_languages": []}
        assert json.loads(written.stdout) == expected
        assert daemon.request("GET", "/translation/primary-language") == (200, expected)

        invalid = run("primary-language", "00", "--json")
        assert invalid.returncode != 0
        assert json.loads(invalid.stderr)["error"]["code"] == "invalid_argument"
        daemon.restart()
        assert json.loads(run("primary-language", "--json").stdout) == expected

        english = {"language": "en", "supported_languages": supported, "project_languages": []}
        assert json.loads(run("primary-language", "en", "--json").stdout) == english
        daemon.restart()
        assert json.loads(run("primary-language", target, "--if-unset", "--json").stdout) == english

        if "fr" in supported:
            packs = run("packs", "list")
            assert packs.returncode == 0, packs.stderr
            assert any(line.startswith("en-fr ") and "English to French" in line for line in packs.stdout.splitlines())
    finally:
        daemon.close()


def write_pdf(
    path: Path, scan: bytes | None = None, texts=(b"First page", b"Phrase on page two"),
    *, scan_page=1, scan_size=(800, 180), scan_rgb=False, scan_render_width=230,
) -> bytes:
    kids = b" ".join(b"%d 0 R" % (4 + 2 * index) for index in range(len(texts)))
    objects = [
        b"<< /Type /Catalog /Pages 2 0 R >>",
        b"<< /Type /Pages /Kids [%s] /Count %d >>" % (kids, len(texts)),
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
    ]
    image_id = 4 + 2 * len(texts)
    for index, text in enumerate(texts):
        scanned = scan is not None and index == scan_page
        page_width, page_height = 250, 200
        if scanned:
            width, height = scan_size
            render_height = (scan_render_width * height + width - 1) // width
            page_width = scan_render_width + 20
            page_height = max(page_height, render_height + 20)
            stream = b"q %d 0 0 %d 10 %d cm /Scan Do Q" % (
                scan_render_width, render_height, min(80, page_height - render_height),
            )
        elif b"\n" in text:
            stream = b"BT /F 10 Tf 12 TL 10 175 Td " + b" ".join(
                b"(" + line + b") Tj T*" for line in text.splitlines()
            ) + b" ET"
        else:
            stream = b"BT /F 14 Tf 10 30 Td (" + text + b") Tj ET"
        xobjects = b"/XObject << /Scan %d 0 R >> " % image_id if scanned else b""
        objects.extend([
            (
                b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %d %d] /Resources "
                b"<< /Font << /F 3 0 R >> %s>> /Contents %d 0 R >>"
                % (page_width, page_height, xobjects, 5 + 2 * index)
            ),
            b"<< /Length %d >>\nstream\n%s\nendstream" % (len(stream), stream),
        ])
    if scan is not None:
        objects.append(
            b"<< /Type /XObject /Subtype /Image /Width %d /Height %d "
            b"/ColorSpace /%s /BitsPerComponent 8 /Filter /DCTDecode /Length %d >>\n"
            b"stream\n%s\nendstream" % (*scan_size, b"DeviceRGB" if scan_rgb else b"DeviceGray", len(scan), scan)
        )
    data = bytearray(b"%PDF-1.4\n")
    offsets = []
    for number, body in enumerate(objects, 1):
        offsets.append(len(data))
        data.extend(b"%d 0 obj\n%s\nendobj\n" % (number, body))
    xref = len(data)
    data.extend(b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1))
    for offset in offsets:
        data.extend(b"%010d 00000 n \n" % offset)
    data.extend(b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objects) + 1, xref))
    path.write_bytes(data)
    return bytes(data)


def translation_ids(results):
    return [item["resource_id"] for item in results]


def eventually(read, accepts, timeout=20, daemon=None, observe_after_timeout=0):
    """Poll for a value, with an optional observation window after a missed deadline."""
    start = time.monotonic()
    deadline = start + timeout
    while True:
        value = read()
        now = time.monotonic()
        if accepts(value):
            if now <= deadline or not observe_after_timeout:
                return value
            message = f"Value arrived after {now - start:.2f} s, beyond the {timeout} s timeout."
            break
        if now >= deadline + observe_after_timeout:
            message = f"No accepted value after {timeout + observe_after_timeout} s. Last value: {value!r}"
            break
        time.sleep(0.5 if now >= deadline else 0.1)
    if daemon is not None:
        daemon.log.flush()
        log = (daemon.directory / "daemon.log").read_text(errors="replace")
        print(log.replace(daemon.token, "[redacted]") if daemon.token else log, end="", file=sys.stderr)
    raise AssertionError(message)


def test_saved_pdf_text_is_searchable_by_attachment_and_page(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = shared_daemon(binary)
    ir = extract(CONTRACT, "interface")
    contract = load_contract(CONTRACT, "interface")
    api = Http(ir, contract, daemon)
    remote = tmp_path / "metadata-remote"
    source = api.call("create_project", project={
        "name": "PDF passage search", "privacy_mode": "encrypted_git", "git_remote_url": str(remote),
    })
    project = source["project_id"]
    other = api.create_project("Other PDF passage search")
    books = CONTRACT.parent / "daemon/docs/pdf-demonstrations"
    french = books / "langlois-seignobos-historical-method-1899.pdf"

    def import_book(project_id, card_id, location_id, book):
        job = api.call("start_asset_import", request={
            "project_id": project_id, "card_id": card_id,
            "location_id": location_id, "source_path": str(book),
        })
        result = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda state: state["status"] in ("completed", "failed"),
        )
        assert result["status"] == "completed", result
        return result

    def setup(project_id, directory):
        card = api.call("create_card", project_id=project_id, card={"title": "Historical methods"})
        location = api.expect(*daemon.request("POST", "/locations", json.dumps({
            "project_id": project_id, "name": "Books", "provider": "local_directory", "configuration": {},
        }).encode()))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / directory)}, "preview": "Local books",
        })
        return card["card_id"], location

    card, location = setup(project, "books")
    other_card, other_location = setup(other, "other-books")
    import_book(project, card, location, books / "locke-commonplace-books-1706.pdf")
    target = import_book(project, card, location, french)
    other_target = import_book(other, other_card, other_location, french)

    def search(project_id):
        return api.call("search_pdf_pages", project_id=project_id, q='"cross-references"', limit=1)

    hit, = eventually(lambda: search(project), bool)
    assert hit["resource_id"] == target["resource_id"]
    assert hit["pdf_page"] == {
        "asset_id": target["asset_id"], "filename": french.name, "page_number": 11,
    }
    span, = hit["snippet_ranges"]
    assert hit["snippet"].encode()[span["start_byte"]:span["end_byte"]].decode() == "cross-references"
    assert hit["translation_id"] is None
    assert hit["attachment_sha256"] == hashlib.sha256(french.read_bytes()).hexdigest()
    saved = api.call("list_asset_extractions", project_id=project, asset_id=target["asset_id"])
    extraction, = (item for item in saved if item["extraction_id"] == hit["extraction_id"])
    page, = (page for page in extraction["pages"] if page["page_number"] == 11)
    assert hit["page_text_sha256"] == hashlib.sha256(page["text"].encode()).hexdigest()
    assert api.call(
        "search_pdf_pages", project_id=project, q='"cross-references"', limit=1, offset=1,
    ) == []
    resource_hit, = api.call(
        "search_resources", project_id=project, q='type:extraction AND "cross-references"',
    )
    assert hit["extraction_id"] == resource_hit["resource_id"]
    assert resource_hit["resource_id"] != target["resource_id"]
    assert "pdf_page" not in resource_hit
    other_hit, = eventually(lambda: search(other), bool)
    assert other_hit["pdf_page"]["asset_id"] == other_target["asset_id"]
    assert other_hit["resource_id"] != hit["resource_id"]
    api.call("rebuild_project", request={"project_id": project})
    rebuilt, = search(project)
    assert rebuilt["extraction_id"] == hit["extraction_id"]
    assert rebuilt["pdf_page"] == hit["pdf_page"]
    assert rebuilt["snippet"] == hit["snippet"]

    token = api.call("export_project_recovery_token", project_id=project, request={"pin": "velvet badger lantern"})
    shutil.copytree(source["root_path"], remote)
    receiver = Daemon(binary)
    try:
        received = Http(ir, contract, receiver)
        recovered = received.call("import_recovery_token_global", request={
            "pin": "velvet badger lantern", "recovery_token": token["recovery_token"],
        })
        assert recovered["pull_status"] == "succeeded", recovered
        synced, = received.call("search_pdf_pages", project_id=project, q='"cross-references"', limit=1)
        assert synced["resource_id"] == target["resource_id"]
        assert synced["extraction_id"] == hit["extraction_id"]
        assert synced["page_text_sha256"] == hit["page_text_sha256"]
        assert synced["pdf_page"] == hit["pdf_page"]
        assert synced["snippet"] == hit["snippet"]
        asset_path = f"/resources/{target['resource_id']}/assets/{target['asset_id']}/content"
        assert receiver.exchange("GET", asset_path)[0] == 409
    finally:
        receiver.close()


@pytest.mark.parametrize(("language", "fixture", "phrase"), [
    ("eng", "walnut-market", "WALNUT MARKET 742"),
    ("fra", "fiche-par-idee", "UNE FICHE PAR IDÉE"),
    ("deu", "offene-buecher", "DIE BÜCHER SIND OFFEN"),
], ids=["english", "french", "system-german"])
def test_ocr_preserves_pdf_page_numbers_and_saves_standalone_image_text(
    tmp_path, monkeypatch, language, fixture, phrase,
):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    if language == "fra" and not os.environ.get("HOLDER_TEST_FRENCH_OCR"):
        pytest.skip("install French Tesseract data and set HOLDER_TEST_FRENCH_OCR to test French OCR")
    if language == "deu" and not os.environ.get("HOLDER_TEST_SYSTEM_GERMAN_OCR"):
        pytest.skip("install German Tesseract data and set HOLDER_TEST_SYSTEM_GERMAN_OCR to test system OCR")
    monkeypatch.setenv("HOLDER_OCR_LANGUAGE", language)
    bundled_data = os.environ.get("HOLDER_TEST_BUNDLED_OCR_DATA")
    fixtures = CONTRACT.parent / "daemon/tests/fixtures/ocr"
    jpeg = fixtures / f"{fixture}.jpg"
    pdf = tmp_path / "mixed.pdf"
    write_pdf(pdf, jpeg.read_bytes())

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        if language == "deu":
            pack, = api.call("list_ocr_packs")["packs"]
            assert pack["language"] == "deu"
            assert pack["status"] == "installed"
            assert api.call("install_ocr_pack", pack_id="deu") == pack
            assert not (daemon.directory / "data/holder/ocr-packs").exists()
        project = api.create_project("Scanned text")
        card = api.call("create_card", project_id=project, card={"title": "Scans"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            b'{"project_id":"%s","name":"Scans","provider":"local_directory","configuration":{}}'
            % project.encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })

        saved = {}
        for path, page_number, operation in (
            (fixtures / f"{fixture}.png", 1, "image_ocr"),
            (jpeg, 1, "image_ocr"),
            (pdf, 2, "pdf_embedded_text"),
        ):
            job = api.call("start_asset_import", request={
                "project_id": project, "card_id": card["card_id"],
                "location_id": location, "source_path": str(path),
            })
            imported = eventually(
                lambda job_id=job["job_id"]: api.call("get_asset_import_job", job_id=job_id),
                lambda job: job["status"] in ("completed", "failed"),
            )
            assert imported["status"] == "completed", imported
            asset_id = imported["asset_id"]
            result, = eventually(
                lambda asset_id=asset_id: api.call("list_asset_extractions", project_id=project, asset_id=asset_id),
                bool,
            )
            assert result["source"]["plaintext_sha256"] == hashlib.sha256(path.read_bytes()).hexdigest()
            assert [page["page_number"] for page in result["pages"]] == list(range(1, page_number + 1))
            assert phrase in " ".join(result["pages"][-1]["text"].upper().split())
            assert result["provenance"]["operation"] == operation
            ocr = api.call("get_extraction_ocr", project_id=project, resource_id=result["extraction_id"])
            assert ocr["pages"] == [{"page_number": page_number}]
            assert ocr["language"] == language
            assert ocr["processor_version"]
            if path == pdf:
                assert result["pages"][0] == {"page_number": 1, "text": "First page"}
                hit, = api.call("search_pdf_pages", project_id=project, q=f'"{phrase}"')
                assert hit["pdf_page"]["asset_id"] == asset_id
                assert hit["pdf_page"]["page_number"] == page_number
                if language == "fra" and os.environ.get("HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION"):
                    extraction_id = result["extraction_id"]
                    job = api.call("start_translation_preview", project_id=project, request={
                        "extraction_id": extraction_id, "source_language": "fr", "target_language": "en",
                    })
                    completed = eventually(
                        lambda job_id=job["job_id"]: api.call(
                            "get_translation_preview_job", project_id=project, job_id=job_id,
                        ),
                        lambda status: status["status"] in ("completed", "failed"),
                    )
                    assert completed["status"] == "completed", completed
                    translated_page = completed["result"]["pages"][1]
                    assert translated_page["source_page_number"] == page_number
                    assert "idea" in translated_page["text"].lower()
                    translation = api.call("create_translation", project_id=project, translation=completed["result"])
                    assert api.call("discard_translation_preview", project_id=project, job_id=job["job_id"]) == {
                        "discarded": True,
                    }
                    assert translation_ids(api.call("list_extraction_translations", project_id=project,
                                                    extraction_id=extraction_id, target_language="en")) == [
                        translation["resource_id"],
                    ]
                    daemon.restart()
                    assert api.call("get_translation", project_id=project,
                                    resource_id=translation["resource_id"]) == translation
                if bundled_data and language in ("eng", "fra"):
                    # The same scanned page must fail explicit OCR when its bundled model is hidden.
                    model = Path(bundled_data) / f"{language}.traineddata"
                    hidden = model.rename(model.with_suffix(".hidden"))
                    try:
                        target = (
                            f"/projects/{project}/extractions/preview?resource_id={imported['resource_id']}"
                            f"&asset_id={asset_id}&ocr_language={language}"
                        )
                        status, body = daemon.request("POST", target)
                        assert status == 422, body
                        assert "OCR language data is unavailable" in body["error"]["message"]
                    finally:
                        hidden.rename(model)
            else:
                preview = api.call("preview_pdf_extraction", project_id=project,
                                   resource_id=imported["resource_id"], asset_id=asset_id,
                                   extraction_id=result["extraction_id"], ocr_language=language)
                assert preview["result"]["pages"] == result["pages"]
                reviewed = api.call("save_pdf_extraction_preview", project_id=project,
                                    preview_id=preview["preview_id"], decision={"mode": "replace"})
                assert reviewed == result
            saved[asset_id] = (result, ocr)

        api.call("rebuild_project", request={"project_id": project})
        for asset_id, (result, ocr) in saved.items():
            assert api.call("list_asset_extractions", project_id=project, asset_id=asset_id) == [result]
            assert api.call("get_extraction_ocr", project_id=project, resource_id=result["extraction_id"]) == ocr
    finally:
        daemon.close()


@pytest.mark.parametrize("managed", [False, True], ids=["system", "managed"])
def test_reviewed_rerun_can_choose_an_installed_ocr_language(tmp_path, monkeypatch, managed):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    if managed and not os.environ.get("HOLDER_TEST_INSTALL_OCR_PACK"):
        pytest.skip("set HOLDER_TEST_INSTALL_OCR_PACK to test the pinned upstream download")
    language = "deu" if managed else os.environ.get("HOLDER_TEST_RERUN_OCR_LANGUAGE", "eng")
    if managed:
        empty_data = tmp_path / "empty-tessdata"
        empty_data.mkdir()
        monkeypatch.setenv("TESSDATA_PREFIX", str(empty_data))
    monkeypatch.setenv("HOLDER_OCR_LANGUAGE", "zz_missing_default")
    fixtures = CONTRACT.parent / "daemon/tests/fixtures/ocr"
    image = fixtures / "walnut-market.png"
    pdf = tmp_path / "mixed.pdf"
    write_pdf(pdf, (fixtures / "walnut-market.jpg").read_bytes())

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("OCR language selection")
        card = api.call("create_card", project_id=project, card={"title": "Scans"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            b'{"project_id":"%s","name":"Scans","provider":"local_directory","configuration":{}}'
            % project.encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })

        for path, ocr_page in ((pdf, 2), (image, 1)):
            job = api.call("start_asset_import", request={
                "project_id": project, "card_id": card["card_id"],
                "location_id": location, "source_path": str(path),
            })
            imported = eventually(
                lambda job_id=job["job_id"]: api.call("get_asset_import_job", job_id=job_id),
                lambda state: state["status"] in ("completed", "failed"),
            )
            assert imported["status"] == "completed", imported
            asset_id = imported["asset_id"]
            resource_id = imported["resource_id"]

            def saved(asset_id=asset_id):
                return api.call("list_asset_extractions", project_id=project, asset_id=asset_id)

            original = eventually(saved, bool) if path == pdf else []
            arguments = {"project_id": project, "resource_id": resource_id, "asset_id": asset_id}
            if original:
                arguments["extraction_id"] = original[0]["extraction_id"]
                assert original[0]["pages"] == [
                    {"page_number": 1, "text": "First page"}, {"page_number": 2, "text": ""},
                ]
            target = f"/projects/{project}/extractions/preview?resource_id={resource_id}&asset_id={asset_id}"
            status, body = daemon.request("POST", f"{target}&ocr_language=zz_missing_requested")
            assert status == 422
            assert "OCR language data is unavailable" in body["error"]["message"]
            status, _ = daemon.request("POST", f"{target}&ocr_language=..%2Feng")
            assert status == 400

            if managed and path == pdf:
                assert daemon.request("POST", f"{target}&ocr_language=deu")[0] == 422
                pack, = api.call("list_ocr_packs")["packs"]
                assert pack["status"] == "available"
                cli = daemon.binary_path.with_stem("holderctl")
                if cli.is_file():
                    installed = subprocess.check_output(
                        [str(cli), "ocr", "packs", "install", "deu", "--json"],
                        env={**os.environ, "XDG_DATA_HOME": str(daemon.directory / "data"),
                             "XDG_CONFIG_HOME": str(daemon.directory / "config")},
                        timeout=30,
                    )
                    assert json.loads(installed)["status"] == "installed"
                installed = api.call("install_ocr_pack", pack_id="deu")
                assert installed["status"] == "installed"
                assert api.call("list_ocr_packs")["packs"] == [installed]
                file = daemon.directory / "data/holder/ocr-packs/deu.traineddata"
                assert hashlib.sha256(file.read_bytes()).hexdigest() == installed["sha256"]

            preview = api.call("preview_pdf_extraction", **arguments, ocr_language=language)
            assert "WALNUT MARKET 742" in " ".join(preview["result"]["pages"][-1]["text"].upper().split())
            assert saved() == original
            result = api.call("save_pdf_extraction_preview", project_id=project, preview_id=preview["preview_id"],
                              decision={"mode": "replace" if original else "create"})
            if original:
                assert result["extraction_id"] == original[0]["extraction_id"]
                assert result["pages"][0] == original[0]["pages"][0]
            ocr = api.call("get_extraction_ocr", project_id=project, resource_id=result["extraction_id"])
            assert ocr["language"] == language
            assert ocr["pages"] == [{"page_number": ocr_page}]
            assert saved() == [result]

        if managed:
            file = daemon.directory / "data/holder/ocr-packs/deu.traineddata"
            file.write_bytes(b"truncated data")
            assert api.call("list_ocr_packs")["packs"][0]["status"] == "available"
            assert daemon.request("POST", f"{target}&ocr_language=deu")[0] == 422
            repaired = api.call("install_ocr_pack", pack_id="deu")
            assert repaired["status"] == "installed"
            assert hashlib.sha256(file.read_bytes()).hexdigest() == repaired["sha256"]
            daemon.restart()
            assert api.call("list_ocr_packs")["packs"] == [repaired]
    finally:
        daemon.close()


@pytest.mark.parametrize("missing_all_data", [True, False], ids=["missing-pack", "incomplete-combination"])
def test_pdf_retries_deferred_ocr_after_restart(tmp_path, monkeypatch, missing_all_data):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    tessdata = os.environ.get("TESSDATA_PREFIX")
    if missing_all_data:
        empty_data = tmp_path / "empty-tessdata"
        empty_data.mkdir()
        monkeypatch.setenv("TESSDATA_PREFIX", str(empty_data))
    elif bundled_data := os.environ.get("HOLDER_TEST_BUNDLED_OCR_DATA"):
        # Let Tesseract load English so this run tests rejection of a partial combination.
        monkeypatch.setenv("TESSDATA_PREFIX", bundled_data)
    monkeypatch.setenv("HOLDER_OCR_LANGUAGE", "eng" if missing_all_data else "eng+zz_missing")
    pdf = tmp_path / "mixed.pdf"
    scan = CONTRACT.parent / "daemon/tests/fixtures/ocr/walnut-market.jpg"
    write_pdf(pdf, scan.read_bytes())

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Deferred recognition")
        card = api.call("create_card", project_id=project, card={"title": "Scan"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            b'{"project_id":"%s","name":"Scans","provider":"local_directory","configuration":{}}'
            % project.encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })
        job = api.call("start_asset_import", request={
            "project_id": project, "card_id": card["card_id"],
            "location_id": location, "source_path": str(pdf),
        })
        imported = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda job: job["status"] in ("completed", "failed"),
        )
        assert imported["status"] == "completed", imported

        def saved():
            return api.call("list_asset_extractions", project_id=project, asset_id=imported["asset_id"])

        original, = eventually(saved, bool)
        assert original["pages"] == [{"page_number": 1, "text": "First page"}, {"page_number": 2, "text": ""}]
        resource_id = original["extraction_id"]
        with pytest.raises(OperationError) as missing:
            api.call("get_extraction_ocr", project_id=project, resource_id=resource_id)
        assert missing.value.kind == "NotFound"
        api.call("update_resource", project_id=project, resource_id=resource_id,
                 update={"metadata": {"extraction.pages": ["Reviewed first page", ""]}})

        if tessdata is None:
            monkeypatch.delenv("TESSDATA_PREFIX", raising=False)
        else:
            monkeypatch.setenv("TESSDATA_PREFIX", tessdata)
        monkeypatch.setenv("HOLDER_OCR_LANGUAGE", "eng")
        daemon.restart()

        completed, = eventually(saved, lambda results: results and results[0]["pages"][1]["text"])
        assert completed["extraction_id"] == resource_id
        assert completed["source"] == original["source"]
        assert completed["created_at"] == original["created_at"]
        assert completed["pages"][0] == {"page_number": 1, "text": "Reviewed first page"}
        assert "WALNUT MARKET 742" in " ".join(completed["pages"][1]["text"].upper().split())
        ocr = api.call("get_extraction_ocr", project_id=project, resource_id=resource_id)
        assert ocr["language"] == "eng"
        assert ocr["pages"] == [{"page_number": 2}]
        resource = api.call("get_resource", project_id=project, resource_id=resource_id)
        assert "extraction.ocr.deferred_page_numbers" not in resource["metadata"]
    finally:
        daemon.close()


def test_discard_pdf_previews_releases_capacity_without_saving(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Discard PDF previews")
        other = api.create_project("Another project")
        card = api.call("create_card", project_id=project, card={"title": "Source"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            json.dumps({
                "project_id": project, "name": "Files", "provider": "local_directory", "configuration": {},
            }).encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })
        pdf = tmp_path / "guide.pdf"
        write_pdf(pdf)
        job = api.call("start_asset_import", request={
            "project_id": project, "card_id": card["card_id"], "location_id": location, "source_path": str(pdf),
        })
        imported = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda state: state["status"] in ("completed", "failed"),
        )
        assert imported["status"] == "completed", imported

        def preview():
            return api.call("preview_pdf_extraction", project_id=project, resource_id=imported["resource_id"],
                            asset_id=imported["asset_id"])["preview_id"]

        def discard(preview_id, project_id=project):
            return api.call("discard_pdf_extraction_preview", project_id=project_id, preview_id=preview_id)

        ids = [preview() for _ in range(8)]
        assert discard(ids[0], other) == {"discarded": False}
        target = (f"/projects/{project}/extractions/preview?resource_id={imported['resource_id']}"
                  f"&asset_id={imported['asset_id']}")
        status, full = daemon.request("POST", target)
        assert status == 503
        assert full["error"]["code"] == "extraction_unavailable"
        assert "Too many PDF previews" in full["error"]["message"]
        for preview_id in ids:
            assert discard(preview_id) == {"discarded": True}
            assert discard(preview_id) == {"discarded": False}

        status, _ = daemon.request(
            "POST", f"/projects/{project}/extractions/preview/{ids[0]}", b'{"mode":"alternative"}',
        )
        assert status == 404
        new_id = preview()
        saved = api.call("save_pdf_extraction_preview", project_id=project, preview_id=new_id,
                         decision={"mode": "alternative"})
        assert saved["pages"][1]["text"] == "Phrase on page two"
        assert discard(new_id) == {"discarded": False}
    finally:
        daemon.close()


def test_pdf_import_restart_review_and_suppression(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("PDF lifecycle")
        card = api.call("create_card", project_id=project, card={"title": "PDF source"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            b'{"project_id":"%s","name":"Files","provider":"local_directory","configuration":{}}'
            % project.encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })
        pdf = tmp_path / "guide.pdf"
        expected_hash = hashlib.sha256(write_pdf(pdf)).hexdigest()
        job = api.call("start_asset_import", request={
            "project_id": project, "card_id": card["card_id"], "location_id": location, "source_path": str(pdf),
        })
        imported = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda job: job["status"] in ("completed", "failed"),
        )
        assert imported["status"] == "completed", imported

        def saved():
            return api.call("list_asset_extractions", project_id=project, asset_id=imported["asset_id"])

        original, = eventually(saved, bool)
        assert original["source"]["plaintext_sha256"] == expected_hash
        assert original["pages"][1] == {"page_number": 2, "text": "Phrase on page two"}
        document = original["extraction_id"]
        root = Path(api.call("get_project", project_id=project)["root_path"])
        extraction_path, = root.glob(f"resources/**/{document}.json")
        extraction_commit = subprocess.check_output(
            ["git", "-C", root, "log", "-1", "--format=%H", "--", extraction_path.relative_to(root)],
            text=True,
        ).strip()
        # Ensure the change feed has observed the saved extraction before reverting it.
        eventually(
            lambda: api.expect(*daemon.request("GET", f"/events/cursor?project_id={project}"))["git_revisions"][project],
            lambda revision: subprocess.run(
                ["git", "-C", root, "merge-base", "--is-ancestor", extraction_commit, revision], check=False,
            ).returncode == 0,
        )
        subprocess.run(
            ["git", "-C", root, "-c", "user.name=Holder Test", "-c", "user.email=test@example.invalid",
             "revert", "--no-edit", extraction_commit],
            check=True, capture_output=True,
        )
        api.call("rebuild_project", request={"project_id": project})
        regenerated, = eventually(saved, bool, timeout=5)
        assert regenerated["extraction_id"] == document
        assert regenerated["pages"] == original["pages"]
        original = regenerated
        daemon.restart()
        assert saved() == [original]

        def preview(extraction_id=None):
            return api.call("preview_pdf_extraction", project_id=project, resource_id=imported["resource_id"],
                            asset_id=imported["asset_id"], extraction_id=extraction_id)

        def save(candidate, mode):
            return api.call("save_pdf_extraction_preview", project_id=project, preview_id=candidate["preview_id"],
                            decision={"mode": mode})

        candidate = preview(document)
        assert candidate["result"]["pages"] == original["pages"]
        assert candidate["base_revision"]
        request = {
            "source": {"resource_id": document, "revision_oid": candidate["base_revision"]},
            "target_language": "fr",
            "pages": [
                {"source_page_number": 1, "text": "Première page"},
                {"source_page_number": 2, "text": "Deuxième page"},
            ],
            "provenance": {
                "processor": "test translator", "processor_version": "1", "model": "test model",
                "source_language": "en",
            },
        }
        for pages in ([], request["pages"][:1], request["pages"][::-1], [request["pages"][0]] * 2):
            with pytest.raises(OperationError) as invalid:
                api.call("create_translation", project_id=project, translation={**request, "pages": pages})
            assert invalid.value.kind == "InvalidArgument"
        for invalid_source in ({"revision_oid": "g" * 40}, {"resource_id": "invalid/id"}):
            with pytest.raises(OperationError) as invalid:
                api.call("create_translation", project_id=project, translation={
                    **request, "source": {**request["source"], **invalid_source},
                })
            assert invalid.value.kind == "InvalidArgument"
        foreign = api.create_project("Other translation project")
        with pytest.raises(OperationError) as missing:
            api.call("create_translation", project_id=foreign, translation=request)
        assert missing.value.kind == "NotFound", missing.value
        translated = api.call("create_translation", project_id=project, translation=request)
        assert translated["source"] == request["source"]
        assert translated["pages"] == request["pages"]
        assert translated["provenance"]["source_language"] == "en"
        renamed = api.call("update_resource", project_id=project, resource_id=translated["resource_id"],
                           update={"label": "French PDF translation"})
        assert renamed["label"] == "French PDF translation"
        assert api.call("get_translation", project_id=project, resource_id=translated["resource_id"]) == translated
        for update in ({"type": "website"}, {"metadata": {"translation.pages": ["Unvalidated text"]}}):
            with pytest.raises(OperationError) as cannot_edit:
                api.call("update_resource", project_id=project, resource_id=translated["resource_id"], update=update)
            assert cannot_edit.value.kind == "InvalidArgument"
        prefix = "One two three four five six seven eight nine ten eleven twelve. "
        english_page = prefix + "Résumé: Cobalt [archive] and sapphire."
        english = api.call("create_translation", project_id=project, translation={
            **request, "target_language": "en",
            "pages": [
                {"source_page_number": 1, "text": "Cover"},
                {"source_page_number": 2, "text": english_page},
            ],
        })
        english_id = english["resource_id"]

        def english_hits():
            return api.call("search_pdf_pages", project_id=project, q="cobalt OR sapphire")

        english_hit, = english_hits()
        assert english_hit["translation_id"] == english_id
        assert "Cobalt [archive] and sapphire." in english_hit["snippet"]
        assert english_hit["snippet"] != english_page
        snippet = english_hit["snippet"].encode()
        assert [
            snippet[span["start_byte"]:span["end_byte"]].decode() for span in english_hit["snippet_ranges"]
        ] == ["Cobalt", "sapphire"]
        page = english_page.encode()
        assert [
            page[span["start_byte"]:span["end_byte"]].decode() for span in english_hit["page_match_ranges"]
        ] == ["Cobalt", "sapphire"]
        api.call("delete_resource", project_id=project, resource_id=english_id)
        assert english_hits() == []
        correction = ["First page", "Corrected page two"]
        api.call("update_resource", project_id=project, resource_id=document,
                 update={"metadata": {"extraction.pages": correction}})
        status, error = daemon.request(
            "POST", f"/projects/{project}/extractions/preview/{candidate['preview_id']}", b'{"mode":"replace"}',
        )
        assert status == 409, error
        assert saved()[0]["pages"][1]["text"] == correction[1]
        alternative = save(candidate, "alternative")
        assert alternative["extraction_id"] != document
        assert alternative["pages"] == original["pages"]
        assert {item["extraction_id"] for item in saved()} == {document, alternative["extraction_id"]}

        replacement = preview(document)
        assert replacement["base_revision"] != candidate["base_revision"]
        api.call("create_card", project_id=project, card={"title": "Unrelated write"})
        assert save(replacement, "replace")["extraction_id"] == document
        correction_snapshot = api.call("get_resource_history_snapshot", project_id=project, resource_id=document,
                                       oid=replacement["base_revision"])
        assert correction_snapshot["snapshot"]["metadata"]["extraction.pages"] == correction
        api.call("attach_card_resource", project_id=project, card_id=card["card_id"], resource_id=document)
        for result in saved():
            api.call("delete_resource", project_id=project, resource_id=result["extraction_id"])
        attached = api.call("list_card_resources", project_id=project, card_id=card["card_id"])
        assert [resource["resource_id"] for resource in attached] == [imported["resource_id"]]
        api.call("rebuild_project", request={"project_id": project})
        # Let the running worker reconsider the PDF after the deletion and rebuild.
        deadline = time.monotonic() + 2
        while time.monotonic() < deadline:
            assert saved() == []
            time.sleep(0.1)
        daemon.restart()
        assert api.call("get_translation", project_id=project, resource_id=translated["resource_id"]) == {
            **translated, "current_source_title": None,
        }
        params = {"extraction_id": document, "target_language": "fr"}
        assert translation_ids(api.call("list_extraction_translations", project_id=project, **params)) == [
            translated["resource_id"],
        ]
        assert api.call("list_extraction_translations", project_id=foreign, **params) == []
        assert api.call("list_extraction_translations", project_id=project,
                        extraction_id=document, target_language="en") == []
        pinned = api.call("get_resource_history_snapshot", project_id=project, resource_id=document,
                          oid=translated["source"]["revision_oid"])["snapshot"]
        assert pinned["metadata"]["extraction.pages"] == ["First page", "Phrase on page two"]
        assert pinned["metadata"]["extraction.source.plaintext_sha256"] == [expected_hash]
        with pytest.raises(OperationError) as missing:
            api.call("get_translation", project_id=foreign, resource_id=translated["resource_id"])
        assert missing.value.kind == "NotFound"
        # Give startup discovery time to run and verify the synced suppression survives.
        deadline = time.monotonic() + 11
        while time.monotonic() < deadline:
            assert saved() == []
            time.sleep(0.1)
        assert save(preview(), "create")["extraction_id"] == document
        assert saved()[0]["pages"] == original["pages"]
    finally:
        daemon.close()


def test_native_translation_can_detect_source_language(monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    model = os.environ.get("HOLDER_TEST_TRANSLATION_MODEL_DIR")
    if not binary or not model or not os.environ.get("HOLDER_TEST_TRANSLATION_LANGUAGE_DETECTION"):
        pytest.skip("enable source-language detection and set HOLDER_TEST_TRANSLATION_LANGUAGE_DETECTION to test it")
    monkeypatch.setenv("HOLDER_TRANSLATION_MODEL_DIR", model)
    german = (
        "Sehr geehrte Frau Schneider, vielen Dank für Ihren Brief. Wir haben die Unterlagen geprüft und werden "
        "Ihnen die schriftliche Bestätigung in der nächsten Woche zusenden. Bitte teilen Sie uns mit, falls sich "
        "Ihre Anschrift inzwischen geändert hat."
    )
    french = (
        "Madame, nous vous remercions pour votre lettre. Nous avons bien reçu les documents et nous vous "
        "adresserons une confirmation écrite la semaine prochaine. Veuillez nous prévenir si votre adresse "
        "a changé depuis notre dernière rencontre."
    )
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Translation with local language detection")

        def translate(pages, **settings):
            extraction = api.call("create_resource", project_id=project, resource={
                "type": "extraction", "label": "Saved extraction",
                "metadata": {
                    "extraction.source.resource_id": ["pdf-source"],
                    "extraction.source.asset_id": ["pdf-asset"],
                    "extraction.source.plaintext_sha256": ["a" * 64],
                    "extraction.operation": ["pdf_embedded_text"],
                    "extraction.processor": ["poppler-cpp"],
                    "extraction.processor_version": ["1"],
                    "extraction.text_layout": ["reading_order"],
                    "extraction.pages": pages,
                },
            })
            job = api.call("start_translation_preview", project_id=project, request={
                "extraction_id": extraction["resource_id"], "target_language": "en", **settings,
            })
            return eventually(
                lambda: api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"]),
                lambda status: status["status"] in ("completed", "failed"),
            )

        translated = translate([german, ""])
        assert translated["status"] == "completed", translated
        assert translated["result"]["provenance"]["source_language"] == "de"
        assert "letter" in translated["result"]["pages"][0]["text"].lower()
        assert translated["result"]["pages"][1] == {"source_page_number": 2, "text": ""}
        english_fixture = CONTRACT.parent / "daemon/tests/fixtures/translation/forging_of_the_sampo.en.txt"
        english = english_fixture.read_text(encoding="utf-8")[:740]
        english_edge = (english + "\n\n") * 2
        mixed_page = english_edge + (german + "\n\n") * 16 + english_edge
        for pages in (["Danke"], [german, french], [mixed_page]):
            failed = translate(pages)
            assert failed["status"] == "failed" and failed["result"] is None
            assert "Could not determine the source language" in failed["error"]
        same_language = translate([english])
        assert same_language["status"] == "failed" and same_language["result"] is None
        assert "already appears to be in the target language" in same_language["error"]
        explicit = translate(["Danke"], source_language="de")
        assert explicit["status"] == "completed", explicit
    finally:
        daemon.close()


def test_native_german_translation_can_be_reviewed_and_saved(monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    model = os.environ.get("HOLDER_TEST_TRANSLATION_MODEL_DIR")
    if not binary or not model:
        pytest.skip("set HOLDER_DAEMON and HOLDER_TEST_TRANSLATION_MODEL_DIR for the native engine test")
    monkeypatch.setenv("HOLDER_TRANSLATION_MODEL_DIR", model)
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Native translation")
        extraction = api.call("create_resource", project_id=project, resource={
            "type": "extraction",
            "label": "Saved German extraction",
            "metadata": {
                "extraction.source.resource_id": ["pdf-source"],
                "extraction.source.asset_id": ["pdf-asset"],
                "extraction.source.plaintext_sha256": ["a" * 64],
                "extraction.operation": ["pdf_embedded_text"],
                "extraction.processor": ["poppler-cpp"],
                "extraction.processor_version": ["1"],
                "extraction.text_layout": ["reading_order"],
                "extraction.pages": [
                    "Die Bibliothek öffnet am Montag um neun Uhr.\n\nBitte bringen Sie Ihren Ausweis mit.",
                    "",
                    "Der letzte Bus fährt um 22 Uhr.",
                ],
            },
        })

        def queue(target):
            return api.call("start_translation_preview", project_id=project, request={
                "extraction_id": extraction["resource_id"], "source_language": "de", "target_language": target,
            })

        def poll(job):
            return api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"])

        def translate(target, timeout=20):
            job = queue(target)
            return eventually(
                lambda: poll(job),
                lambda status: status["status"] in ("completed", "failed"),
                timeout=timeout,
            )

        preview = translate("en")
        assert preview["status"] == "completed", preview
        result = preview["result"]
        assert result["source"]["resource_id"] == extraction["resource_id"]
        assert len(result["source"]["revision_oid"]) == 40
        assert result["pages"] == [
            {"source_page_number": 1, "text": (
                "The library opens on Monday at nine o'clock.\n\nPlease bring your ID with you."
            )},
            {"source_page_number": 2, "text": ""},
            {"source_page_number": 3, "text": "The last bus leaves at 10 p.m."},
        ]
        assert result["provenance"]["processor"] == "ctranslate2"
        assert result["provenance"]["processor_version"]
        assert result["provenance"]["model"] == "argos:de-en@1.3"
        assert result["provenance"]["source_language"] == "de"
        assert translate("fr")["status"] == "failed"

        saved = api.call("create_translation", project_id=project, translation=result)

        # This notice was originally extracted from the hard-wrapped Pango PDF
        # in the native translation spike. Compare with its unwrapped prose.
        fixture = CONTRACT.parent / "daemon/tests/fixtures/translation/library-wrapped.de.txt"
        wrapped = fixture.read_text(encoding="utf-8").rstrip()
        heading, *lines = wrapped.splitlines()
        reference = heading + "\n" + " ".join(lines)
        # Reflowing all of these fragments creates one sentence over the model
        # limit. Keep its source lines without undoing the first page's joins.
        fragments = "\n".join(["die Bibliothek und die vielen neuen Bücher im Lesesaal"] * 18)
        pages = [wrapped, reference, fragments]
        api.call("update_resource", project_id=project, resource_id=extraction["resource_id"], update={
            "metadata": {"extraction.pages": pages},
        })
        prepared = translate("en", timeout=120)
        assert prepared["status"] == "completed", prepared
        notice, expected, long_page = prepared["result"]["pages"]
        assert notice["text"] == expected["text"]
        assert len(notice["text"].splitlines()) == 2
        assert len(long_page["text"].splitlines()) == 18
        raw = api.call("get_resource", project_id=project, resource_id=extraction["resource_id"])
        assert raw["metadata"]["extraction.pages"] == pages

        api.call("update_resource", project_id=project, resource_id=extraction["resource_id"], update={
            "metadata": {"extraction.pages": ["Guten Morgen.", "", " ".join(["Bibliothek"] * 200) + "."]},
        })
        overlong = translate("en")
        assert overlong["status"] == "failed"
        assert overlong["result"] is None
        assert overlong["error"] == "Page 3 contains a sentence that exceeds the 150-token limit."

        api.call("update_resource", project_id=project, resource_id=extraction["resource_id"], update={
            "metadata": {"extraction.pages": ["Bitte bringen Sie Ihren Ausweis mit. " * 20] * 20},
        })
        active = queue("en")
        eventually(lambda: poll(active), lambda job: job["status"] == "running")
        queued = queue("en")
        assert poll(queued)["status"] == "queued"
        if os.name != "nt":
            daemon.process.terminate()
            assert daemon.process.wait(timeout=5) == 0
            assert "holder shutdown complete." in (daemon.directory / "daemon.log").read_text()

        monkeypatch.delenv("HOLDER_TRANSLATION_MODEL_DIR")
        daemon.restart()
        assert api.call("get_translation", project_id=project, resource_id=saved["resource_id"]) == saved
        assert translation_ids(api.call("list_extraction_translations", project_id=project,
                                        extraction_id=extraction["resource_id"], target_language="en")) == [
            saved["resource_id"],
        ]
    finally:
        daemon.close()


def pdf_attachment_importer(api, daemon, project, tmp_path, card=None):
    if card is None:
        card = api.call("create_card", project_id=project, card={"title": "PDF source"})
    location = api.expect(*daemon.request(
        "POST", "/locations",
        b'{"project_id":"%s","name":"Files","provider":"local_directory","configuration":{}}'
        % project.encode(),
    ))["location_id"]
    api.call("put_location_binding", location_id=location, request={
        "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
    })

    def attach(path, second_page=None):
        if second_page is not None:
            path = tmp_path / path
            write_pdf(path, texts=(b"Document", second_page))
        job = api.call("start_asset_import", request={
            "project_id": project, "card_id": card["card_id"],
            "location_id": location, "source_path": str(path),
        })
        imported = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda state: state["status"] in ("completed", "failed"),
        )
        assert imported["status"] == "completed", imported
        saved, = eventually(lambda: api.call(
            "list_asset_extractions", project_id=project, asset_id=imported["asset_id"],
        ), bool)
        return saved["extraction_id"]

    return attach


def test_pdf_title_is_served_in_attachment_summary(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to run HTTP conformance")
    daemon = shared_daemon(binary)
    api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
    project = api.create_project("PDF title")
    other = api.create_project("Other PDF title project")
    card = api.call("create_card", project_id=project, card={"title": "Bibliography"})
    card_id = card["card_id"]
    attach = pdf_attachment_importer(api, daemon, project, tmp_path, card)
    extraction_id = attach("Library_Hours.pdf", b"Here is the ordinary page text.")
    summary, = api.call("list_card_attachments", project_id=project, card_id=card_id)
    assert summary["title"] == "Library Hours"
    assert summary["file_name"] == "Library_Hours.pdf"
    assert summary["extraction_id"] == extraction_id
    with pytest.raises(OperationError) as missing:
        api.call("list_card_attachments", project_id=other, card_id=card_id)
    assert missing.value.kind == "NotFound"
    root = api.call("get_project", project_id=project)["root_path"]
    revision = subprocess.check_output(["git", "-C", root, "rev-parse", "HEAD"], text=True).strip()
    pages = [{"source_page_number": number, "text": "Texte traduit"}
             for number in range(1, summary["page_count"] + 1)]
    translation = api.call("create_translation", project_id=project, translation={
        "source": {"resource_id": extraction_id, "revision_oid": revision},
        "target_language": "fr",
        "pages": pages,
        "provenance": {"processor": "test", "processor_version": "1"},
        "title": "Horaires de la bibliothèque",
        "source_title": "Library Hours",
    })
    assert translation["title"] == "Horaires de la bibliothèque"
    api.call("update_resource", project_id=project, resource_id=summary["resource_id"],
             update={"label": "Library Visitors' Guide"})
    saved = api.call("get_translation", project_id=project, resource_id=translation["resource_id"])
    assert saved["current_source_title"] == "Library Visitors' Guide"
    assert saved.get("title") is None
    assert saved["pages"] == pages


def test_packaged_french_scan_is_searchable_in_english(tmp_path, monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") != "1":
        pytest.skip("requires packaged language detection and bundled French translation")
    monkeypatch.delenv("HOLDER_LANGUAGE_FINGERPRINTS_DIR", raising=False)
    monkeypatch.delenv("HOLDER_TRANSLATION_MODEL_DIR", raising=False)
    monkeypatch.delenv("HOLDER_OCR_LANGUAGE", raising=False)

    fixture = (
        CONTRACT.parent / "apps/desktop/gtk/integration/holder_frontend_tests/fixtures/bibliotheque.pdf"
    )
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("French library scan")
        attach = pdf_attachment_importer(api, daemon, project, tmp_path)
        extraction = attach(fixture)
        ocr = api.call("get_extraction_ocr", project_id=project, resource_id=extraction)
        assert ocr["language"] == "fra"
        assert ocr["pages"] == [{"page_number": 1}, {"page_number": 2}]

        translation, = eventually(lambda: api.call(
            "list_extraction_translations", project_id=project, extraction_id=extraction,
            target_language="en",
        ), bool, timeout=60)
        assert translation["automatic"] and translation["source_is_current"]
        translation_id = translation["resource_id"]
        saved = api.call("get_translation", project_id=project, resource_id=translation_id)
        assert saved["provenance"]["source_language"] == "fr"
        assert [page["source_page_number"] for page in saved["pages"]] == [1, 2]
        assert "library" in saved["pages"][1]["text"].lower()

        def translated_hits():
            return api.call("search_pdf_pages", project_id=project, q="library")

        hit, = eventually(translated_hits, bool)
        assert hit["translation_id"] == translation_id
        assert hit["pdf_page"]["page_number"] == 2
        daemon.restart()
        assert api.call("get_translation", project_id=project, resource_id=translation_id) == saved
        assert translated_hits() == [hit]
    finally:
        daemon.close()


def test_translation_gpu_preference_defaults_to_cpu_and_survives_restart():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("requires HOLDER_DAEMON")
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)

        def settings():
            return api.conforming("get_translation_gpu_settings", *daemon.exchange("GET", "/translation/gpu"))

        def store(enabled):
            response = daemon.exchange("PUT", "/translation/gpu", json.dumps({"enabled": enabled}).encode())
            return api.conforming("set_translation_gpu_enabled", *response)

        initial = settings()
        assert initial["enabled"] is False
        assert store(True) == {**initial, "enabled": True}
        daemon.restart()
        assert settings() == {**initial, "enabled": True}
        assert store(False) == initial
    finally:
        daemon.close()


def test_automatic_pdf_translation_preserves_target_pages_and_changes_primary(tmp_path, monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") != "1":
        pytest.skip("requires language detection and bundled French translation")
    monkeypatch.delenv("HOLDER_TRANSLATION_MODEL_DIR", raising=False)
    source = tmp_path / "bilingual.pdf"
    english = (
        b"The public library is open every morning.\n"
        b"Readers can borrow books for two weeks.\n"
        b"The staff help children find stories.\n"
        b"Please bring your library card with you.\n"
        b"There is a reading room upstairs.\n"
        b"We keep the newspapers on a wooden table.\n"
        b"You can sit there until the doors close.\n"
        b"Ask us if you need help finding something."
    )
    french = (
        b"La bibliotheque ouvre chaque matin.\n"
        b"Les lecteurs empruntent des livres.\n"
        b"Les enfants choisissent leurs histoires.\n"
        b"Les visiteurs lisent les journaux.\n"
        b"Les bibliothecaires aident les familles."
    )
    write_pdf(source, texts=(english, b"", french, b"Pain and fatigue", b"Coin"))
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)

        def settings(language=None):
            method = "GET" if language is None else "PUT"
            operation = "get_primary_translation_language" if language is None else "set_primary_translation_language"
            body = None if language is None else json.dumps({"language": language}).encode()
            return api.conforming(operation, *daemon.exchange(method, "/translation/primary-language", body))

        assert settings() == {"language": "en", "supported_languages": ["en", "fr"], "project_languages": []}
        unsupported = daemon.exchange("PUT", "/translation/primary-language", b'{"language":"00"}')
        assert unsupported[0] == 400
        assert api.conforming("set_primary_translation_language", *unsupported)["error"]["code"] == "invalid_argument"
        assert settings()["language"] == "en"
        project = api.create_project("Bilingual automatic translation")
        extraction = pdf_attachment_importer(api, daemon, project, tmp_path)(source)
        original = api.call("get_resource", project_id=project, resource_id=extraction)["metadata"]["extraction.pages"]

        def saved(target):
            return api.call("list_extraction_translations", project_id=project, extraction_id=extraction,
                            target_language=target)

        def needs():
            return api.call("get_automatic_pdf_translation_needs", project_id=project, extraction_id=extraction)

        def read(resource):
            return api.call("get_translation", project_id=project, resource_id=resource["resource_id"])

        reference, = eventually(lambda: saved("en"), bool, timeout=60)
        in_english = read(reference)
        assert [page["source_page_number"] for page in in_english["pages"]] == [1, 2, 3, 4, 5]
        assert in_english["pages"][0]["text"] == original[0]
        assert in_english["pages"][1]["text"] == ""
        assert "library" in in_english["pages"][2]["text"].lower()
        assert [page["text"] for page in in_english["pages"][3:]] == original[3:] == ["Pain and fatigue", "Coin"]
        assert in_english["provenance"]["source_language"] == "fr"
        assert [page["source_page_number"] for page in in_english["pages"] if page.get("language_unclassified")] == [4, 5]
        assert in_english["provenance"].get("instructions") is None

        assert settings("fr")["language"] == "fr"
        assert needs() == {"target_language": "fr", "missing_packs": ["en-fr"], "unsupported_languages": []}
        assert saved("fr") == []
        daemon.restart()
        assert settings()["language"] == "fr"
        assert needs()["missing_packs"] == ["en-fr"]
        assert read(reference) == in_english

        if os.environ.get("HOLDER_TEST_INSTALL_REVERSE_FRENCH_TRANSLATION") == "1":
            api.call("install_translation_pack", pack_id="en-fr")
            translated, = eventually(lambda: saved("fr"), bool, timeout=180)
            in_french = read(translated)
            assert [page["source_page_number"] for page in in_french["pages"]] == [1, 2, 3, 4, 5]
            assert "biblioth" in in_french["pages"][0]["text"].lower()
            assert in_french["pages"][1]["text"] == ""
            assert in_french["pages"][2]["text"] == original[2]
            assert [page["text"] for page in in_french["pages"][3:]] == original[3:]
            assert [page["source_page_number"] for page in in_french["pages"]
                    if page.get("language_unclassified")] == [4, 5]
            assert in_french["provenance"]["source_language"] == "en"
            assert in_french["source"]["resource_id"] == in_english["source"]["resource_id"]
            assert needs()["missing_packs"] == []
            daemon.restart()
            assert read(translated) == in_french
    finally:
        daemon.close()


def test_a_project_has_its_own_primary_language(tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("requires a daemon")
    source = tmp_path / "notes.pdf"
    write_pdf(source, texts=(b"The public library is open every morning, and the staff help children find stories.",))
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Reads French")
        other = api.create_project("Reads what the device reads")
        attach = pdf_attachment_importer(api, daemon, project, tmp_path)
        extraction = attach(source)

        def choose(language, project_id=project):
            return daemon.exchange("PUT", f"/projects/{project_id}/translation-language",
                                   json.dumps({"language": language}).encode())

        def settings():
            return api.conforming("get_primary_translation_language",
                                  *daemon.exchange("GET", "/translation/primary-language", None))

        def target():
            return api.call("get_automatic_pdf_translation_needs", project_id=project,
                            extraction_id=extraction)["target_language"]

        assert target() == "en"
        chosen = api.conforming("set_project_translation_language", *choose("fr"))["data"]
        assert chosen["language"] == "en"
        assert chosen["project_languages"] == [{"project_id": project, "language": "fr"}]
        assert target() == "fr"
        assert choose("00")[0] == 400
        assert choose("fr", "not-a-project")[0] == 404
        assert settings() == chosen

        # It stays through a restart, and when the device's own language changes.
        daemon.exchange("PUT", "/translation/primary-language", b'{"language":"fr"}')
        api.conforming("set_project_translation_language", *choose("en"))
        daemon.restart()
        assert target() == "en"
        assert settings()["project_languages"] == [{"project_id": project, "language": "en"}]
        assert other not in json.dumps(settings())

        back = api.conforming("set_project_translation_language", *choose(None))["data"]
        assert back["project_languages"] == []
        assert target() == "fr"
    finally:
        daemon.close()


@pytest.mark.parametrize("case", ["english", "missing-french", "explicit-english"])
def test_background_pdf_ocr_keeps_usable_english(tmp_path, monkeypatch, case):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or not (
        os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION")
        or os.environ.get("HOLDER_TEST_TRANSLATION_LANGUAGE_DETECTION")
    ):
        pytest.skip("requires daemon language detection and installed English OCR")
    monkeypatch.delenv("HOLDER_OCR_LANGUAGE", raising=False)
    if case == "english":
        fixture = tmp_path / "english.pdf"
        jpeg = CONTRACT.parent / "daemon/tests/fixtures/ocr/walnut-market.jpg"
        write_pdf(fixture, jpeg.read_bytes())
        query = '"WALNUT MARKET 742"'
    else:
        fixture = CONTRACT.parent / "apps/desktop/gtk/integration/holder_frontend_tests/fixtures/bibliotheque.pdf"
        query = '"une fiche par"'
        if case == "missing-french":
            installed = os.environ.get("HOLDER_TEST_BUNDLED_OCR_DATA") or os.environ.get("TESSDATA_PREFIX")
            if not installed or not (Path(installed) / "eng.traineddata").is_file():
                pytest.skip("set TESSDATA_PREFIX to the directory containing eng.traineddata")
            models = tmp_path / "tessdata"
            models.mkdir()
            shutil.copyfile(Path(installed) / "eng.traineddata", models / "eng.traineddata")
            monkeypatch.setenv("TESSDATA_PREFIX", str(models))
        elif os.environ.get("HOLDER_TEST_FRENCH_OCR"):
            monkeypatch.setenv("HOLDER_OCR_LANGUAGE", "eng")
        else:
            pytest.skip("requires installed French OCR to verify that the explicit choice wins")

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Background OCR fallback")
        attach = pdf_attachment_importer(api, daemon, project, tmp_path)
        extraction = attach(fixture)
        ocr = api.call("get_extraction_ocr", project_id=project, resource_id=extraction)
        assert ocr["language"] == "eng"
        assert {"page_number": 2} in ocr["pages"]
        hits = api.call("search_pdf_pages", project_id=project, q=query)
        assert any(hit["pdf_page"]["page_number"] == 2 for hit in hits)
    finally:
        daemon.close()


def test_background_french_pdf_translation_survives_restart_and_respects_deletion(tmp_path, monkeypatch):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") != "1":
        pytest.skip("requires packaged language detection and bundled French translation")

    # Index a PDF before language detection is available, then let startup discover it.
    monkeypatch.setenv("HOLDER_LANGUAGE_FINGERPRINTS_DIR", str(tmp_path / "unavailable"))
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        settings = api.conforming(
            "set_translation_gpu_enabled",
            *daemon.exchange("PUT", "/translation/gpu", b'{"enabled":true}'),
        )
        assert settings["enabled"] is True
        remote = tmp_path / "translation-remote"
        source_project = api.call("create_project", project={
            "name": "Background PDF translation", "privacy_mode": "encrypted_git", "git_remote_url": str(remote),
        })
        project = source_project["project_id"]
        root = Path(source_project["root_path"])

        def git(*args):
            return subprocess.check_output(
                ["git", "-C", root, "-c", "user.name=Holder Test",
                 "-c", "user.email=test@example.invalid", *args],
                text=True,
            ).strip()

        attach = pdf_attachment_importer(api, daemon, project, tmp_path)

        def translations(document):
            return api.call("list_extraction_translations", project_id=project,
                            extraction_id=document, target_language="en")

        def review(extraction_id, revision):
            return api.call("create_translation", project_id=project, translation={
                "source": {"resource_id": extraction_id, "revision_oid": revision},
                "target_language": "en",
                "pages": [
                    {"source_page_number": 1, "text": "Reviewed cover"},
                    {"source_page_number": 2, "text": "Reviewed by hand"},
                ],
                "provenance": {"processor": "human", "processor_version": "1", "source_language": "fr"},
            })

        french = (
            b"La bibliotheque ouvre a neuf heures.\n"
            b"Les lecteurs consultent les livres dans la salle.\n"
            b"Chaque semaine, les bibliothecaires presentent\n"
            b"de nouveaux ouvrages aux enfants et repondent\n"
            b"aux questions des visiteurs."
        )
        document = attach("existing.pdf", french)
        assert translations(document) == []
        reviewed_document = attach("reviewed.pdf", french + b"\nLes livres se trouvent dans cette salle.")
        extraction_path, = root.glob(f"resources/**/{reviewed_document}.json")
        relative = extraction_path.relative_to(root).as_posix()
        extraction_commit = git("log", "-1", "--format=%H", "--", relative)
        token = api.call("export_project_recovery_token", project_id=project, request={"pin": "velvet badger lantern"})
        shutil.copytree(root, remote)
        api.call("create_card", project_id=project, card={"title": "Unrelated write before translating"})
        reviewed_revision = git("rev-parse", "HEAD")
        assert reviewed_revision != extraction_commit
        assert git("rev-parse", f"{reviewed_revision}:{relative}") == git(
            "rev-parse", f"{extraction_commit}:{relative}",
        )
        reviewed = review(reviewed_document, reviewed_revision)
        assert reviewed["source"]["revision_oid"] == reviewed_revision
        monkeypatch.delenv("HOLDER_LANGUAGE_FINGERPRINTS_DIR")
        daemon.restart()
        translation, = eventually(lambda: translations(document), bool)
        translation_id = translation["resource_id"]
        saved = api.call("get_translation", project_id=project, resource_id=translation_id)
        assert saved["source"]["resource_id"] == document
        assert len(saved["source"]["revision_oid"]) == 40
        source = api.call("get_resource", project_id=project, resource_id=document)
        automatic_resource = api.call("get_resource", project_id=project, resource_id=translation_id)
        assert automatic_resource["metadata"]["translation.source.asset_id"] == source["metadata"]["extraction.source.asset_id"]
        assert saved["provenance"]["source_language"] == "fr"
        assert saved["provenance"]["processor"] == "ctranslate2"
        assert [page["source_page_number"] for page in saved["pages"]] == [1, 2]
        assert "library" in saved["pages"][1]["text"].lower()
        # The first two sentences end at their own line boundaries. The
        # final sentence wraps across three physical lines in the PDF.
        assert len(source["metadata"]["extraction.pages"][1].splitlines()) == 5
        assert len(saved["pages"][1]["text"].splitlines()) == 3, saved["pages"][1]

        def english_hits():
            return api.call("search_pdf_pages", project_id=project, q="library")

        hit, = english_hits()
        assert hit["translation_id"] == translation_id
        assert hit["extraction_id"] == document
        assert hit["pdf_page"]["filename"] == "existing.pdf"
        assert hit["pdf_page"]["page_number"] == 2
        assert hit["page_text_sha256"] == hashlib.sha256(saved["pages"][1]["text"].encode()).hexdigest()
        assert hit["attachment_sha256"] == hashlib.sha256((tmp_path / "existing.pdf").read_bytes()).hexdigest()
        combined = api.call("search_pdf_pages", project_id=project, q="bibliotheque OR library")
        assert sorted((item["pdf_page"]["filename"], item["pdf_page"]["page_number"]) for item in combined) == [
            ("existing.pdf", 2), ("reviewed.pdf", 2),
        ]

        daemon.restart()
        assert translations(document) == [translation]
        assert api.call("get_translation", project_id=project, resource_id=translation_id) == saved
        assert english_hits() == [hit]
        reviewed_original = review(document, saved["source"]["revision_oid"])
        assert translation_ids(translations(document)) == [reviewed_original["resource_id"], translation_id]

        correction = french.decode().replace("neuf heures", "midi")
        api.call("update_resource", project_id=project, resource_id=document,
                 update={"metadata": {"extraction.pages": ["Document", correction]}})
        refreshed = eventually(
            lambda: api.call("get_translation", project_id=project, resource_id=translation_id),
            lambda result: result["source"] != saved["source"],
        )
        assert refreshed["created_at"] == saved["created_at"]
        assert refreshed["pages"] != saved["pages"]
        current_hit, = english_hits()
        assert current_hit["translation_id"] == translation_id
        assert current_hit["page_text_sha256"] == hashlib.sha256(refreshed["pages"][1]["text"].encode()).hexdigest()
        assert translation_ids(translations(reviewed_document)) == [reviewed["resource_id"]]
        current, preceding = translations(document)
        assert current["resource_id"] == translation_id and current["automatic"] and current["source_is_current"]
        assert preceding["resource_id"] == reviewed_original["resource_id"]
        assert not preceding["automatic"] and preceding["source_is_current"] is False
        assert api.call("get_translation", project_id=project,
                        resource_id=reviewed_original["resource_id"]) == reviewed_original
        api.call("delete_resource", project_id=project, resource_id=translation_id)

        # The second device independently translates the two originals. Its newest save
        # competes with a review for one PDF and a suppression record for the other.
        receiver = Daemon(binary)
        try:
            received = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), receiver)
            recovered = received.call("import_recovery_token_global", request={
                "pin": "velvet badger lantern", "recovery_token": token["recovery_token"],
            })
            assert recovered["pull_status"] == "succeeded", recovered

            def incoming(extraction_id):
                return received.call("list_extraction_translations", project_id=project,
                                     extraction_id=extraction_id, target_language="en")

            assert translation_ids(eventually(lambda: incoming(document), bool)) == [translation_id]
            incoming_reviewed, = eventually(lambda: incoming(reviewed_document), bool)
            assert incoming_reviewed["resource_id"] != reviewed["resource_id"]
            automatic = received.call("get_translation", project_id=project,
                                      resource_id=incoming_reviewed["resource_id"])
            assert automatic["source"]["revision_oid"] == extraction_commit
            receiver_root = received.call("get_project", project_id=project)["root_path"]
            git("fetch", receiver_root, "HEAD")
            git("merge", "--no-edit", "FETCH_HEAD")
            assert list(root.glob(f"resources/**/{translation_id}.json"))
            api.call("rebuild_project", request={"project_id": project})
        finally:
            receiver.close()

        def assert_synced_translations():
            assert translation_ids(translations(document)) == [reviewed_original["resource_id"]]
            results = translations(reviewed_document)
            assert translation_ids(results) == [reviewed["resource_id"], incoming_reviewed["resource_id"]]
            assert all(item["source_is_current"] for item in results)
            assert results[0]["label"] == "PDF translation" and results[0]["created_at"] == reviewed["created_at"]
            assert not results[0]["automatic"] and results[1]["automatic"]
            with pytest.raises(OperationError) as suppressed:
                api.call("get_translation", project_id=project, resource_id=translation_id)
            assert suppressed.value.kind == "NotFound"
            ids = {item["translation_id"] for item in english_hits()}
            assert incoming_reviewed["resource_id"] in ids
            assert translation_id not in ids

        assert_synced_translations()
        daemon.restart()

        # A fresh extraction wakes the worker while the deleted translation stays suppressed.
        new_document = attach("new.pdf", french + b"\nLa salle est ouverte demain.")
        other, = eventually(lambda: translations(new_document), bool)
        assert other["resource_id"] != translation_id
        assert_synced_translations()
    finally:
        daemon.close()


@pytest.mark.parametrize("layout", ["installed", "damaged-with-fallback", "damaged-only"])
def test_bundled_french_translation_can_be_saved_offline(tmp_path, monkeypatch, layout):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or not os.environ.get("HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION"):
        pytest.skip("set HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION for an installed French model")
    monkeypatch.delenv("HOLDER_TRANSLATION_MODEL_DIR", raising=False)
    for variable in ("HTTPS_PROXY", "https_proxy", "HTTP_PROXY", "http_proxy", "ALL_PROXY", "all_proxy"):
        monkeypatch.setenv(variable, "http://127.0.0.1:1")
    for variable in ("NO_PROXY", "no_proxy"):
        monkeypatch.setenv(variable, "127.0.0.1,localhost")

    if layout != "installed":
        executable = Path(binary).resolve()
        bin_dir = executable.parent
        prefix = bin_dir.parent
        relative = Path("translation-models/fr-en")
        source_model = next(
            path / relative
            for path in (bin_dir, prefix, prefix / "share/holder-daemon")
            if (path / relative / ".archive-sha256").is_file()
        )
        relocated = tmp_path / "relocated" / "bin"
        relocated.mkdir(parents=True)
        shutil.copy2(executable, relocated / executable.name)
        if os.name == "nt":
            for dll in bin_dir.glob("*.dll"):
                shutil.copy2(dll, relocated / dll.name)
        elif (prefix / "lib").is_dir():
            (relocated.parent / "lib").symlink_to(prefix / "lib", target_is_directory=True)

        shutil.copytree(source_model, relocated / relative)
        config = relocated / relative / "model/config.json"
        original = config.read_bytes()
        damaged = b"!" + original[1:]
        config.write_bytes(damaged)
        if layout == "damaged-with-fallback":
            shutil.copytree(source_model, relocated.parent / relative)
            (relocated.parent / relative / "README.md").unlink(missing_ok=True)

        monkeypatch.setenv(
            "HOLDER_DAEMON_CWD", os.environ.get("HOLDER_DAEMON_CWD", str(prefix)),
        )
        binary = str(relocated / executable.name)

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        packs = {pack["pack_id"]: pack for pack in api.call("list_translation_packs")["packs"]}
        french = packs["fr-en"]
        if layout == "damaged-only":
            assert french["status"] == "failed"
            assert "Repair or reinstall Holder" in french["error"]
            assert api.call("install_translation_pack", pack_id="fr-en") == french
            config.write_bytes(original)
            french = api.call("install_translation_pack", pack_id="fr-en")
            refreshed = {pack["pack_id"]: pack for pack in api.call("list_translation_packs")["packs"]}
            assert refreshed["fr-en"] == french
        assert french["status"] == "installed" and french["received_bytes"] == 0
        assert french["error"] is None
        assert (french["source_language"], french["target_language"], french["version"]) == ("fr", "en", "1.9")
        assert packs["de-en"]["status"] == "available"
        assert api.call("install_translation_pack", pack_id="fr-en") == french

        project = api.create_project("Bundled French translation")
        detect_language = layout == "installed" and os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") == "1"
        french_text = "La bibliothèque ouvre à neuf heures."
        if detect_language:
            french_text += (
                " Les lecteurs peuvent consulter les livres dans la grande salle du premier étage."
                " Chaque semaine, les bibliothécaires présentent de nouveaux ouvrages aux enfants"
                " et répondent aux questions des visiteurs."
            )
        extraction = api.call("create_resource", project_id=project, resource={
            "type": "extraction", "label": "French PDF",
            "metadata": {
                "extraction.source.resource_id": ["pdf-source"],
                "extraction.source.asset_id": ["pdf-asset"],
                "extraction.source.plaintext_sha256": ["a" * 64],
                "extraction.operation": ["pdf_embedded_text"],
                "extraction.processor": ["poppler-cpp"],
                "extraction.processor_version": ["1"],
                "extraction.text_layout": ["reading_order"],
                "extraction.pages": [french_text, "", "Le dernier bus part à 22 heures."],
            },
        })

        def preview(source):
            request = {"extraction_id": extraction["resource_id"], "target_language": "en"}
            if source is not None:
                request["source_language"] = source
            job = api.call("start_translation_preview", project_id=project, request=request)
            return eventually(
                lambda: api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"]),
                lambda status: status["status"] in ("completed", "failed"),
            )

        unsupported = preview("de")
        assert unsupported["status"] == "failed"
        assert "Install the German to English" in unsupported["error"]
        completed = preview(None if detect_language else "fr")
        assert completed["status"] == "completed", completed
        result = completed["result"]
        assert [page["source_page_number"] for page in result["pages"]] == [1, 2, 3]
        assert "library" in result["pages"][0]["text"].lower()
        assert result["pages"][1]["text"] == ""
        assert "bus" in result["pages"][2]["text"].lower()
        assert result["provenance"]["source_language"] == "fr"
        assert result["provenance"]["model"] == f"argos:fr-en@1.9#sha256={french['sha256']}"
        assert not (daemon.directory / "data/holder/translation-packs").exists()
        saved = api.call("create_translation", project_id=project, translation=result)
        if layout == "damaged-only":
            # An incomplete managed pack must report its own repair advice, even
            # when French is usable and both regional tags share the same model.
            version = packs["pt-en"]["version"]
            (daemon.directory / "data/holder/translation-packs" / f"pt-en-{version}").mkdir(parents=True)
        daemon.restart()
        assert api.call("get_translation", project_id=project, resource_id=saved["resource_id"]) == saved
        if layout == "damaged-only":
            portuguese = eventually(
                lambda: next(p for p in api.call("list_translation_packs")["packs"] if p["pack_id"] == "pt-en"),
                lambda pack: pack["status"] == "failed",
            )
            assert "repair" in portuguese["error"]
            for language in ("pt-BR", "pt-PT"):
                job = preview(language)
                assert job["status"] == "failed" and job["error"] == portuguese["error"]

            # The daemon verified the bundle at startup, but has yet to open the model.
            config.write_bytes(damaged)
            rejected = preview("fr")
            assert rejected["status"] == "failed"
            failed, = (pack for pack in api.call("list_translation_packs")["packs"] if pack["pack_id"] == "fr-en")
            assert failed["status"] == "failed" and "Repair or reinstall Holder" in failed["error"]
            assert rejected["error"] == failed["error"]
            assert api.call("install_translation_pack", pack_id="fr-en") == failed
            # With no ready models, the same errors are returned before queuing.
            for language, message in (
                ("fr", failed["error"]), ("pt-BR", portuguese["error"]), ("pt-PT", portuguese["error"]),
                (None, "No translation model is ready"),
            ):
                request = {"extraction_id": extraction["resource_id"], "target_language": "en"}
                if language:
                    request["source_language"] = language
                status, body = daemon.request(
                    "POST", f"/projects/{project}/translation-previews", json.dumps(request).encode(),
                )
                assert status == 503 and body["error"]["message"] == message
    finally:
        daemon.close()


def test_managed_translation_pack_download_and_preview(monkeypatch, tmp_path):
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary or not os.environ.get("HOLDER_TEST_INSTALL_TRANSLATION_PACK"):
        pytest.skip("set HOLDER_TEST_INSTALL_TRANSLATION_PACK to exercise the upstream download")
    monkeypatch.delenv("HOLDER_TRANSLATION_MODEL_DIR", raising=False)
    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)

        def pack():
            model, = (item for item in api.call("list_translation_packs")["packs"] if item["pack_id"] == "de-en")
            return model

        def wait_for_pack():
            return eventually(pack, lambda state: state["status"] in ("installed", "failed"), timeout=120)

        def install_pack():
            request = api.call("install_translation_pack", pack_id="de-en")
            assert request["status"] == "installing", request
            return wait_for_pack()

        initial = pack()
        assert initial["status"] == "available"
        assert initial["received_bytes"] == 0
        cli = daemon.binary_path.with_stem("holderctl")
        cli_env = {
            **os.environ,
            "XDG_DATA_HOME": str(daemon.directory / "data"),
            "XDG_CONFIG_HOME": str(daemon.directory / "config"),
        }

        def install_with_cli():
            installed = subprocess.check_output(
                [str(cli), "translation", "packs", "install", "de-en", "--json"], env=cli_env, timeout=120,
            )
            return json.loads(installed)

        if cli.is_file():
            listed = subprocess.check_output(
                [str(cli), "translation", "packs", "list", "--json"], env=cli_env, timeout=10,
            )
            assert json.loads(listed) == api.call("list_translation_packs")["packs"]
        existing = None
        if os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION") == "1":
            library = api.create_project("German PDF before language installation")
            attach = pdf_attachment_importer(api, daemon, library, tmp_path)
            existing = attach("library.pdf", (
                b"Die Bibliothek ist heute geschlossen.\n"
                b"Alle Leser erhalten eine Nachricht, wenn\n"
                b"die neuen Buecher zur Abholung bereit sind.\n"
                b"Bitte bringen Sie Ihren Ausweis und die\n"
                b"Buecher aus der letzten Woche mit."
            ))

            def background_translations():
                return api.call("list_extraction_translations", project_id=library,
                                extraction_id=existing, target_language="en")

            assert background_translations() == []

        queued = api.call("install_translation_pack", pack_id="de-en")
        assert queued["status"] == "installing"
        assert api.call("install_translation_pack", pack_id="de-en")["status"] in ("installing", "installed")
        if cli.is_file():
            assert install_with_cli() == pack()
        ready = wait_for_pack()
        assert ready["status"] == "installed", ready
        assert ready["received_bytes"] == ready["download_bytes"]
        assert len(ready["sha256"]) == 64

        if existing:
            automatic, = eventually(background_translations, bool)
            document = api.call("get_translation", project_id=library, resource_id=automatic["resource_id"])
            assert document["provenance"]["source_language"] == "de"
            assert "library" in document["pages"][1]["text"].lower()

        project = api.create_project("Managed translation pack")
        extraction = api.call("create_resource", project_id=project, resource={
            "type": "extraction", "label": "German PDF",
            "metadata": {
                "extraction.source.resource_id": ["pdf-source"],
                "extraction.source.asset_id": ["pdf-asset"],
                "extraction.source.plaintext_sha256": ["a" * 64],
                "extraction.operation": ["pdf_embedded_text"],
                "extraction.processor": ["poppler-cpp"],
                "extraction.processor_version": ["1"],
                "extraction.text_layout": ["reading_order"],
                "extraction.pages": ["Die Bibliothek öffnet am Montag um neun Uhr."],
            },
        })
        def translate(language="de"):
            job = api.call("start_translation_preview", project_id=project, request={
                "extraction_id": extraction["resource_id"], "source_language": language, "target_language": "en",
            })
            return eventually(
                lambda: api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"]),
                lambda state: state["status"] in ("completed", "failed"),
            )

        preview = translate()
        assert preview["status"] == "completed", preview
        result = preview["result"]
        assert result["pages"] == [{
            "source_page_number": 1, "text": "The library opens on Monday at nine o'clock.",
        }]
        assert result["provenance"]["model"] == f"argos:de-en@1.3#sha256={ready['sha256']}"
        saved = api.call("create_translation", project_id=project, translation=result)

        installed_dir = daemon.directory / "data/holder/translation-packs/de-en-1.3"
        if os.environ.get("HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION"):
            # Switching to bundled French must evict the managed German engine.
            # With its metadata hidden, German can only succeed from a stale cache.
            french = translate("fr")
            assert french["status"] == "completed", french
            assert french["result"]["provenance"]["source_language"] == "fr"
            metadata = installed_dir / "metadata.json"
            hidden = metadata.rename(installed_dir / "metadata.hidden")
            try:
                assert translate()["status"] == "failed"
            finally:
                hidden.rename(metadata)
            assert translate()["result"] == result

        weights = installed_dir / "model/model.bin"
        expected_size = weights.stat().st_size
        daemon.restart()
        assert wait_for_pack() == ready
        original_write = weights.stat().st_mtime_ns
        assert install_pack() == ready
        assert weights.stat().st_mtime_ns == original_write
        assert api.call("get_translation", project_id=project, resource_id=saved["resource_id"]) == saved

        def assert_translation_works():
            reopened = translate()
            assert reopened["status"] == "completed", reopened
            assert reopened["result"]["pages"] == result["pages"]
            assert reopened["result"]["provenance"] == result["provenance"]

        # Detect corruption even when the running daemon last reported the pack as installed.
        weights.write_bytes(b"truncated")
        assert (install_with_cli() if cli.is_file() else install_pack()) == ready
        assert weights.stat().st_size == expected_size
        assert_translation_works()

        # Repair must invalidate a model that this daemon has already loaded.
        daemon.restart()
        assert wait_for_pack() == ready
        metadata = installed_dir / "metadata.json"
        original_metadata = metadata.read_bytes()
        metadata.write_bytes(original_metadata.replace(b'"1.3"', b'"9.9"', 1))
        cached = translate()
        assert cached["status"] == "completed", cached
        assert cached["result"]["provenance"]["model"].startswith("argos:de-en@9.9#")
        assert install_pack() == ready
        assert metadata.read_bytes() == original_metadata
        assert_translation_works()

        # A same-sized modification must fail validation on restart.
        config = installed_dir / "model/config.json"
        contents = config.read_bytes()
        config.write_bytes(b"x" + contents[1:])
        daemon.restart()
        assert wait_for_pack()["status"] == "failed"
        assert install_pack() == ready
        assert config.read_bytes() == contents
        assert_translation_works()

        # A network failure must leave the damaged directory available for a retry.
        weights.unlink()
        sentinel = installed_dir / "keep-until-repair"
        sentinel.write_text("damaged pack")
        with monkeypatch.context() as offline:
            offline.setenv("HTTPS_PROXY", "http://127.0.0.1:1")
            offline.setenv("https_proxy", "http://127.0.0.1:1")
            offline.setenv("NO_PROXY", "127.0.0.1")
            offline.setenv("no_proxy", "127.0.0.1")
            daemon.restart()
            assert wait_for_pack()["status"] == "failed"
            failed = install_pack()
            assert failed["status"] == "failed"
            assert failed["error"] == "Could not download the translation pack"
            assert sentinel.read_text() == "damaged pack"
            assert not weights.exists()

        daemon.restart()
        assert wait_for_pack()["status"] == "failed"
        assert install_pack() == ready
        assert not sentinel.exists()
        assert weights.stat().st_size == expected_size
        assert_translation_works()
    finally:
        daemon.close()


@pytest.mark.parametrize(
    "case", ["scan", "embedded-cover", "french-only", "no-recognizers", "catalog-cover", "conflicting-scans"],
)
def test_automatic_ocr_and_translation_reuse_language_detection(tmp_path, monkeypatch, capsys, case):
    binary = os.environ.get("HOLDER_DAEMON")
    language_detection = (
        os.environ.get("HOLDER_TEST_PACKAGED_LANGUAGE_DETECTION")
        or os.environ.get("HOLDER_TEST_TRANSLATION_LANGUAGE_DETECTION")
    )
    if not binary or not os.environ.get("HOLDER_TEST_FRENCH_OCR") or not language_detection:
        pytest.skip("requires a daemon with local detection and installed French OCR")
    model = os.environ.get("HOLDER_TEST_GOAP_FRENCH_TRANSLATION_MODEL")
    if model:
        monkeypatch.setenv("HOLDER_TRANSLATION_MODEL_DIR", model)
    monkeypatch.delenv("HOLDER_OCR_LANGUAGE", raising=False)
    monkeypatch.setenv("HOLDER_TEST_OCR_TIMINGS", "1")
    # Tesseract's OpenMP workers compete for CPU on constrained CI runners.
    monkeypatch.setenv("OMP_THREAD_LIMIT", "1")
    scan = CONTRACT.parent / "apps/desktop/gtk/integration/holder_frontend_tests/fixtures/bibliotheque.pdf"

    if case != "scan":
        pdfunite = shutil.which("pdfunite")
        if not pdfunite:
            pytest.skip("pdfunite is needed to prepend the cover")
        cover = (
            b"This book describes how a small public library serves its readers.\n"
            b"The librarian opens the reading room every morning and welcomes visitors.\n"
            b"Readers can borrow books and ask for help finding information.\n"
            b"The library also keeps newspapers and other records about local history."
        )
        if case == "catalog-cover":
            cover = (
                b"ISBN ISSN TIFF JPEG PDF PNG XML HTML CSV\n"
                b"ISSN ISBN JPEG TIFF CSV PDF XML PNG HTML\n"
                b"HTML XML ISBN ISSN PNG JPEG CSV TIFF PDF\n"
                b"ISBN PDF TIFF PNG ISSN HTML JPEG CSV XML\n"
                b"JPEG CSV ISBN PDF HTML ISSN XML TIFF PNG\n"
                b"XML TIFF ISSN HTML ISBN CSV PNG JPEG PDF"
            )
        cover_pdf = tmp_path / "cover.pdf"
        if case != "conflicting-scans":
            write_pdf(cover_pdf, texts=(cover,))
        if case in ("catalog-cover", "conflicting-scans"):
            pdftoppm = shutil.which("pdftoppm")
            if not pdftoppm:
                pytest.skip("pdftoppm is needed to rasterize the cover")
            raster = tmp_path / "cover"
            render_width = 230
            size = (1000, 800)
            raster_options = ["-r", "288"]
            if case == "conflicting-scans":
                cover_pdf = CONTRACT.parent / "daemon/docs/pdf-demonstrations/locke-commonplace-books-1706.pdf"
                render_width = 442
                size = (1326, 2325)
                raster_options = ["-f", "5", "-l", "5", "-scale-to-x", str(size[0]), "-scale-to-y", str(size[1])]
            subprocess.run(
                [pdftoppm, "-singlefile", "-jpeg", *raster_options, str(cover_pdf), str(raster)],
                check=True,
            )
            cover_pdf = tmp_path / "scanned-cover.pdf"
            write_pdf(cover_pdf, raster.with_suffix(".jpg").read_bytes(), texts=(b"",),
                      scan_page=0, scan_size=size, scan_rgb=True, scan_render_width=render_width)
        mixed_pdf = tmp_path / "mixed.pdf"
        subprocess.run([pdfunite, str(cover_pdf), str(scan), str(mixed_pdf)], check=True)
        scan = mixed_pdf
        if case in ("french-only", "no-recognizers"):
            models = tmp_path / "tessdata"
            models.mkdir()
            if case == "french-only":
                installed = os.environ.get("TESSDATA_PREFIX") or os.environ.get("HOLDER_TEST_BUNDLED_OCR_DATA")
                if not installed or not (Path(installed) / "fra.traineddata").is_file():
                    pytest.skip("set TESSDATA_PREFIX to the directory containing fra.traineddata")
                shutil.copyfile(Path(installed) / "fra.traineddata", models / "fra.traineddata")
            monkeypatch.setenv("TESSDATA_PREFIX", str(models))

    daemon = Daemon(binary)
    try:
        api = Http(extract(CONTRACT, "interface"), load_contract(CONTRACT, "interface"), daemon)
        project = api.create_project("Automatic OCR language")
        card = api.call("create_card", project_id=project, card={"title": "Scans"})
        location = api.expect(*daemon.request(
            "POST", "/locations",
            b'{"project_id":"%s","name":"Scans","provider":"local_directory","configuration":{}}'
            % project.encode(),
        ))["location_id"]
        api.call("put_location_binding", location_id=location, request={
            "values": {"root_path": str(tmp_path / "objects")}, "preview": "Local files",
        })
        job = api.call("start_asset_import", request={
            "project_id": project, "card_id": card["card_id"],
            "location_id": location, "source_path": str(scan),
        })
        imported = eventually(
            lambda: api.call("get_asset_import_job", job_id=job["job_id"]),
            lambda state: state["status"] in ("completed", "failed"),
        )
        assert imported["status"] == "completed", imported
        try:
            saved = eventually(
                lambda: api.call("list_asset_extractions", project_id=project, asset_id=imported["asset_id"]),
                bool, timeout=45, daemon=daemon, observe_after_timeout=40,
            )
        except AssertionError as error:
            error.add_note("OCR timing evidence for #899. See https://github.com/HolderTeam/holder/issues/899")
            raise
        if case in ("scan", "conflicting-scans"):
            log = (daemon.directory / "daemon.log").read_text(errors="replace")
            with capsys.disabled():
                for line in log.splitlines():
                    if "] [info] OCR sample page " in line or "] [info] OCR final page " in line:
                        print(line)
        arguments = {
            "project_id": project, "resource_id": imported["resource_id"],
            "asset_id": imported["asset_id"], "extraction_id": saved[0]["extraction_id"],
        }
        if case in ("no-recognizers", "conflicting-scans"):
            target = f"/projects/{project}/extractions/preview"
            status, body = daemon.request(
                "POST", f"{target}?resource_id={imported['resource_id']}&asset_id={imported['asset_id']}"
                "&ocr_language=auto",
            )
            assert status == 422, body
            message = body["error"]["message"]
            if case == "no-recognizers":
                assert "Could not load the configured OCR recognizer (eng)" in message
            else:
                ocr = api.call("get_extraction_ocr", project_id=project, resource_id=saved[0]["extraction_id"])
                assert ocr["language"] == "eng"
                assert "samples disagree" in message
                assert "examined pages 1, 3" in message
            return

        preview = api.call("preview_pdf_extraction", **arguments, ocr_language="auto")
        trace = preview["planning_trace"]
        assert trace["status"] == "satisfied", trace
        assert [step["action_id"] for step in trace["steps"]] == [
            "sample-language:pdf-ocr-pages", "detect-language:pdf-ocr-pages", "select-ocr-configuration",
        ]
        sample, detection, selection = trace["steps"]
        expected_pages = {
            "scan": "1, 2",
            "catalog-cover": "1, 2, 3",
        }.get(case, "2, 3")
        assert f"sampled pages {expected_pages} and supplied text" in sample["detail"]
        if case == "french-only":
            assert "Configured OCR recognizer (eng) is unavailable" in sample["detail"]
            assert "(fra) sampled" in sample["detail"]
        else:
            assert "(eng) sampled" in sample["detail"]
        assert "identified fr" in detection["detail"]
        assert "Tesseract fra" in selection["detail"]
        if case == "catalog-cover":
            assert "examined pages 1, 3" in detection["detail"]
            assert "inconclusive" in detection["detail"]
        elif case != "scan":
            assert "This book describes" in preview["result"]["pages"][0]["text"]

        ocr = api.call("get_extraction_ocr", project_id=project, resource_id=saved[0]["extraction_id"])
        assert ocr["language"] == "fra"
        assert saved[0]["pages"] == preview["result"]["pages"]

        assert api.call("preview_pdf_extraction", **arguments, ocr_language="fra").get("planning_trace") is None

        extraction = api.call("save_pdf_extraction_preview", project_id=project,
                              preview_id=preview["preview_id"], decision={"mode": "replace"})
        ocr = api.call("get_extraction_ocr", project_id=project, resource_id=extraction["extraction_id"])
        assert ocr["language"] == "fra"
        assert [page["page_number"] for page in ocr["pages"]] == [int(page) for page in expected_pages.split(", ")]
        if case == "scan" and (model or os.environ.get("HOLDER_TEST_BUNDLED_FRENCH_TRANSLATION")):
            job = api.call("start_translation_preview", project_id=project, request={
                "extraction_id": extraction["extraction_id"], "target_language": "en",
            })
            translated = eventually(
                lambda: api.call("get_translation_preview_job", project_id=project, job_id=job["job_id"]),
                lambda state: state["status"] in ("completed", "failed"),
            )
            assert translated["status"] == "completed", translated
            assert translated["result"]["provenance"]["source_language"] == "fr"
            assert translated["planning_trace"]["status"] == "satisfied"
            assert [step["action_id"] for step in translated["planning_trace"]["steps"]] == [
                "detect-language:saved-extraction",
            ]
    finally:
        daemon.close()
