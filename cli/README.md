# holderctl

The command line client for the Holder daemon. `holderctl` talks to a running `holderd` over its HTTP API,
and `holderctl ensure` makes sure a compatible daemon is running (see
[`daemon/docs/ensure.md`](../daemon/docs/ensure.md)); client applications call that rather than starting a
daemon themselves.

It is also the reference client. Commands for working with Holder use only the documented HTTP contract
([`api/openapi.yaml`](../api/openapi.yaml) and [`api/docs/CLIENTS.md`](../api/docs/CLIENTS.md)), so its
source shows how any client can do the same. Only the lifecycle and admin commands (`ensure`, `start`,
`restart`, `database`) manage the daemon directly.

## Project IDs

New projects and their cards use UUIDv7 by default. Use `holderctl project new "My project" --id-scheme uuid4`
to generate IDs with no embedded timestamp. Existing projects keep their recorded scheme.

## Card hierarchy

```sh
holderctl move <card> --into <card>    # append as a child
holderctl move <card> --before <card>  # or --after <card>
holderctl move <card> --top-level      # append at the project's top level
holderctl trash <card>                 # its children move up a level
holderctl trash <card> --subtree       # its live descendants go to Trash too
holderctl repair --dry-run             # list cards hidden under missing or trashed parents
holderctl repair                       # make them reachable again
```

Cards are named by ID, an unambiguous ID prefix or an exact title. Placement, trash and repair rules live in
Holder Core; holderctl sends the request and reports the result.

## Sharing over GitHub

Manage who can work on a project whose Git remote is on GitHub:

```sh
holderctl github login                 # type the code it shows on github.com, on any device
holderctl github invite <username>
holderctl github requests --check      # devices asking to join
holderctl github approve <number>
holderctl github add request.holder --for <username>   # a request you were sent as a file
holderctl github devices               # those with access; remove-device <key-id> stops one
holderctl github remove <username>     # their access and their devices', nobody else's
holderctl github join                  # ask to add this device to a project shared with you
```

Syncing doesn't need any of this, and works with any Git host.

## Primary language for PDF translation

```sh
holderctl translation primary-language
holderctl translation primary-language fr
```

The first command prints the daemon's current target and the supported language tags.
The second saves French as the target for automatic PDF translation. Add `--json` to either
command for machine-readable output.
Use `holderctl translation primary-language fr --if-unset` to seed a new daemon while
preserving any saved choice.

## Layout

- `src/holderctl.cpp` - the entry point and command dispatch.
- `src/commands/` - one file per group of commands (`card`, `project`, `sync`, `ensure`, ...).

## Building

`holderctl` is built together with the daemon, by the CMake project in [`daemon/`](../daemon/), because it
links the same Holder Core library and shares its version:

```sh
cd daemon
./make.sh build Debug     # builds holderd and holderctl into daemon/build
```

The command tests live with the daemon's tests in `daemon/tests/` (`HolderCtl*_test.cpp`,
`MilestoneDateTime_test.cpp`), because they compile these sources and run against a real `holderd`.

## Shared code

The few platform files that `holderd` and `holderctl` both need are in [`common/`](../common/).
