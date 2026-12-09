# Keep SDL, game, renderer, and configuration ownership on separate threads

Status: accepted

The SDL main thread owns SDL event pumping, window actions, and frontend input state. Runtime-owned game threads run translated game functions and narrow game-boundary hooks. RT64 owns display-list interpretation and presentation on its graphics path. The configuration writer owns queued file persistence off the main thread.

Cross-calling those boundaries caused reordered input, renderer teardown races, and disk stalls on interactive paths. A single-threaded or lock-everything design would be simpler locally but would not match SDL, RT64, or the cooperative translated runtime. The cost is explicit handoff state and shutdown ordering; the benefit is that each API is used on the thread its owner requires.
