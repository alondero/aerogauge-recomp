# Android imports validate before replacing and lock against the game process

Status: accepted

Every Android import is bounded and validated in full before it replaces anything, so a failed ROM, save, or driver import never displaces a working one. The launcher rejects a region the installed native library cannot run before it touches the stored ROM; the packager ships the Japanese symbol table only when the library contains Japanese generated code, so a locally built USA-only APK refuses Japan Rev A at import time. Save restore swaps directories and repairs the two crash windows that swap leaves at the start of the next export or restore.

Imported AdrenoTools-compatible GPU drivers stay private to this app. The ZIP is read as a flat set of plain file names: directories, links, and paths are never interpreted, and an ELF for a machine other than ARM64 is rejected because the port ships ARM64 only. AdrenoTools loads its hooks from extracted files, which is why the APK keeps legacy JNI library packaging. The game runs in a separate process, so driver and save changes take a process-wide file lock that process death releases; the launcher exports or replaces files only after the game process has released it.

The cost is extra copying, a legacy packaging flag, and launcher actions that wait for the game to exit. The benefit is that no partial import, hostile archive, or concurrent game process can leave the player without a bootable ROM, saves, or driver.
