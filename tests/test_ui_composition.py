"""R3: Enhanced startup/menu composition on the shared 640x400 canvas."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest
from test_engine import ROOT
from game_fixtures import finale_files


class UICompositionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sdk = Path(os.environ.get('SDL_SDK', ROOT.parent / 'cart/vendor/SDL'))
        if not (sdk / 'build/libSDL3.a').is_file():
            raise unittest.SkipTest('SDL SDK unavailable')
        cls.build = tempfile.TemporaryDirectory(prefix='w3r-ui-composition-')
        cls.addClassCleanup(cls.build.cleanup)
        cls.binary = Path(cls.build.name) / 'ui-composition-tests'
        flags = ['-std=c11', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion',
                 '-Wshadow', '-Werror', '-g', '-DWOLF3D_DISPLAY_TEST']
        if os.environ.get('SANITIZE') == '1':
            flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
        sources = sorted(p for p in (ROOT / 'src').rglob('*.c') if p.name != 'main.c')
        subprocess.run(
            shlex.split(os.environ.get('CC', 'gcc')) + flags +
            ['-I' + str(ROOT / 'src'), '-I' + str(sdk / 'include'),
             str(ROOT / 'tests/ui_composition_tests.c'), *map(str, sources),
             str(sdk / 'build/libSDL3.a'), '-pthread', '-lm', '-o', str(cls.binary)],
            check=True,
        )

    def test_startup_menu_composition(self):
        with tempfile.TemporaryDirectory(prefix='w3r-ui-composition-data-') as directory:
            root = Path(directory)
            data = root / 'data'
            data.mkdir()
            finale_files(data)
            env = dict(os.environ, SDL_VIDEODRIVER='dummy',
                       SDL_RENDER_DRIVER='software', SDL_AUDIODRIVER='dummy')
            result = subprocess.run([str(self.binary), str(data), str(root)],
                                    env=env, capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('Enhanced startup/menu composition', result.stdout)
