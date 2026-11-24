"""Run hardware-independent C++ regressions on a host with g++."""
import pathlib
import subprocess
import tempfile
import os

root = pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="epd-refresh-") as temp:
    for name in ("test_epd_frame", "test_epd_driver"):
        source = root / "tests" / (name + ".cc")
        if not source.exists():
            raise RuntimeError("Missing regression: " + str(source))
        binary = pathlib.Path(temp) / name
        subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-subobject-linkage", "-Wno-unused-variable", "-Itests/stubs", "-Icomponents/zectrix_epd/include", str(source), "-o", str(binary)], cwd=root, check=True)
        subprocess.run([str(binary)], cwd=root, check=True)

subprocess.run([__import__("sys").executable, str(root / "tests/test_refresh_log.py")], cwd=root, check=True)
