# Keep RT64 as the player renderer and the software renderer as a test instrument

Status: accepted

RT64 owns normal display-list interpretation, presentation, aspect handling, interpolation, extended GBI commands, and texture replacement. AeroGauge owns ROM-specific evidence and narrow game-specific corrections at the port boundary. The local software renderer exists for bounded headless tests and captures, not as a second player renderer.

Maintaining two player renderers would duplicate graphics work and make visual acceptance ambiguous, while putting AeroGauge-specific rules into RT64 would contaminate a reusable renderer with one game's layout. The cost is that headless behavior remains an approximation; the benefit is one supported player renderer and a small, explicit test instrument.
