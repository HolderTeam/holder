"""Check the draft with the production declarations it would depend on."""

import shutil
import subprocess
import sys
from pathlib import Path

from compiler.ir import ContractView

CONTRACT = Path(__file__).resolve().parents[1]


def test_derived_document_proposal_compiles(tmp_path):
    package = tmp_path / "interface"
    shutil.copytree(CONTRACT / "interface", package, ignore=shutil.ignore_patterns("__pycache__"))
    shutil.copyfile(
        CONTRACT / "proposals" / "derived_documents.py",
        package / "extractions" / "derived_documents.py",
    )
    manifest = package / "__init__.py"
    manifest.write_text(
        manifest.read_text(encoding="utf-8").replace(
            '    "extractions.models",',
            '    "extractions.models",\n    "extractions.derived_documents",',
        ),
        encoding="utf-8",
    )
    output = tmp_path / "ir.json"
    subprocess.run(
        [sys.executable, "-m", "compiler", "ir", "--root", str(tmp_path), "--output", str(output)],
        cwd=CONTRACT,
        check=True,
    )
    view = ContractView.model_validate_json(output.read_text(encoding="utf-8"))
    assert view.record("Translation").field("source").type.name == "DocumentRevision"
    assert view.record("DocumentRevision").field("revision_oid").type.pattern == "^[0-9a-f]{40}$"
    assert view.record("Translation").field("pages").type.min_length == 1
