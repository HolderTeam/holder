# Holder for Python

Use Python to find, edit, and export your Holder cards.

## Get started

Install [Holder](https://www.holder.team/) and Python 3.12 or newer. In a
terminal, install the library.

```sh
python3 -m pip install holder-python
```

Save this as `list_cards.py` and run `python3 list_cards.py` to print your
projects and card titles.

```python
from holder import Holder

with Holder() as holder:
    for project in holder.projects:
        print(project.name)
        for card in project.cards:
            print(f"  {card.title}")
```

## Create and edit cards

This script creates a new project named Research and adds two cards. You can
see both cards in Holder.

```python
from holder import Holder

with Holder() as holder:
    project = holder.projects.create(name="Research")
    card = project.cards.create(title="An idea", content="My notes")
    child = card.children.create(title="Next step")
    child.update(content="Try it out")
    card.tags.add("research")
```

## Find cards

This script searches projects whose names contain `Research`.

```python
from holder import Holder

with Holder() as holder:
    for project in holder.projects.filter(name="Research"):
        for match in project.cards.search("notes"):
            print(match.title, match.snippet)
```

## Guides

- [Script your projects and cards](docs/scripting.md) to edit tags, link cards, manage attachments, and browse history.
- [Export and analyse your cards](docs/analysis.md) with JSON, pandas, or NetworkX.
- [Work in a private workspace](docs/workspaces.md) to script offline or make an editable copy.
- [Advanced session setup](docs/backends.md)
