# Full-track policy cases are guarded by near-miss negatives

Status: accepted

Each generated full-track policy case asserts the exact match and three near misses. The wrong-address case is four bytes, one instruction word, from the verified display-list address: the closest alternative that no real display list can occupy, so the assertion fails for a plausible mistake rather than an arbitrary one. The adjacent zone and track cases step by one and turn inward at the table edges, so zone 0, zone 63, and track 0 still get a meaningful neighbour instead of a wraparound that is false for the wrong reason.

The cost is four assertions per case. The benefit is that a policy entry cannot pass by matching too broadly.
