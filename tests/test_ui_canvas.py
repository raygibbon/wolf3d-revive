"""R2: shared 640x400 interface canvas and authoritative coordinate transforms."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest
from test_engine import ROOT


class UICanvasTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.build = tempfile.TemporaryDirectory(prefix='w3r-ui-canvas-')
        cls.addClassCleanup(cls.build.cleanup)
        cls.binary = Path(cls.build.name) / 'ui-canvas-tests'
        flags = ['-std=c11', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion',
                 '-Wshadow', '-Werror', '-g']
        if os.environ.get('SANITIZE') == '1':
            flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
        subprocess.run(shlex.split(os.environ.get('CC', 'gcc')) + flags +
                       ['-I' + str(ROOT / 'src'),
                        str(ROOT / 'tests/ui_canvas_tests.c'),
                        str(ROOT / 'src/engine/WL_UI_CANVAS.c'),
                        '-o', str(cls.binary)], check=True)

    def run_mode(self, *args):
        result = subprocess.run([str(self.binary), *args], text=True,
                                capture_output=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.strip().splitlines()[-1], 'ok')

    def test_geometry_and_transforms(self):
        self.run_mode('geometry')

    def test_canvas_base_drawing_and_conversion(self):
        self.run_mode('canvas')

    def test_native_design_primitives(self):
        self.run_mode('native')


if __name__ == '__main__':
    unittest.main()
