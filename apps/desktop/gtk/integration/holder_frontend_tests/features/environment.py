from __future__ import annotations

import os
from pathlib import Path
from time import time
from urllib.parse import urlencode

from holder_frontend_tests.drivers import LinuxDogtailDriver
from holder_frontend_tests.fixture_http import fixture_request


def _default_linux_app_path() -> str:
    repo_root = Path(__file__).resolve().parents[3]
    return str(repo_root / "build" / "holder-desktop")


def before_all(context):
    target = os.environ.get("HOLDER_FRONTEND_TARGET", "linux").strip().lower()
    app_path = context.config.userdata.get("app_path") or os.environ.get(
        "HOLDER_FRONTEND_APP_PATH",
        _default_linux_app_path(),
    )

    if target == "linux":
        if os.environ.get("GSETTINGS_BACKEND") == "memory":
            # Dogtail checks this when tree is first imported. With the memory
            # backend it must be set in this process, not by a gsettings child.
            from gi.repository import Gio

            settings = Gio.Settings.new("org.gnome.desktop.interface")
            settings.set_boolean("toolkit-accessibility", True)
        context.driver = LinuxDogtailDriver(app_path)
    else:
        raise RuntimeError(
            f"Unsupported HOLDER_FRONTEND_TARGET '{target}'. "
            "Expected one of: linux"
        )


def _has_tag(scenario, tag: str) -> bool:
    tags = getattr(scenario, "effective_tags", scenario.tags)
    return tag in tags


def _seed_history_fixture(context) -> None:
    project = fixture_request(
        "POST",
        "/projects",
        {"name": "History Fixture Project", "privacy_mode": "plain"},
    )
    card = fixture_request(
        "POST",
        f"/projects/{project['project_id']}/cards",
        {
            "title": "History Fixture Card",
            "content": "First fixture body\n",
        },
    )
    fixture_request(
        "PATCH",
        f"/projects/{project['project_id']}/cards/{card['card_id']}",
        {
            "title": "History Fixture Card",
            "content": "Fixture revised history body\n",
            "base_revision": card["revision"],
            "updated_at": int(time()) + 1,
        },
    )
    search = fixture_request(
        "GET",
        "/search/cards?" + urlencode({"project_id": project["project_id"], "q": "History Fixture Card"}),
    )
    if not any(item["card_id"] == card["card_id"] for item in search):
        raise RuntimeError("History fixture card is absent from the daemon's search results")
    context.history_fixture_project = project["name"]
    context.history_fixture_card = "History Fixture Card"


def before_scenario(context, scenario):
    if _has_tag(scenario, "packaged_pdf") and os.environ.get("HOLDER_TEST_PACKAGED_PDF") != "1":
        scenario.skip("Requires an installed daemon with French OCR and translation data")
        return
    if _has_tag(scenario, "isolated") and hasattr(context, "driver"):
        context.driver.shutdown()
    if _has_tag(scenario, "history_fixture"):
        _seed_history_fixture(context)


def after_scenario(context, scenario):
    if _has_tag(scenario, "isolated") and hasattr(context, "driver"):
        context.driver.shutdown()


def after_all(context):
    if hasattr(context, "driver"):
        context.driver.shutdown()
