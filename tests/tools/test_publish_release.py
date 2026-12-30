# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

# Publishing against a made-up GitHub: a stand-in for gh keeps the releases in a file. What counts is
# what is there in the end, also when a step fails and the run is started again.
import json
import os
import subprocess
import sys

import pytest

from conftest import TOOLS

TOOL = TOOLS / "publish_release.py"
REPO = "o/r"
FILES = ("lgal_test-{v}-x1v1-N16R8.bin", "lgal_test-{v}-x1v1-N16R8-full.bin", "LICENSE")
GH = f"""#!{sys.executable}
import argparse, json, os, pathlib, sys
p = argparse.ArgumentParser()
p.add_argument("release", choices=["release"])
p.add_argument("do", choices=["view", "create", "download", "upload"])
p.add_argument("tag")
p.add_argument("files", nargs="*", type=pathlib.Path)
for option in ("--repo", "--json", "--title", "--notes", "--notes-file", "--target", "--pattern", "--dir"):
    p.add_argument(option)
for option in ("--verify-tag", "--prerelease", "--clobber"):
    p.add_argument(option, action="store_true")
a = p.parse_args()
github = pathlib.Path(os.environ["FAKE_GITHUB"])
state = json.loads(github.read_text())
if a.do + " " + a.tag in state["fails"]:
    sys.exit("HTTP 502: Bad Gateway")
assert a.repo == "{REPO}"
releases = state["releases"]
r = releases.get(a.tag)
if r is None and a.do != "create":
    sys.exit("release not found")
if a.do == "view":
    assets = [dict(name=n, size=len(t)) for n, t in r["assets"].items()]
    print(json.dumps({{k: dict(isDraft=r["draft"], assets=assets)[k] for k in a.json.split(",")}}))
elif a.do == "create":
    if r:
        sys.exit("a release with the same tag name already exists: " + a.tag)
    r = releases[a.tag] = dict(draft=False, prerelease=a.prerelease, title=a.title, target=a.target, assets={{}})
    r["notes"] = a.notes or open(a.notes_file, encoding="utf-8").read()
elif a.do == "download":
    for name in [n for n in r["assets"] if n == a.pattern] or sys.exit("no assets match the file pattern"):
        folder = pathlib.Path(a.dir)
        folder.mkdir(parents=True, exist_ok=True)
        (folder / name).write_text(r["assets"][name])
for f in a.files:
    if f.name in r["assets"] and not a.clobber:
        sys.exit("asset under the same name already exists: " + f.name)
    r["assets"][f.name] = f.read_text()
github.write_text(json.dumps(state))
"""


class GitHub:
    """The device repository with its tags and dist/, and what GitHub has"""

    def __init__(self, repo, github):
        self.repo, self.github = repo, github
        self.save({"releases": {}, "fails": []})

    def state(self):
        return json.loads(self.github.read_text())

    def save(self, state):
        self.github.write_text(json.dumps(state))

    def releases(self):
        return self.state()["releases"]

    def channel(self):
        return json.loads(self.releases()["channel-beta"]["assets"]["manifest.json"])

    def fail(self, *calls):
        self.save(self.state() | {"fails": calls})

    def git(self, *args):
        return subprocess.run(["git", *args], cwd=self.repo, check=True, capture_output=True, text=True).stdout.strip()

    def tag(self, version):
        """Commit and tag of a version, and what release.sh leaves in dist/"""
        self.git("commit", "-q", "--allow-empty", "-m", f"Set the version to {version}")
        self.git("tag", "v" + version)
        dist = self.repo / "dist"
        dist.mkdir(exist_ok=True)
        for old in dist.iterdir():
            old.unlink()
        names = [n.format(v=version) for n in FILES]
        for name in names:
            (dist / name).write_text(f"{name} of {version}")
        (dist / "manifest.json").write_text(json.dumps({"version": version, "builds": [
            {"board": "x1v1", "variant": "N16R8", "url": names[0], "sha256": "0" * 64, "size": 1}]}))

    def publish(self, tag):
        r = subprocess.run([sys.executable, str(TOOL), tag, "--repo", REPO], cwd=self.repo, capture_output=True, text=True)
        return r.returncode, r.stdout + r.stderr


@pytest.fixture
def github(tmp_path, monkeypatch):
    repo, bin = tmp_path / "repo", tmp_path / "bin"
    repo.mkdir()
    bin.mkdir()
    (bin / "gh").write_text(GH)
    (bin / "gh").chmod(0o755)
    monkeypatch.setenv("PATH", f"{bin}{os.pathsep}{os.environ['PATH']}")
    monkeypatch.setenv("FAKE_GITHUB", str(tmp_path / "github.json"))
    g = GitHub(repo, tmp_path / "github.json")
    g.git("init", "-q")
    g.git("config", "user.email", "test@example.com")
    g.git("config", "user.name", "Test")
    (repo / "CHANGELOG.md").write_text("# Changelog\n\n## Unreleased – 0.2.0\n\n- New thing.\n", encoding="utf-8")
    g.git("add", ".")
    return g


