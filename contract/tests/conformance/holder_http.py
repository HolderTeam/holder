"""The daemon's HTTP routes for the contract's operations, for the conformance tests.

Daemon starts a disposable holderd on temporary directories; Http calls the contract's operations
on it through their routes in each domain's operations.py, taking and returning values as
test_support.values describes them, as holder_capi.Core does through the C API. A route the
contract does not have yet sets up a project.

Http checks every response from a contract route against what the route declares, before reading
it: a status the route declares, and a body that its Pydantic model accepts, strictly: the route's
envelope on success, and on failure an ErrorResponse naming one of the route's error kinds, with
that kind's status.
"""

from __future__ import annotations

import atexit
import http.client
import json
import os
import shutil
import subprocess
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path
from typing import Any

from fastapi.routing import APIRoute
from pydantic import ValidationError

from authoring.routes import Contract, ErrorResponse
from generators.core.abi import snake
from holder_capi import OperationError, Unrepresentable

# HTTP error codes without a corresponding declared error kind and their statuses.
CODES = {"invalid_argument": "InvalidArgument", "internal_error": "Runtime"}
STATUSES = {"InvalidArgument": 400, "Runtime": 500}


class Nonconforming(AssertionError):
    """A response its route does not declare."""


class HttpOperationError(OperationError):
    def __init__(self, kind: str, message: str, code: str):
        super().__init__(kind, message)
        self.code = code


def validate_target_rejection(target: str, media_type: str, raw: bytes) -> str:
    """Check a 414 response against the daemon's documented transport limit."""
    if len(target) <= 128 * 1024:
        raise Nonconforming(f"414 for a request target of only {len(target)} wire bytes")
    if media_type != "application/json":
        raise Nonconforming(f"414 as {media_type}, not application/json")
    try:
        payload = ErrorResponse.model_validate_json(raw, strict=True)
    except ValidationError as error:
        raise Nonconforming(f"414 with an invalid ErrorResponse: {error}") from None
    if payload.error.code != "uri_too_long":
        raise Nonconforming("414 without the uri_too_long error code")
    return payload.error.message


class Daemon:
    """A holderd of its own, on directories of its own, until close."""

    def __init__(self, binary: str):
        self.directory = Path(tempfile.mkdtemp(prefix="holder-conformance-daemon-"))
        self.binary_path = Path(binary).resolve()
        self._start()

    def _start(self) -> None:
        environment = {**os.environ}
        if library_path := environment.pop("HOLDER_DAEMON_LIBRARY_PATH", None):
            environment["LD_LIBRARY_PATH"] = library_path
        for variable, name in (("XDG_DATA_HOME", "data"), ("XDG_CONFIG_HOME", "config"),
                               ("XDG_CACHE_HOME", "cache"), ("HOLDER_PROJECTS_ROOT", "projects"),
                               ("HOLDER_TEST_KEYSTORE_DIR", "keystore")):
            environment[variable] = str(self.directory / name)
        binary_path = self.binary_path
        self.log = (self.directory / "daemon.log").open("a")
        # The binary's build directory supplies its resources in a development build.
        self.process = subprocess.Popen([str(binary_path), "--bind", "127.0.0.1", "--port", "0"],
                                        cwd=os.environ.get("HOLDER_DAEMON_CWD", str(binary_path.parent.parent)),
                                        env=environment, stdout=self.log, stderr=self.log)
        info_path = self.directory / "data/holder/server/holder.json"
        deadline = time.monotonic() + 20
        while True:
            if self.process.poll() is not None:
                raise RuntimeError(f"holderd exited during startup; see {self.directory / 'daemon.log'}")
            try:
                info = json.loads(info_path.read_text())
                self.url = f"http://127.0.0.1:{info['port']}"
                self.token = info["auth_token"]
                if self.request("GET", "/health")[0] == 200:
                    break
            except (OSError, ValueError, KeyError):
                pass
            if time.monotonic() >= deadline:
                raise RuntimeError("holderd did not become healthy")
            time.sleep(0.05)

    def exchange(self, method: str, target: str, body: bytes | None = None) -> tuple[int, str, bytes]:
        """Send a request; its response's status, media type and body, whatever the status."""
        request = urllib.request.Request(self.url + target, data=body, method=method,
                                         headers={"Authorization": f"Bearer {self.token}",
                                                  "Content-Type": "application/json"})
        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                return response.status, response.headers.get_content_type(), response.read()
        except (ConnectionError, http.client.HTTPException) as error:
            self.log.flush()
            tail = (self.directory / "daemon.log").read_text(errors="replace").splitlines()[-15:]
            raise RuntimeError(f"holderd did not answer {method} {target}: {error}\n" + "\n".join(tail)) from None
        except urllib.error.HTTPError as error:
            return error.code, error.headers.get_content_type(), error.read()

    def request(self, method: str, target: str, body: bytes | None = None) -> tuple[int, Any]:
        """Send a request; its response's status and JSON body, for routes the contract does not have."""
        status, _, raw = self.exchange(method, target, body)
        try:
            return status, json.loads(raw or b"null")
        except ValueError:
            return status, {"error": {"code": f"http_{status}", "message": raw.decode("replace")}}

    def _stop(self) -> None:
        if self.process.poll() is None:
            self.process.terminate()
        try:
            self.process.wait(timeout=10)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait(timeout=5)
        self.log.close()

    def restart(self) -> None:
        """Restart with the same database, projects, and key store."""
        self._stop()
        self._start()

    def close(self) -> None:
        self._stop()
        shutil.rmtree(self.directory, ignore_errors=True)


