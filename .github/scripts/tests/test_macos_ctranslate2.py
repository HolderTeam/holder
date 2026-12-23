import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import urllib.error


SCRIPT = Path(__file__).resolve().parents[3] / "daemon/packaging/macos-ctranslate2.py"
SPEC = importlib.util.spec_from_file_location("macos_ctranslate2", SCRIPT)
RUNTIME = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(RUNTIME)


class MacosCTranslate2Test(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.inputs = RUNTIME.recipe()

    def pack_install(self):
        staged = self.root / "staged"
        for name in RUNTIME.REQUIRED_FILES:
            path = staged / "install" / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(name)
        library = staged / "install/lib/libctranslate2.4.dylib"
        library.rename(library.with_name("libctranslate2.4.9.1.dylib"))
        library.symlink_to("libctranslate2.4.9.1.dylib")
        release = self.root / "release"
        RUNTIME.pack(staged, release, self.inputs)
        return (release / RUNTIME.INDEX).read_bytes(), (release / RUNTIME.ARCHIVE).read_bytes()

    def test_round_trip_restores_a_relocatable_install(self):
        index, archive = self.pack_install()
        restored = self.root / "restored"
        with patch.object(RUNTIME, "read_asset", side_effect=[index, archive]) as fetch:
            self.assertTrue(RUNTIME.restore(restored, self.inputs))
        library = restored / "install/lib/libctranslate2.4.dylib"
        self.assertTrue(library.is_symlink())
        self.assertEqual(library.read_text(), "lib/libctranslate2.4.dylib")
        for call, name in zip(fetch.call_args_list, (RUNTIME.INDEX, RUNTIME.ARCHIVE), strict=True):
            self.assertTrue(call.args[0].endswith(f"/{RUNTIME.release_tag(self.inputs)}/{name}"))

    def test_missing_index_or_archive_falls_back(self):
        index, _ = self.pack_install()
        for responses in ([None], [index, None]):
            with patch.object(RUNTIME, "read_asset", side_effect=responses):
                self.assertFalse(RUNTIME.restore(self.root / "restored", self.inputs))
        self.assertFalse((self.root / "restored").exists())

    def test_transport_failures_fall_back(self):
        url = "https://example.invalid/index"
        for error in (TimeoutError(), urllib.error.HTTPError(url, 503, "Unavailable", {}, None)):
            with patch.object(RUNTIME.urllib.request, "urlopen", side_effect=error):
                self.assertIsNone(RUNTIME.read_asset(url))

    def test_wrong_recipe_or_damaged_archive_is_fatal(self):
        index, archive = self.pack_install()
        wrong_recipe = json.dumps(json.loads(index) | {"recipe": {}}).encode()
        for responses in ([wrong_recipe], [index, archive + b"extra bytes"]):
            with patch.object(RUNTIME, "read_asset", side_effect=responses):
                with self.assertRaises(ValueError):
                    RUNTIME.restore(self.root / "restored", self.inputs)
        self.assertFalse((self.root / "restored").exists())

    def test_recipe_changes_use_a_different_tag(self):
        changed = self.inputs | {"deployment_target": "16.0"}
        self.assertNotEqual(RUNTIME.release_tag(self.inputs), RUNTIME.release_tag(changed))
