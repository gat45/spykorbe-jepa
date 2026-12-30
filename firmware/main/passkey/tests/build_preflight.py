"""Never flash or erase. Reject incomplete source trees before attempting IDF."""
from pathlib import Path
import shutil
import sys
firmware = Path(__file__).resolve().parents[3]
required = [
    "CMakeLists.txt", "cmake/project.cmake",
    "components/muse/avatar/vivant.h",
    "components/muse/avatar/conscience.h",
    "components/muse/avatar/model.h",
    "components/muse/avatar/cortex.h",
    "components/muse/avatar/rls.h",
    "devices/sdkconfig.muse",
    "devices/sdkconfig.muse-waveshare-s3-18",
]
missing = [x for x in required if not (firmware / x).is_file()]
print("Missing required sources:", ", ".join(missing) or "none")
print("ESP-IDF:", shutil.which("idf.py") or "unavailable")
print("Xtensa toolchain:", shutil.which("xtensa-esp32s3-elf-gcc") or shutil.which("xtensa-esp-elf-gcc") or "unavailable")
sys.exit(1 if missing or not shutil.which("idf.py") else 0)
