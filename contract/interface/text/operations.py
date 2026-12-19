"""Context-free text processing."""

from authoring import Contract

from .models import Tokenization, TokenizeRequest


def register(contract: Contract) -> None:
    @contract.runtime_operation(context="none")
    def tokenize(request: TokenizeRequest) -> Tokenization:
        """Split text into tokens with a named scheme.

        The caller chooses the language. Null asks for processing without one; core never
        substitutes a device setting such as the primary language. index splits and normalises
        text as Holder's search index does, so its normalised tokens are the terms search
        matches. It does not depend on language and reports none.
        """
