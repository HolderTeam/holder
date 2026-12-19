"""Tokenize text through core's C API and the daemon, which serves it without a context."""

import os
from pathlib import Path

import pytest

from holder_capi import Core, OperationError
from holder_http import Http, shared_daemon
from test_support.contract import extract, load_contract

CONTRACT = Path(__file__).resolve().parents[2]
IR = extract(CONTRACT, "interface")


@pytest.fixture(params=["C", "HTTP"])
def transport(request, tmp_path):
    if request.param == "HTTP":
        binary = os.environ.get("HOLDER_DAEMON")
        if not binary:
            pytest.skip("set HOLDER_DAEMON to run HTTP text conformance")
        yield Http(IR, load_contract(CONTRACT, "interface"), shared_daemon(binary))
    else:
        library = os.environ.get("HOLDER_LIBRARY")
        if not library:
            pytest.skip("set HOLDER_LIBRARY to run C text conformance")
        core = Core(IR, library, tmp_path)
        try:
            yield core
        finally:
            core.close()


def test_tokenize_gives_the_search_index_terms_with_utf8_spans(transport):
    text = "Café Straße, NAÏVE 3.5!"
    result = transport.call("tokenize", request={"text": text, "language": "fr", "scheme": "index"})
    assert result["scheme"] == "index"
    assert result["language"] is None
    assert [token["normalized"] for token in result["tokens"]] == ["cafe", "straße", "naive", "3", "5"]
    encoded = text.encode()
    for token in result["tokens"]:
        assert encoded[token["start"]:token["end"]].decode() == token["text"]


def test_tokenize_rejects_an_empty_language(transport):
    with pytest.raises(OperationError) as error:
        transport.call("tokenize", request={"text": "text", "language": "", "scheme": "index"})
    assert error.value.kind == "InvalidArgument"
