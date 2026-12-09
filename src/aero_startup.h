#ifndef AERO_STARTUP_H
#define AERO_STARTUP_H

namespace aero::startup {

enum class Mode { AutoStart, Launcher };

Mode desktop_mode(const char* aero_launcher_value);

Mode desktop_mode();

}

#endif
