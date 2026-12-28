# Work in a private workspace

## Create cards offline

Choose a directory for your script's data. This example creates a project and
prints the title of its first card. See [offline support](backends.md#check-offline-support)
if your installation cannot open a private workspace.

```python
from holder import open_workspace

with open_workspace("research-workspace") as workspace:
    project = workspace.projects.create(name="Research")
    card = project.cards.create(title="Field notes", content="First observation")
    card.tags.add("research")
    print(card.title)
```

Open the same directory later to pick up your work. Use the
[project and card examples](scripting.md) for operations such as searching
cards, editing tags, and attaching files. Private workspace project files
are stored without encryption. To import a file, first create a storage
location with `project.storage_locations.create(name="Files", provider="local_directory")`.

## Make an editable copy of a project's cards

Copy a consistent snapshot of the live project into a new project in a separate
private workspace:

```python
from holder import Holder, open_workspace

with Holder() as session, open_workspace("private-research-workspace") as workspace:
    original = session.projects.get(name="Research")
    copy = session.copy_project_to(original, workspace, name="Research copy")
    for card in copy.cards:
        print(card.title)
```

`copy_project_to()` returns the new project in the workspace. Pass a project
from the same Holder session or a project ID to look up in that session.

The copy includes live cards, hierarchy, milestones, links, people and claims.
People with no cards are included. Links, names, corrections and evidence
refer to the new IDs in the copy. If two claims cite one resource, the copy
declares that resource once. If a source was deleted, its citations share a
fresh ID in the copy and the source stays unavailable. Asset bytes stay in
their original storage locations. The new project is stored without encryption.

Allow room for a temporary copy where Holder and the script run. Temporary
files contain readable cards, names and claims, including those from encrypted projects.
If a large copy times out, set a larger `timeout` on `Holder()`.

To take local copies of the attachments too, use
`session.download_recovery_bundle(project_id, "project.zip")` and
`workspace.restore_recovery_bundle("project.zip", name="Research copy")`,
which returns the new project.
The ZIP contains readable cards, people, claims and attachments, including
files cited only by claims. Treat it
as you would any unencrypted copy of the project.

## Clone and reopen a private Git workspace

Use `clone_workspace()` to work with the committed data of a plain Holder
project from a Git remote. You can specify a branch, tag, or commit. Save
`work.path` to reopen the workspace later.

```python
from holder import clone_workspace, reopen_workspace

with clone_workspace(
    "ssh://git@example.org/research.git",
    ref="main",
) as work:
    path = work.path
    project = work.session.projects.get(work.project_id)
    project.cards.create(title="Local notes", content="Review the evidence.")

with reopen_workspace(path) as work:
    records = work.session.export_project_records(work.project_id)
```

Use `create_managed_workspace("Research")` to start with an empty project.
Both functions choose a new folder in your user data directory. Pass
`workspace=path` to choose the exact folder, or set `HOLDER_WORKSPACES` to
choose where automatically named folders go. Creating or cloning a managed
workspace requires Git.
Cloning uses a detached checkout and keeps the project's existing IDs.
Closing the context keeps local edits, and reopening uses the local checkout.
Use an HTTPS or SSH URL for the remote.

### Publish committed work

Preview the destination and pin the commit you reviewed when you publish.

```python
from holder import reopen_workspace

with reopen_workspace(path) as work:
    preview = work.preview_push(branch="analysis/review")
    print(preview)
    published = work.push(branch=preview.branch, expected_revision=preview.revision)
```

For a cloned workspace the destination defaults to the clone source. Supply
`remote_url=` to choose another destination, or to publish a workspace you
created locally. The first push creates a new branch. Subsequent pushes to
that destination and branch must fast-forward. Holder refuses the advertised
default branch and publishes only the selected commit. Local files and edits
stay in the workspace. If the connection drops during a push, retry the same
destination, branch, and revision to record a push the remote already accepted.

### Discard a managed workspace

Use `work.preview_discard()` to see the exact directory, whether any commits
lack a recorded publication, and whether the checkout has uncommitted or
untracked changes. To permanently remove that directory, call
`work.discard(confirm=True)`. Both work with an active or closed handle.
Discard closes the private session and deletes its local project, database,
and artifacts. Remote branches and assets stored outside the workspace stay
where they are. Publication records describe pushes that succeeded at the time.
