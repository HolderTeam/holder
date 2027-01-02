# People and claims

An [Identity](models.py) lets a project refer to a person before anyone knows their
name. The same model covers a bookbinder I once met, a historian working on my
project and Shakespeare. An ID grants no access and proves nothing about authorship.

## Referring to someone

Holder assigns independent UUIDs to people and to assertions. Read an ID in the
scope of its project. A `ClaimReference` takes its project from the enclosing
claim, so the complete address is `(project_id, object_type, object_id)`. The same
rule applies to `asserted_by`, `corrects` and `preferred_name_claim_id`. No lookup
falls back to another project, even if its IDs or names match.

I can link a card about a bookbinder to an Identity with no preferred name.
When I learn her name, I add a `known_as` text claim about that Identity and
set `preferred_name_claim_id` to the claim's ID. To change the displayed name,
select another name claim. Keep the others as searchable aliases. Names have
no uniqueness constraint. Two Alices can even share an alias.

A name must contain a character other than whitespace. Holder retains the spelling
as recorded. Lookup ignores case and surrounding Unicode whitespace, but keeps
spaces within the name significant.

Use the chosen spelling while the claim is available and has not been withdrawn.
Otherwise show a localised unnamed-person label with the ID for disambiguation.
Keep that label out of the name claims. The original words on a card or in a
document survive a change of display name.

## Who am I in this project?

Call `get_my_identity` when the owner wants to make a claim in their own name.
Only the owner's client needs this preference. It is private to Home or to
this device until Home is ready. Project access through MCP does not include
either operation.

| Saved `identity_id` | `available` | What the client can do |
| --- | --- | --- |
| Null | False | Offer `list_identities`, `create_identity` or saving without attribution. Never preselect a namesake. |
| An ID | False | The person may still be syncing. Keep the choice and offer to wait or save without attribution. |
| An ID | True | For the owner's own statement, pass that ID as `NewClaim.asserted_by`. |

Use `set_my_identity` to confirm a choice, passing the last ID read as
`expected_identity_id` and the chosen ID as `identity_id`. Either may be
null. To clear, send the current ID and a null replacement. On conflict,
read the choice again before asking the owner to confirm a change.

Changing this preference leaves existing claims and Git author details alone.
Attribution on a claim is visible to everyone who can read it. A client can
still record someone else's statement or omit the author. Saving a claim
never looks up the owner's preference.

## Finding someone

Use `list_identities` for an exact name or to browse. Use `search_identities`
when you remember the start of any word in a name or alias, or words from
a card. For example, `Smi` finds both Alice Smith and Smith Alice.
Searching for `Sean O'Neill` also finds Seán O’Neill. Matches that need
accent or apostrophe substitution come after those that preserve the typed
spelling. They have `matched_name.spelling_variant` set to true. This search
preference leaves name claims and exact name listings unchanged.

For `digitised manuscripts`, Holder first looks for the phrase on live cards
linked to people in this project. If none matches, a note about “manuscripts
digitised in Birmingham” qualifies too. All the words must occur on one card,
across its title, body and tags. Each card has `phrase_match` set to false
when this broader search was needed. This choice applies across pages and
is independent of name matches. Name and alias words still stay in order.

