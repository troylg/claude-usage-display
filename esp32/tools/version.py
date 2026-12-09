# PlatformIO pre-build script: FIRMWARE_VERSION comes from the git tag
# (e.g. "v1.2.0", or "v1.2.0-3-gabc1234-dirty" between releases).
# If git isn't available, task_network.h's fallback value is used.
import subprocess
Import("env")

try:
    version = subprocess.check_output(
        ["git", "describe", "--tags", "--dirty", "--always"],
        cwd=env["PROJECT_DIR"], stderr=subprocess.DEVNULL).decode().strip()
except Exception:
    version = ""

if version:
    env.Append(CPPDEFINES=[("FIRMWARE_VERSION", env.StringifyMacro(version))])
    print("Firmware version: " + version)
