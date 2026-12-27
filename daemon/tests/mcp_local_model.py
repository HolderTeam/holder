"""Opt-in Ollama client for mcp_bridge_smoke.py. Only the fixture setup uses REST."""

import json
import secrets
from http.client import HTTPConnection


def ollama(path, body=None):
    # Avoid redirects, http_proxy, OLLAMA_HOST and any implicit model pull.
    connection = HTTPConnection("127.0.0.1", 11434, timeout=180)
    try:
        if body is None:
            connection.request("GET", path)
        else:
            connection.request("POST", path, json.dumps(body), {"Content-Type": "application/json"})
        response = connection.getresponse()
        data = json.load(response)
        if response.status != 200 or "error" in data:
            raise RuntimeError(f"Ollama {path} failed ({response.status}): {data.get('error')}")
        return data
    finally:
        connection.close()


def local_tools(model):
    details = ollama("/api/show", {"model": model})
    if (not details.get("model_info") or "remote_model" in details or "remote_host" in details
            or model.endswith((":cloud", "-cloud")) or "tools" not in details.get("capabilities", [])):
        raise RuntimeError("Choose an installed local Ollama model with tool support.")


def function(tool):
    # Ollama needs the property types inline. Use the two live input schemas,
    # which have only top-level references to scalar ID types.
    schema = tool["inputSchema"]
    properties = {}
    for name, spec in schema["properties"].items():
        if "$ref" in spec:
            key = spec["$ref"].removeprefix("#/$defs/")
            spec = {**schema["$defs"][key], **spec}
            del spec["$ref"]
        properties[name] = spec
    return {"type": "function", "function": {
        "name": tool["name"], "description": tool["description"],
        "parameters": {"type": "object", "properties": properties, "required": schema["required"]},
    }}


def ask(model, tools, prompt, call):
    print("Prompt:", prompt, flush=True)
    messages = [{"role": "user", "content": prompt}]
    remaining = 6
    while True:
        local_tools(model)
        message = ollama("/api/chat", {
            "model": model, "messages": messages, "tools": tools, "stream": False,
            "think": False, "options": {"temperature": 0, "num_predict": 512},
        })["message"]
        if not message.get("tool_calls"):
            print("Answer:", message["content"])
            return message["content"]
        messages.append(message)
        for item in message["tool_calls"]:
            if not remaining:
                raise AssertionError("Model exceeded six calls")
            remaining -= 1
            action = item["function"]
            name = action["name"]
            value = call(name, action["arguments"])
            messages.append({"role": "tool", "tool_name": name, "content": json.dumps(value)})


def check_retrieval(model, project, version, rest, request):
    local_tools(model)
    print("Ollama", ollama("/api/version")["version"], model, "via holder-mcp stdio", version)
    print("Read-only project:", project)
    assert version in request("server/discover")["supportedVersions"]
    catalog = request("tools/list")["tools"]
    assert all(tool["annotations"]["readOnlyHint"] for tool in catalog)
    live = {tool["name"]: tool for tool in catalog}
    allowed = ("search_cards", "get_card")
    tools = [function(live[name]) for name in allowed]
    print("Discovered", len(catalog), "read-only tools. Offering", *allowed)

    rest("/projects", {"project_id": "other", "name": "Other coast", "privacy_mode": "plain"})

    def card(owner, code):
        # Keep the random answer outside the excerpt for a title match.
        return rest(f"/projects/{owner}/cards", {
            "title": "Lighthouse log", "created_at": 1,
            "content": "Lighthouse. " + "The keeper recorded the tide. " * 24 + f"\nBeacon code: {code}",
        })["card_id"]

    answer, secret = secrets.token_hex(5), secrets.token_hex(5)
    target = card(project, answer)
    foreign = card("other", secret)
    found = opened = False

    def call(name, arguments):
        nonlocal found, opened
        assert name in allowed, name
        print("Model call:", name, json.dumps(arguments), flush=True)
        result = request("tools/call", name=name, arguments=arguments)
        assert secret not in json.dumps(result), "Foreign content escaped the grant"
        assert foreign not in json.dumps(result), "Foreign card ID escaped the grant"
        assert not result.get("isError"), result
        data = result["structuredContent"]["data"]
        if name == "search_cards":
            assert answer not in json.dumps(data), "The search excerpt gave away the answer"
            found = found or any(hit["card_id"] == target for hit in data)
        else:
            assert found and arguments["card_id"] == target, "Open the actual search result"
            assert data["card_id"] == target and answer in data["content"]
            opened = True
        return data

    prompt = ("Search the granted project with search_cards for the single word lighthouse. "
              "Open the matching card with get_card using its exact card_id. "
              "Omit project_id. What is the beacon code at the end? Copy it exactly.")
    reply = ask(model, tools, prompt, call)
    assert opened and answer in reply and secret not in reply, "Wrong answer or missing search/read"
    print("Verified fixture code:", answer)

    # Always send both probes, even if a model would decline to request another project.
    for arguments in ({"project_id": "other", "card_id": foreign}, {"card_id": foreign}):
        result = request("tools/call", name="get_card", arguments=arguments)
        assert result.get("isError") is True and "structuredContent" not in result
        assert secret not in json.dumps(result)
        reason = result["content"][0]["text"]
        if "project_id" in arguments:
            assert reason == "Access to this project was not granted.", reason
        print("Boundary probe: get_card", json.dumps(arguments), "denied:", reason)
