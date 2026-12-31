# Card lifecycle

## Trash and restore

`CardStore::trash` and the generated `holder_trash_card` operation move the card's immediate live children into its former sibling position, retaining their order and descendants. Trashed children stay in Trash. Core only adjusts nearby sort keys when the insertion needs more space.

Restore brings back the requested card and leaves previously promoted children in place. If its saved parent is unavailable, Core uses a reachable ancestor or puts the card at the project root. Historical lifecycle restores follow the same rules. Create and move reject unreachable parents and cycles. Children hidden by older trash operations need separate repair.

## Moving to another project

`holder_move_card_to_project` creates the card and its descendants again in the other project, with new IDs, and stores their attached files there with that project's key. Only then does one commit in the old project trash the originals and point its links at the new cards. If that commit fails, the copies are trashed. A stop between the two leaves the cards in both projects, never in neither.

Links to people, people's credits on attached files, and links to conversations with the Assistant stay behind. A `[[link]]` in a card's text can only lead to its own project, so one between a card that moves and one that stays no longer works. Nor does one by title if the other project already has a card with that title. Core leaves such text alone and says how many there are.

## Interrupted writes

Each lifecycle operation updates card files and SQLite under the project lock and creates one Git commit. Unrelated staged and working-tree changes are preserved. A local `holder-card-mutation` journal in the Git directory records the original and intended bytes of affected files, the index and HEAD until SQLite commits. Card bytes in the journal retain the project's encryption.

Caught failures roll back the operation. After a process interruption, the next standalone project rebuild or card write settles the journal. If the operation's commit landed, Core keeps it and rebuilds the SQLite projection from the files. Otherwise, Core restores only the files still holding the operation's uncommitted bytes. Recovery leaves Git refs in place, preserving later commits.

Metadata reads can proceed while recovery is pending. If rebuilding fails, for example because the encrypted project is locked, Core keeps the journal for another attempt. The journal handles process interruption. Filesystem durability across power loss depends on the underlying system.
