"""Read a saved extraction through the daemon contract."""

import os
from pathlib import Path

import pytest

from holder_capi import OperationError
from holder_http import Http, shared_daemon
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
        "pages": [{"page_number": number, "text": text} for number, text in enumerate(pages, 1)],
    }]
    assert api.call("list_asset_extractions", project_id=other, asset_id=source["asset_id"]) == []
    with pytest.raises(OperationError) as missing:
        api.call("list_asset_extractions", project_id="missing-project", asset_id=source["asset_id"])
    assert missing.value.kind == "NotFound"
