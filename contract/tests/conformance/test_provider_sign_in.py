"""Exercise provider sign-in against a disposable daemon without contacting the provider."""

import json
import os
from urllib.parse import parse_qs, urlencode, urlsplit
from urllib.request import urlopen

import pytest

from holder_http import Daemon
from interface.ai.models import AiProviderAccountsResponse, AiProviderSignInResponse


def test_provider_sign_in_cancellation_and_account_list():
    binary = os.environ.get("HOLDER_DAEMON")
    if not binary:
        pytest.skip("set HOLDER_DAEMON to exercise the provider sign-in flow")
    daemon = Daemon(binary)
    provider = "/ai/providers/chadjeopardy"
    try:
        def sign_in(method, path):
            status, response = daemon.request(method, path)
            assert status == 200, response
            return AiProviderSignInResponse.model_validate(response, strict=True).data

        pending = sign_in("POST", f"{provider}/sign-in")
        assert pending.status == "pending"
        assert pending.authorization_url
        attempt = f"{provider}/sign-in/{pending.id}"
        assert sign_in("GET", attempt) == pending
        assert sign_in("POST", f"{provider}/sign-in") == pending
        status, response = daemon.request("POST", f"{provider}/sign-in?account=different")
        assert status == 409
        assert pending.id in response["error"]["message"]
        status, _ = daemon.request("POST", f"{provider}/sign-in?mode=consent")
        assert status == 400

        params = parse_qs(urlsplit(pending.authorization_url).query)
        callback = urlsplit(params["redirect_uri"][0])
        assert callback.hostname == "127.0.0.1" and callback.path == "/auth/callback"
        query = urlencode({"state": params["state"][0], "error": "access_denied"})
        with urlopen(f"{callback.geturl()}?{query}", timeout=5) as returned:
            assert returned.status == 200
            assert returned.headers["Cache-Control"] == "no-store"
        cancelled = sign_in("GET", attempt)
        assert cancelled.status == "cancelled"
        assert cancelled.authorization_url is None

        pending = sign_in("POST", f"{provider}/sign-in")
        cancelled = sign_in("DELETE", f"{provider}/sign-in/{pending.id}")
        assert cancelled.status == "cancelled"
        status, response = daemon.request("GET", f"{provider}/accounts")
        assert status == 200, response
        assert AiProviderAccountsResponse.model_validate(response, strict=True).data == []
        status, _ = daemon.request("GET", f"{provider}/plan/models")
        assert status == 503
        status, response = daemon.request(
            "POST",
            "/ai/runs",
            json.dumps({"prompt": "Question", "provider": "chadjeopardy", "cloud_auth": "plan"}).encode(),
        )
        assert status == 503
        assert response["error"]["code"] == "provider_sign_in_required"
        status, response = daemon.request(
            "PUT", "/ai/providers/settings", b'{"provider":"chadjeopardy","enabled":false}'
        )
        assert status == 200, response
        # That switch is the API key's. The plan has its own.
        status, response = daemon.request("GET", f"{provider}/plan/models")
        assert response["error"]["code"] == "provider_sign_in_required"
        status, response = daemon.request(
            "PUT", "/ai/providers/settings", b'{"provider":"chadjeopardy-plan","enabled":false}'
        )
        assert status == 200, response
        status, response = daemon.request("GET", f"{provider}/plan/models")
        assert status == 503
        assert response["error"]["code"] == "cloud_provider_disabled"
        status, response = daemon.request(
            "POST",
            "/ai/runs",
            b'{"prompt":"Question","provider":"chadjeopardy","cloud_auth":"plan"}',
        )
        assert status == 503
        assert response["error"]["code"] == "cloud_provider_disabled"
    finally:
        daemon.close()
