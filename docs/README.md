# Documentation map

This project has two audiences. Players need a short path to a working game.
Developers need clear build steps, evidence, and ownership.

## Start here

| Task | Read |
| --- | --- |
| Install a release | [README](../README.md) |
| Build from source | [BUILDING.md](../BUILDING.md) |
| Change code | [CONTRIBUTING.md](../CONTRIBUTING.md) |
| Run checks | [Testing](testing.md) |
| Automate gameplay evidence | [Automation harness](automation-harness.md) |
| Reproduce or check graphics coverage | [Graphics acceptance](graphics-acceptance.md) |
| Investigate a failure | [Debugging](debugging.md) |
| Understand dependency patches | [Patch inventory](../patches/README.md) |

## Player help

- [Android](android.md) covers APK installation, ROM and GPU-driver import,
  touch controls, save backups, building, and release signing.
- [Miyoo Mini](miyoo.md) covers the experimental stock-game build for the
  Miyoo Mini handhelds: installation, controls, building, and what is untested.
- [PS5](ps5.md) covers the experimental homebrew title: installation, the
  console test, controls, building, and what is untested.

- [README](../README.md) covers supported systems, installation, controls,
  settings, saves, and known limits.
- [Configuration](configuration.md) is for players who need to inspect or
  change a file by hand. The normal settings screen is the preferred path.
- [Modding](modding.md) explains installing packages and the experimental
  code-mod and texture-pack support.
- [Music packs](music-packs.md) explains installing and making a replacement
  soundtrack.
- [Cheats](cheats.md) covers the session-only damage and standings toggles,
  their ROM entry points, and verification limits.
- [Controllers and accessories](controllers.md) explains input, Controller
  Pak storage, and rumble.

## Developer help

- [Architecture](architecture.md) describes generated code, runtime ownership,
  threads, guest memory, renderer, audio, input, saves, and patches.
- [Decompilation approach](decompilation.md) defines the preservation-quality
  decompilation ethos, measurement contract, and links to the generated
  [decompilation progress map](decompilation-progress/index.html).
- [Testing](testing.md) lists host, ROM-backed, and end-to-end checks with
  prerequisites and exact commands.
- [Automation harness](automation-harness.md) describes deterministic input
  recording and playback, native result files, scenario validation, and the
  evidence artifacts preserved for each automated game run.
- [Performance audit](performance.md) ranks ten opportunities for weaker
  hardware, records the implemented changes, and links follow-up issues.
- [Debugging](debugging.md) describes logs, captures, debugger use, and
  reproducible failures.
- [Settings frontend](frontend.md) describes the current menu boundary and
  its platform limits.
- [Modding](modding.md) describes package types, install and load behavior, and
  the experimental code-mod boundary.
- [Configuration](configuration.md) lists persistent files and environment
  overrides.
- [Glossary](glossary.md) defines project terms in plain English.

## Stable reference

- [ROM reference](reference/rom.md) records the supported ROM and the
  ROM-specific addresses used by the port.
- [Runtime reference](reference/runtime.md) records runtime services, memory,
  threads, callbacks, and shutdown limits.
- [Simulation timing reference](reference/simulation-timing.md) lists every
  30 Hz assumption in the race code and the optional higher simulation rate.
- [Renderer reference](reference/renderer.md) separates RT64 capabilities
  from AeroGauge behavior.
- [Audio reference](reference/audio.md) records audio and save-device
  ownership.
- [Controllers and accessories](controllers.md) records the input and
  device contracts.
- [Peer-project comparison](peer-projects.md) records durable lessons from
  established N64 projects with public player and developer workflows.
- [Architecture decision records](adr/) record the small set of major,
  hard-to-reverse decisions behind those references.

## How evidence becomes documentation

Source, tests, checked-in fixtures, and reproducible measurements are the
project record. Domain knowledge lives in the relevant domain page:
controllers, audio, renderer, full-course geometry, ROM reference, etc. An
uncertain ROM observation goes into a regular bug report while it is being
worked out; once confirmed, the lasting rule moves into a focused test or
domain page and the bug report is closed.

A plausible explanation, an old issue number, or a screenshot is not proof of
a current behavior. State what was checked and what remains unknown.
