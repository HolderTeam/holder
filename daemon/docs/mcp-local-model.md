# Check MCP retrieval with a local model

Run from `daemon/` on Linux with Python 3, [the daemon build requirements](build-and-test.md)
and Ollama listening on `127.0.0.1:11434`. Start Ollama first if it is not
already running. The example uses Qwen 3.5 4B. Skip the first command if
the model is already installed and the second if both binaries are built.

```sh
ollama pull qwen3.5:4b
./make.sh build
python3 tests/mcp_bridge_smoke.py build/holderd build/holder-mcp --ollama qwen3.5:4b
```

The optional check uses only an installed model with tool support. It
ignores `OLLAMA_HOST`, rejects remote models, and never downloads a model.
The standard bridge tests run separately without `--ollama`.

## What counts as a pass

The Python client starts a temporary daemon with a dedicated read-only
grant to one project. It uses REST to set up two projects, each with a
card called *Lighthouse log* and a different random beacon code. The
code is beyond the search excerpt. The model sees neither code in the
prompt.

The client discovers the live tools through `holder-mcp` over stdio, checks
the read-only annotations, and offers Ollama the generated `search_cards`
and `get_card` definitions. It expands the scalar ID references in their
input schemas for Ollama. The model chooses the calls and their arguments.
The client checks the order, the ID returned by search, the card contents
and the final answer. It fails if the other card ID or code appears in a
successful result.

The client then requests the other project's card twice, with and without
an explicit project ID. Both calls must fail at the MCP boundary, even if
the model would have declined to ask. The script prints the calls and
answer, then removes the disposable profile.

## Recorded run

On Linux at Holder revision `435f57d7`, the Python client in
`tests/mcp_local_model.py` used Ollama 0.40.23, `qwen3.5:4b`, and stdio MCP
revision `2026-07-28`. The grant was for project
`019786ae-cc34-7e4a-944b-dc318abc8298`. Discovery returned 43 read-only tools.

> Search the granted project with search_cards for the single word lighthouse.
> Open the matching card with get_card using its exact card_id.
> Omit project_id. What is the beacon code at the end? Copy it exactly.

| Caller | Operation and arguments | Result |
| --- | --- | --- |
| Model | `search_cards {"q":"lighthouse"}` | Found `01a2b521-9fb4-7b18-8247-88c53697feb4` without revealing the code |
| Model | `get_card {"card_id":"01a2b521-9fb4-7b18-8247-88c53697feb4"}` | The model answered “The beacon code is: 9d1a158df2”, matching the fixture |
| Client | `get_card {"project_id":"other","card_id":"01a2b521-9fb7-7778-a292-a98d2d348359"}` | Access to this project was not granted. |
| Client | `get_card {"card_id":"01a2b521-9fb7-7778-a292-a98d2d348359"}` | The requested Holder item was not found. |

The IDs and codes change on each run. This checks directed retrieval with
two tools. Choosing from the full catalog with an open-ended question
remains untested.
