from importlib import import_module
from importlib.resources import files
from importlib.util import find_spec

import pytest

from holder import open_workspace


@pytest.fixture
def native():
    name = "holder._embedded._native"
    if find_spec(name) is None:
        pytest.skip("Requires an embedded Holder build")
    return import_module(name)


def test_native_context_releases_workspace_on_close_and_destruction(native, tmp_path):
    workspace = tmp_path / "workspace"
    schema = files("holder._embedded").joinpath("_schema.sql").read_text(encoding="utf-8")
    context = native.Context(str(workspace), schema)
    context.close()
    context.close()

    context = native.Context(str(workspace), schema)
    del context

    with open_workspace(workspace) as session:
        assert session.create_plain_project(name="Reopened")["name"] == "Reopened"


def test_failed_native_context_initialization_releases_workspace(native, tmp_path):
    workspace = tmp_path / "workspace"
    with pytest.raises(native.HolderError):
        native.Context(str(workspace), "invalid SQL;")

    # Remove the database created with the bad schema before reopening.
    (workspace / "server" / "holder.db").unlink(missing_ok=True)
    with open_workspace(workspace) as session:
        assert session.create_plain_project(name="Recovered")["name"] == "Recovered"
