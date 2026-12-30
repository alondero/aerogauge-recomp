#include <cstdio>

#include "aero_action_script.h"

using namespace aero::action_script;

static int failures = 0;

static void expect(bool condition, const char* what) {
    if (condition) return;
    std::fprintf(stderr, "FAIL: %s\n", what);
    ++failures;
}

int main() {
    const auto events = parse("10:restart,20:menu_open,25:check_freeze,80:menu_close,90:look_behind,90:look_ahead,95:one_lap");
    expect(events && *events == std::vector<Event>{{10, Action::Restart}, {20, Action::MenuOpen}, {25, Action::CheckFreeze},
        {80, Action::MenuClose}, {90, Action::LookBehind}, {90, Action::LookAhead}, {95, Action::OneLap}}, "every action parses in order");
    expect(parse("") && parse("")->empty(), "an empty script has no events");
    for (const char* text : {"restart", "10:", "10:jump", "x:restart", "-1:restart", "20:restart,10:restart",
                             "10:restart,,20:restart", "10 :restart"}) {
        expect(!parse(text), text);
    }
    return failures != 0;
}
