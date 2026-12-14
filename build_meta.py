"""Embed a deterministic source/config digest in each PlatformIO firmware image."""

Import("env")

import hashlib
from pathlib import Path

PROJECT_DIR = Path(env.subst("$PROJECT_DIR")).resolve()
RELEASE_ID = "24S-SMART-HUB-2026-12-06-R1"

INPUTS = [
    PROJECT_DIR / "platformio.ini",
    PROJECT_DIR / "sdkconfig.defaults",
    PROJECT_DIR / "partitions.csv",
    PROJECT_DIR / "CMakeLists.txt",
    PROJECT_DIR / "build_meta.py",
    PROJECT_DIR / "src" / "CMakeLists.txt",
]
INPUTS.extend(sorted((PROJECT_DIR / "src").rglob("*.c")))
INPUTS.extend(sorted((PROJECT_DIR / "src").rglob("*.h")))

hasher = hashlib.sha256()
for source_file in sorted(set(INPUTS)):
    if not source_file.is_file():
        continue
    relative_name = source_file.relative_to(PROJECT_DIR).as_posix()
    hasher.update(relative_name.encode("utf-8"))
    hasher.update(b"\0")
    hasher.update(source_file.read_bytes())
    hasher.update(b"\0")

source_digest = hasher.hexdigest()
env.Append(CPPDEFINES=[
    ("FW_RELEASE_ID", env.StringifyMacro(RELEASE_ID)),
    ("FW_SOURCE_SHA256", env.StringifyMacro(source_digest)),
])
print("24S SmartHub release: " + RELEASE_ID)
print("24S SmartHub source/config SHA256: " + source_digest)