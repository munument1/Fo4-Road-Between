#pragma once
#include "fusionui/Abi.h"

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace fusionui {
    class Client;

    // One row of the global MOD SETTINGS search. `section` is shown under the result; `page` comes back to the panel
    // through TakeSettingsJump so it can open the right page. A `page` starting with '@' has the settings window scroll to
    // the control named `label` and frame it.
    struct SettingsEntry {
        std::string label;
        std::string section;
        std::string help;
        std::string page;
    };
    struct SettingsJump {
        std::string page;
        std::string label;
    };
    // Replaces this settings panel's entries; any thread. Call again whenever the rows change.
    void SetSettingsIndex(const Client& client, std::span<const SettingsEntry> entries);
    std::vector<FUSIONUI_SettingsHit> SearchSettings(std::string_view query, std::uint32_t limit = 60);
    // Opens the panel and leaves the jump for it; the panel's Draw collects it with TakeSettingsJump.
    bool JumpToSetting(FUSIONUI_ClientId id, std::string_view page, std::string_view label);
    std::optional<SettingsJump> TakeSettingsJump(const Client& client);

    std::vector<FUSIONUI_SettingsPanel> SettingsPanels();
    // Zero reopens the last selected panel, or the first registered panel.
    bool OpenSettings(FUSIONUI_ClientId id = 0);
    const char* SettingsCategory(FUSIONUI_ClientId id);
    // The MOD SETTINGS search box, shared by every panel: a panel draws only the rows whose label or help
    // matches (case-insensitive), and a section heading only when one of its rows does.
    std::string_view SettingsSearch();
    bool SettingsMatches(std::string_view label, std::string_view help = {});
}
