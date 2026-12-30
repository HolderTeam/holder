# Export and analyse your cards

## Export a project

Use a project ID to export cards, links, tags, and milestones. To find an ID,
print `project.id` while listing projects in the [quickstart](../README.md#get-started).

```python
from holder import Holder

with Holder() as session:
    records = session.export_project_records("your-project-id", include_content=True)

for card in records["cards"]:
    print(card["title"])
```

The result includes the project record, live cards, outgoing links, tag
memberships, and card milestones. Links can point to other projects. Card
bodies are omitted by default. Records are ordinary Python dictionaries and
lists that you can use after closing the session. Edits during export can
affect the results. To write cards a page at a time,
[save them as JSON Lines](#save-cards-as-json-lines).

Pass `include_resources=True` to include the project's resource records,
including metadata and attachment details, so resource links can be joined
to their targets by ID. Attachment bytes stay in storage.

Use `iter_project_records(session)` to export every project visible in a
session, one project at a time. Pass `project_ids=[first_id, second_id]` to
select particular projects in that order.

## Use pandas or NetworkX

Install pandas and NetworkX with `pip install 'holder-python[pandas,graph]'`.

```python
from holder import Holder, to_dataframes, to_networkx

with Holder() as session:
    records = session.export_project_records("your-project-id")

tables = to_dataframes(records)
print(tables["cards"][["title", "updated_at"]])
graph = to_networkx(records)
print(graph.number_of_nodes(), graph.number_of_edges())
```

The pandas adapter returns tables named `projects`, `cards`, `links`,
`tag_memberships`, and `milestones`. Timestamps are UTC. Request
`include_content=True` on the export if you need bodies in the cards table
and graph nodes. The milestones table keeps `dates` and `people` as separate
lists of records. Exports made with `include_resources=True` also produce a
`resources` table, with nested metadata and asset records in their own columns.

The directed multigraph contains live cards and their explicit card links.
Nodes use `(project_id, card_id)` keys. Links to cards outside the export get
placeholder nodes with `exported=False`. Edges retain the link kind and use it
as their key. Pass `include_resources=True` to `to_networkx()` to include
resource nodes and card-to-resource links, including attachments. Resource
nodes use `("resource", project_id, resource_id)` keys. Export with
`include_resources=True` to populate those nodes with resource metadata.

Both adapters also take an iterable of project exports. Run this inside an
open session to build one graph for all of its projects:

```python
from holder import Holder, iter_project_records, to_networkx

with Holder() as session:
    graph = to_networkx(iter_project_records(session))
```

## Save cards as JSON Lines

`iter_card_records()` reads one project's live cards through the active session
and yields detached dictionaries. Use `session.list_projects()` to find the
project ID. Pass `include_content=True` to include card bodies.

```python
import json

from holder import Holder, iter_card_records

project_id = "your-project-id"
with Holder() as session:
    records = iter_card_records(session.card_operations, project_id, include_content=True)
    with open("cards.jsonl", "w", encoding="utf-8") as output:
        for record in records:
            output.write(json.dumps(record, ensure_ascii=False) + "\n")
```

Use `list(records)` inside the session if you want the dictionaries directly
in a notebook. Each page reads the project's current state, so changes made
during export can appear in the result. The export contains card listing
records and optional Markdown bodies. For an encrypted project, including
bodies writes their decrypted text to the output file.

Both `iter_card_records()` and `iter_card_batches()` accept `tag`, `parent`,
and `order`. Pass `parent="roots"` for root cards or a card ID for its direct
children. Order by card ID (`card_id_asc`, the default), most recently updated
(`updated_desc`), or sibling position (`sort_key_asc`).

```python
from holder import iter_card_batches, open_workspace

project_id = "your-project-id"
with open_workspace("research-workspace") as session:
    for batch in iter_card_batches(
        session.card_operations, project_id, batch_size=256,
        tag="research", parent="roots", order="updated_desc",
    ):
        print([card["title"] for card in batch])
```

`iter_card_batches()` yields a list at a time, and only the last list may be
shorter than `batch_size`.
