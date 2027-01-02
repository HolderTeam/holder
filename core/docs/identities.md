# Project identities and claims

A person can have several names. If Amélie Strauss now goes by A. Smith, add
a `known_as` claim for A. Smith and then select it as the preferred name. Both
spellings still find the same person. If "A. Smith" was a transcription error,
a new claim can cite the mistake with `corrects`. Withdrawing the mistake
removes it from name lookup while keeping it available for citation.

## Files in a checkout

Each file contains one [Identity or Claim](../../contract/interface/identities/models.py).
Keeping each assertion in its own file lets two contributors add evidence about
the same person independently.

| Record | Path relative to the project root |
| --- | --- |
| Identity | `identities/ab/cd/<identity_id>.json` |
| Claim, including a relationship | `claims/ab/cd/<claim_id>.json` |

Use lowercase UUIDs from the project's UUIDv4 or UUIDv7 scheme. The first four
hex digits of the full ID supply the two directory names. A project without
these directories has no people or claims. When indexing, Core ignores ordinary
files without a `.json` extension, including `.DS_Store` and temporary files
left by an interrupted write. It rejects symlinks and misplaced JSON files.

Version 1 uses a UTF-8 JSON object with an integer `version` field alongside
the contract fields. Include every field, writing `null` for absent optional
values. The path identifies the record type. The ID must match the path and
`project_id` must match the enclosing project. For example, a person whose
name is still unknown has this record.

```json
{
  "version": 1,
  "project_id": "018ff31d-01b8-70d2-a7ed-2b4acbd1ed85",
  "identity_id": "abcd0251-d601-49e8-809e-e3ff5a1df101",
  "created_at": 1717171200,
  "preferred_name_claim_id": null
}
```

