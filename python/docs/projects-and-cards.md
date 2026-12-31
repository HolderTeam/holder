# Projects and cards by ID

Use project and card IDs to read or update specific items in a script.
Reads return dictionaries and lists you can keep after closing the session.
To read the current values after an edit, fetch the record again.

## Find and update a project

Open your local Holder installation and list projects by name:

```python
from holder import open_session

with open_session() as session:
    for project in session.list_projects(name="Research", order="name_asc"):
        print(project["project_id"], project["name"])
```

Use `session.get_project(project_id)` to fetch one project by ID.
`updated_after` and `updated_before` are inclusive Unix timestamps in seconds.

Use `session.update_project(project_id, {"name": "Research notes"})` to change
a project's settings. Omitted fields keep their values. Pass `None` for
`git_remote_url` or `git_provider` to clear that setting.

## Find, edit, and move cards

Use `cards = session.card_operations` to work with individual cards by ID.

`list_cards` returns one page at a time. Pass its `next_cursor` with the same
filters to fetch the next page. For updates, omit fields to keep their values
and set `parent_card_id` to `None` to move a card to the root.

Use `cards.get_card_metadata(project_id, card_id)` for the card's title,
parent, and other metadata without reading its body.
`cards.get_card_breadcrumbs(project_id, card_id)` returns the path from the
project through the card's live ancestors to the card itself.

Use `cards.move_card(project_id, card_id, {"intent": "into",
"target_card_id": another_card_id})` to move a card into another one.
For reordering among siblings, use `left`, `right`, `to_start`, or `to_end`.
Omit `parent_card_id` to reorder within the current parent or pass
`None` to reorder among root cards.

## Browse and restore history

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

