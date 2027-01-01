#include "aero_setting_controls.h"

#include <cstdlib>
#include <vector>

#include "aero_config.h"
#include "aero_frontend_settings.h"

namespace aero::menu {
namespace {

using recomp::config::Config;
using recomp::config::ConfigOptionEnumOption;
using recomp::config::ConfigValueVariant;
using recomp::config::OptionChangeContext;
using aero::options::Kind;

struct Control {
    AeroSetting setting;
    std::string_view page;
    std::string_view group;
    const char* section;
    const char* name;
    const char* description;
    std::vector<const char*> labels = {};
    double step = 5;
    int precision = 0;
    bool percent = true;
};

const std::vector<Control>& controls() {
    static const std::vector<Control> list = {
        {AERO_SETTING_POST_PROCESS_PRESET, "graphics", "effects", "Effects", "Post-processing",
         "Finishes the picture with bloom around bright lights, blur at the edges of the screen at speed, richer "
         "colour, and a soft vignette. The race display and menus stay sharp."
         "<br /><br />Off is the Nintendo 64 picture and costs nothing. Custom reveals each effect.",
         {"Off", "Subtle", "Modern", "Neon", "Custom"}},
        {AERO_SETTING_BLOOM_INTENSITY, "graphics", "effects", nullptr, "Bloom",
         "How strongly bright lights, boost flames and tunnel lamps glow."},
        {AERO_SETTING_SPEED_BLUR_STRENGTH, "graphics", "effects", nullptr, "Speed blur",
         "How much the edges of the picture streak at top speed and during Turbo. The road ahead stays sharp."},
        {AERO_SETTING_TONEMAP_MODE, "graphics", "effects", nullptr, "Tone mapping",
         "ACES rolls bright colours off smoothly, like film.", {"Off", "ACES"}},
        {AERO_SETTING_VIGNETTE_STRENGTH, "graphics", "effects", nullptr, "Vignette",
         "How much the corners of the picture darken."},
        {AERO_SETTING_ATMOSPHERIC_HAZE, "graphics", "effects", nullptr, "Atmospheric haze",
         "Tints distant scenery to suit each circuit, which gives long views more depth."
         "<br /><br />Original is the Nintendo 64 fog. Subtle and Cinematic use a colour chosen for each circuit. "
         "Off keeps distant scenery clear.",
         {"Original", "Subtle", "Cinematic", "Off"}},
        {AERO_SETTING_ENHANCED_CRAFT_LIGHTING, "graphics", "effects", nullptr, "Craft lighting",
         "Lights each craft from its surroundings: a coloured edge for every circuit, neon from tunnels, a glow from "
         "Turbo and a flash on impact.<br /><br />Reflective adds a metallic sheen to the bodywork and canopy. "
         "Off is the Nintendo 64 lighting.",
         {"Off", "Standard", "Reflective"}},
        {AERO_SETTING_FX_QUALITY, "graphics", "effects", nullptr, "Trails and sparks",
         "Adds exhaust ribbons, wingtip trails, showers of sparks and water spray. High uses longer trails and more "
         "sparks. Original keeps the Nintendo 64 effects only.",
         {"Original", "Enhanced", "High"}},

        {AERO_SETTING_DRS_ENABLED, "graphics", "performance", "Performance", "Dynamic resolution",
         "Lowers the resolution of the 3D picture when the graphics card cannot keep up, and raises it again when it "
         "can. The Modern race display and menus stay sharp."},
        {AERO_SETTING_DRS_TARGET_FPS, "graphics", "performance", nullptr, "Dynamic resolution target",
         "The frame rate to protect. Display follows the Frame rate setting.",
         {"Display", "60 fps", "120 fps", "Custom"}},
        {AERO_SETTING_DRS_MANUAL_FPS, "graphics", "performance", nullptr, "Custom target",
         "The frame rate to protect, in frames per second.", {}, 1, 0, false},
        {AERO_SETTING_DRS_MIN_SCALE, "graphics", "performance", nullptr, "Lowest resolution",
         "How far the resolution may drop. 1.00 is the Resolution setting.", {}, 0.05, 2, false},
        {AERO_SETTING_DRS_MAX_SCALE, "graphics", "performance", nullptr, "Highest resolution",
         "How far the resolution may rise when there is time to spare. Above 1.00 smooths edges by drawing more "
         "detail than the Resolution setting asks for.", {}, 0.05, 2, false},
        {AERO_SETTING_PERF_OVERLAY, "graphics", "performance", nullptr, "Performance overlay",
         "Shows how fast the game is drawn, apart from how fast it runs. F3 steps through the choices."
         "<br /><br />Minimal shows the frame rate, the simulation rate and the resolution. Detailed adds frame "
         "times and renderer queues. Graph adds a live frame time trace.",
         {"Off", "Minimal", "Detailed", "Graph"}},
        {AERO_SETTING_PERF_OVERLAY_CORNER, "graphics", "performance", nullptr, "Overlay corner",
         "Where the performance overlay sits.", {"Top left", "Top right", "Bottom left", "Bottom right"}},

        {AERO_SETTING_TEXTURE_FILTERING, "graphics", "filtering", nullptr, "Texture smoothing",
         "Original uses the Nintendo 64's own three-point smoothing. Modern is even and free of diagonal creases. "
         "Sharp shows every texel.",
         {"Original", "Modern", "Sharp"}},
        {AERO_SETTING_ANISOTROPIC_FILTERING, "graphics", "filtering", nullptr, "Anisotropic filtering",
         "Keeps surfaces from HD texture packs clear as they stretch into the distance. The game's own textures are "
         "not affected. Restart to apply.",
         {"Off", "4x", "8x", "16x"}},
        {AERO_SETTING_UPSCALE_2D, "graphics", "filtering", nullptr, "2D image scaling",
         "Which menu and race display images are drawn at full resolution. Original keeps their Nintendo 64 pixels.",
         {"Original", "Scaled images", "Everything"}},
        {AERO_SETTING_VI_FILTERING, "graphics", "filtering", nullptr, "Final picture scaling",
         "How a low-resolution picture is stretched to the window. This has no effect while Resolution is Match "
         "window.",
         {"Smooth", "Pixel", "Sharp"}},

        {AERO_SETTING_CAMERA_BASE_FOV, "camera", "", "View", "Field of view",
         "How wide the race camera sees, in degrees. The Nintendo 64 game uses 80. In split screen both views widen "
         "or narrow by the same proportion.", {}, 1, 0, false},
        {AERO_SETTING_CAMERA_ULTRAWIDE_FOV_SCALING, "camera", "", nullptr, "Balance wide screens",
         "On screens wider than 16:9, trims the vertical view a little so the sides of the picture are not "
         "stretched."},
        {AERO_SETTING_CAMERA_CHASE_DISTANCE, "camera", "", nullptr, "Chase distance",
         "How far behind your craft the chase camera sits. 1.00 is the original distance.", {}, 0.05, 2, false},
        {AERO_SETTING_CAMERA_CHASE_HEIGHT, "camera", "", nullptr, "Chase height",
         "Raises or lowers the chase camera. 0 is the original height.", {}, 0.1, 1, false},

        {AERO_SETTING_CAMERA_DYNAMIC_FOV, "camera", "", "Motion", "Speed widens the view",
         "The view opens up as you go faster and punches out when Turbo fires."},
        {AERO_SETTING_CAMERA_DYNAMIC_FOV_STRENGTH, "camera", "", nullptr, "Speed effect strength",
         "How far the view opens. At 100% it adds up to 15 degrees at top speed and 8 more on Turbo."},
        {AERO_SETTING_CAMERA_SHAKE_STRENGTH, "camera", "", nullptr, "Camera shake",
         "Shakes the view on Turbo and when you hit a wall or another craft. 0% turns it off."},
        {AERO_SETTING_CAMERA_BANK_FOLLOW, "camera", "", nullptr, "Lean into corners",
         "How much the horizon tilts with your craft. Lower this if the motion is uncomfortable."},

        {AERO_SETTING_HUD_STYLE, "camera", "", "Race display", "Style",
         "Classic is the Nintendo 64 display. Modern redraws it at your screen's full resolution with split times, "
         "a live circuit map and Turbo and heat gauges. Minimal shows the essentials without panels."
         "<br /><br />Off hides the gauges. Announcements always stay on.",
         {"Classic", "Modern", "Minimal", "Off"}},
        {AERO_SETTING_HUD_SPEED_UNIT, "camera", "", nullptr, "Speed unit",
         "The unit on the Modern and Minimal speedometer.", {"km/h", "mph"}},
        {AERO_SETTING_HUD_SCALE, "camera", "", nullptr, "Display size",
         "How large the Modern and Minimal displays are. Narrow windows limit this so that nothing overlaps."},
        {AERO_SETTING_HUD_OPACITY, "camera", "", nullptr, "Display opacity",
         "How solid the Modern and Minimal displays are."},
        {AERO_SETTING_HUD_SHOW_SPLITS, "camera", "", nullptr, "Split times",
         "Compares each third of a lap with your best lap this session. Green is faster and red is slower."},

        {AERO_SETTING_SKIP_QUALIFYING, "gameplay", "", "Race", "Skip qualifying",
         "Goes straight to the race in Single Race and Grand Prix, starting from the place you choose here. "
         "Off keeps the original qualifying laps."
         "<br /><br />A Grand Prix pole position is only counted when you earn it in qualifying.",
         {"Off", "Random grid", "Middle of the pack", "Pole position"}},
        {AERO_SETTING_CUSTOM_LAP_COUNT, "gameplay", "", nullptr, "Race laps",
         "How many laps a race lasts. 0 keeps the original length. Qualifying and Time Trial never change.",
         {}, 1, 0, false},
        {AERO_SETTING_PAUSE_ON_MENU, "gameplay", "", nullptr, "Pause while settings are open",
         "Freezes the race while this menu is open."},
        {AERO_SETTING_QUICK_RESTART, "gameplay", "", nullptr, "Retry in the pause menu",
         "Adds Retry to the pause menu in every race, not just Time Trial."
         "<br /><br />You can also restart at any time with Ctrl+R, or bind Quick Restart on the Controls page."},
        {AERO_SETTING_MIRROR_MODE, "gameplay", "", nullptr, "Mirror mode",
         "Flips every circuit left to right. Takes effect from the next race. Time Trial always runs the original "
         "way round."},
        {AERO_SETTING_UNLOCK_ALL_CONTENT, "gameplay", "", nullptr, "Unlock everything",
         "Makes all ten craft and six circuits selectable. Your saved progress is not changed."},

        {AERO_SETTING_ANALOG_TRIGGERS, "gameplay", "", "Controls", "Analog triggers",
         "The right trigger accelerates and the left trigger brakes, by as much as you squeeze them. "
         "While this is on, drift is on the left shoulder and Turbo is on the right shoulder."},
        {AERO_SETTING_AUTO_ACCELERATE_P1, "gameplay", "", nullptr, "Auto-accelerate: Player 1",
         "Holds the throttle for you during a race. Braking still slows the craft."},
        {AERO_SETTING_AUTO_ACCELERATE_P2, "gameplay", "", nullptr, "Auto-accelerate: Player 2",
         "Holds the throttle for you during a race. Braking still slows the craft."},
        {AERO_SETTING_FLIGHT_COACH, "gameplay", "", nullptr, "Flight coach",
         "Shows when to press for a boost start and a Turbo, warns about engine heat, and points out water that "
         "cools it. Hints retires each tip once you have done it three times. Full keeps them on.",
         {"Off", "Hints", "Full"}},

        {AERO_SETTING_VOLUME_MUSIC, "audio", "", "Mix", "Music", "How loud the music is."},
        {AERO_SETTING_VOLUME_ENGINE, "audio", "", nullptr, "Engines", "How loud your craft's engine and Turbo are."},
        {AERO_SETTING_VOLUME_SFX, "audio", "", nullptr, "Effects",
         "How loud collisions, scenery and menu sounds are."},
        {AERO_SETTING_VOLUME_ANNOUNCER, "audio", "", nullptr, "Announcer", "How loud the announcer is."},
    };
    return list;
}

void add_control(Config& page, const Control& control, const aero::options::Description& about) {
    const std::string id = about.key;
    if (about.kind == Kind::Toggle) {
        page.add_bool_option(id, control.name, control.description, about.initial != 0.0f);
    } else if (about.kind == Kind::Choice) {
        std::vector<ConfigOptionEnumOption> choices;
        for (uint32_t i = 0; i < control.labels.size(); ++i)
            choices.emplace_back(i, about.names[i], control.labels[i]);
        page.add_enum_option(id, control.name, control.description, choices, uint32_t(about.initial));
    } else {
        page.add_number_option(id, control.name, control.description, about.minimum, about.maximum, control.step,
                               control.precision, control.percent, about.initial);
    }
}

bool governed_by_run_preset(const aero::options::Description& about) {
    switch (aero::options::run_preset()) {
        case aero::options::RunPreset::Authentic: return about.authentic.has_value();
        case aero::options::RunPreset::Modern: return about.modern.has_value();
        default: return false;
    }
}

}

std::span<const AeroSetting> settings_on_page(std::string_view page) {
    static const auto graphics = [] {
        std::vector<AeroSetting> found;
        for (const auto& control : controls()) if (control.page == "graphics") found.push_back(control.setting);
        return found;
    }();
    return page == "graphics" ? std::span<const AeroSetting>(graphics) : std::span<const AeroSetting>();
}

ConfigValueVariant setting_to_page(AeroSetting setting, float value) {
    switch (aero::options::describe(setting).kind) {
        case Kind::Toggle: return value != 0.0f;
        case Kind::Choice: return uint32_t(value);
        default: return double(value);
    }
}

float setting_from_page(AeroSetting setting, const ConfigValueVariant& value) {
    switch (aero::options::describe(setting).kind) {
        case Kind::Toggle: return std::get<bool>(value) ? 1.0f : 0.0f;
        case Kind::Choice: return float(std::get<uint32_t>(value));
        default: return float(std::get<double>(value));
    }
}

void add_settings(Config& page, std::string_view page_id, std::string_view group) {
    for (const Control& control : controls()) {
        if (control.page != page_id || control.group != group) continue;
        const auto& about = aero::options::describe(control.setting);
        if (control.section != nullptr) recompui::config::add_section(std::string(page_id), about.key, control.section);
        add_control(page, control, about);
        if (std::getenv(about.env) != nullptr) lock(page, about.key, {about.env});
        else if (governed_by_run_preset(about)) lock(page, about.key, {"AERO_EXPERIENCE_PRESET"});
        if (page.requires_confirmation) continue;
        page.add_option_change_callback(about.key,
            [setting = control.setting](ConfigValueVariant value, ConfigValueVariant, OptionChangeContext context) {
                if (context != OptionChangeContext::Permanent) return;
                enqueue([setting, chosen = setting_from_page(setting, value)] {
                    if (chosen != aero_setting(setting)) aero::config::set_setting(setting, chosen);
                });
            });
    }
}

void sync_settings(Config& page, std::string_view page_id) {
    for (const Control& control : controls()) {
        if (control.page != page_id) continue;
        sync(page, aero::options::describe(control.setting).key,
             setting_to_page(control.setting, aero_setting(control.setting)));
    }
}

void sync(Config& page, const char* id, ConfigValueVariant value) {
    if (page.get_option_value(id) == value) return;
    page.update_option_value(id, value);
    if (page.requires_confirmation) page.apply_option_value(id);
}

void lock(Config& page, const std::string& id, std::initializer_list<const char*> names) {
    for (const char* name : names) {
        if (std::getenv(name) == nullptr) continue;
        page.update_option_disabled(id, true);
        page.update_option_description(id, page.get_option(id).description +
            "<br /><br />Locked for this run by " + name + ".");
    }
}

std::string experience_summary(aero::config::ExperiencePreset current) {
    using aero::config::ExperiencePreset;
    const char* name = current == ExperiencePreset::Modern2026 ? "Modern 2026"
        : current == ExperiencePreset::Authentic1997 ? "Authentic 1997" : "your own settings";
    return std::string("You are using ") + name + ". Modern 2026 fills the screen at your display's frame rate, adds a "
        "camera that reacts to speed, bloom and haze, runs physics at 60 Hz and skips qualifying. Authentic 1997 plays "
        "exactly like the Nintendo 64 game. That includes the original soundtrack. "
        "Volume, controls and rumble stay as they are.";
}

std::string experience_description() {
    return "Sets the whole game up in one step. You can change anything afterwards."
        "<br /><br />Authentic 1997 plays exactly like the Nintendo 64 game: original picture, camera, handling "
        "rate, race rules and soundtrack."
        "<br /><br />Modern 2026 fills the screen at your display's frame rate, draws the whole circuit with bloom, "
        "speed blur and haze, adds a camera that reacts to speed, runs physics at 60 Hz, and skips qualifying."
        "<br /><br />This changes Graphics, Camera and Gameplay settings, and Authentic 1997 selects the original soundtrack. It leaves volume, controls, rumble and your "
        "window alone.";
}

}