def test_first_release_candidate(github):
    github.tag("0.2.0-rc.1")
    code, out = github.publish("v0.2.0-rc.1")
    assert code == 0, out
    r = github.releases()["v0.2.0-rc.1"]
    assert r["prerelease"] and r["title"] == "v0.2.0-rc.1"
    assert set(r["assets"]) == {n.format(v="0.2.0-rc.1") for n in FILES} | {"manifest.json"}
    assert r["notes"].startswith("**Release candidate of 0.2.0**") and "- New thing." in r["notes"]
    channel = github.releases()["channel-beta"]
    assert channel["prerelease"]  # else releases/latest could be the channel
    assert channel["target"] == github.git("rev-parse", "v0.2.0-rc.1^{commit}")
    assert list(channel["assets"]) == ["manifest.json"]
    # the devices load the files from the release itself
    assert github.channel()["builds"][0]["url"] == (
        "https://github.com/o/r/releases/download/v0.2.0-rc.1/lgal_test-0.2.0-rc.1-x1v1-N16R8.bin")


def test_release_and_channel_move_on(github):
    for version in ("0.2.0-rc.1", "0.2.0-rc.2", "0.2.0"):
        github.tag(version)
        assert github.publish("v" + version)[0] == 0
        assert github.channel()["version"] == version
    assert not github.releases()["v0.2.0"]["prerelease"]
    assert len(github.releases()) == 4


def test_older_release_leaves_the_channel(github):
    github.tag("0.3.0-rc.1")
    github.publish("v0.3.0-rc.1")
    github.tag("0.2.1")  # a fix for the version in use
    code, out = github.publish("v0.2.1")
    assert code == 0 and "channel keeps 0.3.0-rc.1" in out
    assert "v0.2.1" in github.releases() and github.channel()["version"] == "0.3.0-rc.1"


@pytest.mark.parametrize("call", ["create channel-beta", "upload channel-beta", "view channel-beta"])
def test_channel_fails_and_the_run_starts_again(github, call):
    github.tag("0.2.0-rc.1")
    github.fail(call)
    code, out = github.publish("v0.2.0-rc.1")
    assert code != 0 and "HTTP 502" in out
    before = github.releases()["v0.2.0-rc.1"]
    github.fail()
    code, out = github.publish("v0.2.0-rc.1")
    assert code == 0 and "published already" in out
    assert github.releases()["v0.2.0-rc.1"] == before
    assert github.channel()["version"] == "0.2.0-rc.1"


def test_channel_that_cannot_be_read_is_not_overwritten(github):
    github.tag("0.3.0")
    github.publish("v0.3.0")
    github.tag("0.2.1")
    github.fail("download channel-beta")
    code, out = github.publish("v0.2.1")
    assert code != 0 and "HTTP 502" in out
    assert github.channel()["version"] == "0.3.0"


@pytest.mark.parametrize("call", ["view v0.2.0", "create v0.2.0"])
def test_failed_release_leaves_the_channel(github, call):
    github.tag("0.2.0-rc.1")
    github.publish("v0.2.0-rc.1")
    github.tag("0.2.0")
    github.fail(call)
    code, out = github.publish("v0.2.0")
    assert code != 0 and "HTTP 502" in out
    assert "v0.2.0" not in github.releases() and github.channel()["version"] == "0.2.0-rc.1"


def test_draft_is_left_to_a_person(github):
    github.tag("0.2.0")
    github.publish("v0.2.0")
    state = github.state()
    state["releases"]["v0.2.0"]["draft"] = True
    del state["releases"]["channel-beta"]
    github.save(state)
    code, out = github.publish("v0.2.0")
    assert code != 0 and "there is a draft of v0.2.0" in out
    assert "channel-beta" not in github.releases()


def test_files_of_another_version_or_missing(github):
    github.tag("0.2.0-rc.1")
    github.git("tag", "v0.2.0")
    code, out = github.publish("v0.2.0")
    assert code != 0 and "dist/ holds version 0.2.0-rc.1, not v0.2.0" in out
    (github.repo / "dist" / "lgal_test-0.2.0-rc.1-x1v1-N16R8.bin").unlink()
    code, out = github.publish("v0.2.0-rc.1")
    assert code != 0 and "dist/ lacks lgal_test-0.2.0-rc.1-x1v1-N16R8.bin" in out
    (github.repo / "dist" / "manifest.json").unlink()
    code, out = github.publish("v0.2.0-rc.1")
    assert code != 0 and "no update manifest" in out
    assert github.releases() == {}
