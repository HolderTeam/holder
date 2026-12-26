"""Context-free text processing."""

from typing import Annotated

from fastapi import Body

from authoring import Contract, McpTool
from authoring.routes import ErrorResponse

from .hosts import TextSegmenter
from .models import (
    KeyphraseRequest,
    Keyphrases,
    MergedText,
    MergeTextRequest,
    Segmentation,
    SegmentRequest,
    Tokenization,
    TokenizeRequest,
)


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

    @contract.route("POST", "/text/merge", context="none")
    def merge_text(request: Annotated[MergeTextRequest, Body()]) -> MergedText:
        """Merge two edits of one text line by line, as Git merges a file and as update_card merges a card.

        For an editor whose text changed while a save was under way: base is the text it sent, mine the text it
        holds now, and theirs the content update_card returned. Text holding a NUL is an InvalidArgument.
        """

    @contract.route("POST", "/text/keyphrases", context="none", mcp=McpTool(
        description_note="Send one document at a time, such as a card's body, up to 100,000 bytes.",
    ), responses={
        413: {"model": ErrorResponse, "description": "The body exceeds 100,000 bytes. Send one "
              "document at a time, or its first part."},
    })
    def extract_keyphrases(request: Annotated[KeyphraseRequest, Body()]) -> Keyphrases:
        """Find the phrases that best say what a text is about.

        Reads the text alone: nothing about other texts or a project. Candidates are runs of up
        to max_words words and numbers within a sentence, beginning and ending with a word that
        is not a stopword, so "bank of England" can be one. Each word is scored from the text
        itself, after YAKE's published description (Campos et al., 2020): how often it occurs,
        how early, how often capitalised, how many sentences hold it and how varied its
        neighbours are. A phrase scores from its words and how often it occurs. Phrases with the
        same key are one; a phrase that only occurs within a longer one, which occurs at least
        twice, gives way to it; one that shares at least 80% of its character trigrams with a
        better phrase, or occurs once and contains one, is left out.
        """

    @contract.runtime_operation(context="none", host=TextSegmenter)
    def register_text_segmenter() -> None:
        """Install this device's text segmenter for the process.

        Registration takes ownership of the segmenter even when validation fails. A replacement
        releases the previous one after active callbacks finish. Callbacks may run on any
        thread. A callback failure, or spans outside the text or out of order, is an unexpected
        error.
        """
