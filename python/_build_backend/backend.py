"""Prepare product-version metadata before building the Python package."""
import importlib.util
from pathlib import Path

PACKAGE = Path(__file__).resolve().parents[1]
path = PACKAGE / '_build_support.py'
spec = importlib.util.spec_from_file_location('_holder_build_support', path)
support = importlib.util.module_from_spec(spec)
spec.loader.exec_module(support)

globals().update(support.backend_hooks(PACKAGE, 'hatchling.build', preview=True))
