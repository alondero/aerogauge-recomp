# Coordinate shutdown but retain a bounded exit

Status: accepted

Normal shutdown is a handshake: stop new guest work, let translated threads unwind, flush EEPROM and settings while RDRAM is valid, join the owners, and only then release renderer, audio, window, and memory resources. Because that join can legitimately fail to finish, the port retains a bounded `_Exit` path for watchdogs, bounded tests, and shutdown deadlines.

Immediate process termination is simpler and avoids hangs, but it can leave translated threads touching memory while host owners destroy it. Waiting forever is equally unacceptable for a player-facing close path. The trade-off is two shutdown modes with strict ownership rules; the benefit is a clean normal path without making a stuck guest thread unrecoverable.
