#pragma once

#include <initializer_list>
#include <span>
#include <string>
#include <string_view>

#include "aero_settings.h"
#include "recompui/config.h"

namespace aero::menu {

std::span<const AeroSetting> settings_on_page(std::string_view page);

recomp::config::ConfigValueVariant setting_to_page(AeroSetting setting, float value);
float setting_from_page(AeroSetting setting, const recomp::config::ConfigValueVariant& value);

void add_settings(recomp::config::Config& page, std::string_view page_id, std::string_view group = {});
void sync_settings(recomp::config::Config& page, std::string_view page_id);

void sync(recomp::config::Config& page, const char* id, recomp::config::ConfigValueVariant value);
void lock(recomp::config::Config& page, const std::string& id, std::initializer_list<const char*> names);

std::string experience_description();

}
