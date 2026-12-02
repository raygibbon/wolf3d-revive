"""A12: headless Android-port contracts (virtual input, overlay, lifecycle,
folder/file-picker configuration, SAF name discovery, storage and presentation
boundary). Compiles the shared native sources; no device, emulator, CLI
arguments or proprietary WL6 data are required."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import unittest
from audio_fixtures import audio_files
from game_fixtures import finale_files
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
                 '-DWOLF3D_DISPLAY_TEST', '-DWOLF3D_TOUCH_SETTINGS_TEST', '-DWOLF3D_TOUCH_COMPOSITION_TEST']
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

    def test_controller_setup_profiles_and_native_geometry(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-setup-') as directory:
            self.run_mode('controller_setup', directory + os.sep)

    def test_touch_overlay_visibility_and_finger_ownership(self):
        self.run_mode('overlay')

    def test_touch_geometry_and_independent_composition(self):
        self.run_mode('overlay_geometry')

    def test_touch_turn_reaches_classic_and_modern_gameplay(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-turn-') as directory:
            root = Path(directory)
            data = root / 'data'
            slots = root / 'slots'
            data.mkdir()
            slots.mkdir()
            finale_files(data)
            self.run_mode('touch_gameplay', str(data), str(slots))

    def test_touch_menu_settings_and_input_dispatch(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-menu-') as directory:
            data = Path(directory)
            finale_files(data)
            self.run_mode('touch_menu', str(data))

    def test_touch_use_reaches_original_world_actions(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-use-') as directory:
            root = Path(directory)
            data = root / 'data'
            slots = root / 'slots'
            data.mkdir()
            slots.mkdir()
            finale_files(data)
            self.run_mode('touch_use', str(data), str(slots))

    def test_layout_editor_save_cancel_reset_and_lifecycle(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-layout-') as directory:
            data = Path(directory)
            finale_files(data)
            self.run_mode('layout_editor', str(data))

    def test_gamepad_deadzone_and_transient_state(self):
        self.run_mode('controller')

    def test_full_width_touch_ids_and_suppression_window(self):
        self.run_mode('touch_tracker')

    def test_contextual_menu_and_weapon_pulses(self):
        self.run_mode('ui_context')

    def test_touch_tuning_and_aim_region(self):
        self.run_mode('touch_tuning')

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

    def test_native_saf_picker_and_app_side_validation(self):
        source = (ROOT / 'src/platform/android_data.c').read_text()
        self.assertNotIn('SDL_ShowOpenFolderDialog', source)
        self.assertNotIn('SDL_ShowOpenFileDialog', source)
        self.assertIn('SAF_REQUEST_GAME_DATA_TREE', source)
        self.assertIn('Java_com_gibbyte_wolf3drevive_Wolf3DActivity_nativeOnGameDataTree', source)
        self.assertIn('"showGameDataFolderPicker"', source)
        self.assertIn('"android/provider/DocumentsContract"', source)
        self.assertIn('"isTreeUri"', source)
        self.assertIn('"buildChildDocumentsUriUsingTree"', source)
        self.assertIn('NewStringUTF(env, "document_id")', source)
        self.assertIn('NewObjectArray(env, 3, string_class, NULL)', source)
        self.assertIn('AndroidData_MatchRequiredName(name, canonical)', source)
        header = (ROOT / 'src/platform/android_data.h').read_text()
        self.assertIn('int AndroidData_MatchRequiredName(const char *name, '
                      'char canonical[ANDROID_DATA_NAME_MAX]);', header)
        matcher = source.split('int AndroidData_MatchRequiredName', 1)[1].split('\n}', 1)[0]
        self.assertIn('AndroidData_CanonicalName(name, canonical);', matcher)
        self.assertIn('KnownIndex(canonical)', matcher)
        required = source.split('static const char *const required_files[] = {', 1)[1].split('};', 1)[0]
        for name in ('AUDIOHED.WL6', 'AUDIOT.WL6', 'GAMEMAPS.WL6', 'MAPHEAD.WL6',
                     'VGADICT.WL6', 'VGAGRAPH.WL6', 'VGAHEAD.WL6', 'VSWAP.WL6'):
            self.assertIn('"' + name + '"', required)
        self.assertIn('CA_ValidateDirectory(stage)', source)
        self.assertIn('CA_ValidateDirectory(private_dir)', source)

        java = (ROOT / 'android/java/com/gibbyte/wolf3drevive/Wolf3DActivity.java').read_text()
        self.assertIn('extends SDLActivity', java)
        self.assertIn('Intent.ACTION_OPEN_DOCUMENT_TREE', java)
        self.assertIn('if (requestCode == REQUEST_GAME_DATA_TREE)', java)
        self.assertIn('if (data == null)', java)
        self.assertIn('super.onActivityResult(requestCode, resultCode, data);', java)
        self.assertIn('public static native void nativeOnGameDataTree', java)
        self.assertTrue(java.index('if (requestCode == REQUEST_GAME_DATA_TREE)') <
                        java.index('super.onActivityResult(requestCode, resultCode, data);'))

        config = (ROOT / 'cart.toml').read_text()
        self.assertIn('activity = "com.gibbyte.wolf3drevive.Wolf3DActivity"', config)
        self.assertIn('java_sources = ["android/java"]', config)

    def test_folder_name_discovery_is_case_insensitive_and_ignores_unrelated_files(self):
        self.run_mode('folder_names')

    def test_transactional_wl6_import_and_recovery(self):
        with tempfile.TemporaryDirectory(prefix='w3r-android-import-') as directory:
            self.run_mode('import', directory)

    def test_overlay_never_modifies_game_framebuffer(self):
        self.run_mode('presentation')


if __name__ == '__main__':
    unittest.main()
