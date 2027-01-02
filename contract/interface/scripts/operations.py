"""Operations for the Python that runs scripts. Only the daemon installs one."""

from authoring import Contract
from authoring.routes import ErrorResponse

from .models import ScriptPython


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
