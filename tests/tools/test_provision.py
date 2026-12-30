# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Values provision.py writes into the factory partition "fctry" (read by the firmware at start).
import sys

import pytest

import provision

MAC = "AA:BB:CC:DD:EE:FF"
COLOR = provision.Value("--color", "color", "color of the case, red or blue (default: white)",
                        lambda text: ["red", "blue"].index(text) + 1,
                        lambda n: f"Color: {['white', 'red', 'blue'][n or 0]}")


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


@pytest.fixture
def dry_run(tmp_path, monkeypatch, capsys):
    """Runs the tool without a device; the input of the partition generator and the output."""
    (tmp_path / "master").write_text("00" * 32)
    rows = []
    monkeypatch.setattr(provision, "nvs_image", lambda text, size, out: (rows.append(text), out.write_bytes(b"")))

    def run(*options, values=()):
        monkeypatch.setattr(sys, "argv", ["provision.py", "--mac", MAC, "--dry-run", "--master-file",
                                          str(tmp_path / "master"), *options])
        provision.main(values)
        return rows.pop().splitlines()[2:], capsys.readouterr().out
    return run


def test_board_rev_is_stored_only_when_given(dry_run):
    rows, out = dry_run()
    assert [r.split(",")[0] for r in rows] == ["secret"] and "Board revision: 1.0\n" in out
    rows, out = dry_run("--board-rev", "1.1")
    assert rows[1:] == ["board_rev,data,u8,11"] and "Board revision: 1.1\n" in out


def test_a_device_adds_its_own_number(dry_run):
    rows, out = dry_run("--board-rev", "2.0", "--color", "blue", values=[COLOR])
    assert rows[1:] == ["color,data,u8,2", "board_rev,data,u8,20"]
    assert "Color: blue\nBoard revision: 2.0\n" in out
    rows, out = dry_run(values=[COLOR])
    assert len(rows) == 1 and "Color: white\nBoard revision: 1.0\n" in out


@pytest.mark.usefixtures("kinds")
def test_kind(dry_run, capsys):
    rows, out = dry_run("--kind", "ec", "--board-rev", "1.1")
    assert rows[1:] == ["kind,data,string,ec", "board_rev,data,u8,11"]
    assert "Device     : LGAL Test EC\n" in out and "Hostname   : lgal-test-ec-eeff.local\n" in out
    # never without it: a device that is provisioned again would lose its kind unnoticed
    for options, said in ((), "--kind"), (("--kind", "EC"), "invalid choice"):
        with pytest.raises(SystemExit):
            dry_run(*options)
        assert said in capsys.readouterr().err


def test_no_kind_for_a_device_without_kinds(dry_run):
    with pytest.raises(SystemExit):
        dry_run("--kind", "ph")
    rows, out = dry_run()
    assert len(rows) == 1 and "Device" not in out and "Hostname   : lgal-test-eeff.local\n" in out


def test_a_wrong_number_stops_before_anything_is_written(dry_run):
    with pytest.raises(SystemExit):
        dry_run("--color", "green", values=[COLOR])
    with pytest.raises(SystemExit):
        dry_run("--color", "red")  # an option of another device
