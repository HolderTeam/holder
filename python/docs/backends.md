# Advanced session setup

## Choose where a script works

Holder for Python has two backends. A session opened with `Holder()` works
with the Holder application over HTTP. A private workspace opened with
`open_workspace(path)` runs Holder inside the Python process and stores its
data in the directory you specify.

To use a local Holder installation when available and fall back to your own
workspace when Holder is absent, open a session like this.

```python
from holder import open_session

with open_session(fallback_workspace="research-workspace") as session:
    for project in session.projects:
        for card in project.cards:
            print(card.title)
```

The choice is made when the session opens. A failed startup, sign-in, or
request raises an error. To work offline every time, use
[`open_workspace()`](workspaces.md). Use the
[projects and cards reference](projects-and-cards.md) for the operations you
can call with a project or card ID.

Project and card collections, edits, search, tags, links, milestones,
history, and attachments are available in a private workspace. Live change
feeds, live Git sync, and intelligence require a running Holder installation.

## Connect to Holder on another computer

Set `HOLDER_TOKEN` to the access token for that installation and replace the URL.

```python
import os

from holder import Holder

with Holder(url="https://holder.example.org", token=os.environ["HOLDER_TOKEN"]) as holder:
    for project in holder.projects:
        print(project.name)
```

Connection and API failures raise exceptions from `holder.exceptions`.
For direct endpoint access, see the [low-level client](low-level-client.md).

## Check offline support

On supported platforms, pip installs a wheel with private workspace support.
These include x86-64 Linux with glibc 2.39 or newer, ARM64 macOS 15 or newer,
and x86-64 Windows. Offline support is available in these wheels for CPython
3.11 through 3.15. Other platforms can use the HTTP backend.

Use a private directory for offline work. Access your existing Holder app
data through the running application.

## Developer references

- [Direct HTTP endpoint access](low-level-client.md)
- [Build and test the library](development.md)
- [Publish Python packages](publishing.md)
