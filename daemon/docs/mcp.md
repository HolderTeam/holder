# Local MCP

Holder serves a read-only `/mcp` endpoint by default on its loopback listener.
Start Holder, then configure your MCP client to run `holder-mcp` with no
arguments or token. The bridge reads the running daemon's private connection
file. No cloud account is required. Starting the daemon or bridge sends no
card data to any AI provider.

Run `holderctl projects` to find project IDs. If you have more than one
project, supply `project_id` for each project tool, inside `request` when
the tool schema puts it there. With a single project you can omit the ID.
The default bridge allows local reads across your projects. Only connect
clients you trust with that access. An external client controls what it does
with the results, including whether it forwards them to its own provider.

For a native Streamable HTTP client using protocol revision `2026-07-28`,
connect to the daemon's loopback URL at `/mcp`. Give it a named connection
token for one project. Keep the daemon's own bearer token private because
it also grants full REST access.

To disable the external endpoint, set `HOLDER_MCP_USE_DAEMON_AUTH=0`, unset
`HOLDER_MCP_PROJECT` and `HOLDER_MCP_TOKEN`, and restart the daemon.

## Named connections

With Holder running in its default local mode, give each client its own
read-only token for one project. For example, give a research assistant
30 minutes to read a project.

```sh
holderctl projects
holderctl mcp grant "Research assistant" --project PROJECT_ID --minutes 30
```

Replace `PROJECT_ID` with the exact ID. The command prints the secret once
on standard output and the connection details on standard error. Configure
the client to run `holder-mcp --connection` and set `HOLDER_MCP_TOKEN` to
that secret **only in the bridge's environment**. The bridge finds Holder's
current port on each launch. A missing or rejected token stops access.
An HTTP client can use the same token directly with `Authorization: Bearer`.

```sh
holderctl mcp list
holderctl mcp revoke CONNECTION_ID
```

Use the connection ID from the list to revoke one client, even when two
share a name. Holder checks access on every request. Revocation or expiry
blocks the next call, including from an open bridge. An accepted request
can finish and the client keeps anything it already received.

- The default lifetime is two hours. Choose 1 to 525600 minutes or
  `--until-revoked`. This computer can have 64 active connections.
- Connections survive daemon restarts. Holder saves a hash of the token
  and the connection details locally, outside the project. Disabling MCP
  or configuring a dedicated project grant suspends named connections.
  Unexpired connections work again when default mode returns.
