"""PlatformIO: writes the version in firmware.bin, and again when only the version changed."""
from pathlib import Path
import sys

Import('env')  # noqa: F821
sys.path.insert(0, str(Path(env.subst('$PROJECT_DIR')) / 'tools'))  # noqa: F821
import version  # noqa: E402

name = version.current()


def write(target, source, env):
    path = Path(str(target[0]))
    path.write_bytes(version.stamp(path.read_bytes(), name, version.assets_format()))
    print(f'PDA-OS {name}')


binary = '$BUILD_DIR/${PROGNAME}.bin'
env.AddPostAction(binary, write)  # noqa: F821
env.Depends(binary, env.Value(f'{name} {version.assets_format()}'))  # noqa: F821
