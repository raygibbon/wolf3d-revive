"""A12: headless Android-port contracts (virtual input, overlay, lifecycle,
storage and presentation boundary). Compiles the shared native sources; no
device, emulator, CLI arguments or proprietary WL6 data are required."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest
from audio_fixtures import audio_files
from test_engine import ROOT, fixtures


class AndroidTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sdk = Path(os.environ.get('SDL_SDK', ROOT.parent / 'cart/vendor/SDL'))
        if not (sdk / 'build/libSDL3.a').is_file():
            raise unittest.SkipTest('SDL SDK unavailable')
        cls.build = tempfile.TemporaryDirectory(prefix='w3r-android-build-')
        cls.addClassCleanup(cls.build.cleanup)
        cls.binary = Path(cls.build.name) / 'android-tests'
        flags = ['-std=c11', '-Wall', '-Wextra', '-Wpedantic', '-Wconversion', '-Wshadow', '-Werror', '-g',
                 '-DWOLF3D_DISPLAY_TEST']
        if os.environ.get('SANITIZE') == '1':
            flags += ['-fsanitize=address,undefined', '-fno-omit-frame-pointer']
        sources = sorted(p for p in (ROOT / 'src').rglob('*.c') if p.name != 'main.c')
        subprocess.run(shlex.split(os.environ.get('CC', 'gcc')) + flags +
                       ['-I' + str(ROOT / 'src'), '-I' + str(sdk / 'include'),
                        str(ROOT / 'tests/android_tests.c'), *map(str, sources),
                        str(sdk / 'build/libSDL3.a'), '-pthread', '-lm', '-o', str(cls.binary)], check=True)
        cls.env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy',
                       SDL_RENDER_DRIVER='software')

    def run_mode(self, mode, *args):
        result = subprocess.run([str(self.binary), mode, *args], env=self.env,
                                text=True, capture_output=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        self.assertEqual(result.stdout.strip().splitlines()[-1], 'ok')

    def test_virtual_input_sources_and_edges(self):
        self.run_mode('virtual')

    def test_touch_overlay_visibility_and_finger_ownership(self):
        self.run_mode('overlay')

    def test_gamepad_deadzone_and_transient_state(self):
        self.run_mode('controller')

    def test_full_width_touch_ids_and_suppression_window(self):
        self.run_mode('touch_tracker')

    def test_contextual_menu_and_weapon_pulses(self):
        self.run_mode('ui_context')

    def test_touch_overlay_setting_round_trip(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-config-') as directory:
            self.run_mode('touch_settings', directory + os.sep)

    def test_pause_aware_clock_and_lifecycle_input_clear(self):
        self.run_mode('lifecycle')

    def test_renderer_reset_recovers_presentation(self):
        self.run_mode('renderer_reset')

    def test_audio_pause_resume_clears_stale_pcm(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-audio-') as directory:
            data = Path(directory)
            fixtures(data, ui=True)
            audio_files(data)
            self.run_mode('audio_lifecycle', directory + os.sep)

    def test_wl6_storage_validation_and_saf_names(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-data-') as directory:
            self.run_mode('storage', directory + os.sep)

    def test_transactional_wl6_import_and_recovery(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-import-') as directory:
            self.run_mode('import', directory)

    def test_overlay_never_modifies_game_framebuffer(self):
        self.run_mode('presentation')


if __name__ == '__main__':
    unittest.main()
