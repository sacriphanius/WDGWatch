"""PlatformIO post-build script for the M5Launcher variant.

Copies the freshly built plain app image (firmware.bin) to
    firmware/SCR_Terminal_M5Launcher_v<FW_VERSION>.bin
so it can be committed / distributed as the file users drop onto
bmorcelli's Launcher (SD card, WebUI upload, or Favorites URL).

M5Launcher supplies its own bootloader + partition table and boots this
app image from an OTA slot, so only the app `firmware.bin` is shipped -
NOT the merged bootloader/partitions/factory image.
"""
import re
import shutil
from os.path import join, dirname, abspath, isfile
from typing import TYPE_CHECKING, Any

if TYPE_CHECKING:
    Import: Any = None
    env: Any = {}

Import("env")  # type: ignore

PROJECT_DIR = env.subst("$PROJECT_DIR")


def read_fw_version() -> str:
    """Parse FW_VERSION "x.y.z" out of src/config.h (single source of truth)."""
    config_h = join(PROJECT_DIR, "src", "config.h")
    try:
        with open(config_h, "r", encoding="utf-8") as fh:
            text = fh.read()
        m = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', text)
        if m:
            return m.group(1)
    except OSError:
        pass
    return "unknown"


def package_m5launcher(source, target, env):  # noqa: ARG001
    version = read_fw_version()
    src_bin = env.subst(join("$BUILD_DIR", "${PROGNAME}.bin"))
    if not isfile(src_bin):
        print("[m5launcher] app image not found: %s" % src_bin)
        return

    out_dir = join(PROJECT_DIR, "firmware")
    out_name = "SCR_Terminal_M5Launcher_v%s.bin" % version
    out_path = join(out_dir, out_name)

    shutil.copyfile(src_bin, out_path)
    print("[m5launcher] packaged app image -> firmware/%s" % out_name)


# Run after the app .bin is produced from the ELF.
env.AddPostAction(
    join("$BUILD_DIR", "${PROGNAME}.bin"),
    package_m5launcher,
)
