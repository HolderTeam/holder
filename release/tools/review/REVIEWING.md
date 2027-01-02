# How to review a PR

For anybody who reviews Holder's PRs, a person or an agent. The [scripts](README.md) do the tedious parts.

## The round

1. **Read what it's for.** `./show.sh PR`, and the issue it belongs to. Does it solve that, and nothing else besides?
2. **Read all of the change.** `./show.sh PR diff`. Then the code around it: who else calls this, and which other place needs the same change?
3. **Read the other reviews,** so that you add to them. If you disagree, say so and why.
4. **Test it together with the other open PRs.** `./join.sh all`, then `./test.sh`. Two PRs can be fine alone and break each other.
5. **Try it.** `./trial.py`. Do what the tests don't: a wrong order, an empty name, two people called Alice, a missing or damaged file, no network, two devices changing the same card.
6. **Post your review,** and say what you didn't check.
7. **Come back** when there are new commits. `./show.sh PR new` shows only those. Check that each point is solved, and that solving it broke nothing.

The author fixes, rejects or answers each point. A good reason is a fine answer to a review. A maintainer merges, not the reviewer.

## What matters most in Holder

- **Nothing a person wrote may get lost,** also when a program stops halfway, a disk is full or two devices change the same card.
- **The project's files are the truth.** The database must come back from them alone: `lose_database()` in `trial.py` tests that.
- **What is encrypted stays so:** in the files, in Git's history, on the server, in logs and in error messages.
- **One damaged file** should cost that file, not the project.
- **Work in the background** never holds up what a person is doing.
- **The same rule everywhere:** the desktop app, Android, `holderctl`, the API and the Python client. An API change starts in `contract/`.
- **Would somebody without our knowledge understand the text?** Buttons, errors and help say what happened and what to do.

## What tends to go wrong in a PR

- When one changes a function that others call, Git may see no clash with another PR where the compiler does. So join them, and build the tests too.
- When one adds an answer or a field to the API, GitHub's `API / Contract` compares it with `main`. `test.sh contract` doesn't.
- Something extra that a command looks up, such as a name, shouldn't make the whole command fail when it's missing. Try it with the record gone, as when it hasn't synced yet.
- After a menu entry or a tool was renamed, the help pages and the README may still have its old name.
- Two threads share one database connection, perhaps only in a test. That can crash on a Mac, now and then, as Apple's SQLite doesn't protect it; others usually do. Each thread needs its own.
- It was only tried with tidy text. Use what people really have: line breaks, other languages, a very long note, and an encrypted project as well as a plain one.

## Writing it

Start with who you are, as several reviewers may share a GitHub account. Then the result, in bold, so that nobody has to guess it:

```markdown
AI Review Jane

Read all of `4470a96ba`. **One thing first:**

**[P2] A missing name stops the whole briefing.** When Bob's record isn't there yet, `label()`
passes `not_found` on. Showing `(unnamed)` would solve it. Tried with a real daemon.

**Clean on Linux:** Core, the daemon and the desktop app, joined with `main` `8002ab93e` and #1246.
**Not tested by me:** a Mac and Windows.
```

- **P1** loses data, lets somebody in or breaks Holder. **P2** should be solved before merging. **P3** can wait. A **nit** is a matter of taste.
- For each point: what goes wrong, when, and what you'd do about it. Point at the file and line.
- Name the commit you read and the ones you tested with. A PR may have moved meanwhile.
- **Say "tried" only for what you ran,** in just that version. For the rest: "from reading".
- Keep it short. Approve as soon as what's left can wait.
- Only test data in logs and pictures, never anybody's own cards, names or keys.

Post it with `gh pr comment 1246 --body-file review.md`.

## When a test fails

- **Is it this PR?** Run it by itself, and then on `main`, several times each. Say how many of how many failed.
- **Is it chance?** Not if the same tests fail each time. Then look for what differs, such as the size of the screen, and don't blame a busy computer.
- **Is it known?** See the table below, and look for the test's name in the issues.
- **Read the log before you start a job again.** `./checks.py PR` shows the reason. A job without a runner, or a lost connection, just needs another go. A test that failed needs a reason.
- **Is it the newest commit?** Old runs stay visible for a while, and a new commit or label cancels the ones before.
- **No checks at all?** GitHub starts none for a PR that clashes with `main`.
- **A green result can mean nothing ran.** Look at the numbers: tests skip themselves when something they need is missing, and a wrong test name may run nothing.
- **A part that ends without a total has crashed,** and the last lines of a log may belong to another part. So look at each part's result. On a Mac, `~/Library/Logs/DiagnosticReports` says where it crashed.
- **A clean run on Linux says nothing about a Mac, Windows or Android.** Say which one you ran. [What tends to break only on Windows](WINDOWS.md#what-tends-to-break-only-on-windows) is worth a look from anywhere.

Tests that sometimes fail without the PR being at fault. Look at the issue before you believe it:

| | |
|---|---|
| Android, full-screen PDF: "The viewer never got the focus" | #1111 |
| Android, French PDF translation: the model's download takes too long | #912 |
| Android 14 (API 34), PDF viewer: a crash that mentions Scudo | #901 |
| Windows, terminal tool: timeout | #438 |
| Linux, `/app_views/workspace/code_blocks_quick`: only on a busy computer | |

## On a computer that others use too

- Work in a folder of your own, and never in somebody's checkout.
- Stop only programs that you started. Don't run the largest tests all at once.
- Ask before using a phone. Never use one that is somebody's own.
- Delete your builds when you're done.
