# Holder for Python

**Your knowledge belongs to you. Now you can program it.**

[Holder](https://holder.team/) is an open-source, local-first knowledge system.
You organise ideas, research and information as cards that are connected to
each other. Your cards stay on your own devices, in formats and repositories
that you control.

Holder for Python brings that knowledge into Python. You can automate your own
knowledge base, build your own tools, explore the connections between ideas,
or use your cards as the starting point for data science and AI experiments.

You can work with the Holder app while it runs, so that changes from your
scripts appear in the app straight away. You can also work in a separate
workspace from scripts, notebooks and servers, with no app needed.

## Install

Holder for Python needs Python 3.12 or newer.

```sh
python3 -m pip install holder-python
```

To work with the Holder app, [install Holder](https://holder.team/) as well.
To work without the app, see [Work without the app](#work-without-the-app).

## Your first script

Save this as `list_cards.py` and run `python3 list_cards.py`. It prints each of
your projects and the titles of their cards.

```python
from holder import Holder

with Holder() as holder:
    for project in holder.projects:
        print(project.name)
        for card in project.cards:
            print(f"  {card.title}")
```

## Choose a language for PDF translation

```python
from holder import Holder

with Holder() as holder:
    settings = holder.get_primary_translation_language()
    if "fr" in settings["supported_languages"]:
        holder.set_primary_translation_language("fr")
```

This saves the daemon's target for automatic PDF translation. The setting also appears
in the desktop Languages panel. Pass `seed_if_unset=True` to save a default only when
the daemon has no saved choice.

## Create knowledge

Projects contain cards. Cards hold text, can contain other cards, and can have
tags.

```python
from holder import Holder

with Holder() as holder:
    project = holder.projects.create(name="Research")

    card = project.cards.create(
        title="An interesting question",
        content="How do we turn information into knowledge?",
    )
    card.children.create(title="Further reading")
    card.children.create(title="Experiments")
    card.tags.add("epistemology")
```

Open Holder and the new Research project is already there, with its three cards.

## Find knowledge

```python
from holder import Holder

with Holder() as holder:
    for project in holder.projects.filter(name="Research"):
        for match in project.cards.search("knowledge"):
            print(match.title, match.snippet)
```

## What can you do with Holder?

### Automate your knowledge

Import information from other applications, organise large collections of
cards, and stop doing repetitive tasks by hand. Changes made in Python appear
in the Holder app. See [Script your projects and cards](https://github.com/HolderTeam/holder/blob/main/python/docs/scripting.md).

### Explore your data

Load a project into pandas tables, or turn its links into a NetworkX graph.
Look for patterns in your research, or prepare structured datasets from your
projects. See [Export and analyse your cards](https://github.com/HolderTeam/holder/blob/main/python/docs/analysis.md).

```python
from holder import Holder, to_dataframes, to_networkx

with Holder() as holder:
    project = holder.projects.get(name="Research")
    records = holder.export_project_records(project.id, include_content=True)

tables = to_dataframes(records)    # tables["cards"], tables["links"], …
graph = to_networkx(records)       # cards as nodes, links as edges
```

Install the optional extras with `pip install 'holder-python[pandas,graph]'`.

### Prepare data for AI

Turn your cards, links and tags into structured datasets for language models,
embeddings, classification, clustering and retrieval. Export them to JSON
Lines, pandas or NetworkX and use the tools you already have.

### Build your own applications

Use Holder as a programmable foundation for research tools, personal knowledge
systems and other software that works with structured, connected information.

### Experiment without disturbing your original work

Copy a project into a separate workspace. Transform it, reorganise it and
analyse it there, then keep the results or throw them away. The original
project is not changed.

## Work without the app

Holder for Python normally talks to the Holder app while it runs. Sometimes
you may want to use Holder projects and cards without the whole app being
installed: on a server or in a CI job, for example. For this, Holder for Python
can keep your projects in a folder of their own, called a private workspace.

```python
from holder import open_workspace

with open_workspace("research-workspace") as workspace:
    project = workspace.projects.create(name="Research")
    project.cards.create(title="Field notes", content="First observation")
```

To experiment on a copy of a project from the app, copy it into a workspace:

```python
from holder import Holder, open_workspace

with Holder() as holder, open_workspace("scratch") as workspace:
    original = holder.projects.get(name="Research")
    copy = holder.copy_project_to(original, workspace, name="Research copy")
    for card in copy.cards:
        print(card.title)
```

You can also clone a Holder project from a Git remote into a workspace. See
[Work in a private workspace](https://github.com/HolderTeam/holder/blob/main/python/docs/workspaces.md).

Private workspaces work on x86-64 Linux (glibc 2.39 or newer), ARM64 macOS 15
or newer, and x86-64 Windows, with CPython 3.12 to 3.15. On other platforms,
use Holder for Python with the Holder app.

## Capabilities

| Capability | What you can do |
|---|---|
| Projects | Keep separate collections of knowledge. |
| Cards | Create, edit, move and search cards, and arrange them in a hierarchy. |
| Links | Connect cards to each other, within and across projects. |
| Tags | Categorise cards and find related ones. |
| Milestones | Give cards dates and deadlines, and search across them. |
| Resources | Attach files to cards and import them into projects. |
| History | Browse earlier versions of a card and restore them. |
| Trash | Restore cards you deleted, or delete them for good. |
| Git sync | Sync Git-backed projects and check their remotes. |
| Change events | Watch a project and react when it changes. |
| Analysis | Export to JSON Lines, pandas or NetworkX. |
| Workspaces | Work without the app, on new projects or copies of existing ones. |

## Documentation

- [Script your projects and cards](https://github.com/HolderTeam/holder/blob/main/python/docs/scripting.md)
- [Export and analyse your cards](https://github.com/HolderTeam/holder/blob/main/python/docs/analysis.md)
- [Work in a private workspace](https://github.com/HolderTeam/holder/blob/main/python/docs/workspaces.md)
- [Advanced session setup](https://github.com/HolderTeam/holder/blob/main/python/docs/backends.md)

## About Holder

Holder runs on Windows, macOS and Linux. Python scripts, the desktop app and
the command line all work with the same local knowledge. Find out more at
[holder.team](https://holder.team/) or in the
[Holder repository](https://github.com/HolderTeam/holder).

## Licence

Holder for Python is licensed under the GNU General Public License v3.0 only.
