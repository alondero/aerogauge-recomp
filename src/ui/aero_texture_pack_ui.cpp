// SPDX-License-Identifier: GPL-3.0-or-later
#include "aero_texture_pack_ui.h"

#include "composites/ui_mod_menu.h"

#if !defined(__ANDROID__) && !defined(__PROSPERO__)
#include "aero_http.h"
#include "aero_log.h"
#include "aero_texture_pack.h"
#include "elements/ui_label.h"
#include "librecomp/mods.hpp"
#include "recompui/config.h"
#include "recompui/recompui.h"
#include "ultramodern/ultramodern.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <string>
#include <thread>
#endif

namespace aero::menu {

#if !defined(__ANDROID__) && !defined(__PROSPERO__)
namespace {

using namespace recompui;
using texture_pack::Outcome;

struct Entry {
    texture_pack::Pack pack;
    const char* title;
    const char* short_description;
    const char* overview;
};

constexpr std::array<Entry, 2> entries{{
    {texture_pack::hd, "HD texture pack", "Download or update every HD texture",
     "Sharper textures for tracks, skies, craft, menus, the race display and all lettering. USA only. "
     "Download gets the newest pack from this project\u2019s GitHub releases (about 200 MB) and puts it "
     "in your mods folder. It then appears in this list, where you can turn it on or off. Use this pack "
     "or HD text, not both."},
    {texture_pack::hd_text, "HD text pack", "Download or update the HD lettering",
     "Sharper lettering only, in fonts, menus, the race display, course signs and craft. USA only. "
     "Download gets the newest pack from this project\u2019s GitHub releases (about 150 MB) and puts it "
     "in your mods folder. It then appears in this list, where you can turn it on or off. Use this pack "
     "or HD, not both."},
}};

constexpr char user_agent[] = "AeroGaugeRecomp";
constexpr char update_waiting[] = "The update is downloaded. It will be installed when you restart the game.";

std::jthread worker;
const Entry* job = nullptr;
std::atomic<bool> done{false};
std::atomic<std::uint64_t> received{0};
std::atomic<std::uint64_t> total{0};
texture_pack::Result result;

std::filesystem::path staging_path(const Entry& entry) {
    return recomp::mods::get_mods_directory() / (std::string(entry.pack.file_name) + ".part");
}

std::filesystem::path known_pack(const Entry& entry) {
    return recomp::mods::get_mod_filename(entry.pack.mod_id);
}

std::filesystem::path target_path(const Entry& entry) {
    const auto known = known_pack(entry);
    return known.empty() ? recomp::mods::get_mods_directory() / entry.pack.file_name : known;
}

void press(const Entry& entry) {
    if (worker.joinable()) {
        if (job == &entry) worker.request_stop();
        return;
    }
    if (!http::available()) {
        open_info_prompt(entry.title, "Downloads need the libcurl library, which is not installed. Install it, or get " +
            std::string(entry.pack.file_name) + " from " + texture_pack::releases_page +
            " and put it in the mods folder.", "OK", {}, ButtonStyle::Tertiary);
        return;
    }
    std::error_code ec;
    if (ultramodern::is_game_started() && std::filesystem::exists(texture_pack::pending_path(target_path(entry)), ec)) {
        open_info_prompt(entry.title, update_waiting, "OK", {}, ButtonStyle::Tertiary);
        return;
    }
    done.store(false, std::memory_order_relaxed);
    received.store(0, std::memory_order_relaxed);
    total.store(0, std::memory_order_relaxed);
    job = &entry;
    worker = std::jthread([name = entry.pack.file_name, installed = target_path(entry),
                           staging = staging_path(entry)](std::stop_token stop) {
        result = texture_pack::fetch(name, installed, staging, user_agent, http::perform,
            [stop] { return stop.stop_requested(); },
            [](std::uint64_t count, std::uint64_t size) {
                total.store(size, std::memory_order_relaxed);
                received.store(count, std::memory_order_relaxed);
            });
        done.store(true, std::memory_order_release);
    });
}

std::string install(const Entry& entry) {
    const bool playing = ultramodern::is_game_started();
    const auto known = known_pack(entry);
    const auto target = target_path(entry);
    const bool wait = playing && !known.empty();

    if (!playing) recomp::mods::close_mods();
    std::string error;
    const bool replaced = texture_pack::replace_file(staging_path(entry),
        wait ? texture_pack::pending_path(target) : target, error);
    if (replaced && wait) return update_waiting;
    std::error_code ec;
    if (replaced) std::filesystem::remove(texture_pack::pending_path(target), ec);
    recomp::mods::scan_mods();
    update_mod_list(false);
    if (!replaced) {
        AERO_LOG_ERROR("mods", "texture pack: %s\n", error.c_str());
        const auto path = target.u8string();
        return "The pack was downloaded but could not be put in the mods folder. Check that " +
            std::string(path.begin(), path.end()) + " can be replaced, then try again.";
    }
    AERO_LOG_INFO("mods", "texture pack installed\n");
    if (known_pack(entry).empty())
        return "The pack was downloaded, but this version of the game cannot use it. Update the game, then try again.";
    if (!recomp::mods::is_mod_enabled(entry.pack.mod_id))
        return std::string("The ") + entry.title + " is installed. Select it in the Mods list and turn it on.";
    if (known.empty()) {
        for (const Entry& other : entries) {
            if (&other == &entry || known_pack(other).empty() ||
                !recomp::mods::is_mod_enabled(other.pack.mod_id)) continue;
            recomp::mods::enable_mod(other.pack.mod_id, false);
            update_mod_list(false);
            return std::string("The ") + entry.title + " is installed and turned on. The " + other.title +
                " was turned off.";
        }
    }
    return std::string("The ") + entry.title + " is installed and turned on.";
}

class DownloadControls;
DownloadControls* controls = nullptr;

class DownloadControls : public Container {
public:
    DownloadControls(ResourceId id, Element* parent, const Entry* entry)
        : Container(id, parent, FlexDirection::Row, JustifyContent::SpaceBetween), entry(*entry) {
        auto context = get_current_context();
        set_width(100.0f, Unit::Percent);
        set_align_items(AlignItems::Center);
        set_gap(16.0f);

        status = context.create_element<Label>(this, LabelStyle::Small);
        status->set_min_width(0.0f);
        action = context.create_element<Button>(this, "Download", ButtonStyle::Secondary);
        action->set_flex_shrink(0.0f);
        action->add_pressed_callback([entry] { press(*entry); });
        installed = !known_pack(*entry).empty();
        controls = this;
        refresh();
    }

