# Keep explanatory knowledge out of source comments

Status: accepted

Source comments decay independently of the behavior they describe, and this repository already has subsystem references, tests, and issue history for evidence. We therefore treat explanatory comments as documentation debt: durable facts belong in the owning reference page, important trade-offs belong in an architecture decision record, and executable expectations belong in tests. New or edited comments are rejected by the comment ratchet; functional directives such as script interpreters remain exempt because tools consume them.

The cost is that a reader sometimes has to follow a documentation link rather than read context beside the code. The benefit is one reviewed home for ROM evidence, ownership rules, and architectural rationale instead of thousands of unversioned inline copies.
