"""Core's runtime operations: they make, release or run without a context, so the daemon serves none."""

from typing import Annotated

from authoring import Bytes, Contract, Field, Int32

from ..locations.models import HostedStorageProvider
from .hosts import GitSignIn, KeyringProvider, SshSigner, StorageProvider, TimeZoneProvider, UserWork
from .models import CoreVersion, DatabaseRebuildReport


def register(contract: Contract) -> None:
    @contract.runtime_operation(context="none")
    def version() -> CoreVersion:
        """The version of the core library loaded."""

    @contract.runtime_operation(context="none", host=TimeZoneProvider)
    def register_time_zone_provider() -> None:
        """Install this device's time-zone provider for the process.

        Registration takes ownership of the provider even when validation fails. A replacement
        releases the previous provider after active callbacks finish. Callbacks may run on any
        thread. Null offset means an unknown zone; a callback failure is an unexpected error.
        """

    @contract.runtime_operation(context="none", host=UserWork)
    def register_user_work() -> None:
        """Install this process's view of people's work, so derived work gives way to it.

        Term statistics and card keyphrases ask it between cards and saves, and stop early when
        work is waiting, as when their budget runs out: the work done is kept, at least one card
        is counted, and the result says it is incomplete. Without one, derived work never stops
        early for it. Registration takes ownership even when validation fails; a replacement
        releases the previous one after active callbacks finish. A callback failure counts as no
        work waiting.
        """

    @contract.runtime_operation(context="none", host=KeyringProvider)
    def register_keyring_provider() -> None:
        """Install a process-wide secure store for secrets.

        Registration takes ownership even on failure. Replacement releases the previous provider
        after active callbacks finish. Callbacks may run on any thread. A null lookup result means
        no secret; callback failure remains distinct from a miss.
        """

    @contract.runtime_operation(context="required", host=SshSigner)
    def register_ssh_signer(username: Annotated[str, Field(min_length=1)], public_key_blob: Bytes) -> None:
        """Install a context's SSH identity, replacing its previous signer.

        public_key_blob is the raw SSH wire-format ecdsa-sha2-nistp256 key. Registration
        takes ownership of the signer even when validation fails; replacement or context
        destruction releases it after active signing calls finish. Callbacks may run on any thread.
        """

    @contract.runtime_operation(context="none", host=GitSignIn)
    def register_git_sign_in() -> None:
        """Install this process's GitHub sign-in, so projects on GitHub sync as that person.

        Git connects to repositories on github.com over HTTPS with the account's token, and with
        the context's SSH signer when there is no token or GitHub refuses it. Changes to those
        projects, and to ones without a remote, name the account as their author. Other hosts
        never see the sign-in. Registration takes ownership even when validation fails; a
        replacement releases the previous provider after active callbacks finish. Callbacks may
        run on any thread.
        """

    @contract.runtime_operation(context="none", host=StorageProvider)
    def register_storage_provider(kind: HostedStorageProvider) -> None:
        """Install or replace the process-wide storage provider for one location provider kind.

        local_directory is built into core and cannot be registered. Registration takes
        ownership even on failure; replacement releases the old provider after active asset
        operations finish. Callbacks may run on any thread. Storage callback failures carry
        one of StorageProvider's declared error codes and a message.
        """

    @contract.runtime_operation(context="none")
    def configure_git_home(path: Annotated[str, Field(min_length=1)]) -> None:
        """Set libgit2's process-wide home directory before Git operations.

        On Android, pass a writable app-private directory so SSH can find its known_hosts file.
        Call once before Git work starts; desktop hosts with a normal home directory need no override.
        """

    @contract.runtime_operation(context="none")
    def configure_git_certificates(path: Annotated[str, Field(min_length=1)]) -> None:
        """Trust the certificate authorities in a PEM file when Git connects over HTTPS.

        For a system whose own list Git can't find, as on Android; without it Git refuses every HTTPS
        server there. Call once before Git work starts. Desktop systems need no override, and macOS and
        Windows, which check with the system itself, refuse one.
        """

    @contract.runtime_operation(context="none")
    def trust_git_server(host: Annotated[str, Field(min_length=1)], port: Annotated[Int32, Field(ge=1, le=65535)],
                         key: Annotated[str, Field(min_length=1)]) -> None:
        """Trust an SSH server's key from now on, as RemoteTestResult's server gives it.

        Call it only after the person has seen the key's fingerprint and said so. It replaces any other key this
        device has for that host and port, in the known_hosts file SSH uses. Holder never does either by itself.
        """

    @contract.runtime_operation(context="opens")
    def context_open(data_dir: Annotated[str, Field(min_length=1)], schema_sql: str | None = None) -> None:
        """Open a context on a data directory: the handle every other operation works through.

        Opening makes the directory's database, or rebuilds it from the project files when it is
        missing, damaged or from an older schema; that needs schema_sql. A context holds one database
        connection and must not run two calls at once: open one per thread or serial worker, the first
        before the others since it may rebuild. The platform keyring must be registered first when
        encrypted projects may need rebuilding. Release the context with context_destroy.
        """

    @contract.runtime_operation(context="closes")
    def context_destroy() -> None:
        """Release a context. No call on it may still be running, and it must not be used again."""

    @contract.runtime_operation(context="none")
    def database_rebuild(data_dir: Annotated[str, Field(min_length=1)],
                         schema_sql: Annotated[str, Field(min_length=1)], dry_run: bool = False) -> DatabaseRebuildReport:
        """Rebuild a data directory's database from its project files, keeping the old one aside.

        No context on the directory may be open while this runs: close them all first and open them
        again after. The platform keyring must be registered first when encrypted projects are present.
        A dry run only counts what a rebuild would read.
        """

    @contract.runtime_operation(context="none", error="reads")
    def error_message() -> str:
        """The message of an error core returned, as UTF-8 text.

        The text belongs to the error and lasts until error_destroy releases it. An error that is null has the
        empty message.
        """

    @contract.runtime_operation(context="none", error="closes")
    def error_destroy() -> None:
        """Release an error core returned. Releasing null does nothing; an error must not be used again."""