Each result gives the person's ID, the matching spelling if any and evidence
from live cards linked to that ID. The recorded roles explain the association.
Use `list_identity_backlinks` to continue to other cards about that person.
See the [ranking and paging rules](../../../core/docs/identities.md#finding-someone-from-a-conversation)
and the [Python example](../../../api/examples/people.py).

## Links, claims and evidence

A link such as `mentions` is enough to get from a card to a person and back.
Use a claim when a statement needs dates, evidence or an ID of its own. For
example, two scholars can independently attribute the same play to Shakespeare.
These are two claims, even though the subject, property and value agree.

| Field | First assertion | Second assertion |
| --- | --- | --- |
| `claim_id` | A | B |
| `subject` | Play card | Same play card |
| `property` | `attributed_to` | `attributed_to` |
| `value` | Reference to Shakespeare | Reference to Shakespeare |
| `asserted_by` | First scholar | Second scholar |
| `source` | First edition resource | Second edition resource |

The historian who transcribed both accounts appears in project history. Leave
`asserted_by` or `source` null when unknown. A challenge can refer to claim A
alone. To correct A, make a new claim with `corrects` set to A's ID. Withdrawing
A sets its `withdrawn` flag and keeps it available for citation. A correction
alone does not withdraw another person's assertion. Neither action changes B.

For an external account, keep the service, host, identifier type and identifier
together. A login on one GitLab installation can belong to a different person
on another. A login and a stable service ID are distinct even when their text
matches. An email address is a text claim. None of these observations automatically
assigns a Git commit to a person.

## Two kinds of time

`recorded_at` is when Holder learned of the assertion. `validity` describes
when it applied. An alias recorded today may have fallen out of use long ago.
All instants use Unix seconds, including negative values for dates before 1970.

| Known boundaries | `validity` |
| --- | --- |
| Neither | `null` |
| Start only | `{"kind":"from","valid_from":100,"duration_seconds":null}` |
| End only | `{"kind":"until","valid_until":160}` |
| Both | `{"kind":"from","valid_from":100,"duration_seconds":60}` |

The last example includes second 100 and excludes second 160. A positive
duration rules out empty and reversed intervals using constraints shared by
the native and HTTP generators. The exclusive end must fit in a signed 64-bit
Unix timestamp. Before adding a duration, Core rejects a `valid_from` greater
than `INT64_MAX - duration_seconds`. An unknown boundary does not establish that
a claim still holds. Keep approximate dates in the evidence when exact
boundaries are unknown.

## Meetings and promises

Use [`list_identity_milestones`](../milestones/operations.py) to find a
person's milestones on live cards. For a promise, `role=responsible` selects
the person who owes the work and `role=promised_to` selects its recipient.
Supply `counterpart_id` to require the opposite role on that same milestone.
With `role=participant`, both people must be participants. Use
`outcome=outstanding` without date filters to keep undated promises.

See the [query examples](../../../core/docs/identities.md#look-up-a-persons-milestones)
for the difference between a recorded meeting and a planned date.

## Two records for the same person

`propose_identity_match` creates a `same_person_as` relationship. A
`decide_identity_match` call records an independent confirmation or
decline about that proposal. Inspect `get_identity_group` for connected
IDs and evidence, and use `withdraw_claim` to undo a decision or retire
a proposal. Both original IDs remain usable throughout. See the
[examples of chains, cycles and conflicting decisions](../../../core/docs/identities.md#when-two-records-describe-one-person).

## Future Git credit

Only the owner can use `get_my_commit_author` and `set_my_commit_author`.
These operations are absent from MCP. The read returns the current selection
by default. To preview another policy, pass `preview` as `automatic`, `git`,
`github`, `pseudonym` or `anonymous`. A new pseudonym preview is a proposal
until saved. Show both fields and explain their visibility in Git history.
Check `source` for unavailable or damaged settings before offering a choice.

On confirmation, send the preview's `mode`, `name` and `email` with its
`revision` as `expected_revision` (initially null). For `custom`, supply
the exact pair the owner entered and the revision from the current read.
On conflict, read again and ask before applying a different result. A save
updates [the local preference](../../../core/docs/identities.md#who-will-git-credit-on-the-next-save).
The owner's encrypted Home remembers this choice for checkouts that have
none. Each device resolves a pinned Git or GitHub pair against its own
settings. After a backup restore, `mode: anonymous` with a null `revision`
can be temporary while waiting for Home. Never infer consent to
`confirm_git_author` from the preference.

## Confirming a contributor review

Use `apply_git_author_review` after showing the user which records will be
shared and which commits are affected. Include the `expected_head_oid` from
`list_git_contributors`. For each exact pair, include every live
`expected_claim_ids` entry in claim ID order from `list_git_author_claims`,
including periods outside the proposed dates. On conflict, start over
with current history and evidence.

- `link` credits up to 200 pairs to one `identity_id` or creates a person
  with `new_name` as the preferred name. The same period applies to each pair.
- `correct` supplies a single pair and `previous_claim_id`. The server withdraws
  that assertion and returns a new one citing it in `corrects`. Supply the
  full replacement period, source and reviewer as appropriate.
- `withdraw` supplies a single pair and `previous_claim_id` without creating
  another assertion.

The response includes the changed claims. The whole review is one project
write. The operation never consults the owner's private person preference.
See [review and correction semantics](../../../core/docs/identities.md#review-and-correct-git-credit).

## Git author evidence

Use `list_git_contributors` for a [directory of recorded contributions](../../../core/docs/identities.md#who-contributed-to-this-project).
Its limit counts commits before grouping. Each page has its own totals.
Review commit IDs and original author fields with `list_git_authors`.
Use `confirm_git_author` for an explicit association, `list_git_author_claims`
to inspect them and `withdraw_claim` to retract one. Pass the exact name,
email and author time to `resolve_git_author`. Read the
[matching and time rules](../../../core/docs/identities.md#who-wrote-a-git-commit)
before interpreting ambiguous results or citing external accounts.

## Resource credits

Use `add_resource_attribution` for an explicit match between a person and a
Resource. Use `list_resource_attributions` or `list_identity_attributions`
to follow those claims in either direction. The roles are `creator`,
`sender`, `recipient` and `depicted_person`. A quoted credit preserves the
spelling at the position the caller checked. See the
[paper and letter examples](../../../core/docs/identities.md#who-is-credited-on-a-resource)
for corrections, disputes and changes to the original metadata.

## Briefing

[`get_identity_briefing`](operations.py) combines a person's recent sources,
recorded meetings, scheduled starts and outstanding work in one read.
Use the subject's ID for `identity_id`. The optional `viewer_id` narrows
meetings and promises to a pair. No private choice is read. The separate
[sections](briefing.py) are limited independently. Check `more` before
treating one as complete. See the [ordering and evidence rules](../../../core/docs/identities.md#before-i-see-alice).

## Validation boundary

The contract checks the shape of individual records, including the alternatives
for values and time periods. Core checks new references in the owning project. For example, a preferred
name must be a live `known_as` text claim about the right person. See the
[operations](operations.py) and [runnable example](../../../core/docs/identities.md#working-with-people-from-a-script).
