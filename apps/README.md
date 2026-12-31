# Holder Apps

These are the apps people use to read, write and organise their cards. The Holder Team makes two:

- **[Desktop](desktop/gtk/)**, for Linux, macOS and Windows. It's built with GTK 4 and libadwaita, and talks to the Holder daemon on the same computer.
- **[Android](mobile/android/)**, for phones. It's built with Kotlin and Compose, and has Holder Core inside, so it needs no daemon.

They don't have to look or work the same. Each should suit the device it runs on.

Holder is an open framework, so yours could be next. An app can use the daemon's [HTTP API](../api/), as Desktop does, or build in [Holder Core](../core/) through its C API, as Android does.

## Screenshot and video evidence

Use the native GitHub CLI `--attach` option to upload screenshots and screen recordings to issues, pull requests and comments.

```bash
gh pr comment <number> --body "Description" --attach 'screenshot.png#The board with a card open'
```

- Requires GitHub CLI v2.99.0 or later.
- To put a picture in a certain place, refer to it in the text, such as `![The board](./board.png)`, and give the same file after `--attach`. A path in the text counts from the folder you run the command in. If the two don't match, the picture ends up at the bottom.
- Include descriptive alt text where appropriate. It goes after the `#`; without it, GitHub CLI uses the file's name.
- Screenshots are public, so check that no private cards, names or keys are showing.
- Do not commit temporary screenshots to the repository.
- Do not create dedicated screenshot branches, repositories, gists or release assets for review evidence.
- Do not use external image hosting or undocumented GitHub upload endpoints.
- If attachment support is unavailable, report the limitation rather than inventing an alternative upload mechanism.

Screenshots intended as permanent documentation, application assets or test fixtures are exempt from this policy.
