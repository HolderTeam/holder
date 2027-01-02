# Where does a new setting go?

For anyone adding a setting to the desktop app, person or bot. The aim is that
people can guess where a setting is, and that Holder works well for someone who
never opens this dialog.

## Does it need to be a setting?

Prefer a good default. Add a setting only when people who both use Holder as
intended would want different things.

## Which dialog?

| Who or what is it about? | Where it goes |
| --- | --- |
| You, in every project | **Preferences** (called **Settings** on macOS, Windows and Android) |
| One project | **Project Settings**, in the ⋮ menu beside the project |
| One card or document, now | Not a setting. Put it next to the card or document, such as **Translate** on an attachment, or in the card's own ⋮ menu (`card_menu` in `src/views/workspace_pane.vala`) and the one on the card in the list (`src/views/sidebar.vala`). Not in the ☰ menu |

Project Settings has three pages:

| Page | What belongs there |
| --- | --- |
| **Sharing** (`src/views/sharing_settings.vala`) | Who can work on the project, and inviting them |
| **Privacy** (`src/views/card_titles_section.vala`) | Who could read the project. The same for everybody in it |
| **Overrides** (`src/views/overrides_settings.vala`) | App settings that you want differently in this project |

Overrides are personal: they never change anything for the other people in the
project. A rule for everybody in the project is a project setting instead. The
page lists only what differs, so most projects have an empty one.

Also decide who has to see the value, as that decides where it is stored: only
this device, you on all your devices, or everybody in the project. Keys,
passwords and sign-ins go in the keyring, never in GSettings or Git. #499 has
the full list.

## Which category?

| Category | What belongs there |
| --- | --- |
| **Appearance** | How Holder looks: themes and fonts |
| **Editor** | How writing works: what the editor shows, and whitespace |
| **Languages** | Translation, and reading the text in scans |
| **Assistant** | Who answers, online services, and what the Assistant may do |
| **Scripts** | Python, which runs them, and later which scripts may run |
| **Sync** | Keeping copies on a server, your devices, and how changes are combined |
| **Privacy** | What Holder keeps, and who could read it |

Use an existing category, and an existing group in it if one fits. A category
can hold many settings, and the search finds single ones. Use the same names as
Android where the setting does the same thing. Discuss a new category in an
issue first.

## Every switch starts off

Off is how Holder normally behaves. Turning a switch on is an exception that
somebody chose, so name the switch after the exception:

| Instead of | Write |
| --- | --- |
| Show line numbers (starts on) | **Hide line numbers** |
| Show spell checking (starts on) | **Turn off spell checking** |

Name the GSettings key the same way, with `false` as its default. A test checks
that every switch in Preferences starts off.

## Wording

- Say what changes for the person, not how it works inside.
- Add a description only if the title isn't enough. If turning it on can lose
  something, say so there.

## Adding it

1. Add the key to `data/team.holder.Holder.gschema.xml` and
   `src/services/app_settings.vala`. A setting that the daemon owns, such as the
   primary language, is read and saved through its API instead.
2. Add the row to its category in `src/views/preferences_dialog.vala`, or in
   `src/views/languages_settings.vala` for Languages,
   `src/views/assistant_settings.vala` for Assistant and
   `src/views/scripts_settings.vala` for Scripts. Search finds it by its
   title and description, with nothing more to do.
3. Test in `tests/preferences_dialog_test.vala` that it is saved and applied.
4. If people could want it differently in one project, let them override it: add
   it to `choices()` in `src/views/overrides_settings.vala` with the same title,
   call `add_overrides()` after its row in Preferences, and read it with
   `ProjectOverrides.get_boolean()` wherever it is used. That is for
   switches in GSettings. The daemon keeps the primary language and **Never use
   online services**, also for each project.
5. Look at it, wide and narrow. Start the app without `GTK_THEME` set, as that
   variable turns off the app's normal styling.
