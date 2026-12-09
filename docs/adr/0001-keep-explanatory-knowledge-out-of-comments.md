# Keep explanatory knowledge out of source comments

Status: accepted

Source comments decay independently of the behavior they describe, and this repository already has subsystem references, tests, and issue history for evidence. We therefore treat explanatory comments in the enforced scope as documentation debt: durable facts belong in the owning reference page, important trade-offs belong in an architecture decision record, and executable expectations belong in tests. The enforced comment-ratchet scope is the file types implemented by `scripts/check_comments.py` beneath `src/`, `tests/`, `scripts/`, and `cmake/`, plus `CMakeLists.txt`, `build.ps1`, and `build.sh`; generated `src/aspMain.cpp` is excluded. New or edited explanatory comments in that scope are rejected by the comment ratchet. Functional directives consumed by tools, such as script interpreters, SPDX license or file-copyright identifiers, and copyright lines, remain exempt.

The ratchet does not cover documentation, vendored dependencies, dependency patches, workflow or repository configuration, hand-maintained recompiler inputs such as `aspMain.us.toml` and `force_stub*.txt`, or generated recompiler outputs. If one of those files moves into the enforced scope, migrate or remove its explanatory comments in the same change.

The cost is that a reader sometimes has to follow a documentation link rather than read context beside the code. The benefit is one reviewed home for ROM evidence, ownership rules, and architectural rationale instead of thousands of unversioned inline copies.
