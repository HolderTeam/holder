"""Operations for scripts on this computer, and the Python that runs them. Only the daemon has them.

A script that runs has a key of its own, which opens nothing under /scripts. So these routes stay together, and
none of them is an MCP tool.
"""

from typing import Annotated

from fastapi import Body, Path

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import ScriptDetails, ScriptList, ScriptPermission, ScriptPython, ScriptRun, ScriptRunDetails


def register(contract: Contract) -> None:
    @contract.route("GET", "/scripts/python", core=False)
    def get_script_python() -> ScriptPython:
        """Read whether the Python for scripts is installed."""

    @contract.route("POST", "/scripts/python/install", core=False, status=202, responses={
        503: {"model": ErrorResponse, "description": "There is no Python for this computer, or the daemon is stopping."},
    })
    def install_script_python() -> ScriptPython:
        """Install the Python for scripts, with Holder's library for it.

        It is downloaded, checked and kept among Holder's own files. Any other Python on the computer stays as it is.
        Poll the state to follow it. Installing it again when it is installed or being installed changes nothing.
        """

    @contract.route("POST", "/scripts/python/cancel", core=False)
    def cancel_script_python_install() -> ScriptPython:
        """Stop installing the Python for scripts. Nothing of it is kept. Without an install going on, nothing changes."""

    @contract.route("DELETE", "/scripts/python", core=False, responses={
        409: {"model": ErrorResponse, "description": "It is being installed."},
        503: {"model": ErrorResponse, "description": "Its files could not be removed."},
    })
    def remove_script_python() -> ScriptPython:
        """Remove the Python that Holder installed for scripts. Scripts themselves stay."""

    @contract.route("GET", "/scripts/projects/{project_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script."},
        503: {"model": ErrorResponse, "description": "The project can't be read now."},
    })
    def list_scripts(project_id: Annotated[str, Path()]) -> ScriptList:
        """List a project's scripts, by title, with whether each may run on this computer."""

    @contract.route("GET", "/scripts/projects/{project_id}/{card_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script."},
        503: {"model": ErrorResponse, "description": "The project can't be read now."},
    })
    def get_script(project_id: Annotated[str, Path()], card_id: Annotated[str, Path()]) -> ScriptDetails:
        """Read a script, whether it may run on this computer, and its runs here."""

    @contract.route("PUT", "/scripts/projects/{project_id}/{card_id}/permission", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script."}, 409: {"model": ErrorResponse, "description": "The script has other code now."},
        503: {"model": ErrorResponse, "description": "The project can't be read now."},
    })
    def allow_script(
        project_id: Annotated[str, Path()],
        card_id: Annotated[str, Path()],
        permission: Annotated[ScriptPermission, Body()],
    ) -> ScriptDetails:
        """Allow a script to run on this computer, with exactly this code.

        Only for a person's own decision, in Holder's window. Allowing doesn't sync, and any change to the code ends it.
        """

    @contract.route("DELETE", "/scripts/projects/{project_id}/{card_id}/permission", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script."},
        503: {"model": ErrorResponse, "description": "The project can't be read now."},
    })
    def forbid_script(project_id: Annotated[str, Path()], card_id: Annotated[str, Path()]) -> ScriptDetails:
        """Stop allowing a script on this computer, and stop it if it runs."""

    @contract.route("POST", "/scripts/projects/{project_id}/{card_id}/runs", core=False, status=202, responses={
        403: {"model": ErrorResponse, "description": "It isn't allowed on this computer as it is now."},
        404: {"model": ErrorResponse, "description": "There is no such script."},
        409: {"model": ErrorResponse, "description": "It is already running."},
        503: {"model": ErrorResponse, "description": "Python isn't installed, the project can't be read, or the daemon is stopping."},
    })
    def run_script(project_id: Annotated[str, Path()], card_id: Annotated[str, Path()]) -> ScriptRun:
        """Run a script that is allowed on this computer. Read the run to follow it."""

    @contract.route("GET", "/scripts/runs/{run_id}", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script or run."},
    })
    def get_script_run(run_id: Annotated[str, Path()]) -> ScriptRunDetails:
        """Read a run, the code it ran and what it has printed."""

    @contract.route("POST", "/scripts/runs/{run_id}/stop", core=False, responses={
        404: {"model": ErrorResponse, "description": "There is no such script or run."},
    })
    def stop_script_run(run_id: Annotated[str, Path()]) -> ScriptRunDetails:
        """Ask a run to stop. What it has done stays. A run that has ended doesn't change."""
