import json
import os
from urllib.request import Request, urlopen


def fixture_request(method: str, path: str, payload: dict | None = None):
    base_url = os.environ.get("HOLDER_INTEGRATION_BASE_URL", "").rstrip("/")
    auth_token = os.environ.get("HOLDER_INTEGRATION_AUTH_TOKEN", "")
    if not base_url or not auth_token:
        raise RuntimeError("Integration fixture requires the isolated Holder daemon connection")
    body = None if payload is None else json.dumps(payload).encode("utf-8")
    request = Request(
        f"{base_url}{path}",
        data=body,
        method=method,
        headers={
            "Authorization": f"Bearer {auth_token}",
            "Content-Type": "application/json",
        },
    )
    with urlopen(request, timeout=10) as response:  # nosec B310: isolated local daemon
        result = json.loads(response.read().decode("utf-8"))
    if not result.get("ok"):
        raise RuntimeError(f"Integration fixture request failed: {method} {path}")
    return result["data"]
