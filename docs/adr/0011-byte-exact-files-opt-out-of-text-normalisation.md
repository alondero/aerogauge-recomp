# Byte-exact build inputs opt out of whitespace and line-ending normalisation

Status: accepted

Dependency patches are unified diffs against pinned commits. A blank source line appears in a hunk as a context line holding only the required leading space, so trailing-whitespace checks are disabled for `patches/*.patch` rather than rewriting hunks to satisfy them. The generated recompiler TOML files are compared byte-for-byte with the generator on every host, so they are pinned to LF line endings regardless of the checkout platform.

The cost is that these files escape the repository's general whitespace rule. The benefit is that patches keep applying to the pinned dependencies and the generated-file check gives the same answer on Windows and Linux.
