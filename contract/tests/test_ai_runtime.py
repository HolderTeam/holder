"""The generated AI dispatcher serves exactly the AI routes declared by the Python contract."""

import json
import re
from collections import Counter
from pathlib import Path

from generators.daemon.paths import route_pattern
from test_support.contract import extract

ROOT = Path(__file__).resolve().parents[2]


def dispatched_routes(header):
    source = (ROOT / "daemon/src/api/generated" / header).read_text(encoding="utf-8")
    routes = re.findall(
        r'if \(static const std::regex route\(("(?:\\.|[^"\\])*")\);\s*'
        r'method == "([A-Z]+)" && std::regex_match\(route_path, match, route\)\)', source)
    return [(method, json.loads(literal)) for literal, method in routes
            if json.loads(literal).startswith("^/ai/")]


def test_ai_dispatcher_routes_match_contract():
    actual = Counter(dispatched_routes("DaemonRoutes.h"))
    bindings = extract(ROOT / "contract", "interface")["http"]
    expected = Counter((binding["method"], route_pattern(binding["path"])[0])
                       for binding in bindings if binding["path"].startswith("/ai/"))
    assert actual == expected
