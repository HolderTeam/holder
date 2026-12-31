# Privacy Recovery Scenarios and Recovery Token Shape

This document defines the restore flow and token shape for practical recovery
with minimal user decisions. The token travels as the payload of a Holder Message
(a `.holder` file) of type `recovery.key`. The message's envelope carries no
project name or ID, so the token's own rules on cleartext metadata still hold.

## Goals

- Make restore work even when the user has no local project selected.
- Keep project metadata private by default.
- Minimize manual "project matching" work.

## Scenario 1: Device Lost/Stolen, Recovery Key + Git Backup

Target flow:

1. User chooses **I already use Holder** in **Preferences → Sync**, or under the projects while nothing has been made yet, and chooses the `.holder` file.
2. User enters the password.
3. Holder decrypts wrapped metadata from the token.
4. Holder reads `project_id` from decrypted metadata.
5. If local project with that `project_id` exists, Holder reuses it.
6. Otherwise Holder creates a new local project with that `project_id`.
7. If decrypted metadata includes `git_remote_url`, Holder sets remote and tries pull.
8. If pull fails (for example stale URL), user updates remote in Git config UI and retries.

Notes:
- User does not need to preselect a project.
- `project_name` is non-authoritative; name collisions are acceptable.
- Two projects named `Home` are valid if they have different `project_id`s.

## Scenario 2: A Copy of the Holder Folder, Without a Server

The project keys are in the system's keyring, so a copy of the Holder folder
doesn't have them. Home has the keys of the other projects in its own encrypted
records. Opening Home's recovery file gives Holder Home's key, and Holder then
takes each missing key from Home. A key that is already on the device is never
replaced.

The copy must include Home and Holder's database, and go back to the same path:
the database has the full path of each project's folder.

## Derived Requirements

Must have:
- Token format/version marker.
- password-wrapped payload containing:
  - `project_id`
  - project key material
  - KDF/cipher metadata needed to unwrap

Should have in wrapped payload:
- `project_name` (non-authoritative hint)
- `git_remote_url` (best-effort hint)
- `default_branch` (optional hint)
- `exported_at`

## Token Shape

Design decision:
- Do not keep project metadata in cleartext.
- Keep only minimum format/version information clear.
- Put project metadata inside the password-wrapped payload.

Conceptual structure:

```json
{
  "version": 2,
  "kdf": {
    "name": "Argon2id",
    "memory_kib": 65536,
    "passes": 3,
    "lanes": 1,
    "salt_b64": "..."
  },
  "cipher": {
    "name": "holder-privacy-envelope-v1",
    "wrapped": "{...encrypted payload...}"
  }
}
```

Wrapped payload contents (decrypted with the password):
- `project_id` (authoritative)
- `project_name` (hint only)
- `project_key` / key material
- `git_remote_url` (hint only)
- `default_branch` (optional)
- `exported_at` (optional)

`version`, `kdf` and the cipher's name are authenticated with the encrypted
payload, so a file with any of them changed doesn't open. Other fields may be
added beside them, such as `github_invitation_id`. This is the only version
Holder opens.

## The Password

A file can be attacked offline for years, so the password alone has to hold.

- The key is made with Argon2id: 64 MiB of memory, 3 passes, 1 lane. A file may
  ask for up to 256 MiB and 10 passes. Anything else is refused before any work.
- Core normalises the password when making and when opening a file, and apps pass
  on what was typed. White space and invisible characters go, A to Z become lower
  case, and accents are composed (NFKC). Digits and punctuation count.
  `core/tests/data/password_vectors.json` has examples.
- A new file needs 12 characters after that. Opening one has no minimum.

`POST /passwords/generate` makes a password up: six words from a list of 7,776,
about 77 bits. No word starts with another, so it still means the same words
without its spaces.

## Trust Model

- `project_id` is authoritative identity.
- `project_name` and `git_remote_url` are hints only.
- Remote hints can be wrong/outdated; user must be able to edit and retry.

## Suggested UI Flow

1. User chooses the `.holder` file.
2. User enters the password.
3. Holder decrypts metadata.
4. Holder auto-matches or auto-creates local project by `project_id`.
5. Holder applies remote hint and attempts sync.
6. On sync failure, user edits remote and retries.
7. Holder rebuilds and project opens.

## Open Questions

- Do we keep a separate strict mode, or is wrapped-only metadata always the default?
- Do we support multiple remote hints in one token?