On project, card and resource history records, read
`row["author"].get("attribution")` for the current project match. Only a
`resolved` match has an `identity_id`. A missing or withdrawn preferred
name leaves `display_name` as `None`. For grouped card edits check
`save.get("attribution")` at each save's author time. See the
[history example](scripting.md#browse-activity-and-recover-a-saved-card-version).

Use `session.list_project_history(project_id)` for commits across the project.
Each activity groups changed paths by object kind and includes historical
titles or details when available. Pass `kind="resource"`, for example, to
find commits that affected resources. Keep the same filter when fetching the
next page with `cursor`.

## Search card titles and bodies

Use `cards.search_cards(project_id, '"café notes"')` to search live card
titles and bodies with an SQLite FTS5 query. Results are ordered by relevance
and include excerpts from the card body. Use `limit` and `offset` to read
additional results.

To look up an exact title, full ID, or eligible ID prefix, use
`cards.resolve_card_reference({"project_id": project_id, "reference": "An idea",
"scope": "live"})`. Use `trashed` to search Trash or `either` to search both.
The result reports a match, two example candidates for an ambiguous reference,
or no match.

## Trash, restore, and permanently delete cards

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

## Manage tags and links

Use `cards.add_card_tag(project_id, card_id, "research")` to add a tag and
`cards.remove_card_tag(project_id, card_id, "research")` to remove it. Neither
changes the card's text. Removing a tag written in the text raises a conflict.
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

## Manage resources and attachments

Use `session.list_resources(project_id)` to list a project's resources,
`session.get_resource(project_id, resource_id)` to follow a resource ID, or
`session.list_card_resources(project_id, card_id)` to read the resources attached
to a live card. Resource records include metadata, asset details, and the
locations where files are stored.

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
location already set up in that project. When connected to Holder, it uses the
preferred location or the only configured location. In a private workspace,
it uses the only local-directory location. Pass `location_id` to choose a
particular location. The source path must be readable on the computer running
Holder when connected to it, or on the computer running the script when
working offline. The method returns the resource and asset IDs and says
whether it reused existing bytes or added a new attachment.

Use `session.list_storage_locations(project_id)` to find existing locations and
`session.get_storage_location(project_id, location_id)` to check one by ID.
In a fresh workspace, create one with
`session.create_local_storage_location(project_id, name="Local files")` and
import the file. A private workspace can use the location immediately and
stores files inside the workspace. When connected to Holder, use
`session.bind_local_storage_location(project_id, location_id, path)` to set
the folder on the computer running Holder before importing. The `bound` field
reports whether a folder has been set for that installation.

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

## Track milestones and calendar dates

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

### Record a meeting and two promises

Given a `card` for the meeting notes and two identity IDs in its project,
record who attended, who owes the draft and who owes the review.

```python
from datetime import date
from holder import MilestoneDate, MilestonePerson

def record_meeting(card, alice_id, bob_id):
    card.milestones.create(
        kind="meeting",
        description="Discuss the paper",
        dates=[MilestoneDate("occurred", date(2026, 6, 1))],
        people=[MilestonePerson(p, "participant") for p in (alice_id, bob_id)],
    )
    draft = card.milestones.create(
        description="Send the draft",
        people=[MilestonePerson(bob_id, "responsible"),
                MilestonePerson(alice_id, "promised_to")],
    )
    card.milestones.create(
        description="Return comments",
        people=[MilestonePerson(alice_id, "responsible"),
                MilestonePerson(bob_id, "promised_to")],
    )
    draft.update(dates=[MilestoneDate("due", date(2026, 6, 3))])
```

The draft now has a due date. The review remains undated. Both retain
their original roles. To find what Bob still owes Alice across all live cards
in the project, query both roles on the same milestone. Switch Bob's role to
`promised_to` to find the undated review he is waiting for.

```python
from datetime import UTC, date, datetime

for milestone in project.milestones.for_person(
    bob_id, role="responsible", counterpart_id=alice_id, outcome="outstanding"
):
    print(milestone.description, milestone.card_id, milestone.id)


def last_meeting(end):
    meetings = project.milestones.for_person(
        bob_id, role="participant", counterpart_id=alice_id,
        kind="meeting", date_role="occurred", end=end,
    )
    return next(iter(meetings), None)

last_by_day = last_meeting(date.today())
last_by_time = last_meeting(datetime.now(UTC).replace(microsecond=0))
```

A search by day leaves out meetings recorded with a time, and a search by time
leaves out those with only a day. Compare the two results to find the last
meeting of all.

Both daemon and embedded workspaces fetch pages as you iterate. The results
include undated promises unless you supply `date_role`, `start` or `end`.
Bounds are inclusive and accept calendar days or aware datetimes in separate
queries. With bounds the latest matching date comes first. Without bounds
the newest creation comes first. Use `milestone.card` to read the source.

After Bob sends the draft, use
`draft.update(outcome="completed")`. Alice's review stays open. You can also
record `"cancelled"` or `"skipped"`, or reopen the draft with
`draft.update(outcome="outstanding")`. These edits keep the dates and people.
Rescheduling leaves the outcome alone. A `resolved` date by itself leaves a
milestone open.

The dictionary API takes `{"resolution": {"outcome": "completed"}}`.
Omit `resolution` on creation for an outstanding milestone or on update to
keep the current outcome.

Use `milestone.update(people=[...])` to replace the roles or
`milestone.update(people=[])` to clear them. The dictionary API accepts
the same pairs as `{"identity_id": alice_id, "role": "responsible"}`.


### Before seeing Alice

Given the two people above, Bob can check what to follow up with Alice.
Use aware datetimes with whole seconds. Both a daemon project and a private
embedded copy support the same read.

```python
from datetime import UTC, datetime, timedelta

now = datetime.now(UTC).replace(microsecond=0)
report = project.briefing(
    alice_id,
    viewer_id=bob_id,
    since=(now - timedelta(days=30)).astimezone(),
    as_of=now.astimezone(),
    until=(now + timedelta(days=7)).astimezone(),
)
for item in report.promised_to:
    print("I owe Alice", item.description, item.card_id, item.milestone_id)
for item in report.responsible:
    print("Waiting for Alice", item.description, item.card_id, item.milestone_id)
for item in report.recent_cards:
    print(item.role, item.title, item.card_id)
for item in report.recent_resources:
    print(item.role, item.label, item.resource_id, item.claim_id)
if report.more:
    print("More results available in", ", ".join(report.more))
```

The role is always Alice's. Omit `viewer_id` to see her work with anyone.
The time window filters recent sources and meetings. Open work remains
visible even if it is overdue or has no date. Check `recorded_days` and
`recorded_instants` for past occurrences. A planned start before `as_of`
with no recorded occurrence appears in `unconfirmed_days` or
`unconfirmed_instants` while the meeting is outstanding. Attendance is
unknown. Check `upcoming_days` and `upcoming_instants` for plans starting
at or after `as_of`, including all-day plans for that day. Each list has its own
`limit` of 1–20 items, default 5. Use `project.cards.get(item.card_id)` or
`project.resources.get(item.resource_id)` to open the evidence.
