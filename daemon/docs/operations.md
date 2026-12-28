# Running and maintaining the daemon

## Starting a development build

Run `./make.sh` from `daemon/` to build, test and start the daemon. It listens on
`127.0.0.1:11499` by default and prints the API docs URL and auth token in the
terminal. Use `./build/holderd --help` to see the runtime options. Run
`./build/holderd --reindex` to rebuild the search index.

The AI catalogue lives in [config/ai_catalog.yaml](../config/ai_catalog.yaml) and
is served at `/ai_catalog.yaml`. Local AI routes can use Ollama on `PATH`, with a
default endpoint of `127.0.0.1:11434`. Set `HOLDER_MODEL_RUNNER_HOST` and
`HOLDER_MODEL_RUNNER_PORT` to use another endpoint. The card and project APIs
work without Ollama.

Automatic thread and PDF titles, card title suggestions and reminders use only
a model running on this device. Holder checks a loopback Ollama endpoint with
the model name alone before sending any text. If it cannot confirm an installed
model, or if the model points to a cloud service, Holder falls back to its
built-in suggestions. A local PDF title request can include up to 2,000 bytes
of extracted text. These rules apply to all projects, including encrypted ones.
They do not prevent explicitly sending a prompt to a configured runner.

## Event streams

The authenticated change feed and AI streams support asynchronous subscriptions
with bounded output and explicit reconnect recovery. See
[the event-stream contract](../../api/docs/event-streams.md) for snapshot synchronization,
Git revisions, replay limits and client behavior.

## Starting the daemon from a client

`holderctl ensure` checks that a compatible daemon is running and starts one if it is not,
so a client application does not have to reimplement that. It prints one JSON object with
`--json` and uses distinct exit codes. See [the ensure contract](ensure.md).

A daemon started for one client can stop by itself when nothing needs it:
`holderd --idle-exit SECONDS` (or `holderctl ensure --idle-exit SECONDS`). It stays up while a
request, an open event stream or background work needs it. See
[the idle-exit contract](idle-exit.md).

To start a daemon yourself that keeps running until you stop it, use `holderctl start`. It reports
(exit status 15) if the daemon already running is one that will stop itself when idle.

## Project removal and upgrades

The daemon uses the platform key store for project keys. Linux builds can
use libsecret, macOS uses Keychain, and Windows uses Credential Manager.

Removing a project through the API removes it from this device's database and
records that choice in the local project registry. Startup and database rebuilding
leave it removed, even when its files remain on disk. Files and encryption keys
are retained so the project can be explicitly imported again. If no projects
remain, the next startup creates a new encrypted Home with its own identity and key.

Existing version 1 registries are read automatically. The first project removal
upgrades the registry to version 2 to preserve removal records. Older daemon
versions cannot read version 2; downgrading after a removal is unsupported.
Keep the local registry alongside the device configuration when backing up or
restoring an installation, since project files alone do not record local removals.

The Home lifecycle tests cover restarts, schema upgrades, database reconstruction,
missing and leftover keys, removal failures, and explicit recovery. They use an
isolated test keystore; native Keychain permissions and app signing changes still
need testing on macOS.

### Database recovery

Stop the daemon before running `holderctl database rebuild --dry-run`. The
JSON report shows what the rebuild can reconstruct and how many missing card
files would cause rows to be quarantined. The preview leaves those rows and
the quarantine log alone. An interrupted card change must be recovered before
previewing a rebuild.

A successful rebuild preserves the previous database and its SQLite sidecars
under `server/database-backups/`. A corrupt database or sidecars without a
database go into a `quarantine-*` directory. A successful rebuild of a healthy
database records missing card files in `server/quarantined-cards.json`. The
preserved database still has those rows for later inspection.

If a rebuild fails, keep the database and sidecars, project roots, registry,
device configuration, cloud usage ledger, and access to the original key store.
Correct the reported blocker before retrying. If the error names a backup that
could not be restored, preserve the files and inspect the backup before
attempting another rebuild. A `holder.db.rebuild.tmp` file left by a rebuild
that was killed is removed by the next one.

## HTTP request limits

The daemon accepts a request target of up to 128 KiB on the wire. This covers
the 8,192-character card cursor even if each character takes four UTF-8 bytes
and every byte is percent-encoded, with room for the path and other parameters.
The full request line is capped at 128 KiB plus 64 bytes for the method, version,
and delimiters. Request headers have a separate 16 KiB budget, including field
separators and the terminating blank line.
If the request exceeds these limits, the daemon sends a JSON error and closes
that connection. An oversized target or request line returns `414 uri_too_long`.
Oversized headers return `431 request_header_fields_too_large`.

Request bodies are capped at 1 MiB. Saving a translation with
`POST /projects/{project_id}/translations` has a 16 MiB budget for the full
encoded JSON body. A translation preview completes only if its save payload
fits that budget in the daemon's compact UTF-8 JSON encoding. An oversized
request body is rejected with `413 payload_too_large`.
