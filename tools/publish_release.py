#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Lars Greiss / LG Aquatic Life
# SPDX-License-Identifier: GPL-3.0-or-later

"""Publishes a release of the device on GitHub, from the files that release.sh wrote:

  1. the release of the tag with all files, its text from release_notes.py. A
     tag with a pre-release part (v1.0.0-rc.1) becomes a pre-release, which
     releases/latest skips.
  2. the manifest of the beta channel (channel_manifest.py), when the release
     is newer than what the channel has. It is the only file of the pre-release
     "channel-beta", which the first release creates.

A release that is there already stays as it is, and only the channel is looked
after. So when a run stops halfway, it can simply be started again.

Usage: publish_release.py <tag> --repo <owner>/<name> [--dist DIR]   (DIR: dist)

Works in the root of the device repository. Needs the GitHub CLI (gh) with a
token that may write releases, and the git history with tags. The action
.github/actions/release-publish runs it.
"""
import argparse
import json
import pathlib
import subprocess
import sys
import tempfile

import channel_manifest
import release_notes

CHANNEL = "channel-beta"
CHANNEL_NOTES = (
    "Update manifest of the beta channel (newest release candidate or release). Not a release of its own: "
    "devices set to the beta channel read manifest.json here.")


def gh(*args):
    r = subprocess.run(["gh", *map(str, args)], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"gh {args[0]} {args[1]} {args[2]} failed: {r.stderr.strip()}")
    return r.stdout


def find(repo, tag):
    """The release of a tag as GitHub has it, None = there is none. Any other answer ends the script: to
    go on as if there was none would overwrite what is there."""
    r = subprocess.run(["gh", "release", "view", tag, "--repo", repo, "--json", "isDraft,assets"],
                       capture_output=True, text=True)
    if r.returncode == 0:
        return json.loads(r.stdout)
    if "release not found" in r.stderr:
        return None
    sys.exit(f"gh cannot look up the release {tag}: {r.stderr.strip()}")


def check(tag, dist):
    """Are the files those of this release, and are they all there?"""
    try:
        doc = json.loads((dist / "manifest.json").read_text(encoding="utf-8"))
    except (OSError, ValueError) as e:
        sys.exit(f"no update manifest: {e}")
    if "v" + doc["version"] != tag:
        sys.exit(f"{dist}/ holds version {doc['version']}, not {tag}")
    if missing := [b["url"] for b in doc["builds"] if not (dist / b["url"]).is_file()]:
        sys.exit(f"{dist}/ lacks {', '.join(missing)}")


def publish(tag, repo, dist, tmp):
    if have := find(repo, tag):
        if have["isDraft"]:
            sys.exit(f"there is a draft of {tag}: publish or delete it first")
        print(f"{tag} is published already, it stays as it is")
        return
    text = tmp / "notes.md"
    text.write_text(release_notes.notes(tag, repo) + "\n", encoding="utf-8")
    gh("release", "create", tag, *sorted(dist.iterdir()), "--repo", repo, "--verify-tag", "--title", tag,
       "--notes-file", text, *(["--prerelease"] if "-" in tag else []))
    print(f"{tag} published")


def update_channel(tag, repo, dist, tmp):
    current = ""
    channel = find(repo, CHANNEL)
    if channel is None:
        commit = release_notes.git("rev-parse", f"{tag}^{{commit}}")
        gh("release", "create", CHANNEL, "--repo", repo, "--prerelease", "--target", commit, "--title",
           "Beta channel", "--notes", CHANNEL_NOTES)
    elif any(a["name"] == "manifest.json" for a in channel["assets"]):
        gh("release", "download", CHANNEL, "--repo", repo, "--pattern", "manifest.json", "--dir", tmp / "current")
        current = tmp / "current" / "manifest.json"
    new = tmp / "channel" / "manifest.json"
    if channel_manifest.write(dist / "manifest.json", f"https://github.com/{repo}/releases/download/{tag}", new,
                              current):
        gh("release", "upload", CHANNEL, new, "--clobber", "--repo", repo)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("tag")
    ap.add_argument("--repo", required=True)
    ap.add_argument("--dist", type=pathlib.Path, default=pathlib.Path("dist"))
    a = ap.parse_args()
    check(a.tag, a.dist)
    with tempfile.TemporaryDirectory() as tmp:
        publish(a.tag, a.repo, a.dist, pathlib.Path(tmp))
        update_channel(a.tag, a.repo, a.dist, pathlib.Path(tmp))


if __name__ == "__main__":
    main()