    ~DownloadControls() override { if (controls == this) controls = nullptr; }

    void refresh() {
        const bool busy = worker.joinable() && job == &entry;
        const bool other_busy = worker.joinable() && job != &entry;
        const bool cancelling = busy && worker.get_stop_token().stop_requested();
        std::string message;
        if (cancelling) message = "Cancelling\u2026";
        else if (busy) {
            const auto size = total.load(std::memory_order_relaxed);
            message = size == 0 ? "Checking for the newest pack\u2026"
                : "Downloading " + std::to_string(received.load(std::memory_order_relaxed) / 1'000'000) +
                    " of " + std::to_string(size / 1'000'000) + " MB\u2026";
        } else if (other_busy) message = "Waiting for the other download";
        else message = installed ? "Installed" : "Not installed";
        if (message == last_status) return;
        auto context = config::get_config_context_id();
        const bool opened = context.open_if_not_already();
        status->set_text(message);
        action->set_text(busy ? "Cancel" : installed ? "Update" : "Download");
        action->set_enabled(!cancelling && !other_busy);
        if (opened) context.close();
        last_status = std::move(message);
    }

private:
    const Entry& entry;
    Label* status = nullptr;
    Button* action = nullptr;
    bool installed = false;
    std::string last_status;
};

}

std::vector<BuiltinMod> texture_pack_entries() {
    std::vector<BuiltinMod> rows;
    for (const Entry& entry : entries) {
        rows.push_back({
            .details = {
                .display_name = entry.title,
                .description = entry.overview,
                .short_description = entry.short_description,
            },
            .is_enabled = [] { return true; },
            .create_controls = [&entry](ContextId context, Element* parent) {
                context.create_element<DownloadControls>(parent, &entry);
            },
        });
    }
    return rows;
}

void tick_texture_packs() {
    if (!worker.joinable()) return;
    if (done.load(std::memory_order_acquire)) {
        const Entry& entry = *job;
        worker.join();
        worker = {};
        job = nullptr;
        std::string message;
        switch (result.outcome) {
        case Outcome::Failed: message = result.error; break;
        case Outcome::Cancelled: break;
        case Outcome::UpToDate:
            if (known_pack(entry).empty()) {
                recomp::mods::scan_mods();
                update_mod_list(false);
            }
            message = "You already have the newest pack. Select it in the Mods list to turn it on or off.";
            break;
        case Outcome::Downloaded: message = install(entry); break;
        }
        if (!message.empty()) {
            if (is_context_shown(config::get_config_context_id()) && !is_prompt_open())
                open_info_prompt(entry.title, message, "OK", {}, ButtonStyle::Tertiary);
            else open_notification(entry.title, message);
        }
    }
    if (controls) controls->refresh();
}

void shutdown_texture_packs() {
    if (!worker.joinable()) return;
    worker.request_stop();
    worker.join();
}

#else
std::vector<recompui::BuiltinMod> texture_pack_entries() { return {}; }
void tick_texture_packs() {}
void shutdown_texture_packs() {}
#endif

}
