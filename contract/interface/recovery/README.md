# Recovery

## Project snapshots

Restore a snapshot to make an independent project alongside the original.
The [daemon download](operations.py) captures a consistent UTF-8 JSON Lines
stream. The default response is limited to 2 MiB. Use `stream=true` for a
larger project. The download contains plaintext, including names, claims and
card bodies from encrypted projects. Keep it somewhere private.

Core's paged reader returns the same records in `lines`. Store **every line**
and follow `next_cursor` until it is null. The limit counts records. People
come first, then claims, then live cards in descending update order. The
`cards` field previews only the card lines at the end of a page and can be
empty even when there are more pages. An empty project has no lines.

The cursor keeps the format selected on the first page. If the first
milestone role is added during a version 1 or 2 backup, the next backup can
include it. If an older page format cannot carry the outcome of a milestone
on a later page, Core refuses that page. Restart the snapshot from the
beginning. For a consistent view during edits, use the daemon download.

Each line has `format` set to `holder-recovery-snapshot`, an integer `version`
and exactly one of these records.

| Field | Snapshot version | Contents |
| --- | --- | --- |
| `card` | 1–5 | A live card, links, milestones and portable resource and location declarations. |
| `identity` | 2–5 | One [person](../../../core/docs/identities.md#files-in-a-checkout), including people with no cards. |
| `claim` | 2–5 | One claim in the same project file format. Sibling `resources` and `locations` arrays describe resources used as subjects, relationship targets or evidence. |

Core selects the oldest version that preserves the project. Card-only
snapshots use version 1. People and claims require version 2. A live
milestone with any [people](../../../core/docs/identities.md#who-promised-what-at-a-meeting)
requires at least version 3. From version 3 every milestone has a `people` array,
possibly empty. Restore treats earlier versions as having no milestone
roles. A person's roles follow the same new ID as their links and claims.

A live milestone marked `completed`, `cancelled` or `skipped` requires
version 4. Every milestone in a version 4 card line has an `outcome` string,
including `outstanding` for open milestones. Earlier versions restore as
outstanding regardless of their dates. Restore rejects unknown outcomes,
missing version 4 outcomes and outcomes in earlier versions.

A live card with a type, such as an AI card or a thread, requires version 5.
Every version 5 card line has `card_type` and `prompted`, both null for a plain
card. `prompted` holds what an AI card was asked, what answered and how that
ended. Earlier versions restore as plain cards, and restore rejects either field
in them.

Every line has the same version so older readers can reject a snapshot
even if they encounter an unrelated card first. The versions inside person and
claim records and the Python ZIP manifest are independent of this version.
The ZIP adds one verified payload per distinct asset digest. Snapshot lines
alone carry declarations and omit asset bytes. Neither format exports local
storage bindings, credentials, private Home mappings, device preferences,
Git history, trashed cards or AI conversations.

Restore accepts records in any order. It rejects unknown or mixed versions,
mixed projects, duplicate records and malformed person or claim records.
If a card's link to a person contains a mistyped ID such as `alice` or an
uppercase UUID, restore skips just that link. A link to a person in another
project still fails validation. A placement still needs its storage location
when restoring without bundled files.
Failed restores leave no new project. As in version 1, an absent card parent
makes a root and explicit links to cards in other projects stay external.

Claims and links to people can outlive their targets. For example, a letter
in Trash is absent from the snapshot even if two claims still cite it.
Restore assigns one fresh ID to that missing letter and uses it for both
citations. It creates no placeholder card and never looks up the original
ID on the device. The same rule applies to absent resources, people and
claims, including withdrawn assertions and missing preferred names. When a
preferred name or correction refers to a claim that is present, the claim
must still concern the right subject and property.

Android's rolling backup saves the complete records that fit its 20 MiB
compressed budget. A project can end partway through its records. References
to omitted targets stay unresolved in the copy. Earlier projects remain
readable, and the previous backup stays in place if no record fits.

People, claims, cards and resources receive new IDs. A letter can name the
same person as both author and recipient. Both links then lead to one person
in the copy. Preferred names, corrections, withdrawals, attribution and
evidence follow the copied records. Two claims citing one edition share a
single restored resource, even when no card directly attaches it.

## Recovery token pulls and retries

A recovery token carries an encrypted project's identity, key and optional remote hint. Import stores the key and updates the local project row before pulling. Conflict resolution and indexing read that updated row, so they use the restored key and the existing device's project settings. A fresh repository starts with an unborn branch. An existing repository can diverge from the remote after local edits. Imported pulls use the ordinary sync policy for related history: the remote version wins conflicts and a readable local card edit is preserved as a conflicted copy. While a recovered project waits for its first successful pull, a local history unrelated to the remote's is joined to it: the remote wins paths on both sides, local cards are kept, and local commits that add nothing are left behind. Every pull in that state first reads the fetched remote's clear-text bootstrap and refuses one that names another project, before anything is checked out. Outside recovery, unrelated histories fail without changing the local branch, because they may belong to different projects.

A recovery token records the project's ID scheme for generating new card IDs, including on an offline restore. Old tokens without a scheme fall back to UUIDv4. If the first pull retrieves a project manifest, its recorded scheme takes precedence.

On a device waiting for its first successful pull, the local project row and daemon registry entry are available. Existing data can still be read. A marker inside the Git directory keeps the incomplete project discoverable to database reconstruction. It also tells daemon startup to skip manifest backfill, and a settings change to skip its manifest commit, so neither starts an unrelated Git history. A rebuild preserves the database and reports that recovery is pending even if the profile has an older readiness marker. The marker contains no token or key.

Android retries with its usual JNI pull after registering a device key. The daemon's ordinary, scheduled and explicit pulls use the same core completion path, and reimporting the token also retries. If the remote supplies a project manifest, recovery checks that its identity, mode and key match the token and keeps its durable settings. The live project's settings come from its local row, which import initially populates from the token. If the remote is older and has no project manifest, recovery writes encrypted settings and the privacy bootstrap after Git and index reconciliation succeed. The successful path then clears the pending marker. Recovery without a remote writes local metadata immediately. Ordinary plain sync does not enter pending token recovery.

The same transactional rebuild refreshes cards, links, tags and full-text indexes after either a fast-forward or conflict resolution. A failed index rebuild rolls back the SQLite changes and records a failed pull. Git can already be ahead of the index, so the next pull reconciles again even when Git reports that it is up to date. Git, key storage and SQLite are separate durable stores. They do not form one transaction.

The generated C API tests cover remote manifests, divergence, a first pull that fails and then succeeds, and rollback after an injected SQLite failure. The daemon HTTP and Android JNI tests exercise the ordinary retry entry points. See [CApiRecovery_test.cpp](../../../core/tests/CApiRecovery_test.cpp), [HttpProjectRecoveryToken_test.cpp](../../../daemon/tests/HttpProjectRecoveryToken_test.cpp) and [HolderNativeIntegrationTest.kt](../../../apps/mobile/android/app/src/androidTest/java/team/holder/android/HolderNativeIntegrationTest.kt).
