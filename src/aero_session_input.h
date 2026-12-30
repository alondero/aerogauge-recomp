#pragma once

namespace aero::session_input {

void initialize();
void attach_memory(unsigned char* rdram);
void run_script(int vi);
void sample(bool menu_open);

}
