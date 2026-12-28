#!/bin/sh
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Builds the release files of every board and module variant of the device repository into its
# dist/ folder (<P>: name of the project in its CMakeLists.txt):
#   <P>-<version>-<B>-<V>.bin        app image: OTA update and update manifest
#   <P>-<version>-<B>-<V>-full.bin   bootloader, partition table, OTA data and app in one file,
#                                    for the first USB flash at 0x0
#   <P>-<version>-<B>-<V>.spdx.json  SBOM of the build, SPDX 2.2 JSON (sbom.py)
#   manifest.json                    update manifest (make_manifest.py); the only fixed name,
#                                    devices look the image up there
#   LICENSE, THIRD-PARTY-NOTICES.txt
#
#   tools/release.sh                 all of boards/*.cmake and variants/*.defaults, the smallest
#                                    flash first, version from version.txt
#   BOARDS="d5v1" VARIANTS="N16R8" tools/release.sh   only some
#   NOTES=https://…/releases/tag/v0.2.0 tools/release.sh
#
# Needs the ESP-IDF environment (export.sh). Each build uses its own directory build-<B>-<V>/ with
# its own sdkconfig. The SBOM needs esp-idf-sbom (pip install esp-idf-sbom==1.5.0); without it a
# local run leaves the SBOM out, in GitHub Actions it fails.
set -eu
TOOLS="$(dirname "$(readlink -f "$0")")"
PROJECT="$(python3 "$TOOLS/device.py" project)"
cd "$(python3 "$TOOLS/device.py" root)"
BOARDS="${BOARDS:-$(for f in boards/*.cmake; do basename "$f" .cmake; done)}"
VARIANTS="${VARIANTS:-$(for f in variants/*.defaults; do basename "$f" .defaults; done | sort -V)}"
VERSION="$(tr -d ' \n' < version.txt)"
rm -rf dist
mkdir dist
BUILDS=""
for b in $BOARDS; do
    for v in $VARIANTS; do
        echo "=== $b $v"
        idf.py -B "build-$b-$v" -DBOARD="$b" -DVARIANT="$v" build
        grep -q "^CONFIG_PARTITION_TABLE_CUSTOM_FILENAME=" "build-$b-$v/sdkconfig"
        name="$PROJECT-$VERSION-$b-$v"
        cp "build-$b-$v/$PROJECT.bin" "dist/$name.bin"
        idf.py -B "build-$b-$v" -DBOARD="$b" -DVARIANT="$v" merge-bin -o "$PWD/dist/$name-full.bin"
        if [ -n "${GITHUB_ACTIONS:-}" ] || python -c "import esp_idf_sbom" 2>/dev/null; then
            python "$TOOLS/sbom.py" "build-$b-$v" "dist/$name.spdx.json"
        else
            echo "esp-idf-sbom not installed: no SBOM for $b $v"
        fi
        BUILDS="$BUILDS $b-$v"
    done
done
# shellcheck disable=SC2086  # one argument per build
python3 "$TOOLS/make_manifest.py" dist $BUILDS --version "$VERSION" ${NOTES:+--notes "$NOTES"}
cp LICENSE THIRD-PARTY-NOTICES.txt dist/
ls -l dist
