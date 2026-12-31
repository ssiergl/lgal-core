# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""cmake/device.cmake: which settings, board and module variant ESP-IDF gets to see. In place of ESP-IDF a
project.cmake that prints them; the build check in tests/firmware runs with the real one."""
import pathlib
import re
import shutil
import subprocess

import pytest

CORE = pathlib.Path(__file__).resolve().parents[2]
pytestmark = pytest.mark.skipif(not shutil.which("cmake"), reason="CMake is not installed")

DEVICE = f"""cmake_minimum_required(VERSION 3.22)
set(BOARD "x1v1" CACHE STRING "Board the firmware is built for, see boards/")
include({CORE}/cmake/device.cmake)
include($ENV{{IDF_PATH}}/tools/cmake/project.cmake)
project(lgal_test)
"""
PROJECT = """
macro(project name)
    get_directory_property(definitions COMPILE_DEFINITIONS)
    message(STATUS "sdkconfig=[${SDKCONFIG}] defaults=[${SDKCONFIG_DEFAULTS}] definitions=[${definitions}] components=[${EXTRA_COMPONENT_DIRS}]")
endmacro()
"""


@pytest.fixture
def build(repo, monkeypatch):
    (repo / "CMakeLists.txt").write_text(DEVICE)
    for path, text in {
        "boards/x1v1.cmake": 'set(LGAL_BOARD_MODEL "LGAL Test 1")\nset(LGAL_BOARD_HEADER "test/boards/x1v1.h")\n',
        "boards/x2v1.cmake": 'set(LGAL_BOARD_MODEL "LGAL Test 2")\n',
        "boards/x3v1.cmake": "",
        "variants/N8R8.defaults": "CONFIG_ESPTOOLPY_FLASHSIZE_8MB=y\n",
        "brand/logo/lgal-plaque.svg": "<svg/>",
        "idf/tools/cmake/project.cmake": PROJECT,
    }.items():
        (repo / path).parent.mkdir(parents=True, exist_ok=True)
        (repo / path).write_text(text)
    monkeypatch.setenv("IDF_PATH", str(repo / "idf"))

    def run(*args):
        r = subprocess.run(["cmake", "-S", repo, "-B", repo / "build", *args], capture_output=True, text=True)
        # CMake breaks the lines of its messages
        return r.returncode, " ".join(re.sub(r"^-- ", "", r.stdout + r.stderr, flags=re.M).split())

    return run


def test_default(build):
    code, out = build()
    assert code == 0
    assert "Board x1v1 (LGAL Test 1)" in out
    # the settings of the core come first, those of the device win; ./sdkconfig as ESP-IDF does by itself
    assert f"sdkconfig=[] defaults=[{CORE}/sdkconfig.defaults;sdkconfig.defaults]" in out
    assert ('definitions=[LGAL_BOARD_ID="x1v1";LGAL_BOARD_MODEL="LGAL Test 1";'
            'LGAL_BOARD_HEADER="test/boards/x1v1.h"]') in out


def test_variant_and_board(build, repo):
    code, out = build("-DVARIANT=N8R8", "-DBOARD=x2v1")
    assert code == 0
    # each variant keeps its sdkconfig in its build directory
    assert (f"sdkconfig=[{repo}/build/sdkconfig] "
            f"defaults=[{CORE}/sdkconfig.defaults;sdkconfig.defaults;variants/N8R8.defaults]") in out
    # a board without pins of its own has no header
    assert 'definitions=[LGAL_BOARD_ID="x2v1";LGAL_BOARD_MODEL="LGAL Test 2"]' in out


@pytest.mark.parametrize("args, message", [
    (["-DVARIANT=N4R2"], "Unknown VARIANT 'N4R2', see variants/"),
    (["-DBOARD=x9v9"], "Unknown BOARD 'x9v9', see boards/"),
    (["-DBOARD=x3v1"], "boards/x3v1.cmake does not set LGAL_BOARD_MODEL"),
])
def test_unknown(build, args, message):
    code, out = build(*args)
    assert code != 0 and message in out


def test_without_submodules(build, repo):
    (repo / "brand/logo/lgal-plaque.svg").unlink()  # as after a ZIP download
    code, out = build()
    assert code != 0 and "brand/ is empty: the Git submodules are not checked out" in out
    assert build(f"-DLGAL_BRAND_DIR={repo}")[0] == 0  # the brand repository in another place


def test_optional_parts(build, repo):
    (repo / "CMakeLists.txt").write_text(DEVICE.replace("set(BOARD", "set(LGAL_OPTIONAL lgal_display)\nset(BOARD", 1))
    code, out = build()
    part = CORE / "optional/lgal_display"
    assert code == 0
    assert f"defaults=[{CORE}/sdkconfig.defaults;{part}/sdkconfig.defaults;sdkconfig.defaults]" in out
    assert f"components=[{part}]" in out
    (repo / "CMakeLists.txt").write_text(DEVICE.replace("set(BOARD", "set(LGAL_OPTIONAL lgal_radio)\nset(BOARD", 1))
    code, out = build()
    assert code != 0 and "Unknown LGAL_OPTIONAL 'lgal_radio', see optional/ in the core" in out


def test_version_of_the_optional_parts():
    """That of the core: the list of software of a device names both"""
    versions = {f.parent.name: re.search(r'^version: "(.+)"$', f.read_text(), re.M).group(1)
                for f in (CORE / "idf_component.yml", *CORE.glob("optional/*/idf_component.yml"))}
    assert len(versions) > 1 and len(set(versions.values())) == 1, versions


def test_common_settings():
    """One value each, and none that belongs to a device"""
    keys = re.findall(r"^(CONFIG_\w+)=", (CORE / "sdkconfig.defaults").read_text(), re.M)
    assert len(keys) == len(set(keys)) and len(keys) > 25
    # idf.py looks for the target only in the file of the device; the values of the core are the device's
    assert not [k for k in keys if k == "CONFIG_IDF_TARGET" or k.startswith("CONFIG_LGAL_")]
