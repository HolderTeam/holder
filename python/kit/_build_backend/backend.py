"""Prepare product-version metadata, then delegate to the existing build backend."""
import importlib.util
from pathlib import Path
from shutil import copytree

PACKAGE = Path(__file__).resolve().parents[1]
shared = PACKAGE.parent / '_build_support.py'
path = shared if shared.is_file() else PACKAGE / '_build_support.py'
spec = importlib.util.spec_from_file_location('_holder_build_support', path)
support = importlib.util.module_from_spec(spec)
spec.loader.exec_module(support)

hooks = support.backend_hooks(PACKAGE, 'scikit_build_core.build')
build_prepared_sdist = hooks.pop('build_sdist')
globals().update(hooks)


def build_sdist(sdist_directory, config_settings=None):
    native = PACKAGE.parent / 'native'
    if shared.is_file() and native.is_dir():
        copytree(native, PACKAGE / 'native', dirs_exist_ok=True)
    return build_prepared_sdist(sdist_directory, config_settings)