- The token allows the same reads as a [dedicated read-only project
  grant](#dedicated-project-grants), including conversation search and
  attachments. It cannot write, run scripts or administer the daemon.
  The project cloud setting governs Holder's own assistants. An external
  client can send results to its provider.
- A connection limits requests using that token. A program running as
  your OS user may already have independent access to your files and the
  default local bridge. Only run software you trust on your computer.

## Assistants in Holder

The built-in assistants use a small set of the same operations directly.
These work independently of the external endpoint and its grants. A local
Ollama model with tool support on the automatic loopback runner can look
up cards without a cloud connection. For these lookups, Holder requests
up to 16,384 tokens of context, capped at the model's reported limit. It
uses 4,096 if the model does not report a limit. A larger context can use
more memory. Other local models can still answer using the supplied context.

To use a cloud assistant, select the provider in Intelligence and send a
prompt. On first use, Holder explains that the provider receives the
prompt, up to eight recent messages from the same chat and the open card’s
ID. It may also receive relevant card contents, names, meetings, promises,
milestones, attachment names and the dates and types of card changes from
the current project. Lookups can use additional requests. There are no
per-card prompts or project approvals. Holder does not run cloud lookups
in the background.

To keep cards away from cloud assistants, open **Preferences → Assistant** and
turn on **Never use online services**. One project can have it differently, in
**Project Settings → Overrides**. The daemon then rejects cloud runs, including
ones from the CLI and requests that only name a thread. This setting persists
on this device and is independent of local MCP and local assistants. Set it
separately on other devices. Clients can read it with `GET /ai/project-access`
and change it with `PUT /ai/project-access`:

- `{"project_id":null,"cloud_allowed":false}` for every project without a choice of its own
- `{"project_id":"…","cloud_allowed":false}` for one project
- `{"project_id":"…","cloud_allowed":null}` to remove a project's own choice

If the prompt leaves no room for lookup tools, the assistant can still
answer the prompt on its own. For API keys, Holder also checks the remaining
request and token limits before offering tools. It reserves room for an
answer and stops offering lookups when only one request will fit.

Once the lookup budget runs out, Holder asks for a final answer from the
results so far and disables further calls. If a batch is too large for the
model, Holder keeps earlier turns and as many results from the batch as
will fit. The progress list shows which cards were read, read in part or
skipped. Holder asks the assistant to flag unread cards and avoid drawing
conclusions from missing text.

During a run, the assistant can search cards, list recent cards, read a
card and follow links or backlinks. Card and link lookups accept an ID
or a unique exact title among live cards in this project. IDs take
precedence. If several cards share a title, the assistant can search
for their IDs. The daemon fixes the project and rejects writes. Searches
and lists return up to five matches. A card read returns up to 8 KiB of
text. The run allows six lookups and up to 32 KiB of results.
Progress appears during the run. Raw lookup results are not added to the
conversation, though the saved answer may include information from cards.

Ordinary assistant lookups exclude conversations and their replies, even
when they match a search or a link points to them. The assistant checks
up to 100 local search hits for five matching cards. Your own search and
the tools available to external MCP clients are independent of this filter.

The assistant is asked to cite cards as `[[Card title]]`. Click an underlined
reference in a desktop reply or put the cursor in it and press Ctrl+Enter
(⌘Return on a Mac).
Holder looks for the card in the current project. If several cards match,
choose one from the list. An incorrect or outdated reference cannot create
a card or open a browser.

### What did I promise Alice?

Check the project with `holderctl current` and run `holderctl me choose`
to [choose your identity](../../cli/README.md#your-name-in-history). The
assistant uses that private choice to look up open promises in either
direction or meetings where both people are listed as participants. A
scheduled start alone does not establish that a meeting took place.

The `lookup_person` tool matches a name or alias in this project. When
several people match, it returns up to five names and stops lookups for
that answer. Ask again with a more specific name, or pick one of them: if
both Alice and Alice Green match, answering “Alice” means the first.
Without an available identity for you, it returns no records.

For one match, the tool checks the five most recently created records for
the requested topic, including undated and overdue promises. It flags
omissions. Results include the matched name, short descriptions, outcomes,
relevant dates and source card titles and IDs. The assistant can cite those
sources as `[[card_id]]`. The lookup omits card bodies, identity IDs and
the list of participants. Reading a card takes a separate lookup.

### Where was I with the renovation?

Open the starting card or give its exact title in **Ask**. Try “Where
was I with the renovation? What did I decide and what is still open?
Show me the sources.” The assistant can use `catch_up_card` for one live
card, then read the current text or check relevant neighbours separately.
Each follow-up uses another lookup. Sources open as `[[card_id]]` links.

The lookup returns up to five items in each section.

- **Milestones** show outstanding work first, including undated tasks,
  followed by other outcomes. Each group lists recent updates first.
  Short descriptions and up to five dates distinguish starts, ends,
  due dates, recorded occurrences and resolutions. A booking alone or a
  file name cannot establish completion or the next due date.
- **History** gives the type and time of recent changes to this card.
  A merge records activity without identifying who did the work. The
  tool omits Git authors, commit messages and text from old versions.
- **Attachments** show the names and types of recently updated resources
  on this card. File contents and extracted text stay out of the lookup.
- **Related cards** include titles, IDs and how each card is connected.
  Holder considers the parent, the five most recently updated children
  and up to five direct links in each direction, newest links first.
  It removes duplicates and shows the most recently updated cards first.
  It stops there, even if a linked card has further links.

`more` lists sections with additional results or a limited history scan.
`unavailable` lists sections Holder could not read. `truncated` flags
shortened fields or omitted dates. The assistant is asked to explain gaps.

### If Git locks the project

If another Git client is working, let it finish. If it stopped and left a
lock behind, choose **Remove Lock** in Desktop. If an answer
is ready, Holder keeps trying to save it for up to 30 seconds. Clearing
a lock never sends a prompt. Check the conversation before sending again.
Desktop puts a blocked prompt back only when it knows the question was
not saved and the prompt box in the same conversation is still empty.

A thread or message write refused by a Git lock returns HTTP 409 with
`error.code` set to `repository_locked`. A run can return the same error
before streaming. During streaming, a `progress` event with `error_code`
set to `repository_locked` means the answer is waiting to be saved. Keep
reading for `done` or `failed`. On a lock failure, `question_saved` says
whether the question is in the conversation. If absent, treat that as
unknown. The assistant may already have received the prompt.

### Written by AI

Holder shows **Written by AI** above a card when you copy an Assistant
reply to it, accept a draft as proposed, or ask an assistant to create a
summary card. This applies to local and cloud assistants. The label stays
outside the card text.

An accepted replacement gets the label only if the body was empty or
the card already had the label. If you wrote the original text, History
records the assistant's edit and the card stays unlabelled, even after
a complete rewrite.

Change the title or body and the label goes away. If you edit a suggestion
during review, the saved card starts without the label. Moving a card or
changing its tags or links leaves the label alone. History still credits
the assistant on the original save after you edit the card.

Holder checks the text on your device. It sends nothing to an AI provider
to do this and makes no guesses about cards saved before this feature.

### Choose how to work with the desktop Assistant

- **Ask** opens by default. Type a question and choose **Send**. The
  assistant can look up information in this project without changing cards.
- **Plan** lets the assistant investigate a request, propose changes and
  suggest assignments. Choose **Plan changes** for the open card. Under
  **More** you can also draft cards from a conversation, suggest an edit
  or suggest tags and links.
- **Delegate** lets you assign one task to the assistant. Choose **Add
  tags…**, **Add links…** or **Create summaries…**, select the notes
  and check the limits. Only **Allow once and start** begins the work.

Switching modes sends nothing. Ask and Plan share your draft. Delegate
sets it aside while you choose notes. Switch back to find your draft.
Changing projects returns the composer to Ask.

### Draft cards in the desktop Assistant

Choose a conversation and an assistant. Select **Plan → More → Draft cards** with an empty
prompt to ask for three cards, or type a request such as “Make a card for
each decision we reached” and select **Draft cards**. Holder includes up to
eight recent messages from that conversation, with a combined limit of
12,000 bytes of message text. A cloud assistant receives those messages.
The same project block and read-only lookup limits apply.

Review the destination project, titles and bodies. Edit the text, uncheck
anything you want to leave out, then choose **Create** with the displayed
count. **Discard** leaves the conversation intact and creates nothing.
Ordinary replies and instructions in cards cannot approve a change. If the
assistant does not separate its drafts with `## Title` headings, you can
ask it to try again.

The results let you open each new card or choose **Undo creation**. Undo
moves unchanged cards to Trash and leaves edited cards in place. Review
controls and unsaved edits last until you dismiss them or close the window.
Holder saves the assistant's original reply in the conversation.

Creation and undo are local actions. They send nothing to the provider and
require no MCP grant. The daemon records the approving device user, assistant,
project, conversation, run, selection digest and card outcomes in
`assistant-approvals.db` beside the daemon database. This record omits the
draft text. Retrying after a lost reply returns the existing results for
that selection. If a write was interrupted and its outcome is uncertain,
check the project before requesting new drafts.

### Review an edit to the open card

Open a saved card in the desktop app and choose an assistant. Enter a request
such as “Shorten the introduction” and select **Plan → More → Suggest edit**. An empty
prompt asks for a clarity edit. Save any pending editor changes first.

This action shares the saved title and body with the selected assistant.
The project’s cloud block applies. The body must fit in 8 KiB so Holder
can send the whole card. No conversation history or lookup tools are
included in an edit request.

Review the project, title and card ID. Edit the proposed body and check the
comparison below it. Lines starting with `-` would be removed and lines
starting with `+` would be added. **Apply edit** changes the body only.
**Discard** leaves the card untouched.

The proposal stays with its conversation. If you switch projects or cards,
return to the original card to apply or undo. If another client saves a
change, Holder keeps your proposal and shows a new comparison against the
latest saved text. Review it and choose **Apply edit** again to proceed.
A missing card cannot be recreated by an edit.

**Undo edit** restores the body shown in the last approved comparison.
It leaves later changes intact. The local approval record includes the
original, reviewed and applied revisions and a digest of the two bodies.
Apply, retry and undo use the authenticated daemon without making any
further model requests. As with new cards, dismissing the review or closing
the window ends the review session.

### Plan changes

Open a saved card, select **Plan**, describe what you want and choose
**Plan changes**. For example, open your gardening notes and ask “Draft a
planting guide, link it from this card and suggest which other notes I
could delegate for tagging. Leave uncertain dates for me.”

The assistant receives the saved card and the relevant titles and tags
described under **Suggest tags and links** below. With tool support it
can also investigate using the same read-only lookups and limits as
**Ask**. A cloud provider can receive relevant results from this project.
The assistant cannot write cards or start work during its investigation.
Only its final answer goes into the review.

The review can contain up to 16 changes, questions and suggested
assignments in total. **Questions for you** shows decisions the assistant
has left open. If a plan includes questions or assignments, an edit to
the original card starts unchecked. Review the edit before including it.

Expand a change to edit a new card,
compare the proposed replacement with the saved body, correct a tag or
inspect a link. Letters A through H identify new cards even if you rename
them. For other destinations, Holder resolves titles locally and asks you
to choose between matches. Holder skips suggestions that copy example
placeholders from the instructions. If it skips a suggestion or cannot
read the whole plan, it shows a warning and leaves the edit to the
original card unchecked. Check that
the new cards contain any text the edit removes before including it.
Uncheck a change to leave it out. If a link or tag depends on an excluded
card, include the card again or uncheck the dependent change.

**Apply selected** sends the reviewed selection to the local daemon in one
decision. **Discard** saves nothing. Holder checks the project, conversation,
source and selected destinations before saving. If a card has changed, review
a new plan or exclude the obsolete link. New cards get their actual IDs
before any links are added.

**Apply selected** never starts an assignment. Under **Optional
assignments**, choose **Review assignment…** to open an editable selection
for existing tags, links to one saved destination or summaries under one
saved parent. Holder matches exact titles locally. Missing or ambiguous
suggestions stay unselected. Check the notes, tags and destination,
then choose **Review permission** to see the assistant, account, limits
and deadline. Only **Allow once and start** starts that assignment.
You can cancel and return to the plan. Existing text edits always stay
in the change review.

Each confirmed assignment has its own progress and undo options in
**Assignments** and **History**. Discarding or undoing the plan leaves
that work alone. If a delegated change makes a reviewed revision stale,
check the current card and request a fresh plan.

If the project becomes busy partway through, **Retry plan** continues the
same selection. **Undo plan** reverses the changes already saved and leaves
the remaining steps unattempted. Once undo starts, only undo can be retried.

Each row shows its result. If a save cannot be confirmed, check the card’s
history. Holder won’t repeat that write or start the remaining changes.

**Undo plan** reverses confirmed changes in reverse order. It leaves later
edits in place and keeps a new card if it has gained children, attachments
or incoming links. Other unchanged new cards move to Trash. Keep the review
open until you are finished. Dismissing it, closing the window or losing the
original conversation ends the opportunity to retry or undo.

Apply and undo share a local record keyed by project and run. It records the
assistant, approver, time, affected IDs, revisions and individual outcomes.
The selection is checked by its digest. Card bodies, titles, tag text and
reasons are not copied into the approval log. Reviewing, applying, retrying
and undoing the reviewed changes make no additional provider requests.

For clients using `POST /ai/runs`, send `plan_lookups: true` alongside
`plan_revision` for this mode. Omitting it keeps the original proposal
format and limited context. Questions and assignment suggestions are
displayed locally and never appear in an apply or undo request.

### Delegate existing tags once

**Plan changes** still asks you to review proposals. To let the Assistant
save tags while you work elsewhere, select an assistant and choose
**Delegate → Add tags…**. Pick 1–16 saved plain notes from this project and
1–8 tags already in use here. Check the project, notes, tags, runner,
model, account and deadline. Only **Allow once and start** authorizes work.
No saved preference starts an assignment.

The preview marks each note over 4,096 UTF-8 bytes for title and body
together as **Too long**. Holder skips those notes without sending their
text to the assistant. If all are too long, the dialog offers only **Close**.

Holder can add one permitted tag per eligible note, up to 12 saves and one model
call per eligible note. The ten minutes start at preview and include any
pause. The assignment stays in its original project when you switch views
or edit another project. Saves can sync to other devices.

- Choose the built-in local runner for on-device inference. A cloud API
  key or a named subscription model sends the selected note’s saved title
  and body with the allowed tags to that provider, one note at a time.
  This job has no conversation context, lookup tools or provider fallback.
- An on-device model may only answer with one of the allowed tags or “none of these”.
  Small models still pick wrong ones more often. The first note gets up to
  three minutes, as a large model can take a while to load, and later ones 45
  seconds. Replacing the model under the same name ends the assignment.
- Holder skips changed notes. A doubtful result or an answer outside the
  list is left for review.
  Check the saved tags too. An assistant can still pick the wrong allowed tag.
- **Stop** in the Assistant or **Revoke** under **Preferences → Assistant**
  ends permission. A request already sent can finish, but its answer is
  discarded. Blocking cloud AI for the project ends cloud delegation.
  Local MCP access is independent and exposes no delegation operations.
- A Git lock can pause the assignment. After resolving it, **Resume…**
  uses the same answer, selection, budget and deadline. An unconfirmed
  save ends the run. Check History before deciding what to do next.
  A daemon restart also ends permission. Start a new selection for any
  remaining notes.

The authenticated daemon holds one active permission in memory.
`POST /ai/tag-assignments/preview` resolves the scope without calling
the model. Confirm with `POST /ai/tag-assignments/{assignment_id}/run`.
While that request is in progress, use `GET /ai/tag-assignments` to read
progress and `POST /ai/tag-assignments/{assignment_id}/stop` to stop or
revoke. A duplicate confirmation cannot repeat a call or save.

### Delegate links to one destination

Choose an assistant and select **Delegate → Add links…**. Pick one destination
and 1–16 other saved plain notes in this project. The destination needs
a title of up to 512 bytes. For example, choose **Allotment planting
plan** as the destination and select notes about
seeds and planting dates as sources. Check the direction of the links,
the titles and the card IDs, especially when two notes share a name.
Only **Allow once and start** authorizes the assignment. Use **Plan
changes** if you prefer to approve suggestions before saving.

The assistant can add one ordinary reference from each matching source
to that destination. It cannot pick a different destination, change the
text or remove an existing link. Holder skips a source that already links
to the destination without asking the model. A changed source is left for
review. If the destination changes, the assignment stops, including when
a paused save resumes.

- The model receives one saved source title and body at a time, plus the
  destination title. The destination body, card IDs and other notes stay
  out of the prompt. A cloud assistant sends that prompt to the selected
  provider. Blocking cloud AI for the project ends a cloud assignment.
- Holder asks for a brief description of the connection and a decision.
  It discards the description. Only an explicit match can add a link.
  A model can still miss useful links or link unrelated notes.
- Holder allows one active assignment at a time. It can add
  up to 12 links in ten minutes including pauses, with one model call per
  eligible source. The preview marks sources over 4,096 UTF-8 bytes for
  title and body together as **Too long**. They count towards neither
  limit, and Holder sends none of their text. If all are too long, choose
  shorter notes. Use **Stop** or **Revoke** to end permission. Already
  saved changes can sync.
- The authenticated daemon uses `POST /ai/link-assignments/preview`,
  `POST /ai/link-assignments/{assignment_id}/run`,
  `GET /ai/link-assignments` and
  `POST /ai/link-assignments/{assignment_id}/stop`. A tag confirmation
  cannot start a link assignment or vice versa. These operations are
  unavailable through local MCP and assistant lookup tools.

### Create summary cards under one parent

Choose an assistant and **Delegate → Create summaries…**. Pick a saved parent note
and 1–8 different saved plain notes in this project. For example, choose
**Meeting briefs** as the parent and select the minutes from three meetings.
Check the source titles, parent, provider, model, account and limits.
The preview marks notes over 4,096 UTF-8 bytes for the title and body together
as **Too long**. Holder excludes them from the call and card limits and
sends none of their text to the assistant. If none fit, choose shorter notes.

Choose **Allow once and start** to let the assistant create one short
summary per eligible source without further approval. Existing cards stay
unchanged. Check the results for mistakes before relying on them.

- Holder names each child **Summary of** followed by the source title.
  It skips a title already in use by a live child of that parent, including
  a summary just created for another source with the same title.
- Each call sends only one source’s saved title and body as project data.
  The parent, card IDs, other notes and conversation stay out of the prompt.
  A cloud assistant sends that data to the selected provider. The project
  cloud block applies before and during the assignment.
- Holder asks for a single sentence. On this device the model gets up to
  256 tokens to finish the reply, including its JSON punctuation.
  Holder accepts one JSON field, `summary`,
  with up to 512 Unicode characters of single-line text. It rejects extra
  fields, tags and Markdown links. The assistant cannot set the title,
  parent or metadata.
  Holder skips sources over 4,096 bytes including the title, empty titles,
  generated titles over 512 bytes and changes that would reorder other cards.
- A changed source is skipped. A changed parent ends the run. The ten-minute
  limit starts at preview and includes pauses. **Resume…** after a Git lock
  reuses the pending answer. **Stop**, **Revoke** or a restart ends permission.
  Completed Git saves remain and can sync to other devices.
- The authenticated daemon provides `POST /ai/summary-assignments/preview`,
  `POST /ai/summary-assignments/{assignment_id}/run`,
  `GET /ai/summary-assignments` and
  `POST /ai/summary-assignments/{assignment_id}/stop`. Only a summary
  confirmation can start or resume this work. Local MCP and assistant
  lookup tools cannot start assignments.

### Inspect an Assistant assignment

Open **Intelligence → Assignments** to find reviewed plans and delegated
work for the current project on this device. Choose a row to open that
assignment in **History**, even after a restart or after deleting the
conversation. Choose **Load older assignments** to go further back.
Opening or refreshing the list never calls a model or restarts work.

While a task is running, you can check its progress or choose **Stop**.
If a Git lock pauses it, clear the lock and choose **Resume…** to review
and confirm the remaining work. Restarting the daemon ends the permission.
You can still inspect the changes it saved.

When delegated work ends, choose **Inspect changes** in the Assistant to
open that assignment in project **History**. If you are in another project,
return to the one named in the Assistant first. The shortcut keeps your
card selected. Opening the record reads local history and leaves the
changes in place until you explicitly confirm an undo.

Choose **Show all assignments** to see the other records. You can also
open project **History** and choose **Assistant assignments** from the
filter, including after a restart. Each approved **Plan changes** selection
or delegated assignment appears once, even after a retry.
The entry shows the assistant, the local profile that approved the work,
when it was approved and how many changes and distinct cards were saved.

For delegated tags, **Inspect changes** groups notes by the tag added in
each recorded Git save. The titles come from those saves, so a later rename
or edit cannot move a note into another group. For example, if **#garden**
includes both **Peas** and **Invoice**, you can select just the save for
**Invoice**. Skipped notes and saves that Holder cannot verify appear under
**Other outcomes**. When a skipped note is still available, Holder labels
its current title separately because the assignment made no save for it.

For delegated links, **Inspect changes** shows source notes under the
destination with both ends named as they were at the save. If a save
cannot be loaded, use **Refresh History** to try again. To correct one
misplaced link, select its source and choose **Undo selected…**. The
preview shows current titles alongside the IDs. Removing the link leaves
the destination and unrelated links alone.

For summaries, **Inspect changes** groups new cards under the chosen parent
as it appeared at each save. Each row identifies its source separately.
Expand the change to read the saved text. **Undo selected…** offers to move
eligible new cards to Trash. The sources and parent stay in place.

For reviewed plans, choose **Inspect assignment**. Expand any individual
save to inspect its Git ID and the exact change to the card, including tags
and link destinations. If you used **Undo plan**, its saves appear alongside
the original changes. A blocked, skipped or unconfirmed change is labelled
separately. Check ordinary project history before acting on an unconfirmed
save. Inspecting an assignment does not contact the model or change a card.

Assignment history is local to the device that approved the plan. The index
and receipts live in `assistant-approvals.db`, separate from the project
database. Rebuilding the project database leaves them available as long as
that file and the original project ID remain. Another device gets individual
Git saves through sync. It cannot reconstruct the approvals from commit
messages. Older plans and a missing approval database leave only Git history.
When a receipt or a saved version is unavailable, Holder says so. For example,
rewriting Git history can remove an original save. Holder won’t substitute a
different commit. An encrypted project needs its key to read the saved contents.

The authenticated daemon exposes `GET /ai/assignments?project_id=…`.
Pass the previous page’s `next_cursor` as `cursor` for older assignments.
Each page holds up to 20 assignments. The endpoint is unavailable to MCP
clients and assistant lookup tools. History does not extend the time during
which an open review can apply or undo a plan.

### Undo an Assistant assignment from History

On the device and local profile that approved the work, open **Inspect
assignment** or **Inspect changes**. Stop active work before undoing it.
Tick individual saves and choose **Undo selected…**, or choose
**Undo assignment…** to review all remaining confirmed saves. The original
conversation can be closed or deleted. You can do this offline.

Read the preview before choosing **Confirm undo**. For a link, the preview
shows the destination's current title when available and its stable card ID
so you can distinguish cards with the same name. Expand a save to see the
original change. **Compare later changes** shows why Holder left a changed
card alone. If the project changed since the preview, refresh and preview
again. **Cancel** leaves the project alone.

- Holder can remove an added tag or link while keeping a later text edit. If
  someone removed the addition and put it back, Holder leaves it in place.
  This can also happen after sync. For example, another device may have
  edited the same note before it received the new tag. If the combined
  history includes that version without the tag, Holder may be unable to
  verify that the tag stayed on the note. Check the note before removing
  the tag by hand. Restoring an earlier body requires the Assistant's
  replacement text to have remained intact.
- New cards stay in the project unless you explicitly tick **Move … to
  Trash** for each one in the preview. If a creation depends on reversing
  other steps, cancel and select those steps too. Holder never adds them
  automatically. Later work, children, attachments and incoming links can
  prevent moving a card to Trash.
- Each reversal makes a new Git save, so it syncs like an ordinary edit.
  **Refresh History** to see those saves with the original assignment.
  Continue a partial undo here. The original review can no longer resume it.
- If Git is busy, wait for it to finish and preview the remaining saves
  again. A save interrupted with an unknown outcome needs investigation.
  Holder won't repeat it. Even if Git created a commit, a later database
  error may have rolled back the change. History keeps any known commit ID
  for inspection and marks the outcome unconfirmed.
- Undo requires the original save to be in the current project's history.
  After a history rewrite, an old save can still open locally even when
  Holder can no longer verify what happened since. The preview distinguishes
  a save outside the current history from an unavailable save. If Holder
  reaches the search limit (128 saves per card or 2,048 project commits)
  before finding the original, it reports too many later saves. In each
  case the change stays in place.

The authenticated daemon accepts `POST /ai/assignments/{assignment_id}/undo`.
Use `action: preview` with the project ID, selected original Git IDs in
`saves`, an empty `preview` string and empty `trash` list. For `action: undo`,
return the same selection, the preview value and only the creation save IDs
explicitly chosen for Trash. The daemon checks the assignment and current
versions again under the project lock. It never accepts replacement text or
new link targets here. Neither action contacts a provider or exposes a tool
to MCP or an assistant.

### Suggest tags and links

Open a saved card, choose an assistant and select **Plan → More → Suggest tags and links**.
You can add a request such as “Link to the watering schedule and suggest
missing garden tags.” The card is the source of every addition. Links point
from this card to another live card in the same project.

The chosen assistant receives your request, the saved title, body (up to
8 KiB) and tags, and up to six relevant titles and six suggested tag names
from Holder’s local matching. The project’s cloud block applies. The
suggestion run has no lookup or write tools. Destination previews are read
locally for review. They are never sent to the provider by this action.

Review up to eight suggestions and their reasons. You can edit tag names.
Invalid tags start unchecked. Inspect the source and destinations, choose
between same-titled cards by their IDs and contents, and uncheck anything
you want to leave out. **Apply selected** sends one
decision to the local daemon. **Discard** saves nothing.

Holder checks saved revisions again. If the source changed, inspect the
updated source before confirming again. Missing or changed destinations,
duplicates and existing additions are skipped. Each row shows the result.
A retry uses the original selection. If Holder cannot confirm a save, check
the card. Holder leaves the remaining additions unattempted even on retry.
**Undo additions** removes only what this batch added, while the source is
still at the recorded revision.
Later changes are kept. As with edits, undo is available until you dismiss
the review or close the window. Local MCP grants are independent.

## Dedicated project grants

Set `HOLDER_MCP_PROJECT` to one project ID and `HOLDER_MCP_TOKEN` to a
dedicated random bearer token (32 to 128 base64url characters) before
starting `holderd`. This replaces default access with a read-only grant for
the selected project. Leave `HOLDER_MCP_USE_DAEMON_AUTH` unset.

The selected project can be browsed with `list_cards` and searched with
`search_cards`. Use `get_card` for a card body, `get_card_metadata` for
metadata without the body, `get_card_breadcrumbs` for its position, and
`get_card_neighbours` for the cards edited just before and after it and
beside it.
Use `resolve_card_reference` to match an ID, eligible ID prefix, or exact
title. Set `request.scope` to `live`, `trashed`, or `either` and omit
`request.project_id` to use the granted project.
Use `list_card_milestones` for its dates and `list_project_tags` for tag
counts. Use `get_calendar` for milestones and card activity within a date
range, or `list_milestones_by_day` and `list_milestones_by_instant` to query
project milestones by date range and optional role. `list_card_links` and
`list_card_backlinks` return links whose endpoints both belong to the
selected project. `get_resource` reads
resource metadata, `list_resources` lists project resources, and
`list_resource_backlinks` finds links to a resource. Use `list_card_resources`
for attachments on a card. `list_trash` lists trashed cards. Omit `project_id`
to use the project configured for MCP.

Use `list_identities` to page through people or match a name or alias. Use
`get_identity` for the preferred name's claim ID and `get_claim` for its text.
`list_claims` returns assertions about an object or relationships involving it.
Both lists return at most 100 items per call. Pass a smaller `limit` to read less,
then supply `next_cursor` as `cursor` with the same filters to continue.
Use `search_identities` with `q` to find a person by the start of any word
in a name or alias, or by words from a linked card. For example, `Smi`
finds Alice Smith. A search for `Muller` can also return Müller. The
`matched_name.spelling_variant` flag indicates that a Latin accent or
apostrophe difference was ignored. Check the original spelling and ID,
especially when several people have similar names. The tool returns up to
20 people by default, with up to three matching cards per person.
If no live card linked to a person in the project contains the phrase,
Holder looks for all the words on one card in any order. For example,
`digitised manuscripts` can find “manuscripts digitised in Birmingham”.
When `phrase_match` is false, the words may be in different fields. Open
the card to check the wording. Check the excerpts and roles before choosing
a person. A mention alone does not establish expertise.
Use `list_identity_backlinks` to find the live cards that refer to a person.
Group links by `kind` and use `get_card` with each `source_id` to read the notes.
For example, a letter can have an `authored_by` link to Alice and an `about`
link to Bob. Both people must belong to the selected project.
Use `get_identity_group` to find which project records are currently
treated as the same person. Follow only `identity_ids` for membership.
The `matches` list also explains proposed, declined and disputed pairs.
Open proposal and decision IDs with `get_claim` before reporting why
records were linked. Keep the original ID when citing each source.
The group read returns all links together. For an unusually large group
that exceeds the MCP result limit, use the project HTTP endpoint.

For `list_project_history`, `list_card_history` and `list_resource_history`,
check `author.attribution`. Use the project Identity ID only when the
state is `resolved`. A display name can change. Keep the commit ID and
recorded name and email when citing a save. For a `mixed` card entry
inspect each save's own attribution and author time. If attribution is
absent, leave the contributor undecided.

The owner's next Git author and local preference are private. MCP exposes
neither `get_my_commit_author` nor `set_my_commit_author`. A published author
claim says nothing about what the next save on another device will use.

Use `list_git_contributors` to find who has contributed to this project's
Git history. Each page groups commits by person or unresolved author.
Follow `next_cursor` before reporting project totals. Keep anonymous saves
separate and check current project access independently.

Use `list_git_authors` to review the recorded author on each commit. Pass
the original `name`, `email` and `authored_at` to `resolve_git_author`.
Cite the commit ID and inspect the returned claim IDs with `get_claim`.
Leave ambiguous and unknown authors unresolved. Use `list_git_author_claims`
to check existing associations, including ones with a limited period.
Use `list_contributor_accounts` for explicit account claims in this project
at a given time. Compare IDs within the same service and host. These claims
do not prove who signed a commit or who can sync. A Git author field or a
matching login cannot prove account ownership.

Use `list_identity_attributions` with a confirmed person's ID to find their
works, or `list_resource_attributions` to find people on a work. Filter by
`creator`, `sender`, `recipient` or `depicted_person`. Each page holds at
most 100 claims. Follow the subject with `get_resource` and check any
cited claim with `get_claim`. Preserve disagreements between sources.

Use `list_identity_milestones` with the chosen `identity_id` to find meetings
and promises on live cards. For what Bob owes Alice, supply Bob's ID,
`role=responsible`, Alice's `counterpart_id` and `outcome=outstanding`.
Switch to `role=promised_to` for what Bob is waiting for from Alice.
Omit date filters to keep undated promises. To find recorded meetings,
use `role=participant`, `kind=meeting` and `date_role=occurred` with
`last_day` or `last_instant` for the latest matching dates first.
A search by day leaves out meetings dated with a time, and a search by
instant leaves out those with only a day. Before saying when two people last
met, do both and compare.
Use the returned `card_id` with `get_card` and cite the `milestone_id`.
Pages contain up to 100 results. Continue with the same filters and
`next_cursor` as `cursor`.

Use `get_identity_briefing` for a single read before a meeting. Supply the
person's ID plus `since`, `as_of` and `until` as RFC 3339 timestamps with
whole seconds and offsets. The requested project must match the grant.
If the caller supplies a second, confirmed person as `viewer_id`, the
meetings and promises must involve both. The tool has no access to the
owner's private identity choice. Without a viewer, avoid calling a
promise “yours”.

Check both `recorded_days` and `recorded_instants` before reporting the
latest recorded meeting. Check `unconfirmed_days` and `unconfirmed_instants`
for plans with starts from `since` up to but excluding `as_of`. Describe
them as planned meetings whose attendance is unknown. A start exactly
at `as_of` appears in `upcoming_instants`. A plan for that day without a
time appears in `upcoming_days`.

Each section has a separate `limit` (default 5, maximum 20). Report when
`more` lists omitted results. Cite the card and milestone or the Resource
and claim. A scheduled start is a plan. A `sender` claim on a paper does
not say whether the reader opened it. See the
[briefing sections](../../core/docs/identities.md#before-i-see-alice).

These tools can read personal details and evidence in the granted project.

`search_ai_messages` returns matching excerpts from AI conversations in that
project. Both search tools accept FTS5 queries and return at most 100 results
per call.

For owner access, set `HOLDER_MCP_USE_DAEMON_AUTH=1` and `HOLDER_MCP_PROJECT`
before starting the daemon, and leave `HOLDER_MCP_TOKEN` and
`HOLDER_MCP_ALLOW_WRITES` unset in the daemon environment. This mode accepts
the running daemon's REST bearer token and grants full MCP access within the
selected project. The token also grants REST access, so use this mode with
clients you trust with that credential. The token rotates on daemon restart.
Use the dedicated MCP token mode to delegate narrower access.

Use `list_project_history` or `list_card_history` to browse saved revisions
with a cursor. History pages default to 20 entries and accept up to 50.
`get_card_history_snapshot` and `compare_card_history` inspect a saved version
or compare changes within the granted project.

`list_cards` returns metadata and defaults to 50 cards. Keep the filters and
order unchanged when passing the next cursor. Listing and search accept up
to 100 results per call. Each tool call has a 256 KiB structured result limit.
The endpoint serves finite JSON responses.

Set `HOLDER_MCP_ALLOW_WRITES=1` before starting the daemon to let the
dedicated token also create, edit, move and tag cards, manage milestones, and add or
remove links within the selected project. The token can also create and edit
resource metadata, attach or detach resources, and move a card to Trash or
restore it. Trashing one card promotes its live children, and restoring the
card keeps those children in their new places. Write access also enables
`create_identity`, `set_preferred_name`, `add_claim`, `withdraw_claim`,
`propose_identity_match`, `decide_identity_match` and `add_resource_attribution`.
Only confirm a match the user has explicitly identified. Send the
proposal's claim ID and `review.decision` set to `confirm` or `decline`.
Use `withdraw_claim` on the decision or proposal to undo it. See the
[group rules](../../core/docs/identities.md#when-two-records-describe-one-person).

Use `confirm_git_author` only when the user has identified the exact
author name, email and person. Include the period if the address was
reused. Use `withdraw_claim` to retract a mistaken association.
For several pairs or a correction, show the affected commits, dates and
competing evidence before asking the user to confirm. Only then use
[`apply_git_author_review`](../../contract/interface/identities/README.md#confirming-a-contributor-review).
A conflict requires a fresh review and confirmation.
See the [Git author example](../../core/docs/identities.md#who-wrote-a-git-commit).

Only attribute a work to a person the user has
identified. A matching name alone is insufficient. To cite a credit, supply
the exact field, zero-based index and text from `get_resource`. A correction
with `replaces` withdraws the specified match. See the
[credit example](../../core/docs/identities.md#who-is-credited-on-a-resource).

Set `HOLDER_MCP_ALLOW_WRITES=full` to additionally allow subtree trashing,
permanent removal of individual trashed cards, and restoring a card from a
saved revision in the granted project. Restoring a parent trashed with its
subtree restores that card alone. Restoring a saved revision creates a new
commit and preserves prior history. Full access also allows deleting a
resource record and removing its card links in the granted project.
Stored file copies stay in their storage locations.

For card, resource, milestone, identity and claim creation, pass an optional
`idempotency_key` of up to 128 ASCII letters, digits, dots, hyphens or
underscores. Retry with the same key and arguments after a lost response.
Keys are scoped to the agent label, project and operation. A successful retry
returns the cached result or a receipt with the original object IDs after a
restart or cache eviction. An uncertain operation keeps its reservation.
Check the project before using a new key when the outcome is uncertain.
The daemon keeps request digests and receipts in `server/mcp-creations.db`
under the Holder data directory.

Set `HOLDER_MCP_AGENT_NAME` to label the configured token for auditing. The
default label is `local-agent`. Use up to 64 ASCII letters, digits, dots,
hyphens or underscores. Clients sharing the token share its label.
The daemon appends write attempts and outcomes to
`server/logs/mcp-audit.jsonl` under the Holder data directory. Events share a
daemon-generated audit ID and include successful object IDs and the eventual
outcome of queued attachment imports. The log records the configured label
and omits bearer tokens, card text and attachment bytes. If the daemon cannot
record a write attempt, it rejects the write. Attribution is available locally
in the daemon audit log.

`import_attachment` accepts up to 32 KiB of standard base64 file content,
a card ID, a configured storage location ID, and a portable ASCII filename.
It requires write access and returns a job ID. Poll `get_attachment_import`
for the outcome. `download_attachment` returns up to 128 KiB of verified file
bytes as standard base64, with the filename, media type and byte count.

## Connecting with explicit credentials

For a dedicated grant or owner access, launch the installed `holder-mcp`
executable with arguments `--port 11499` (use the running daemon's actual port)
and set `HOLDER_MCP_TOKEN` in that command's environment to the dedicated
token or, in owner mode, to the running daemon's REST bearer token. Supply
`--bind ::1` if the daemon is listening on IPv6 loopback. The bridge supports
`2026-07-28` clients and `2025-11-25` clients that use the initialization
handshake. Start and enable the selected daemon before connecting. The bridge
reports connection and authentication failures to the client over JSON-RPC.
