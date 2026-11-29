# From Holder Kit to `holder`

Use `holder-python` (`import holder`) to work with Holder or in a private
workspace. See [supported platforms](../../holder/docs/backends.md#check-offline-support) for offline work.

```sh
python -m pip install 'holder-python[pandas,graph]'
```

Use `holder-python` on its own when you only need Python records.

## Open data and choose a project

| In `holderkit` | In `holder` |
| --- | --- |
| `holderkit.open(data_dir)` | `with open_workspace(data_dir) as session` |
| `holderkit.create(name, workspace=path)` | `with create_managed_workspace(name, workspace=path) as work` |
| `holderkit.clone(url, workspace=path, ref=ref)` | `with clone_workspace(url, workspace=path, ref=ref) as work` |
| `holderkit.reopen(path)` | `with reopen_workspace(path) as work` |
| `context.projects.list()` | `session.list_projects()` |

A managed workspace provides `work.session` and `work.project_id`. Use
`work.project` for the project's current record and `work.revision` for its
current Git commit. Supply the destination directory for a new or cloned
workspace, and use that same directory to reopen it. End the context to close
the session and keep the local workspace. For publication, call
`work.preview_push()` and pass the reviewed
revision as `expected_revision` to `work.push()`. Use `work.preview_discard()`
before `work.discard(confirm=True)`. See the examples for
[publishing](../../holder/docs/workspaces.md#publish-committed-work) and
[discarding](../../holder/docs/workspaces.md#discard-a-managed-workspace).

For data in your running Holder installation, use `Holder()` as the session.
[`open_session(fallback_workspace=path)`](../../holder/docs/backends.md#choose-where-a-script-works)
uses your local Holder installation when available and can fall back to a
private workspace.

## Work with cards

Use `session.card_operations` to work with cards by ID. Supply the
project ID and, for a single card, the card ID. Reads return dictionaries you
can keep after the session closes. Fetch the card again for its current state.

| Workflow | Python call |
| --- | --- |
| Read the metadata or body | `cards.get_card_metadata(project_id, card_id)` or `cards.get_card(project_id, card_id)` |
| Create or update a card | `cards.create_card(project_id, fields)` or `cards.update_card(project_id, card_id, changes)` |
| Find children or root cards | `cards.list_cards(project_id, parent=card_id)` or `cards.list_cards(project_id, parent="roots")` |
| Move a card | `cards.move_card(project_id, card_id, move)` |
| Read all tags or tags you can remove | `cards.get_card(project_id, card_id)["tags"]` or `["removable_tags"]` on the same record |
| Edit tags or count tagged cards | `cards.add_card_tag(project_id, card_id, tag)`, `cards.remove_card_tag(project_id, card_id, tag)` or `session.list_project_tags(project_id)` |
| Find cards with a tag | `cards.list_cards(project_id, tag=tag)` |
| Read connections | `cards.list_card_links(project_id, card_id)` and `cards.list_card_backlinks(project_id, card_id)` |
| Add a connection | `cards.add_card_link(project_id, card_id, {"target_type": "card", "target_id": target_id})` |
| Remove a connection | `cards.remove_card_link(project_id, card_id, "card", target_id, kind=kind)` |
| Read milestone dates | `cards.list_card_milestones(project_id, card_id)` or `session.get_calendar(project_id, first_day, last_day)` |
| Write a milestone | `cards.add_card_milestone(project_id, card_id, fields)` or `cards.update_card_milestone(project_id, card_id, milestone_id, changes)` |
| Remove a milestone | `cards.remove_card_milestone(project_id, card_id, milestone_id)` |
| Trash or restore a card | `cards.trash_card(project_id, card_id)` or `cards.restore_card(project_id, card_id)` |
| List or permanently delete trashed cards | `session.list_trash(project_id, type="card")` or `session.delete_trash_item(project_id, card_id, type="card")` |

See [Work with projects and cards](../../holder/docs/projects-and-cards.md) for write
arguments and more examples.

## Export and analyse records

| In `holderkit` | In `holder` |
| --- | --- |
| `project.cards.to_records()` | `list(iter_card_records(session.card_operations, project_id))` |
| `project.cards(batch_size=256, tag="research")` | `iter_card_batches(session.card_operations, project_id, batch_size=256, tag="research")` |
| Project records for links, tag memberships, and milestones | `session.export_project_records(project_id)` |
| `project.to_dataframes()` or `project.to_networkx()` | Pass a project export to `to_dataframes(records)` or `to_networkx(records)` |
| `context.to_dataframes()` or `context.to_networkx()` | Pass `iter_project_records(session)` to either adapter |

Use `include_content=True` when you need bodies. `iter_project_records()`
can take `project_ids=[first_id, second_id]` for a selected set. The pandas
adapter returns `links` and `tag_memberships` tables alongside `projects`,
`cards`, and `milestones`. Graph node keys are `(project_id, card_id)` pairs.
This example uses Git and a native wheel to create and reopen a temporary
workspace. The exported records remain usable after the workspace closes.

```python
from pathlib import Path
from tempfile import TemporaryDirectory

from holder import create_managed_workspace, reopen_workspace, to_dataframes, to_networkx

with TemporaryDirectory() as temporary:
    workspace = Path(temporary) / "research"
    with create_managed_workspace("Research", workspace=workspace) as work:
        cards = work.session.card_operations
        evidence = cards.create_card(
            work.project_id, {"title": "Observation", "content": "A note. #research"}
        )
        report = cards.create_card(work.project_id, {"title": "Report"})
        cards.add_card_link(
            work.project_id,
            report["card_id"],
            {"target_type": "card", "target_id": evidence["card_id"]},
        )

    with reopen_workspace(workspace) as work:
        records = work.session.export_project_records(work.project_id, include_content=True)

tables = to_dataframes(records)
print(tables["cards"][["title", "content"]])
print(tables["tag_memberships"])
print(to_networkx(records).number_of_edges())
```
