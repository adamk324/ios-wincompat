# Dependency Manifest

`manifest.json` is the single source of truth for upstream component revisions.
Rules:

- Every dependency is pinned to a full commit hash.
- Nothing upstream is vendored into this repository.
- Fetch scripts must check out the pinned commit and verify it before building.
- License texts are preserved in binary distributions.
- Changing a pin requires updating the audit document and re-running the
  dependency workflow.

`verify_manifest.py` checks that every pinned commit exists upstream using the
GitHub API. It performs no clone and modifies nothing.
