import json

import httpx
from test_library import holder_for, ok

from holder import DeviceRequest, MessageFile, MessageSummary

KEY = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIOMqqnkVzrm0SdG6UOoqKLsabgH5C9okWi0dh2l9GKJl"


def test_reading_a_message_says_what_it_is():
    requests = []

    def respond(request):
        requests.append(request)
        return ok({
            "id": "m-1",
            "type": "device.request",
            "created_at": 100,
            "project_name": "Notes",
            "from_device": "Pixel 6",
            "device_request": {"public_key": KEY, "device_name": "Pixel 6", "repository": "alice/notes"},
        })

    with holder_for(respond) as holder:
        summary = holder.messages.read("{\"format\": \"holder-message\"}")
    assert summary == MessageSummary(
        id="m-1",
        type="device.request",
        created_at=100,
        project_id=None,
        project_name="Notes",
        from_device="Pixel 6",
        device_request=DeviceRequest(public_key=KEY, device_name="Pixel 6", repository="alice/notes"),
    )
    assert requests[0].url.path == "/messages/read"
    assert json.loads(requests[0].content) == {"message": "{\"format\": \"holder-message\"}"}


def test_a_recovery_key_message_is_read_without_its_contents():
    def respond(request):
        return ok({"id": "m-2", "type": "recovery.key", "created_at": 1, "project_id": "p-0"})

    with holder_for(respond) as holder:
        summary = holder.messages.read("message")
    assert (summary.type, summary.project_id, summary.device_request) == ("recovery.key", "p-0", None)


def test_writing_a_device_request():
    requests = []

    def respond(request):
        requests.append(request)
        return ok({"id": "m-3", "message": "{...}", "file_name": "Pixel-6-key-request.holder"})

    with holder_for(respond) as holder:
        written = holder.messages.device_request(KEY + " bob@laptop", device_name="Pixel 6")
    assert written == MessageFile(id="m-3", text="{...}", file_name="Pixel-6-key-request.holder")
    assert requests[0].url.path == "/messages/device-request"
    assert json.loads(requests[0].content) == {
        "request": {"public_key": KEY + " bob@laptop", "device_name": "Pixel 6"},
    }


def test_empty_input_is_refused_before_any_request():
    import pytest

    with holder_for(lambda request: httpx.Response(500)) as holder:
        with pytest.raises(ValueError):
            holder.messages.read("")
        with pytest.raises(ValueError):
            holder.messages.device_request("")