Claims use the [contract's value and time formats](../../contract/interface/identities/README.md).
The record version is independent of SQLite's schema version. A reader rejects
unknown versions, extra or duplicate fields, malformed values and misplaced
records. Future changes to the shape require a new record version and a reader
for earlier versions.

In a plain project Git stores this JSON. In an `encrypted_git` project the
entire file is a `HolderPriv1` envelope under the project key. Paths and commit
messages contain no names, addresses or assertion text. File counts, IDs and
Git history remain visible. SQLite holds decrypted records locally, like the
card index. Core checks that the project can be unlocked before serving a
cached record.

## The owner's choice

Use [`holderctl me choose`](../../cli/README.md#your-name-in-history) to
select a person in the current project. Review a recorded Git author with
`holderctl me link` or preview your next save with `holderctl me author`.
Sharing an authorship claim requires its own confirmation.

Each project has its own answer to “which person am I?”. The ordinary person
record lives alongside everyone else's. Choosing an existing person leaves
the shared project untouched. The private `my_identity_id` lives in Home's
encrypted `.holder/home/projects/<project_id>.json` beside that project's
other details. An explicit null records a clear. Home has no entry in its
own list, so its choice goes in its encrypted mark, `.holder/home/home.json`.
When Home's people move to another Home, the destination keeps its own choice
or clear. If it has neither, it takes the choice alongside the people.

Before Home is ready, the device secret store keeps the choice under
`org.holder.PendingIdentity` for that project. When the project list settles,
an existing Home choice, including a clear, takes precedence. Otherwise the
device moves its choice into Home. A damaged record prevents replacement.
Another device can receive the ID before it has the person. Check
[`available` before citing them](../../contract/interface/identities/README.md#who-am-i-in-this-project).

## Who will Git credit on the next save?

Every Holder commit, including a merge, uses the same selection as the
owner's preview. It supplies both the author and the committer. Anyone who
receives the Git history can read both fields, even for encrypted projects.
Saving needs no setup, person record, account or network.

| Choice | Fields written by Holder |
| --- | --- |
| Automatic (default) | Use the host account address when available, with Git's configured name if usable or the account name otherwise. Next try Git's own name and email. Finally use the anonymous pair. |
| Anonymous | `Holder <holder@localhost>`, shared by everyone using this fallback. |
| Git | The confirmed pair from Git configuration, while both fields still match. |
| GitHub | The confirmed login and account-specific no-reply address while that account is signed in and origin is on GitHub or absent. |
| Custom | The confirmed name and email, independent of sign-in and Git settings. |
| Pseudonym | `Contributor` with a random UUIDv4 at `holder.invalid`. No person, account, machine or project ID goes into the address. |

With Git or GitHub selected, a changed or unavailable pair gives anonymous
credit until it matches again or the owner makes another choice. This
includes switching accounts or moving a GitHub fetch or push URL to another host.
Automatic follows changes, including a switch from a no-reply address
to Git's configured email. A damaged preference gives anonymous credit.

The local Git config key `holder.saveAuthor` holds one versioned record
with a revision, mode, any pinned pair and the random address if chosen.
Changing mode retains that address for later use. The record is plaintext
on disk and applies to anyone using that checkout. Holder leaves Git's
`user.name`, `user.email` and global configuration alone.

### How Home remembers the choice

Git sync of the shared project never copies this setting. The owner's
encrypted Home keeps a private `save_author` field alongside `my_identity_id`
in the project's record, or in the Home mark for Home itself. The entire
setting is one field so a merge keeps the mode and pinned address together.
An automatic choice carries no account details from the preview.

A new checkout opened through Home starts with this choice. A checkout
with its own choice keeps it. Selecting a new policy here updates Home's
default for future checkouts. The device notes the last local revision
in its own list of seen projects so a later sync cannot put an old default
back. If Home is unavailable, the local choice takes effect immediately.
When the list settles, an earlier local choice can fill an absent default.

When two Homes join, an existing choice in the destination takes precedence.
Otherwise the old Home's choice can apply before Holder copies the cards.
A new checkout restored from a backup uses Home's choice from the first
metadata commit. If the setting is missing or unreadable, it starts
anonymously with no revision, so a later choice from Home can still apply.
An ordinary Git clone without Home or a local setting starts in automatic
mode.

Saving a choice may commit an encrypted record in Home. Earlier commits,
project access and shared author claims stay unchanged. See [the owner
operations](../../contract/interface/identities/README.md#future-git-credit)
and [the CLI](../../cli/README.md#credit-for-future-saves).

## Saves and recovery

`IdentityStore::save` accepts one project's changed records. Allocate their IDs
with `generate_id(project.id_scheme)`. When saving an original claim and its
correction together, list the original first. A new preferred name must identify a live
text claim about that person. Existing creation times and assertions are
immutable except for withdrawal. When the selected claim is withdrawn or
unavailable, keep the ID and use the unnamed-person fallback.

The store holds the project lock, checks the affected files against the local
index and uses the [project mutation journal](card-lifecycle.md#interrupted-writes).
A failed write rolls back the batch. After an interruption the next identity
read, save or project rebuild settles the journal. A landed Git commit wins.
Otherwise Core rolls back the interrupted writes. The journal holds encrypted
record bytes in an encrypted project.

Schema 21 adds `identities` and `claims` with project-scoped primary keys.
The in-place migration creates empty tables. If an older client has already
checked out files from a newer device, Core indexes them on first access.
This lets the upgrade run while encrypted projects are locked. A full database
rebuild reads the files directly, even when the previous database predates
schema 21.

The name index uses Unicode case folding and canonical composition for live
`known_as` text claims. The original spelling stays in the record. Schema 24
indexes an additional spelling for search. Each later word has two byte
offsets because removing an accent or replacing an apostrophe can shorten
the text before that word.

An in-place upgrade from schema 21, 22 or 23 builds this index from existing
name keys, even when a project is locked. It preserves the card types and
prompt offsets introduced in schema 23. Searches still require access to
the project. Withdrawing a claim removes its words. A rebuild recreates
them from the same claims.

Subject and target lookups include the object type and keep each assertion's
ID, even when the endpoints and property are identical.

Project reconstruction indexes the claims first and then the people in the
same transaction as the rest of the project. References to unavailable objects
survive reconstruction. A bad record or missing key aborts the rebuild and
leaves the previous projection and the source files available for recovery.

## Syncing two devices

Suppose a laptop records that Alice was at a conference in Bristol and a phone
records Birmingham. Each claim has its own file, so a pull keeps both claims,
their dates and their sources. A correction also has its own ID. If the other
device withdraws the original, the correction still points at that withdrawn
claim. People created independently keep distinct IDs even if their names match.

When both devices changed the same file, Core compares the decoded records with
their common version. Reformatting JSON or encrypting it again makes no change
to the record. The rules for competing edits are the same in plain and encrypted
projects.

| Concurrent changes | Result |
| --- | --- |
| Different preferred names, including clearing a preference | The remote choice stands. All name claims remain available. The pull reports a clash on `preferred_name_claim_id`. |
| The same assertion with different withdrawal flags | The claim stays withdrawn. Repeating a withdrawal adds no claim. |
| Incompatible changes to the contents of one claim by another writer | The remote record stays intact. A whole-file clash points to the path, and the local version remains in Git history. |

For a preference clash, look in `pull.changes.clashes` or the device's
`last_pull_changes`. The path identifies the person. The `dropped_text` field
holds the local claim ID, or null if this device cleared the choice. Read the
person again and use `set_preferred_name` with the current `expected_claim_id`
to restore the local choice if the claim is still available. The notice contains
no name or assertion text. The existing history kind for these paths is `unknown`.

If a damaged record prevents indexing, the pull fails and the sync skips its
push. The checkout may already have advanced. Repair the damaged file and pull
again to rebuild the index. Device settings and private associations between
projects stay outside the shared identity and claim records.

## Finding cards by a person's role

Suppose Alice wrote a letter about Bob and mentioned Carol. Add three links
from the letter with `target_type` set to `identity`. Use `authored_by` for
Alice, `about` for Bob and `mentions` for Carol. Each `target_id` is the
person's ID in the card's project. The person who saved the letter can be
someone else entirely.

Use `list_identity_backlinks` to read the links to Alice. Group by `kind` and
open each card by `source_id`. The links follow Alice when she changes her
name. The words of the letter stay as written.

- Adding the same person and role again replaces the label and keeps the
  original creation time. Set `if_absent` to keep the existing label too.
  Use separate claims for independent evidence.
- To correct a role or person, add the right link, then remove the mistaken
  one by target type, ID and kind. Other roles on the same card are independent.
- Trashing a card hides its backlinks unless `include_deleted=true`. Restoring
  brings them back. Purging removes them.
- If a person's file disappears, the card still lists the ID. You can remove
  that link. Reading backlinks or adding links to a missing person returns
  `NotFound`. A link cannot refer to an Identity in another project.
- Git sync carries the links and people together. A [recovery snapshot](../../contract/interface/recovery/README.md#project-snapshots)
  also includes people with no cards. Restoring gives each person a fresh ID
  and rewrites all their roles, claims, evidence and preferred names to use
  the restored records. Two people with the same name stay distinct. If a
  person's file has disappeared, their links and claims share a fresh,
  unresolved ID in the copy. The same rule keeps historical citations to
  unavailable cards, resources and claims together.

## Who promised what at a meeting

One meeting note can record three separate milestones. Each has its own
`milestone_id` and an ordered `people` list. Each entry pairs an `identity_id`
in the card's project with a role.

| Milestone | Alice | Bob | Dates |
| --- | --- | --- | --- |
| Discuss the paper | `participant` | `participant` | Start on 1 June |
| Send the draft | `promised_to` | `responsible` | Due on 3 June |
| Return comments | `responsible` | `promised_to` | Undated |

Bob owes Alice the draft. Alice owes Bob comments. Participation alone
creates no obligation. Each role can have several people and one person can
have several roles. A person and role pair may appear only once per
milestone. These roles are independent of card links and name claims.

Use `add_card_milestone` and `update_card_milestone` to record or correct
the roles. Supply the full list to replace it, or `[]` to clear it. Omitting it
keeps the existing roles when rescheduling. Holder checks that each supplied
person exists in this project. A missing person or a person in another
project gives `NotFound`. A malformed ID or duplicate pair gives
`InvalidArgument`.

`list_card_milestones` includes undated commitments. Calendar and date
searches return the people on matching milestones. Their `role` filter
selects a date label such as `due`. A past date says nothing about completion.
Use the project, card and milestone IDs to return to the source.

### Look up a person's milestones

Use `list_identity_milestones` or
`GET /projects/{project_id}/identities/{identity_id}/milestones`. Supply the
person's ID in this project. A client answering a question about “me” can use
the project's private `get_my_identity` choice if that person is available.
Never infer the choice from a matching name.

For Bob's ID, use Alice's ID as `counterpart_id` in these queries.

| Question | Bob's `role` | Other filters |
| --- | --- | --- |
| What do I owe Alice? | `responsible` | `outcome=outstanding` |
| What am I waiting for from Alice? | `promised_to` | `outcome=outstanding` |
| When did we last meet on a recorded calendar day? | `participant` | `kind=meeting&date_role=occurred&last_day=2026-06-30&limit=1` |

Leave out `counterpart_id` to find promises involving anyone. In the last
example, use the desired cutoff day. A scheduled start alone cannot answer
that question. The meeting needs an explicit `occurred` date and both
participants.

A search by day leaves out dates with a time, and a search by instant leaves
out dates without one. To find when two people last met, search once with
`last_day` and once with `last_instant` in Unix seconds, then compare the two
results. If both fall on the same day, the order is unknown.

A date filter requires one date to satisfy its label and all supplied bounds.
Either bound can be omitted. With bounds the latest matching value comes
first. Otherwise results are ordered by creation time, newest first. Ties
use ascending milestone ID. Pass `next_cursor` as `cursor` with the same
project, people and filters. Each result includes the full milestone once,
including dates outside the search window and the IDs needed to open the card.

### What is still outstanding?

A promise is outstanding until someone records an outcome. Once Bob sends
the draft, update that milestone with `{"resolution":{"outcome":"completed"}}`.
Alice's review stays outstanding. To find what Bob still owes Alice, look
for an `outstanding` milestone where Bob is `responsible` and Alice is
`promised_to`. Both roles must be on the same milestone.

| Outcome | Meaning |
| --- | --- |
| `outstanding` | Open. The default for new and older milestones. Set this to reopen. |
| `completed` | The work was done. |
| `cancelled` | The commitment was called off. |
| `skipped` | This instance was intentionally passed over. |

An edit can correct any outcome. Omitting `resolution` keeps the current
value. Changing it leaves the dates and people alone. A `due` or `end` date
can pass while the promise stays open. Even an explicit `occurred` or
`resolved` date only records when something happened. Holder never adds
or clears either date when closing or reopening a milestone. Calendar
and date searches include all outcomes.

The card file stores an `outcome` string only for closed milestones. Schema
26 projects the value into `milestones.outcome`. The outcome belongs to
the whole milestone, so give independently resolvable promises separate IDs.

**Update all devices before recording people or outcomes on milestones.**
Older clients may lose these fields when rewriting a card, even on a body edit.
Rebuild native clients with the matching Core headers.

Core keeps unfamiliar fields on individual milestones when rewriting a
card, including nested values. It preserves their values and types. YAML
formatting and comments inside milestones can change. These fields stay in
the Git file and do not appear in the SQLite index or a recovery snapshot.
When moving details from a conflict copy, Core checks the people on every
chosen link and milestone before saving any of them. If a person is missing,
sync their record or leave that detail on the copy.

Core stores the roles beside the dates in the card's front matter. Schema
25 indexes them in `milestone_people`. Rebuild and Git sync preserve the IDs
even if a person's file arrives later. Removing a milestone removes its
roles. Trashing the card hides all its milestones until restore. Purging the
card removes them. A [project copy](../../contract/interface/recovery/README.md#project-snapshots)
remaps each person consistently across milestones, links and claims.

## Finding someone from a conversation

If all you remember is a conversation about manuscripts, try
`GET /search/identities?project_id=PROJECT_ID&q=manuscripts` or
`holder_search_identities`. Look for the conference in the matching cards.
Then use the person's `identity_id` with `list_identity_backlinks` to find
other notes, including a promise that never mentions manuscripts.

If you remember `digitised manuscripts`, Holder first looks for that phrase
in the title, body or tags of live cards linked to people in this project.
If none contains the phrase, Holder also finds a note that says
“manuscripts digitised in Birmingham”. Every word must occur on the same
card, possibly in different fields. Two separate notes about the same
person cannot supply one word each.

The choice applies to the whole project before paging. Name matches,
unlinked notes and cards in the trash cannot prevent the second search.
Each card's `phrase_match` is true when the indexed words appear together
in order, and false for the broader search. The excerpt highlights matching
words from one field, so open the card for the rest of the context.

To find Alice Louise Smith, try `Smith`, `Smi` or `Louise Sm`. These work
for aliases too. `Smith` also finds Smith Alice, but skips Alice Goldsmith
unless another name or a linked card matches. Holder uses Core's Unicode word
boundaries. A hyphen separates words in Marie-José, while the apostrophe in
O'Brien keeps the name together.

If you type `Jose`, people named Jose appear before people named José.
Type `José` and the preference reverses. `O'Neill` and `O’Neill` work the
same way. The result preserves the recorded spelling. Check
`matched_name.spelling_variant` to see whether a looser match was needed.
Case differences and equivalent Unicode compositions leave this flag false.

The additional spelling maps the curly apostrophe (U+2019) to the straight
one and ignores combining accents on basic Latin letters after canonical
decomposition. This includes `Müller` for `Muller`. It preserves letters
such as `Ł`, marks in other scripts and the apostrophe itself. `list_identities`
still distinguishes these spellings. A search match never merges people or
establishes that two names refer to the same person.

- Supply 1 to 256 characters of non-blank text. Name and alias words must
  stay together in order. Card search uses the index's word boundaries.
  Quotes and punctuation cannot introduce search operators. For example,
  `tea OR coffee` requires the word `OR` too. The broader search requires
  at least two distinct indexed words and checks each once.
- Each person appears once. Whole names and aliases rank first, followed by
  prefixes at the start of a name, then prefixes starting at a later word.
  Spelling variants follow in the same order.
  People found only through cards follow by their best card's BM25 score.
  Identity ID breaks ties. `matched_name` identifies the best matching claim,
  breaking ties by folded spelling then claim ID. `preferred_name` can be
  different or absent. A name match can also have matching cards.
- Only explicit links from live cards in this project count. A `mentions`
  link alone tells you nothing about expertise. Each result shows up to three
  cards by relevance then card ID, with matching text in brackets. Each card
  shows up to three roles in lexical order. `matching_card_count` and
  `role_count` include any further evidence.
- The default page contains up to 20 people. Set `limit` from 1 to 100 and
  pass `next_cursor` as `cursor` with the same project and query until null.
  Pages read the current index. Restart the search after changes that could
  affect the order.

## When two records describe one person

A laptop has an Identity for “Alice Smith” from a conference. A phone has
one for “A. Smith” from a letter. Both records are now in the same project.
The names, a shared address and even matching service accounts leave the
two IDs separate. You can check the evidence before deciding whether the
records belong together.

1. Call `propose_identity_match` on the laptop record with the phone
   record's ID as `other_id`. Cite the letter as `source` and supply
   `asserted_by` if you know who made the suggestion.
2. Read `get_identity_group` from either record. The pair is `proposed`.
   Open the claim in `proposal_ids` with `get_claim` to check its source.
   Only the starting ID appears in `identity_ids` at this point.
3. Call `decide_identity_match` on the proposal's claim ID. Send
   `{"decision": "confirm"}` or `{"decision": "decline"}`. This creates a
   separate claim with its own ID, optional source and optional author.
4. Read the group again. For a confirmed match, use each ID in
   `identity_ids` to look up its own cards, works, meetings or promises.
   Keep the member ID with the evidence. Existing single-person operations
   still read exactly the record you request.

Group membership is a project read. It leaves both records intact and
does not change anyone's preferred name, private choice, Git authorship or
permissions. Reading the group from any member returns the same members
and evidence. Only the starting `identity_id` changes.

### How Holder decides which links to follow

A proposal is an undated `same_person_as` claim between two distinct
Identities. A decision is an undated `same_person_decision` text claim
whose subject is that proposal. Its value is `confirm` or `decline`.
Use `withdraw_claim` to undo either one. The two properties use these
same rules through `add_claim`. Neither accepts `corrects` or a validity
period. Both people must still exist in the project for the link to count.

Holder collects live proposals in both directions for each unordered
pair, then combines the live decisions on those proposals. A decision
cannot outlive its proposal in this view. All the claims remain available
for inspection by ID, even after withdrawal.

| Live decisions across the pair | State | Follow the link |
| --- | --- | --- |
| None | `proposed` | No |
| Only confirmations | `confirmed` | Yes |
| Only declines | `declined` | No |
| Both | `disputed` | No |

The group includes all records reachable through confirmed links, once
each. `matches` includes every pair touching a member, so you can also see
proposals and disputes at the edge of the group. Check `identity_ids` for
membership. A person's mere presence in `matches` is insufficient.
Member IDs and the claim IDs in each list are sorted lexically. Pairs
appear once, ordered by their smaller ID then their larger ID.

For example, confirm A–B and B–C and all three are connected. Withdraw
A–B and A stands alone while B and C stay connected. If C–A was also
confirmed, A can still reach B through C. A decline blocks the direct link
only. Check other confirmed paths before concluding that two records
are separate.

If a laptop confirms a proposal while a phone declines it, sync keeps
both decisions. The pair is disputed regardless of the devices' clocks or
the order of arrival. Follow `confirmation_ids` and `decline_ids` to see
who said what about which proposal. Withdraw a mistaken decision by ID to
let the remaining evidence take effect. Withdrawing the last proposal for
a pair removes that pair from the view.

Core reads one project snapshot and follows the existing subject and target
indexes from each member. It stores no merged record or group ID. Rebuild
and recovery use the ordinary claim files. Recovery remaps the people, the
proposal referenced by each decision, its source and its author together.

## Who wrote a Git commit

Bob's earlier commits say `Bob Jones <2+bob@users.noreply.github.com>`.
His later work says `Bob <work@example.org>`. The repository has since
moved to GitLab. A project member who recognises both authors can associate
them with Bob, even offline.

1. Call `list_git_authors` to review the original name, email, author time
   and full commit ID. There is one observation per commit, including
   merges. The same pair can occur many times. Copy `next_cursor` to
   continue the project's walk from HEAD, up to 200 records per call.
   Restart the walk after rewriting history.
2. Ask `resolve_git_author` about the observed `name`, `email` and
   `authored_at`. Use the author's Unix second even if the commit was
   imported or committed later by someone else.
3. Once someone has identified Bob, call `confirm_git_author` for each
   spelling and address. Supply Bob's `identity_id` and the two original
   strings. You can also cite a `source`, say who confirmed the association
   with `asserted_by`, and limit it to a period with `validity`.
4. Inspect the project with `list_git_author_claims`, optionally filtered
   by `identity_id`. This pages through unwithdrawn assertions in claim ID
   order, including periods outside today's date. To correct a mistake,
   use `apply_git_author_review` to withdraw the old claim and record the
   replacement together. Open either claim with `get_claim` to see the evidence.

For example, suppose two people used the same editorial address and name.
The first person's confirmation can end at the handover.

```json
{
  "identity_id": "abcd0251-d601-49e8-809e-e3ff5a1df101",
  "name": "Editor",
  "email": "team@example.org",
  "validity": {"kind": "until", "valid_until": 1700000000}
}
```

Give the second person a period of
`{"kind":"from","valid_from":1700000000,"duration_seconds":null}`.
At exactly that second the second person's claim applies. A duration
sets an exclusive end. Without a period, the claim applies at all times.

### Who contributed to this project?

Use [`holderctl contributors`](../../cli/README.md#who-contributed-to-this-project)
or `GET /projects/{project_id}/git-contributors`. The directory is a read of
the local checkout. It requires the same project key and access as
`list_git_authors`. It does not consult Home, a Git host or its membership list.

Each call to `list_git_contributors` examines up to `limit` commits (1–200,
default 200) in the same walk from HEAD as `list_git_authors`. Each reachable
commit, including a merge, counts once. Core checks every pair at the
individual commit's author time using a single project snapshot for the page.
The author details are read without loading file diffs.

Groups and the author pairs within them follow their first appearance in
the walk. For each pair, `example_oid` and `example_authored_at` identify
that first observation. The earliest and latest dates are the minimum and
maximum author times, which can be in a different order from the walk.

To combine pages, add the counts and take the earliest and latest times.
Group resolved rows by `identity_id`, even when two people have the same
name. For other rows, group by `state` and the exact name and address.
A single anonymous group can contain saves by many people.
Keep counts for each pair **within** its group. If an editor's address
changed hands, it can appear under several different people.

The cursor is tied to the project, listing and HEAD. Start again after a
new commit, a sync that moved HEAD or a history rewrite. Each new listing
uses the current claims and preferred names, including after rebuilding
the index. A project with no commits has a null `head_oid` and no rows.

For longer histories, Core reuses the topological order of commit IDs
across author and contributor pages. It keeps up to four windows of 131,072
IDs in memory, keyed by checkout and HEAD. Each request still checks
project access and reads its own commits and evidence. A cursor stays
usable after eviction or a restart. Shallow checkouts and repositories
with grafts use a fresh walk because their ancestry can change at the
same HEAD.

### Review and correct Git credit

[`holderctl contributors review`](../../cli/README.md#review-another-contributor)
starts with example commits from the directory. The client walks local author
observations and gathers live claims for just the selected pairs. For each
pair, the applicable evidence can change only at a claim's start or end.
The client asks Core to resolve an observed author time in each occupied
interval. It previews the effect of removing or adding evidence at every
matching commit's author time. Overlap warnings include periods without
any current matching commits.

A confirmed review goes to `POST /projects/{project_id}/git-authors/review`.
Under the project lock, Core checks the reviewed HEAD and the complete list
of live claim IDs for every pair using History's evidence lookup. A conflict
requires a fresh review. Core saves the changes together through the normal
project mutation path, including any new Identity and preferred name.

A correction withdraws one live assertion and cites it in `corrects`.
For this operation the original and replacement must concern the same exact
Git pair, so a reviewer can correct the person as well as the period. The
general `add_claim` rule requiring the same subject and property is unchanged.
The original dates, reviewer and source remain inspectable on the withdrawn
claim. Neither a withdrawal nor a new association changes any earlier Git
object. Independent reviews made offline can still disagree after sync.

### How Holder resolves the evidence

A confirmation is a `git_author` text claim on an Identity. Its value is
the exact name, one space, then the address in angle brackets. Both parts
must contain a non-whitespace character. Neither can contain angle brackets
or line breaks. The same validation applies through `add_claim`. The lookup
compares both fields byte for byte, including case and accents. It never
shortens a no-reply address or searches ordinary email or name claims.

Older tools can leave names in another encoding than UTF-8. Holder reads
those as Windows-1252, which includes Latin-1's letters, in the list of
authors and in history. So copy the name as `list_git_authors` shows it.
Names from other encodings get the wrong letters, but still differ from
each other and can be confirmed.

| Applicable evidence in this project | State | Reason |
| --- | --- | --- |
| One distinct Identity, even with several claims | `resolved` | `exact_author` |
| Several distinct Identities | `ambiguous` | `competing_identities` |
| No live claim for the pair and time | `unknown` | `no_matching_claim` |
| Reserved `holder@localhost` address, ignoring case and surrounding whitespace | `unknown` | `holder_fallback` |
| Missing or malformed author details | `unknown` | `invalid_author` |

Only a resolved result has an `identity_id`. Follow `claim_ids` to see every
applicable assertion. A newer assertion does not override an older one.
Even confirmed same-person links leave distinct authorship claims separate.
Withdrawals take effect as soon as the project has them, including after
sync or rebuild. The local schema 27 indexes the existing claim records.
It never stores a winner or edits old commits.

An external account can be cited separately using a project `account`
claim. Record the service, host and stable account ID when known, or a login
scoped to the same service and host. A GitHub login of `bob` and a GitLab
login of `bob` are independent, as are identical IDs at two installations.
Neither the email in a commit nor the project's current remote proves a
login or identifies the server used in the past. Author confirmations have
no effect on sign-in, access, signatures, future Git author settings or
the original author fields in history.

### Checking access alongside Git credit

Once you have confirmed Bob's account, use `add_claim` in this project
(`POST /projects/{project_id}/claims`). Replace `PERSON_ID` with his
Identity ID and `42` with his GitHub account ID. This claim syncs with
the project and is visible to its readers.

```json
{
  "subject": {"object_type": "identity", "object_id": "PERSON_ID"},
  "property": "account",
  "value": {
    "kind": "account", "service": "github", "host": "github.com",
    "identifier_type": "id", "identifier": "42"
  }
}
```

`list_contributor_accounts` reads the project's unwithdrawn account claims
at `as_of` in Unix seconds. Keep the same time across pages and check every
page for competing claims before attaching a host entry. A stable ID must
point to exactly one person on that service and host. A login alone can be
reassigned.

[The contributor access report](../../cli/README.md#check-a-contributors-project-access)
checks current GitHub sharing separately. Removing Bob's access preserves
his work, and withdrawing the account claim leaves his author pairs intact.
An absent member row cannot establish whether Bob had access in the past.

### Reading the contributor in History

Project activities, card entries and Resource revisions keep Git's original
`author.name`, `author.email` and `author.username` fields. Look at
`author.attribution` for the project's current answer. For example, two
commits with different Git addresses can now show the same person.

```json
{
  "name": "Bob Jones",
  "email": "2+bob@users.noreply.github.com",
  "username": "bob",
  "attribution": {
    "state": "resolved",
    "identity_id": "abcd0251-d601-49e8-809e-e3ff5a1df101",
    "display_name": "Robert Jones"
  }
}
```

| State | How to read the result |
| --- | --- |
| `resolved` | Open `identity_id` in the project. Use the current preferred name if available. |
| `ambiguous` | Several Identity records have applicable claims. Leave the contributor undecided. |
| `unknown` | No applicable person, including the reserved fallback. Show the original Git author. |
| `mixed` | The saves in this card entry have different answers. Check each save separately. |

Only a resolved result supplies an Identity ID. A person without a live
preferred name still has an ID and a null `display_name`. Older daemons
omit attribution. So do encrypted projects when the key or the manifest
needed to authenticate claims is missing and Git metadata is still
readable. If a damaged record prevents indexing, People reports the
error and History omits attribution. In each case, retain the recorded
author.

Two records linked as the same person can still have competing claims.
Show both records and their evidence so the user can withdraw a mistaken
association or narrow its dates. Removing a contributor's access leaves
the claims and their earlier work intact.

To explain a result, pass the original name, email and `authored_at` to
`resolve_git_author` and inspect its claim IDs. Resource revisions include
`authored_at` alongside `committed_at` for this purpose. On a card, use
each exact save's `authored_at` and `attribution`. For example, two
consecutive edits from the same editorial address can fall on opposite
sides of a handover. The editing session stays together and each save
keeps its own author time, commit ID and match.

Core reads one authenticated Identity snapshot for the page. It looks up
only author pairs present in the results and shares the evidence for
repeated pairs. A new read sees changes to the claims and preferred names,
including changes from another device. History uses no signed-in account
and needs no current remote to explain older work.

## Who is credited on a Resource

A paper lists `["A. Smith", "Bob Jones"]` under `author`. Another credits
“Alice Smith”. Importing either list creates no people or matches. Once
you know which Alice each paper credits, use her project ID for both.
For the first paper, send this body to
`POST /projects/{project_id}/resources/{resource_id}/attributions`,
substituting the IDs of Alice and the card that identifies her.

```json
{
  "identity_id": "alice-id",
  "role": "creator",
  "credit": {"field": "author", "index": 0, "text": "A. Smith"},
  "source": {"object_type": "card", "object_id": "title-page-notes"}
}
```

Add Bob separately with index 1 and his exact spelling. On a letter use
`sender` for Alice and `recipient` for Bob. On a photograph someone can be
both `creator` and `depicted_person`. Multiple claims can name the same
person or disagree about authorship. Use `asserted_by` to record who
made each assertion.

Each match is a claim. The subject is the Resource, the property is the
role, and `value.target` is the Identity. The optional `source` can cite a
card, Resource, Identity or claim. When you also supply a credit, Holder
checks the metadata field, zero-based position and exact spelling under
the project lock. A mismatch returns a conflict without saving anything.
The attribution then cites a text claim on the same Resource. Open it
with `get_claim` to see the original spelling and its own source, here the
title-page notes. Its property is `credit:0:author`, with the entire field
name after the second colon. The position describes the entry when quoted.

Use `list_identity_attributions` with Alice's ID and `role=creator` to find
both papers. Use `list_resource_attributions` for the people on one work.
Both include unwithdrawn relationships in the four roles, including those
made with `add_claim`, while both endpoints are present. Each result is an
assertion. Read `get_resource` for the current order of credits. The lists
use ascending claim ID, default to 100 entries and accept a `limit` of
1–1,000. Continue with `next_cursor` as `cursor` on the same project,
endpoint and role.

To correct a mistaken match, post the right person's ID and the same
role with `replaces` set to the mistaken claim ID. To cite the same
quotation, pass the original claim's `source` again. Holder withdraws the
old match and adds the correction with `corrects` in one commit. Another
attempt to replace an already withdrawn match returns a conflict. For an
independent interpretation omit `replaces`. Use `withdraw_claim` to
retract one match without a replacement. Its citation remains readable.

Changing or restoring metadata leaves the claims and their quotations
alone. Assigning a person leaves the metadata, Resource update time and
file bytes alone. Deleting the Resource removes it from active lists and
briefings. `list_claims` and `get_claim` retain the history. The Resource ID
identifies the work, so restoring the same ID in the same project makes
its live matches visible again. Give an unrelated import a fresh ID.
Sync and rebuild use the existing claim files. Recovery rewrites the
Resource, people, source and correction IDs together.

## Before I see Alice

From a terminal, [find the person and check the sources](../../cli/README.md#before-meeting-someone)
with `holderctl briefing --find manuscripts`, then run
`holderctl briefing --person ALICE_ID`. Add `--as-me` to use your own saved
project identity for the meetings and promises.

Use `get_identity_briefing` or
`GET /projects/{project_id}/identities/{identity_id}/briefing`. Start with a
confirmed ID from `search_identities`. If Bob is preparing to see Alice,
supply Alice's ID as `identity_id` and Bob's as `viewer_id`. The viewer
must be a different person in the same project. An owner client can use an
available `get_my_identity` choice. The briefing itself never reads that
private choice.

With Bob as viewer, each meeting requires both participants. Each promise
requires the opposite roles on the same milestone. Leave out the viewer to
see Alice's recorded roles involving anyone. In that case the result says
nothing about which promises involve the caller. The viewer never filters
card links or Resource claims.

| Section | Reason for inclusion | Order |
| --- | --- | --- |
| `recent_cards` | A live card links to Alice. Each link keeps its own role. | Latest card update, then card ID and role |
| `recent_resources` | An unwithdrawn claim links a Resource to Alice. | Latest Resource update, then Resource ID and claim ID |
| `recorded_days`, `recorded_instants` | Alice is a participant on a `meeting` with an `occurred` date. | Latest matching occurrence first |
| `unconfirmed_days`, `unconfirmed_instants` | Alice is a participant on an outstanding `meeting` with a past `start` and no recorded occurrence. | Latest matching start first |
| `upcoming_days`, `upcoming_instants` | Alice is a participant on an outstanding `meeting` with a `start` at or after `as_of` and no recorded occurrence. | Earliest matching start first |
| `responsible` | Alice owes Bob work. | Newest open commitment first |
| `promised_to` | Bob owes Alice work. | Newest open commitment first |

Supply `since`, `as_of` and `until` as RFC 3339 timestamps with seconds and
explicit offsets. Recent changes and recorded occurrences run from `since`
through `as_of`, inclusive. Outstanding plans without any `occurred` date
are unconfirmed for starts from `since` up to but excluding `as_of`, and
upcoming for starts from `as_of` through `until`, inclusive.

For example, a meeting planned for ten minutes ago and a conference that
was due to start yesterday and end tomorrow both appear as unconfirmed.
Neither a start nor an end tells you whether Alice attended. A meeting
planned for today without a time stays upcoming all day.

The written calendar days and the instants must each be in order. For example,
`2026-06-01T00:00:00+01:00` starts 1 June for all-day meetings, and
represents 23:00 UTC on 31 May for timed meetings. This lets a caller keep
all-day dates separate from exact instants, even across a clock change.
Open work has no time cutoff. The result always describes current records.
Moving the window into the past cannot recover an earlier version of a promise.

Each section returns at most `limit` items (default 5, range 1–20). Milestone
ties use ascending ID. Each milestone carries all its people and dates, even
those outside the window. Multiple matching dates of the same precision
produce a single result in that section. A meeting with both kinds of date
can appear in both sections. Check `more` for the names of sections with
further matches. Increase the limit or follow the full links, claims or
milestone searches for that person.

Open the card with `card_id` and find the cited `milestone_id`. For a
letter, use the Resource as the claim subject, `sender` or `recipient`
as the property and a reference to Alice as the value. Use `resource_id`
to open the letter and `claim_id` to check the assertion, its source and
any limits on its validity. The current label or credit text alone cannot
identify Alice. A file's update time says nothing about whether a letter
was delivered or a paper was read. A participant list cannot prove attendance.

Core checks the project key and reads all sections in one SQLite snapshot.
It uses the card link, claim target and milestone person indexes. Nothing
is saved by the briefing, and it calls no remote service or language model.

## Working with people from a script

With a local daemon running, use the [read-only script](../../api/examples/briefing.py)
to find candidates. Choose the ID after checking the matching notes. The
briefing covers the last 30 days and the next seven days, plus open work.

```sh
python3 api/examples/briefing.py PROJECT_ID --find manuscripts
python3 api/examples/briefing.py PROJECT_ID --person ALICE_ID
python3 api/examples/briefing.py PROJECT_ID --person ALICE_ID --as-me
```

The last command uses your saved choice. If there is no available choice,
it stops without guessing. Both scripts use the Python standard library and
accept `--server-file PATH` for a custom daemon discovery file.

### Create a demonstration

Use a **disposable project** for this example.
Each run adds two people, three cards, a milestone and several claims to its Git history,
then rebuilds this project's local index from its files.
It uses Python 3 and the standard library. Run it from the repository root,
substituting the ID of your test project.

```sh
python3 api/examples/people.py PROJECT_ID
```

The [script](../../api/examples/people.py) reads the daemon's local server file.
Use `--server-file PATH` if it is elsewhere. The script creates two people
named Alice, finds the one from Birmingham by searching for `digitised manuscripts` and
follows a backlink to a promise. It opens the paper from her briefing,
then corrects the sender link to the other Alice. The promise stays with
the first Alice. Watch the same ID appear after Alice takes
the name Alice Smith, her role is corrected and the index is rebuilt.

Add `--as-me` to attribute the two meeting claims and the promise to yourself. The first time,
choose a person by number, type `new` to create an unnamed person, or press
Return to leave the claims unattributed. On the next run the script reuses
your choice. The preference stays private. The author ID on each attributed
claim is visible in the project.

The [contract](../../contract/interface/identities/operations.py) defines the
same operations for the C API and HTTP. The C functions take the prefix
`holder_`. HTTP paths below are relative to `/projects/{project_id}`.

| Operation | HTTP | Use |
| --- | --- | --- |
| `get_my_identity` | GET /my-identity | Check the owner's private choice and whether the person is available here. |
| `set_my_identity` | PUT /my-identity | Choose, correct or clear the person using the last seen ID. |
| `get_my_commit_author` | GET /my-commit-author | Preview the next Git name and address and their source. |
| `set_my_commit_author` | PUT /my-commit-author | Confirm future credit for this local repository. |
| `get_identity_briefing` | GET /identities/{identity_id}/briefing | Look up recent evidence, meetings and open work. |
| `create_identity` | POST /identities | Start with an unnamed person. |
| `list_identities` | GET /identities | Match a whole name or alias with `name`. Omit it to include unnamed people. |
| `get_identity` | GET /identities/{identity_id} | Read the record and its selected name ID. |
| `list_identity_backlinks` | GET /identities/{identity_id}/backlinks | Find cards referring to this person, newest link first. |
| `set_preferred_name` | PUT /identities/{identity_id}/preferred-name | Supply the last read `expected_claim_id` and the new `claim_id`. Either can be null. On conflict, read again before choosing. |
| `propose_identity_match` | POST /identities/{identity_id}/matches | Suggest a second record for this person. |
| `decide_identity_match` | POST /claims/{claim_id}/decision | Confirm or decline the proposal. |
| `get_identity_group` | GET /identities/{identity_id}/group | Find the connected records and the evidence for each link. |
| `list_git_contributors` | GET /git-contributors | Group commits by person or unresolved author. |
| `list_contributor_accounts` | GET /contributor-accounts | Read applicable project account claims at `as_of`. |
| `list_git_authors` | GET /git-authors | Review author fields, commit IDs and author times. |
| `confirm_git_author` | POST /git-authors/claims | Associate one exact author pair with a person. |
| `apply_git_author_review` | POST /git-authors/review | Apply reviewed links, a correction or a withdrawal in one commit. |
| `list_git_author_claims` | GET /git-authors/claims | Inspect live assertions, optionally for one person. |
| `resolve_git_author` | GET /git-authors/resolve | Check a name and address at an author time. |
| `add_resource_attribution` | POST /resources/{resource_id}/attributions | Associate a person with a work or replace one match. |
| `list_resource_attributions` | GET /resources/{resource_id}/attributions | Find the people on a work, optionally by role. |
| `list_identity_attributions` | GET /identities/{identity_id}/attributions | Find a person's works, optionally by role. |
| `add_claim` | POST /claims | Record a new claim. Use `corrects` for a correction to the same subject and property. |
| `get_claim` | GET /claims/{claim_id} | Inspect a particular assertion, including its dates and evidence. |
| `list_claims` | GET /claims | Supply `object_type` and `object_id`. The default scope is `about`. Use `incoming` for relationships to it or `relationships` for both directions. |
| `withdraw_claim` | POST /claims/{claim_id}/withdraw | Mark a claim withdrawn, retaining its ID. Repeating this leaves history unchanged. |

`list_identity_backlinks` returns an array of links. `list_identities` and
`list_claims` return `items` and `next_cursor` in ID order. The default page size is
100. Set `limit` to a value from 1 to 1,000. Pass `next_cursor` as `cursor` until
it is null. Keep the project and name filter or the project, object kind, object
ID and scope unchanged between pages.

Name lookup ignores case and surrounding Unicode whitespace. The stored spelling
and internal spaces are preserved. Blank names and blank filters are invalid.
If a stored record cannot be decoded, the operation reports `DataCorrupted` and
leaves the file intact.

New assertions require references in the same project. Existing references
remain readable if their source is trashed or later disappears. Names are
retired by withdrawing their claims. A person keeps their ID even if every name
is withdrawn. Lists of claims include withdrawn records so clients can explain
corrections. The [change feed](../../api/docs/event-streams.md) identifies which
records to refresh after a save or a pull.
