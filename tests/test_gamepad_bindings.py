"""Exercise native-dialog binding conflict and profile isolation without Android."""
import pathlib
import shutil
import subprocess
import tempfile
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[1]


class GamepadBindingsTest(unittest.TestCase):
    def test_swap_clear_reset_and_context_isolation(self):
        if not shutil.which('javac') or not shutil.which('java'):
            self.skipTest('Java compiler/runtime unavailable')
        source = '''package com.gibbyte.wolf3drevive;
public class GamepadBindingsHarness {
    public static void main(String[] args) {
        int[] saved=new int[GamepadBindings.COUNT];
        saved[GamepadBindings.offset(0)]=1;saved[GamepadBindings.offset(0)+1]=2;
        saved[GamepadBindings.offset(1)]=1;
        int[] original=saved.clone(), edited=saved.clone();
        GamepadBindings.assign(edited,0,0,2);
        if(edited[10]!=2 || edited[11]!=1 || edited[20]!=1) throw new AssertionError("swap and isolation");
        if(saved[10]!=1 || saved[11]!=2) throw new AssertionError("cancel must not mutate saved data");
        GamepadBindings.assign(edited,0,0,0);
        if(edited[10]!=0 || edited[11]!=1) throw new AssertionError("clear");
        GamepadBindings.resetContext(edited,original,0);
        if(edited[10]!=1 || edited[11]!=2 || edited[20]!=1) throw new AssertionError("context reset");
        GamepadBindings.assign(edited,1,0,28);
        if(edited[20]!=28 || edited[10]!=1) throw new AssertionError("trigger and context isolation");
    }
}'''
        with tempfile.TemporaryDirectory(prefix='wolf-gamepad-java-') as temp:
            harness = pathlib.Path(temp) / 'GamepadBindingsHarness.java'
            harness.write_text(source, encoding='utf-8')
            subprocess.run(['javac', '-d', temp, str(ROOT / 'android/java/com/gibbyte/wolf3drevive/GamepadBindings.java'), str(harness)], check=True, capture_output=True)
            subprocess.run(['java', '-cp', temp, 'com.gibbyte.wolf3drevive.GamepadBindingsHarness'], check=True, capture_output=True)


if __name__ == '__main__':
    unittest.main()
