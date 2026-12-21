"""Context-free text processing."""

from typing import Annotated

from fastapi import Body

from authoring import Contract, McpTool
from authoring.routes import ErrorResponse

from .hosts import TextSegmenter
from .models import Segmentation, SegmentRequest, Tokenization, TokenizeRequest


def register(contract: Contract) -> None:
    @contract.route("POST", "/text/tokenize", context="none", mcp=McpTool(
        description_note="Results over 256 KiB are refused, and each token takes about 100 bytes: send a few "
        "kilobytes of text at a time, such as a paragraph or a page.",
    ), responses={
        413: {"model": ErrorResponse, "description": "The body exceeds 100,000 bytes, which keeps the response "
              "to at most 100,000 tokens and 100,000 sentences. Split longer texts, by paragraph or page, and call again."},
    })
    def tokenize(request: Annotated[TokenizeRequest, Body()]) -> Tokenization:
        """Split text into tokens with a named scheme.

        The caller chooses the language. Null asks for processing without one; core never
        substitutes a device setting such as the primary language. index splits and normalises
        text as Holder's search index does, so its normalised tokens are the terms search
        matches. It does not depend on language and reports none. segments takes every token segment
        finds for the language, with its kind, and case-folds words and numbers. stems also reduces
        words with Snowball's stemmer for the language's primary subtag, keeping accents, which the
        stemmers need. Both return segment's sentences too, and name the stemmer and stopword list
        they used. Results carry a version, so stored ones can tell when they are stale.
        """

    @contract.route("POST", "/text/segment", context="none", mcp=McpTool(
        description_note="Results over 256 KiB are refused, and each token takes about 100 bytes: send a few "
        "kilobytes of text at a time, such as a paragraph or a page.",
    ), responses={
        413: {"model": ErrorResponse, "description": "The body exceeds 100,000 bytes, which keeps the response "
              "to at most 100,000 tokens and 100,000 sentences. Split longer texts, by paragraph or page, and call again."},
    })
    def segment(request: Annotated[SegmentRequest, Body()]) -> Segmentation:
        """Divide text into tokens and sentences.

        The caller chooses the language; null asks for division without one. A registered
        TextSegmenter does the work, so languages written without spaces are divided properly;
        without one, core divides by Unicode's character properties, and segmenter says which did
        it. Tokens include punctuation, symbols and emoji; tokenize's segments scheme gives each
        one's kind.
        """

    @contract.runtime_operation(context="none", host=TextSegmenter)
    def register_text_segmenter() -> None:
        """Install this device's text segmenter for the process.

        Registration takes ownership of the segmenter even when validation fails. A replacement
        releases the previous one after active callbacks finish. Callbacks may run on any
        thread. A callback failure, or spans outside the text or out of order, is an unexpected
        error.
        """
