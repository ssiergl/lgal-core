# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Values provision.py writes into the factory partition "fctry" (read by the firmware at start).
import pytest

import provision


@pytest.mark.parametrize("text,rev", [("1.0", 10), ("1.1", 11), (" 2.3 ", 23)])
def test_parse_board_rev(text, rev):
    assert provision.parse_board_rev(text) == rev


@pytest.mark.parametrize("text", ["1", "1.10", "0.9", "v1.1"])
def test_parse_board_rev_rejects(text):
    with pytest.raises(ValueError):
        provision.parse_board_rev(text)


def test_factory_partition(repo):
    assert provision.factory_partition() == (0x1C000, 0x4000)
    (repo / "partitions_8mb.csv").write_text("fctry, data, nvs, 0x1C000, 0x4000\n")
    assert provision.factory_partition() == (0x1C000, 0x4000)


def test_factory_partition_must_be_the_same_in_all_tables(repo):
    (repo / "partitions_8mb.csv").write_text("fctry, data, nvs, 0x20000, 0x4000\n")
    with pytest.raises(SystemExit):
        provision.factory_partition()
