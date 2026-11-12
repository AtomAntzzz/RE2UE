"""Run with Python for boundary checks, and inside UE for real ZIP mutation checks."""
import importlib.util
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import library_runtime

IN_EDITOR = 'unreal' in sys.modules or importlib.util.find_spec('unreal') is not None


class LibraryRuntimeTests(unittest.TestCase):
    def test_wrong_process_cannot_write(self):
        with self.assertRaisesRegex(RuntimeError, 'PID'):
            library_runtime.enable_types('unused.reassetlib', ['scn'], expected_pid=-1)

    @unittest.skipUnless(IN_EDITOR, 'Requires the actual UE process')
    def test_redirected_library_cannot_write(self):
        with patch.object(library_runtime, 'inspect_library', return_value={
            'redirected': True, 'physical_path': 'package-private-copy'
        }), self.assertRaisesRegex(RuntimeError, 'redirected'):
            library_runtime.enable_types('unused.reassetlib', ['scn'], expected_pid=os.getpid())

    @unittest.skipUnless(IN_EDITOR, 'Requires the actual UE process')
    def test_preserves_members_and_backup_and_noop(self):
        import unreal
        # Project Saved is outside the redirected AppData on the affected machine.
        with tempfile.TemporaryDirectory(dir=unreal.Paths.project_saved_dir()) as folder:
            package = Path(folder).resolve() / 'Test.reassetlib'
            metadata = {'GameName': 'Test', 'fileTypeWhiteList': ['mesh']}
            with zipfile.ZipFile(package, 'w') as archive:
                archive.writestr('Test/GameInfo_Test.json', json.dumps(metadata))
                archive.writestr('Test/catalog.tsv', b'original catalog\n')
                archive.writestr('Test/thumbnail.bin', bytes(range(256)))
            original = package.read_bytes()
            result = library_runtime.enable_types(package, ['scn'], expected_pid=os.getpid())
            self.assertEqual(result['after'], ['mesh', 'scn'])
            self.assertEqual(Path(result['backup']).read_bytes(), original)
            self.assertEqual(result['unchanged_members'], 2)
            updated = package.read_bytes()
            stamp = package.stat().st_mtime_ns
            result = library_runtime.enable_types(package, ['scn'], expected_pid=os.getpid())
            self.assertFalse(result['changed'])
            self.assertEqual(package.read_bytes(), updated)
            self.assertEqual(package.stat().st_mtime_ns, stamp)

    @unittest.skipUnless(IN_EDITOR, 'Requires the actual UE process')
    def test_empty_whitelist_remains_unrestricted(self):
        import unreal
        with tempfile.TemporaryDirectory(dir=unreal.Paths.project_saved_dir()) as folder:
            package = Path(folder).resolve() / 'Unrestricted.reassetlib'
            with zipfile.ZipFile(package, 'w') as archive:
                archive.writestr('GameInfo_Test.json', '{"fileTypeWhiteList": []}')
            original = package.read_bytes()
            result = library_runtime.enable_types(package, ['scn'], expected_pid=os.getpid())
            self.assertFalse(result['changed'])
            self.assertEqual(package.read_bytes(), original)


if __name__ == '__main__':
    unittest.main()