_shared: Daemon | None = None


def shared_daemon(binary: str) -> Daemon:
    """The one holderd the HTTP tests share, started on first use and stopped at exit."""
    global _shared
    if _shared is None:
        _shared = Daemon(binary)
        atexit.register(_shared.close)
    return _shared


def text(value: Any) -> str:
    """A path or query value, percent-encoded; bytes pass as they are, for text that is not UTF-8."""
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return str(value)
    return urllib.parse.quote(value, safe="")


class Http:
    def __init__(self, ir: dict[str, Any], contract: Contract, daemon: Daemon, *,
                 legacy_bad_request_operations: tuple[str, ...] = ()):
        self.daemon = daemon
        self.legacy_bad_request_operations = legacy_bad_request_operations
        self.bindings = {b["operation"]: b for b in ir["http"]}
        self.kinds = {**CODES, **{snake(e["name"]): e["name"] for e in ir["errors"]}}
        self.routes = {r.endpoint.__name__: r for r in contract.router.routes if isinstance(r, APIRoute)}
        self.errors = {o.function.__name__: {e.__name__ for e in o.errors} | set(STATUSES)
                       for o in contract.operations}
        self.statuses = {**STATUSES, **{e.__name__: s for e, s in contract.statuses.items()}}

    def close(self) -> None:
        """The daemon outlives each run; Daemon.close stops it."""

    def error_kind(self, operation: str | None, code: str) -> str | None:
        if code == "bad_request" and operation in self.legacy_bad_request_operations:
            return "InvalidArgument"
        return self.kinds.get(code)

    def expect(self, status: int, payload: Any, *, operation: str | None = None) -> Any:
        if 200 <= status < 300 and payload.get("ok") is True:
            return payload["data"]
        code = payload.get("error", {}).get("code", f"status {status}")
        raise HttpOperationError(self.error_kind(operation, code) or code,
                                 payload.get("error", {}).get("message", ""), code)

    def create_project(self, name: str) -> str:
        body = json.dumps({"name": name, "privacy_mode": "plain"}).encode()
        return self.expect(*self.daemon.request("POST", "/projects", body))["project_id"]

    def serves(self, operation: str) -> bool:
        """Whether the daemon has a route for the operation; operations only core's C API has do not."""
        return operation in self.bindings

    def call(self, operation: str, **arguments: Any) -> Any:
        """Call an operation; raises OperationError with the error kind's name when it fails."""
        binding = self.bindings[operation]
        path = binding["path"]
        for name in binding["path_parameters"]:
            value = arguments.get(name, ...)
            if value is ... or value is None or value in ("", b""):
                raise Unrepresentable(f"{name} has no place in the path")
            path = path.replace("{" + name + "}", text(value))
        query = [f"{name}={text(arguments[name])}" for name in binding["query"]
                 if arguments.get(name, None) is not None]
        target = path + ("?" + "&".join(query) if query else "")
        body = None
        if "body" in binding:
            value = arguments.get(binding["body"], ...)
            if value is ...:
                raise Unrepresentable("a request body is required")
            try:
                body = json.dumps(value).encode()
            except TypeError as error:  # bytes, which JSON cannot carry
                raise Unrepresentable(str(error)) from None
        status, media_type, raw = self.daemon.exchange(binding["method"], target, body)
        if status == 414:
            raise Unrepresentable(validate_target_rejection(target, media_type, raw))
        return self.expect(status, self.conforming(operation, status, media_type, raw), operation=operation)

    def conforming(self, operation: str, status: int, media_type: str, raw: bytes) -> Any:
        """The response's JSON, after checking it is one the operation's route declares."""
        route = self.routes[operation]
        where = f"{operation} answered {status}"
        if status not in {route.status_code, *route.responses}:
            raise Nonconforming(f"{where}, a status its route does not declare: {raw[:200]!r}")
        if media_type != "application/json":
            raise Nonconforming(f"{where} as {media_type}, not application/json")
        success = 200 <= status < 300
        model = route.response_model if success else ErrorResponse
        try:
            model.model_validate_json(raw, strict=True)
        except ValidationError as error:
            raise Nonconforming(f"{where} with what is not its {model.__name__}: {error}\n{raw[:500]!r}") from None
        payload = json.loads(raw)
        if success:
            return payload
        kind = self.error_kind(operation, payload["error"]["code"])
        if kind not in self.errors[operation]:
            raise Nonconforming(f"{where} with {payload['error']['code']}, not one of its error kinds")
        if status != self.statuses[kind]:
            raise Nonconforming(f"{where} with {kind}, whose status is {self.statuses[kind]}")
        return payload
