# Script do ambiente "native" (PlatformIO): no Windows, usa o g++/gcov do próprio PlatformIO
# (toolchain-gccmingw32, instalado com: python -m platformio pkg install --tool platformio/toolchain-gccmingw32).
import os
import sys

from SCons.Script import DefaultEnvironment

env = DefaultEnvironment()
if sys.platform == "win32":
    core = os.environ.get("PLATFORMIO_CORE_DIR", os.path.join(os.path.expanduser("~"), ".platformio"))
    gcc_bin = os.path.join(core, "packages", "toolchain-gccmingw32", "bin")
    if os.path.isdir(gcc_bin):
        env.PrependENVPath("PATH", gcc_bin)
    # programa de teste sem DLLs do MinGW (roda de qualquer pasta)
    env.Append(LINKFLAGS=["-static"])

# Cobertura (gcov): o link também precisa de --coverage.
env.Append(LINKFLAGS=["--coverage"])
