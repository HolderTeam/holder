"""Context-free text processing."""

from typing import Annotated

from authoring import Contract, Field

from .models import Tokenization, TokenScheme


def register(contract: Contract) -> None:
    @contract.runtime_operation(context="none")
    def tokenize(
        input: str,
        language: Annotated[str, Field(min_length=1)] | None,
        scheme: TokenScheme,
    ) -> Tokenization:
        """Split input text into tokens with a named scheme.

        The caller chooses the language. Null asks for processing without one; core never
        substitutes a device setting such as the primary language. index splits and normalises
        text as Holder's search index does, so its normalised tokens are the terms search
        matches. It does not depend on language and reports none.
        """
