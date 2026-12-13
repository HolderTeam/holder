# Local MCP

Set `HOLDER_MCP_PROJECT` to the ID of the project you want to share and
`HOLDER_MCP_TOKEN` to a dedicated random bearer token (32 to 128 base64url
characters) before starting `holderd`. The daemon serves `/mcp` on its normal
loopback listener. Configure a native Streamable HTTP client that speaks
protocol revision `2026-07-28` with that URL and token. Disable the endpoint
by unsetting `HOLDER_MCP_PROJECT`, `HOLDER_MCP_TOKEN`, and
`HOLDER_MCP_USE_DAEMON_AUTH` and restarting the daemon.

The selected project can be browsed with `list_cards` and searched with
`search_cards`. Use `get_card` for a card body, `get_card_metadata` for
metadata without the body, `get_card_breadcrumbs` for its position, and
`get_card_neighbours` for the cards edited just before and after it and
beside it.
Use `resolve_card_reference` to match an ID, eligible ID prefix, or exact
title. Set `request.scope` to `live`, `trashed`, or `either` and omit
`request.project_id` to use the granted project.
Use `list_card_milestones` for its dates and `list_project_tags` for tag
counts. Use `get_calendar` for milestones and card activity within a date
range, or `list_milestones_by_day` and `list_milestones_by_instant` to query
project milestones by date range and optional role. `list_card_links` and
`list_card_backlinks` return links whose endpoints both belong to the
selected project. `get_resource` reads
resource metadata, `list_resources` lists project resources, and
`list_resource_backlinks` finds links to a resource. Use `list_card_resources`
for attachments on a card. `list_trash` lists trashed cards. Omit `project_id`
to use the project configured for MCP.
`search_ai_messages` returns matching excerpts from AI conversations in that
project. Both search tools accept FTS5 queries and return at most 100 results
per call.

For owner access, set `HOLDER_MCP_USE_DAEMON_AUTH=1` and `HOLDER_MCP_PROJECT`
before starting the daemon, and leave `HOLDER_MCP_TOKEN` and
`HOLDER_MCP_ALLOW_WRITES` unset in the daemon environment. This mode accepts
the running daemon's REST bearer token and grants full MCP access within the
selected project. The token also grants REST access, so use this mode with
clients you trust with that credential. The token rotates on daemon restart.
Use the dedicated MCP token mode to delegate narrower access.

Use `list_project_history` or `list_card_history` to browse saved revisions
with a cursor. History pages default to 20 entries and accept up to 50.
`get_card_history_snapshot` and `compare_card_history` inspect a saved version
or compare changes within the granted project.

`list_cards` returns metadata and defaults to 50 cards. Keep the filters and
order unchanged when passing the next cursor. Listing and search accept up
to 100 results per call. Each tool call has a 256 KiB structured result limit.
The endpoint serves finite JSON responses.

Set `HOLDER_MCP_ALLOW_WRITES=1` before starting the daemon to let that
token also create, edit, move and tag cards, manage milestones, and add or
remove links within the selected project. The token can also create and edit
resource metadata, attach or detach resources, and move a card to Trash or
restore it. Trashing one card promotes its live children, and restoring the
card keeps those children in their new places.

Set `HOLDER_MCP_ALLOW_WRITES=full` to additionally allow subtree trashing,
permanent removal of individual trashed cards, and restoring a card from a
saved revision in the granted project. Restoring a parent trashed with its
subtree restores that card alone. Restoring a saved revision creates a new
commit and preserves prior history. Full access also allows deleting a
resource record and removing its card links in the granted project.
Stored file copies stay in their storage locations.

For card, resource and milestone creation, pass an optional
`idempotency_key` of up to 128 ASCII letters, digits, dots, hyphens or
underscores. Retry with the same key and arguments after a lost response.
Keys are scoped to the agent label, project and operation. A successful retry
returns the cached result or a receipt with the original object IDs after a
restart or cache eviction. An uncertain operation keeps its reservation.
Check the project before using a new key when the outcome is uncertain.
The daemon keeps request digests and receipts in `server/mcp-creations.db`
under the Holder data directory.

Set `HOLDER_MCP_AGENT_NAME` to label the configured token for auditing. The
default label is `local-agent`. Use up to 64 ASCII letters, digits, dots,
hyphens or underscores. Clients sharing the token share its label.
The daemon appends write attempts and outcomes to
`server/logs/mcp-audit.jsonl` under the Holder data directory. Events share a
daemon-generated audit ID and include successful object IDs and the eventual
outcome of queued attachment imports. The log records the configured label
and omits bearer tokens, card text and attachment bytes. If the daemon cannot
record a write attempt, it rejects the write. Attribution is available locally
in the daemon audit log.

`import_attachment` accepts up to 32 KiB of standard base64 file content,
a card ID, a configured storage location ID, and a portable ASCII filename.
It requires write access and returns a job ID. Poll `get_attachment_import`
for the outcome. `download_attachment` returns up to 128 KiB of verified file
bytes as standard base64, with the filename, media type and byte count.

For clients configured with a command, launch the installed `holder-mcp`
executable with arguments `--port 11499` (use the running daemon's actual port)
and set `HOLDER_MCP_TOKEN` in that command's environment to the dedicated
token or, in owner mode, to the running daemon's REST bearer token. Supply
`--bind ::1` if the daemon is listening on IPv6 loopback. The bridge supports
`2026-07-28` clients and `2025-11-25` clients that use the initialization
handshake. Start and enable the selected daemon before connecting. The bridge
reports connection and authentication failures to the client over JSON-RPC.
