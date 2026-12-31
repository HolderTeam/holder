# Card lifecycle

## Assistant attribution

A card can carry an optional `ai_text_blob` field in its front matter. Its
value for assistant-written text is the Git blob ID of the title length in decimal UTF-8 bytes,
a colon, the title and the body, with CRLF converted to LF before counting
and hashing. Holder checks the ID when it reads the card, including after
sync or an edit in another program. A missing or mismatched ID leaves the
card unlabelled. For an assistant's edit to a person's text, an `edit-` prefix
limits the credit to History. The field records attribution and grants no
permissions.

Holder removes the field on a human change to either part of the text.
A move, a tag or a link leaves it intact. Recovery snapshots carry the
matching flag and restore it with the card's text. History uses the original
Git save to show attribution even after a subsequent edit. In encrypted
projects, History reads the marker from the decrypted version so that
Git commit messages reveal no new information about assistant use.

## Trash and restore

`CardStore::trash` and the generated `holder_trash_card` operation move the card's immediate live children into its former sibling position, retaining their order and descendants. Trashed children stay in Trash. Core only adjusts nearby sort keys when the insertion needs more space.

Restore brings back the requested card and leaves previously promoted children in place. If its saved parent is unavailable, Core uses a reachable ancestor or puts the card at the project root. Historical lifecycle restores follow the same rules. Create and move reject unreachable parents and cycles. Children hidden by older trash operations need separate repair.

## Interrupted writes

Each lifecycle operation updates card files and SQLite under the project lock and creates one Git commit. Unrelated staged and working-tree changes are preserved. A local `holder-card-mutation` journal in the Git directory records the original and intended bytes of affected files, the index and HEAD until SQLite commits. Card bytes in the journal retain the project's encryption.

Caught failures roll back the operation. After a process interruption, the next standalone project rebuild or card write settles the journal. If the operation's commit landed, Core keeps it and rebuilds the SQLite projection from the files. Otherwise, Core restores only the files still holding the operation's uncommitted bytes. Recovery leaves Git refs in place, preserving later commits.

Metadata reads can proceed while recovery is pending. If rebuilding fails, for example because the encrypted project is locked, Core keeps the journal for another attempt. The journal handles process interruption. Filesystem durability across power loss depends on the underlying system.
