# Project identities and claims

A person can have several names. Renaming Amélie Strauss to A. Smith adds a
`known_as` claim and changes the person's preferred claim ID in one save. Both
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
`known_as` text claims. The original spelling stays in the record. Subject and
target lookups include the object type and keep each assertion's ID, even when
the endpoints and property are identical.

Project reconstruction indexes the claims first and then the people in the
same transaction as the rest of the project. References to unavailable objects
survive reconstruction. A bad record or missing key aborts the rebuild and
leaves the previous projection and the source files available for recovery.
