"""Context-free text processing."""

from typing import Annotated

from fastapi import Body

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import Tokenization, TokenizeRequest


def register(contract: Contract) -> None:
    @contract.route("POST", "/text/tokenize", context="none", responses={
        413: {"model": ErrorResponse, "description": "The body exceeds 100,000 bytes, which keeps the response "
              "to at most 50,000 tokens. Split longer texts, by paragraph or page, and call again."},
    })
    def tokenize(request: Annotated[TokenizeRequest, Body()]) -> Tokenization:
        """Split text into tokens with a named scheme.

        The caller chooses the language. Null asks for processing without one; core never
        substitutes a device setting such as the primary language. index splits and normalises
        text as Holder's search index does, so its normalised tokens are the terms search
        matches. It does not depend on language and reports none.
        """
