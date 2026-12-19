#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Verify that every dependency pin exists in its upstream GitHub repository."""

import json
import os
import pathlib
import sys
import urllib.error
import urllib.request

MANIFEST = pathlib.Path(__file__).with_name("manifest.json")


def main() -> int:
    data = json.loads(MANIFEST.read_text(encoding="utf-8"))
    token = os.environ.get("GITHUB_TOKEN")
    failures = 0

    for component in data["components"]:
        name = component["name"]
        repo = component["github"]
        commit = component["commit"]
        url = f"https://api.github.com/repos/{repo}/commits/{commit}"

        request = urllib.request.Request(
            url,
            headers={
                "Accept": "application/vnd.github+json",
                "User-Agent": "wincompat-deps-verifier",
            },
        )
        if token:
            request.add_header("Authorization", f"Bearer {token}")

        try:
            with urllib.request.urlopen(request, timeout=30) as response:
                payload = json.load(response)
        except (urllib.error.URLError, urllib.error.HTTPError) as error:
            failures += 1
            print(f"FAIL {name}: {repo}@{commit}: {error}")
            continue

        actual = payload.get("sha")
        if actual != commit:
            failures += 1
            print(f"FAIL {name}: expected {commit}, upstream returned {actual}")
        else:
            print(f"OK   {name}: {repo}@{commit[:12]}")

    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
