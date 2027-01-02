# holderctl

The command line client for the Holder daemon. `holderctl` talks to a running `holderd` over its HTTP API,
and `holderctl ensure` makes sure a compatible daemon is running (see
[`daemon/docs/ensure.md`](../daemon/docs/ensure.md)); client applications call that rather than starting a
daemon themselves.

It is also the reference client. Commands for working with Holder use only the documented HTTP contract
([`api/openapi.yaml`](../api/openapi.yaml) and [`api/docs/CLIENTS.md`](../api/docs/CLIENTS.md)), so its
source shows how any client can do the same. Only the lifecycle and admin commands (`ensure`, `start`,
`restart`, `database`) manage the daemon directly.

## Project IDs

New projects and their cards use UUIDv7 by default. Use `holderctl project new "My project" --id-scheme uuid4`
to generate IDs with no embedded timestamp. Existing projects keep their recorded scheme.

## MCP and assistant lookups

With Holder running, use `holder-mcp` as your MCP client's stdio command.
Default access is local and read-only. Use `holderctl projects` to find IDs.

When you explicitly choose a cloud provider, `--project` lets it request
relevant card contents, names, meetings, promises, milestones, attachment
names and the dates and types of card changes from that project. Lookups
are read-only and may use additional requests. For example, with a
connected ChatGPT plan, run

```sh
holderctl ai run --provider chadjeopardy --auth plan --project <id> "Which cards mention the launch date?"
```

Replace `<id>` with the project ID. Omit `--project` for a standalone prompt.
Lookup progress goes to stderr and the answer to stdout. Use `--json` for
all events on stdout. See [local MCP and project privacy](../daemon/docs/mcp.md)
for dedicated grants and the setting that blocks cloud AI for a project.

## AI providers

```sh
holderctl ai provider login chadjeopardy  # use a ChatGPT plan; signs in with the browser
holderctl ai provider set-key <provider>  # use an API key instead, or as well
holderctl ai provider status <provider>   # which of them is ready
holderctl ai provider remove-key <provider>
holderctl ai provider logout chadjeopardy
```

`set-key` asks for the key without showing it, or reads it from standard input, for example from a password
manager. A run uses the plan or the key, whichever `ai run --auth plan|api_key` names, and never falls back
to the other. The sign-in and keys belong to the daemon, so the desktop app has the same ones. If the plan's
sign-in can't be read, `status` says why and still shows the key; with `--json` the reason is in `plan.error`.

## Card hierarchy

```sh
holderctl move <card> --into <card>    # append as a child
holderctl move <card> --before <card>  # or --after <card>
holderctl move <card> --top-level      # append at the project's top level
holderctl trash <card>                 # its children move up a level
holderctl trash <card> --subtree       # its live descendants go to Trash too
holderctl repair --dry-run             # list cards hidden under missing or trashed parents
holderctl repair                       # make them reachable again
```

Cards are named by ID, an unambiguous ID prefix or an exact title. Placement, trash and repair rules live in
Holder Core; holderctl sends the request and reports the result.

## Before meeting someone

Search the current project by name, alias or words you remember from a linked card.

```sh
holderctl briefing --find "digitised manuscripts"
holderctl briefing --person ALICE_ID
holderctl briefing --person ALICE_ID --as-me
```

If two people are called Alice, check the excerpts and roles before replacing
`ALICE_ID` with the matching ID. Open a source with `holderctl card CARD_ID`.
A meeting with a past start and no recorded occurrence appears as unconfirmed.

By default, meetings and promises can involve anyone in the project, and each
one says who else is in it. Add `--as-me` to see meetings with you, what you owe
Alice and what she owes you. This requires an available person chosen with
`holderctl me choose`. Both views show Alice's recent cards and correspondence
with their source IDs.

The default window covers the previous 30 days and the next seven days.
Open promises stay visible regardless of date. To set your own window,
supply all three times with seconds and a time zone.

```sh
holderctl briefing --person ALICE_ID --since 2026-05-01T00:00:00+01:00 \
  --as-of 2026-06-01T09:00:00+01:00 --until 2026-06-08T09:00:00+01:00 --json
```

