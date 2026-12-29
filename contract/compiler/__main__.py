"""python -m compiler: check the contract, write its IR, or generate code from it."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from pydantic import ValidationError

from compiler.errors import ContractError
from generators.android.client import generate_android_client
from generators.common import Unsupported
from generators.core import CORE_PATHS, generate_core
from generators.core.card_types import PATH as CARD_TYPES_PATH
from generators.core.card_types import generate_card_types
from generators.core.emoji import PATH as EMOJI_PATH
from generators.core.emoji import generate_emoji
from generators.core.html_entities import PATH as HTML_ENTITIES_PATH
from generators.core.html_entities import generate_html_entities
from generators.core.stopwords import PATH as STOPWORDS_PATH
from generators.core.stopwords import generate_stopwords
from generators.daemon import DAEMON_PATHS, OPENAPI_PATHS, api_documents, generate_daemon
from generators.mcp import ASSET_POLICY_PATH as MCP_ASSET_POLICY_PATH
from generators.mcp import BINDINGS_PATH as MCP_BINDINGS_PATH
from generators.mcp import PATH as MCP_TOOLS_PATH
from generators.mcp import generate_mcp_asset_policy, generate_mcp_bindings, generate_mcp_tools
from generators.python import ADAPTER_SPEC_PATH as PYTHON_ADAPTER_SPEC_PATH
from generators.python import PATH as PYTHON_WORKSPACE_PATH
from generators.python import generate_python_adapter_spec, generate_python_workspace

from .ir import ContractView
from .pipeline import Compiler, ContractSource

CONTRACT = Path(__file__).resolve().parents[1]
REPOSITORY = CONTRACT.parent
COMMANDS = {
    "check": "report every problem in the contract, and fail if a generated file in core, Android, the daemon, api/ or Python is "
             "out of date",
    "ir": "write the contract's IR as JSON",
    "generate": "write every generated file into --output, a directory: core's C API, stopword and emoji tables, Android's Card and Project bridges, "
                "the daemon's routes, JSON codec and OpenAPI paths, MCP tool definitions, and the shared "
                "Python workspace API",
    "update": "write the generated files into their consuming projects",
}


def repository_files(ir: ContractView, files: dict[str, str]) -> dict[str, str]:
    """Every generated file the repository holds, by its path in the repository."""
    daemon = generate_daemon(ir)
    return {**{CORE_PATHS[name]: text for name, text in files.items()},
            CARD_TYPES_PATH: generate_card_types(ir),
            STOPWORDS_PATH: generate_stopwords(),
            EMOJI_PATH: generate_emoji(),
            HTML_ENTITIES_PATH: generate_html_entities(),
            **generate_android_client(ir),
            PYTHON_WORKSPACE_PATH: generate_python_workspace(ir),
            PYTHON_ADAPTER_SPEC_PATH: generate_python_adapter_spec(ir),
            MCP_TOOLS_PATH: generate_mcp_tools(ir),
            MCP_BINDINGS_PATH: generate_mcp_bindings(ir),
            MCP_ASSET_POLICY_PATH: generate_mcp_asset_policy(),
            **{DAEMON_PATHS[name]: daemon[name] for name in DAEMON_PATHS},
            **{OPENAPI_PATHS[name]: text for name, text in api_documents(ir, REPOSITORY).items()}}


def stale_files(files: dict[str, str]) -> list[str]:
    stale = []
    for path, text in files.items():
        target = REPOSITORY / path
        if not target.exists() or target.read_text(encoding="utf-8") != text:
            stale.append(path)
    return stale


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="python -m compiler", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter,
                                     epilog="\n".join(f"  {name}: {text}" for name, text in COMMANDS.items()))
    parser.add_argument("command", choices=list(COMMANDS))
    parser.add_argument("--root", type=Path, default=CONTRACT, help="the directory holding the contract package")
    parser.add_argument("--package", default="interface", help="the contract package's name")
    parser.add_argument("--output", type=Path, help="ir: a file instead of standard output; generate: a directory")
    args = parser.parse_args(argv)
    try:
        ir = Compiler().compile(ContractSource(args.root, args.package))
    except ContractError as error:
        print(error, file=sys.stderr)
        print(f"{len(error.problems)} problem(s) in the contract.", file=sys.stderr)
        return 1
    except ValidationError as error:
        print(f"The extractor produced invalid IR: {error}", file=sys.stderr)
        return 1
    if args.command == "ir":
        text = json.dumps(ir.model_dump(exclude_unset=True), indent=2, ensure_ascii=False) + "\n"
        if args.output:
            args.output.parent.mkdir(parents=True, exist_ok=True)
            args.output.write_text(text, encoding="utf-8")
        else:
            sys.stdout.write(text)
        return 0
    if args.command == "check" and (args.root.resolve(), args.package) != (CONTRACT, "interface"):
        return 0
    try:
        files = generate_core(ir)
    except Unsupported as error:
        print(f"The C generator does not support this yet: {error}", file=sys.stderr)
        return 1
    if args.command in ("check", "update"):
        try:
            files = repository_files(ir, files)
        except (Unsupported, ValueError) as error:
            print(f"A generated file cannot be written: {error}", file=sys.stderr)
            return 1
    if args.command == "check":
        stale = stale_files(files)
        for path in stale:
            print(f"{path} is out of date; run make -C contract update.", file=sys.stderr)
        return 1 if stale else 0
    if args.command == "generate":
        if not args.output:
            parser.error("generate needs --output, a directory")
        try:
            files = {**files, **generate_daemon(ir),
                     **{path.rsplit('/', 1)[-1]: text
                        for path, text in generate_android_client(ir).items()}}
            if (args.root.resolve(), args.package) == (CONTRACT, "interface"):
                files[Path(PYTHON_WORKSPACE_PATH).name] = generate_python_workspace(ir)
                files[Path(PYTHON_ADAPTER_SPEC_PATH).name] = generate_python_adapter_spec(ir)
                files[Path(MCP_TOOLS_PATH).name] = generate_mcp_tools(ir)
                files[Path(MCP_BINDINGS_PATH).name] = generate_mcp_bindings(ir)
                files[Path(MCP_ASSET_POLICY_PATH).name] = generate_mcp_asset_policy()
                files[Path(CARD_TYPES_PATH).name] = generate_card_types(ir)
                files[Path(STOPWORDS_PATH).name] = generate_stopwords()
                files[Path(EMOJI_PATH).name] = generate_emoji()
                files[Path(HTML_ENTITIES_PATH).name] = generate_html_entities()
        except (Unsupported, ValueError) as error:
            print(f"A generator does not support this yet: {error}", file=sys.stderr)
            return 1
        targets = {name: args.output / name for name in files}
    else:
        targets = {path: REPOSITORY / path for path in files}
    for name, text in files.items():
        targets[name].parent.mkdir(parents=True, exist_ok=True)
        targets[name].write_text(text, encoding="utf-8")
    return 0


if __name__ == "__main__":
    sys.exit(main())
