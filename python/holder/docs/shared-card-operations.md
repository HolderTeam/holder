# Shared Card operations

The contract-based Card API provides the same operations for a running Holder
installation or a private embedded workspace. Both sessions return detached
records. Use `session.list_projects()` to find a project and
`session.get_project(id)` to fetch its record.
For a shorter list, use `session.list_projects(name="Research", order="name_asc")`.
`updated_after` and `updated_before` are inclusive Unix timestamps in seconds.

Use `session.update_project(project_id, {"name": "Research notes"})` to change
a project's settings. Omitted fields keep their values. Pass `None` for
`git_remote_url` or `git_provider` to clear that setting.

To start with an empty private workspace:

```python
from holder import open_workspace

with open_workspace("private-holder-workspace") as session:
    project = session.create_plain_project(name="Research")
    project_id = project["project_id"]
    cards = session.card_operations
    card = cards.create_card(project_id, {"title": "An idea", "content": "My notes"})
    cards.update_card(project_id, card["card_id"], {"title": "A better title"})
    print(cards.list_cards(project_id)["items"])
```

Opening a private workspace requires a native Holder wheel. See
[building native wheels](development.md#build-the-linux-wheel-variants)
for source development. Use a separate data directory for embedded work. To
run this code against the desktop Holder profile, open the session with `Holder()` or
`open_session()`. The desktop profile requires HTTP even when its daemon is stopped.
Opening a directory already in use by a daemon or another embedded session
raises a workspace conflict.
`create_plain_project` stores project files without encryption in both modes.

`list_cards` returns one page at a time. Pass its `next_cursor` with the same
filters to fetch the next page. For updates, omit fields to keep their values
and set `parent_card_id` to `None` to move a card to the root.

Use `cards.get_card_metadata(project_id, card_id)` for the card's title,
parent, and other metadata without reading its body.
`cards.get_card_breadcrumbs(project_id, card_id)` returns the path from the
project through the card's live ancestors to the card itself.

Use `cards.list_card_history(project_id, card_id)` to browse saved changes.
Pass `next_cursor` as `cursor` to fetch the next page. Each entry includes its
exact saves and their commit IDs. Use
`cards.get_card_history_snapshot(project_id, card_id, oid)` to read the saved
title and body at a full commit ID or a unique prefix of at least eight hex
characters. The snapshot's `exists` field tells you whether the card was
present at that revision.

Use `cards.compare_card_history(project_id, card_id, to_oid, from_oid=from_oid)`
to compare two saves, or pass `mode="change"` to compare one save with its
first parent. `cards.restore_card_history_snapshot(project_id, card_id, oid)`
restores a saved state in a new commit and returns the new commit ID as
`result_oid`.

Use `session.list_project_history(project_id)` for commits across the project.
Each activity groups changed paths by object kind and includes historical
titles or details when available. Pass `kind="resource"`, for example, to
find commits that affected resources. Keep the same filter when fetching the
next page with `cursor`.

Use `cards.search_cards(project_id, '"café notes"')` to search live card
titles and bodies with an SQLite FTS5 query. Results are ordered by relevance
and include excerpts from the card body. Use `limit` and `offset` to read
additional results.

To look up an exact title, full ID, or eligible ID prefix, use
`cards.resolve_card_reference({"project_id": project_id, "reference": "An idea",
"scope": "live"})`. Use `trashed` to search Trash or `either` to search both.
The result reports a match, two example candidates for an ambiguous reference,
or no match.

Use `cards.move_card(project_id, card_id, {"intent": "into",
"target_card_id": another_card_id})` to move a card into another one.
For reordering among siblings, use `left`, `right`, `to_start`, or `to_end`.
Omit `parent_card_id` to reorder within the current parent or pass
`None` to reorder among root cards.

Use `cards.trash_card(project_id, card_id)` to move a card to Trash and
promote its children. Pass `children="trash_subtree"` to trash the descendants
too. `cards.restore_card(project_id, card_id)` restores one card at a time.
Both calls return the card's record after the change. To find a card to
restore later, use `session.list_trash(project_id, type="card")`. The listing
includes titles and IDs. Omit the filter to include trashed AI messages too.

Use `session.delete_trash_item(project_id, card_id, type="card")` to permanently
remove an item already in Trash. The same call accepts `type="ai_message"`
with a message ID. It returns the removed ID. Older card revisions remain
available in Git history.

Use `cards.add_card_tag(project_id, card_id, "research")` to add a tag and
`cards.remove_card_tag(project_id, card_id, "research")` to remove it from
the trailing tag line. Removing a tag mentioned in prose raises a conflict.
`session.list_project_tags(project_id)` returns tag names and live card
counts. Pass `tag="research"` to `list_cards` to find matching cards.

Use `cards.list_card_links(project_id, card_id)` for outgoing links and
`cards.list_card_backlinks(project_id, card_id)` for incoming links. Each
record identifies both ends by project, type, and ID. Backlinks default to
the current project. Pass `scope="external"` for other projects on this
device or `scope="all_available"` for both. Use `include_deleted=True` to
include trashed targets in outgoing links or trashed sources in backlinks.

Use `cards.add_card_link(project_id, card_id, {"target_type": "card",
"target_id": target_id})` to create a link. Adding the same link again updates
its label and preserves its creation time. Use
`cards.remove_card_link(project_id, card_id, "card", target_id)` to remove
that link and get the remaining outgoing links. Specify `kind` or
`target_project_id` when they differ from `"ref"` and the source project.
`session.list_link_kinds()` returns the built-in kinds and their forward and
reverse labels. You can also use custom kinds.

Use `session.list_resources(project_id)` to list a project's resources,
`session.get_resource(project_id, resource_id)` to follow a resource ID, or
`session.list_card_resources(project_id, card_id)` to read the resources attached
to a live card. Both the daemon and embedded sessions return `ResourceRecord`
dictionaries with metadata, asset details, and storage placements.

Use `session.create_resource(project_id, {"type": "book", "label": "Field guide"})`
to create a resource. `session.update_resource(project_id, resource_id, changes)`
keeps fields and metadata names you omit. Set a metadata name to an empty list
to remove it.

Use `session.attach_card_resource(project_id, card_id, resource_id)` and
`session.detach_card_resource(project_id, card_id, resource_id)` to change a
card's attachments. Both return the current attachment records. Detaching
keeps the resource in the project.

`session.list_resource_backlinks(project_id, resource_id)` returns incoming
links, including attachments. Pass `include_deleted=True` to include sources
in Trash. `session.delete_resource(project_id, resource_id)` removes the
record and its links, returns the deleted record, and keeps stored file copies.

Use `session.import_asset_file(project_id, card_id, source)` with a storage
location already set up in that project. A daemon session chooses its preferred
bound location or the only bound location. An embedded session chooses the only
local-directory location. Pass `location_id` to choose a particular location.
The file must be readable by the daemon host for an HTTP session, or by the
Python process for an embedded session. The method returns the resource and
asset IDs and says whether it reused existing bytes or added a new attachment.

Use `session.list_storage_locations(project_id)` to find existing locations and
`session.get_storage_location(project_id, location_id)` to check one by ID.
In a fresh workspace, create one with
`session.create_local_storage_location(project_id, name="Local files")` and
import the file. Embedded sessions can use the declaration
immediately and store files inside the workspace. The `bound` field reports a
private device binding. For a daemon session, bind the declaration to a path on
the daemon host with `session.bind_local_storage_location(project_id, location_id, path)`
before importing.

Use `session.rename_storage_location(project_id, location_id, name="Field files")`
to change the display name or `session.delete_storage_location(project_id, location_id)`
to remove an unused declaration. Holder rejects deletion while an asset has a
stored copy at that location.

Use `session.download_asset(resource_id, asset_id, output)` to copy verified
attachment bytes to an open binary file. To save directly to a path, use
`session.download_asset_to(resource_id, asset_id, path)`. It replaces the file
only after a successful download and returns its `Path`. Both methods accept
`placement_id` to select a specific stored copy and work offline with local
attachments, including those restored from a recovery bundle.

Use `cards.list_card_milestones(project_id, card_id)` to read a card's
milestones. To add one, pass an ordered list of dates to
`cards.add_card_milestone(project_id, card_id, {"dates": [{"role": "due",
"date": "2026-11-30"}]})`. Each entry takes a calendar `date` or an RFC 3339
`datetime`. Use `update_card_milestone` to change fields and
`remove_card_milestone` to remove one by ID. On update, omit fields to keep them,
use `None` to clear the kind or description, or pass `dates=[]` to clear dates.

To find milestones across a project, call
`session.list_milestones_by_day(project_id, first_day, last_day)` for calendar
dates or `session.list_milestones_by_instant(project_id, first, last)` for Unix
timestamps in seconds. Both ranges are inclusive. Pass `role="due"` to match
only dates with that role. Each matching milestone appears once.

Use `session.get_calendar(project_id, first_day, last_day,
time_zone="Europe/London")` to read milestones, newly created cards, and
updated cards in a window. Calendar dates stay on their labelled day. Holder
uses the selected time zone to decide which timestamps fall inside the window.