Search returns 20 people by default. Use `--limit` (1–100) and repeat the
search with `--cursor TOKEN` for another page. A briefing returns up to five
items per section by default. Increase `--limit` to at most 20 if a section
has more. Both commands are read-only. Use `--json` for the daemon response,
including `data.next_cursor` for searches or `data.more` for briefings.
See [how Holder chooses the evidence](../core/docs/identities.md#before-i-see-alice).

## Who contributed to this project?

```sh
holderctl contributors
holderctl contributors --all --json
holderctl history --person PERSON_ID
```

The first command looks at up to 200 commits in the current checkout, including
merges. It shows each recognised person, how many commits they made, the range
of author dates, and an example commit for each recorded name and address.
From the project's Git checkout, run `git show --stat COMMIT_ID` with
an example ID to see what changed. A single person can have several addresses.
Unidentified authors, disputed matches and anonymous saves appear separately.
The directory works offline and says nothing about who currently has access.

Use `--limit N` (1–200) to read a smaller page, or `--cursor TOKEN` to
continue. Counts and dates on a single page only describe that page.
`--all` walks the history from the first page and combines the
totals. Restart the listing if a new save or sync changes the project during
the walk.

Use the Identity ID beside a name as `PERSON_ID` to inspect that person's
commits. This filters each page of project history, so follow
the History cursor even if a page has no matches. Add `--kind card` for
changes to cards or `--json` for the full details. The filter needs a daemon
that supplies attribution.

### Check a contributor's project access

```sh
holderctl contributors access
holderctl contributors access --person PERSON_ID
holderctl contributors access --offline --json
```

This reads the whole local history and the project's Git author and account
claims. It also checks GitHub unless you use `--offline`. The report names
the repository and when it was checked. Use `holderctl history --person PERSON_ID`
to open the changes and `holderctl contributors claim CLAIM` to inspect a
Git author association, including its dates and supporting evidence.

For example, Bob may have saved work under two addresses and since left
the project. His commits and the evidence for both addresses remain
available offline. Carol can be a member with zero attributed commits.

Only a unique, currently applicable project account claim can connect a
GitHub entry to a person. The claim has property `account` and an account
value such as this one for GitHub account 42.

```json
{"kind":"account","service":"github","host":"github.com","identifier_type":"id","identifier":"42"}
```

See [how to record the shared account claim](../core/docs/identities.md#checking-access-alongside-git-credit).
The ID belongs to that service on that host. A login, email address,
remote URL or private Home mapping cannot supply the link. A login-only
claim remains visible as evidence. Entries without a unique ID match
appear separately in the full report. A person's Git author claims are
independent of their account claims.

GitHub can report direct members, their push permission when available,
pending or expired invitations, and current deploy keys labelled for Holder
devices. A key shows approval. The time of the last sync remains unknown.
An invitee may still be waiting to join. Access through an organization may be missing.
An absent entry does not establish that someone has left. Offline, unsupported
and denied checks leave current access unknown. No previous result is reused.

In JSON, `data.accounts_as_of` gives the time used to evaluate local claims.
`data.access` gives the status and source of the host check, with
`checked_at` in Unix seconds on success. Each person's `access` contains
only linked observations. An empty list alone says nothing about permission.
Use [the GitHub sharing commands](#sharing-over-github) to change
access. Authorship claims grant no permissions and verify no signatures.

### Review another contributor

Start with the full example commit IDs from `holderctl contributors --all`.
Each ID selects the **exact Git name and address** on that commit. Reviewing
one example finds all commits by that pair, even after the address changed
hands. Use `claim` to open an assertion by its claim ID, including a
withdrawn one.

```sh
holderctl contributors review COMMIT
holderctl contributors review COMMIT --json
holderctl contributors link FIRST_COMMIT SECOND_COMMIT
holderctl contributors claim CLAIM
```

For example, select Bob's old GitHub address and his later work address
together. Pick Bob by number and check his project ID, especially if two
people share a name. Enter `new` to create a person using the first recorded
name. The preview shows the proposed name, shared links and matching saves.
Return cancels the entire change. Confirmation saves everything in one Git
commit. Anonymous or incomplete authors cannot be linked.

For a shared editorial address, use the same example commit for both
periods. Here Carol takes over at midnight UTC on 1 May.

```sh
holderctl contributors link COMMIT --person BOB_ID --until 2026-05-01T00:00:00Z
holderctl contributors link COMMIT --person CAROL_ID --from 2026-05-01T00:00:00Z
holderctl contributors correct CLAIM --person CAROL_ID
holderctl contributors withdraw CLAIM
```

Times can also be Unix seconds. A start is inclusive and an end is
exclusive. Without dates, a new link covers all time. Corrections keep
the original period unless you give new bounds or use `--all-time`.
A correction that specifies only dates keeps the person. An overlap
with another person requires typing `overlap`. Competing claims leave
affected saves ambiguous until the evidence is corrected.

Use `--as-me` to name yourself as reviewer or `--source-card CARD_ID` to
cite evidence on the new links. Earlier evidence stays on the original
claim. The review leaves your private person, future Git credit, sign-in
and previous commits unchanged.

Add `--json` for a **read-only preview**, including on commands that
normally write. Use `--person ID` or `--new` when choosing a person in
JSON mode. Each commit includes its current attribution. An `after`
field shows the proposed result for affected commits. Review again if
the history or evidence changed before confirmation.

## Your name in History

Run `holderctl current` to check the project first. Use `holderctl use PROJECT` to switch projects.

```sh
holderctl me             # show the person you've chosen here
holderctl me choose      # choose a person by number, or enter new
holderctl me link        # review Git authors and confirm one exact name and address
holderctl history        # see how earlier commits are credited
holderctl history CARD   # see who saved a particular card
```

Choosing an existing person is private. Holder remembers the ID in Home, or on
this device until Home is ready. Two people can have the same name. Check the
IDs before choosing, type `more` to see another page, or press Return to
cancel. Creating a new person shares their record and name with the project.
Use `holderctl me --json` to check the saved ID and whether that person is
available. A saved person can still be syncing.

**Linking is a separate, shared action.** Check the example commit ID and
the exact Git name and email before typing `yes`. The claim identifies you
as the person confirming it. It applies to past and future commits in this
project. Repeat for each of your addresses. Holder's fallback cannot be
claimed. If someone else used the same pair, use the [dated Git author
claims](../core/docs/identities.md#who-wrote-a-git-commit) instead.

History shows the preferred name alongside the Git name when they differ.
`[ambiguous]` means several records match. `[mixed]` means the saves in a
single group have different answers. Use `holderctl history CARD --json`
to check each save. Git commits and author settings are unchanged.

- `holderctl me unlink` withdraws a shared, undated link you made for yourself.
  The original claim remains in the project history.
- `holderctl me clear` forgets your private choice. Shared claims stay in place.
  Use `holderctl me choose` again to correct your choice.

### Credit for future saves

Run `holderctl me author` to see the next Git name and address in the
current project and why Holder picked them. Add `--json` for the exact
fields. **Anyone with Git history can read them, even in an encrypted
project.** Saving never waits for setup.

```sh
holderctl me author
holderctl me author choose
holderctl me author link
```

For example, enter `pseudonym` and check the proposed random address
before typing `yes`. It stays the same in this local repository. Other
projects generate their own addresses. Enter `anonymous` to use the
shared `Holder <holder@localhost>` instead. That address cannot be claimed.

You can also enter `custom` for a fixed pair, `git` for your configured
pair, or `github` for your login and no-reply address. GitHub's address
can still identify you. With `git` or `github`, if the pair changes or
becomes unavailable, Holder saves anonymously. The default `automatic`
choice follows account, remote and Git settings and may expose a different
address if they change.

The choice applies to everyone using this checkout. It leaves your normal
Git settings, your chosen person and earlier commits alone.

Your encrypted Home remembers the choice for this project. For example,
choose `anonymous` on your laptop and sync Home before setting up your
phone. When the phone opens the project through Home, its first save uses
`Holder <holder@localhost>`. A pseudonym keeps its exact address. Existing
checkouts with a choice keep it. Run `holderctl me author` on each device
to check what will be visible.

A new project restored from backup before Home arrives uses anonymous
credit until Home supplies a choice or you choose one here. An ordinary
Git clone without your Home starts in automatic mode.

`holderctl me author link` asks separately before sharing a claim for your
previewed pair, including past and future commits. First choose a person
with `holderctl me choose`. If a checkout lacks your private choice, you
can also enter `reuse` in `holderctl me author choose` to pick a published
pseudonym you recognise as yours.

## Sharing over GitHub

Manage who can work on a project whose Git remote is on GitHub:

```sh
holderctl github login                 # type the code it shows on github.com, on any device
holderctl github setup                 # give a project a private repository on your account
holderctl github invite <username>
holderctl github people                # who can work on it, and who is invited
holderctl github remove <username>     # their access, not what they already have
holderctl github join --file <file>    # accept the invitation to a project shared with you
```

A project on GitHub syncs as whoever is signed in, or with an SSH key. Other Git hosts need none of this.

## Primary language for PDF translation

```sh
holderctl translation primary-language
holderctl translation primary-language fr
```

The first command prints the daemon's current target and the supported language tags.
The second saves French as the target for automatic PDF translation. Add `--json` to either
command for machine-readable output.
Use `holderctl translation primary-language fr --if-unset` to seed a new daemon while
preserving any saved choice.

## Layout

- `src/holderctl.cpp` - the entry point and command dispatch.
- `src/commands/` - one file per group of commands (`card`, `project`, `sync`, `ensure`, ...).

## Building

`holderctl` is built together with the daemon, by the CMake project in [`daemon/`](../daemon/), because it
links the same Holder Core library and shares its version:

```sh
cd daemon
./make.sh build Debug     # builds holderd and holderctl into daemon/build
```

The command tests live with the daemon's tests in `daemon/tests/` (`HolderCtl*_test.cpp`,
`MilestoneDateTime_test.cpp`), because they compile these sources and run against a real `holderd`.

## Shared code

The few platform files that `holderd` and `holderctl` both need are in [`common/`](../common/).
