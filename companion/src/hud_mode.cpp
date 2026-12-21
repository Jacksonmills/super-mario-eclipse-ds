#include "eclipse_ds/hud_mode.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <utility>
#include <vector>

namespace eclipse_ds {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toLower(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

}  // namespace

uint32_t computeTopHudHiddenMask(TopHudMode effectiveMode, GamePhase phase) {
    if (effectiveMode != TopHudMode::CleanTop) {
        return 0u;
    }
    if (phase != GamePhase::InStage) {
        return 0u;
    }
    return kHudElemGameplayAll;
}

const char* topHudModeToConfigValue(TopHudMode mode) {
    return (mode == TopHudMode::ClassicTop) ? "classic" : "clean";
}

bool parseTopHudModeConfigValue(const std::string& value, TopHudMode& outMode) {
    const std::string norm = toLower(trim(value));
    if (norm == "clean" || norm == "cleantop" || norm == "clean_top" || norm == "wiiu" || norm == "0") {
        outMode = TopHudMode::CleanTop;
        return true;
    }
    if (norm == "classic" || norm == "classictop" || norm == "classic_top" || norm == "3ds" || norm == "1") {
        outMode = TopHudMode::ClassicTop;
        return true;
    }
    return false;
}

const char* autoDimPresetToConfigValue(AutoDimPreset preset) {
    switch (preset) {
    case AutoDimPreset::Sec15:
        return "15s";
    case AutoDimPreset::Sec30:
        return "30s";
    case AutoDimPreset::Sec60:
        return "60s";
    case AutoDimPreset::Off:
    default:
        return "off";
    }
}

bool parseAutoDimPresetConfigValue(const std::string& value, AutoDimPreset& outPreset) {
    const std::string norm = toLower(trim(value));
    if (norm == "off" || norm == "0" || norm == "none" || norm == "false") {
        outPreset = AutoDimPreset::Off;
        return true;
    }
    if (norm == "15s" || norm == "15") {
        outPreset = AutoDimPreset::Sec15;
        return true;
    }
    if (norm == "30s" || norm == "30") {
        outPreset = AutoDimPreset::Sec30;
        return true;
    }
    if (norm == "60s" || norm == "60") {
        outPreset = AutoDimPreset::Sec60;
        return true;
    }
    return false;
}

const char* mapOrientationToConfigValue(MapOrientation orientation) {
    return (orientation == MapOrientation::HeadingUp) ? "heading_up" : "north_up";
}

bool parseMapOrientationConfigValue(const std::string& value, MapOrientation& outOrientation) {
    const std::string norm = toLower(trim(value));
    if (norm == "north_up" || norm == "northup" || norm == "north" || norm == "0") {
        outOrientation = MapOrientation::NorthUp;
        return true;
    }
    if (norm == "heading_up" || norm == "headingup" || norm == "heading" || norm == "1") {
        outOrientation = MapOrientation::HeadingUp;
        return true;
    }
    return false;
}

std::string resolveDefaultConfigPath() {
    namespace fs = std::filesystem;

    if (const char* explicitCfg = std::getenv("SMS_ECLIPSE_DS_CONFIG")) {
        if (explicitCfg[0] != '\0') {
            return std::string(explicitCfg);
        }
    }
    if (const char* settingsPath = std::getenv("SMS_SETTINGS")) {
        if (settingsPath[0] != '\0' && std::string(settingsPath) != "/dev/null") {
            fs::path p(settingsPath);
            fs::path dir = p.parent_path();
            if (!dir.empty()) {
                return (dir / "eclipse_ds.cfg").string();
            }
            return "eclipse_ds.cfg";
        }
    }
    if (const char* saveDir = std::getenv("SMS_SAVE_DIR")) {
        if (saveDir[0] != '\0') {
            fs::path p(saveDir);
            fs::path dir = p.parent_path();
            if (!dir.empty()) {
                return (dir / "eclipse_ds.cfg").string();
            }
            return (p / "eclipse_ds.cfg").string();
        }
    }
    if (const char* xdgData = std::getenv("XDG_DATA_HOME")) {
        if (xdgData[0] != '\0') {
            return (fs::path(xdgData) / "sms-port" / "eclipse_ds.cfg").string();
        }
    }
    if (const char* home = std::getenv("HOME")) {
        if (home[0] != '\0') {
            return (fs::path(home) / ".local" / "share" / "sms-port" / "eclipse_ds.cfg").string();
        }
    }
    return "eclipse_ds.cfg";
}

HudModeController::HudModeController(std::string configPath)
    : configPath_(std::move(configPath)) {}

void HudModeController::setConfigPath(std::string configPath) {
    configPath_ = std::move(configPath);
}

bool HudModeController::loadFromDisk(const std::string& configPath) {
    configPath_ = configPath;
    return loadFromDisk();
}

bool HudModeController::loadFromDisk() {
    requestedMode_ = TopHudMode::CleanTop;
    experimentalExactStates_ = false;
    autoDimPreset_ = AutoDimPreset::Off;
    mapDefaultOrientation_ = MapOrientation::NorthUp;
    if (configPath_.empty()) {
        return false;
    }
    std::ifstream in(configPath_);
    if (!in.is_open()) {
        return false;
    }

    bool parsedAny = false;
    std::string line;
    while (std::getline(in, line)) {
        const std::string trimmed = trim(line);
        if (trimmed.empty() || trimmed[0] == '#') {
            continue;
        }
        const size_t eq = trimmed.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        const std::string key = toLower(trim(trimmed.substr(0, eq)));
        const std::string val = trim(trimmed.substr(eq + 1));
        if (key == "top_hud_mode") {
            TopHudMode parsed = TopHudMode::CleanTop;
            if (parseTopHudModeConfigValue(val, parsed)) {
                requestedMode_ = parsed;
                parsedAny = true;
            }
        } else if (key == "experimental_exact_states") {
            const std::string norm = toLower(val);
            if (norm == "1" || norm == "true" || norm == "on" || norm == "yes") {
                experimentalExactStates_ = true;
                parsedAny = true;
            } else if (norm == "0" || norm == "false" || norm == "off" || norm == "no") {
                experimentalExactStates_ = false;
                parsedAny = true;
            }
        } else if (key == "auto_dim_preset") {
            AutoDimPreset parsed = AutoDimPreset::Off;
            if (parseAutoDimPresetConfigValue(val, parsed)) {
                autoDimPreset_ = parsed;
                parsedAny = true;
            }
        } else if (key == "map_default_orientation") {
            MapOrientation parsed = MapOrientation::NorthUp;
            if (parseMapOrientationConfigValue(val, parsed)) {
                mapDefaultOrientation_ = parsed;
                parsedAny = true;
            }
        }
    }
    return parsedAny;
}

bool HudModeController::saveToDisk() const {
    if (configPath_.empty()) {
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path target(configPath_);
    if (target.has_parent_path()) {
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            return false;
        }
    }

    // Preserve any unrelated companion keys/comments that may already live in eclipse_ds.cfg.
    struct ManagedKey {
        const char* key;
        std::string line;
        bool written;
    };
    ManagedKey managed[4] = {
        {"top_hud_mode", std::string("top_hud_mode = ") + topHudModeToConfigValue(requestedMode_), false},
        {"experimental_exact_states",
         std::string("experimental_exact_states = ") + (experimentalExactStates_ ? "1" : "0"), false},
        {"auto_dim_preset", std::string("auto_dim_preset = ") + autoDimPresetToConfigValue(autoDimPreset_), false},
        {"map_default_orientation",
         std::string("map_default_orientation = ") + mapOrientationToConfigValue(mapDefaultOrientation_), false},
    };

    std::vector<std::string> lines;
    {
        std::ifstream in(configPath_);
        std::string line;
        while (std::getline(in, line)) {
            const std::string trimmed = trim(line);
            const size_t eq = trimmed.find('=');
            bool handled = false;
            if (!trimmed.empty() && trimmed[0] != '#' && eq != std::string::npos) {
                const std::string key = toLower(trim(trimmed.substr(0, eq)));
                for (ManagedKey& mk : managed) {
                    if (key == mk.key) {
                        if (!mk.written) {
                            lines.push_back(mk.line);
                            mk.written = true;
                        }
                        handled = true;
                        break;
                    }
                }
            }
            if (!handled) {
                lines.push_back(line);
            }
        }
    }
    if (lines.empty()) {
        lines.push_back("# Super Mario Eclipse DS companion preferences");
    }
    for (const ManagedKey& mk : managed) {
        if (!mk.written) {
            lines.push_back(mk.line);
        }
    }

    const fs::path tmpPath = target.string() + ".tmp";
    {
        std::ofstream out(tmpPath, std::ios::trunc);
        if (!out.is_open()) {
            return false;
        }
        for (const std::string& l : lines) {
            out << l << '\n';
        }
        out.flush();
        if (!out.good()) {
            return false;
        }
    }
    fs::rename(tmpPath, target, ec);
    if (ec) {
        fs::remove(tmpPath, ec);
        std::ofstream direct(target, std::ios::trunc);
        if (!direct.is_open()) {
            return false;
        }
        for (const std::string& l : lines) {
            direct << l << '\n';
        }
        return direct.good();
    }
    return true;
}

void HudModeController::setSecondaryDisplayActive(bool active) {
    secondaryDisplayActive_ = active;
}

bool HudModeController::isSecondaryDisplayActive() const {
    return secondaryDisplayActive_;
}

TopHudMode HudModeController::requestedMode() const {
    return requestedMode_;
}

bool HudModeController::setRequestedMode(TopHudMode mode, bool persist) {
    if (mode != TopHudMode::CleanTop && mode != TopHudMode::ClassicTop) {
        return false;
    }
    requestedMode_ = mode;
    if (persist && !configPath_.empty()) {
        saveToDisk();
    }
    return true;
}

TopHudMode HudModeController::toggleRequestedMode(bool persist) {
    const TopHudMode next = (requestedMode_ == TopHudMode::CleanTop)
        ? TopHudMode::ClassicTop
        : TopHudMode::CleanTop;
    setRequestedMode(next, persist);
    return requestedMode_;
}

TopHudMode HudModeController::effectiveMode() const {
    return resolveEffectiveTopHud(requestedMode_, secondaryDisplayActive_);
}

bool HudModeController::setExperimentalExactStates(bool enabled, bool persist) {
    experimentalExactStates_ = enabled;
    if (persist && !configPath_.empty()) {
        saveToDisk();
    }
    return true;
}

bool HudModeController::setAutoDimPreset(AutoDimPreset preset, bool persist) {
    autoDimPreset_ = preset;
    if (persist && !configPath_.empty()) {
        saveToDisk();
    }
    return true;
}

bool HudModeController::setMapDefaultOrientation(MapOrientation orientation, bool persist) {
    mapDefaultOrientation_ = orientation;
    if (persist && !configPath_.empty()) {
        saveToDisk();
    }
    return true;
}

bool HudModeController::applyCommand(const CompanionCommand& cmd, bool persist) {
    if (cmd.type != CommandType::SetTopHudMode) {
        return false;
    }
    if (cmd.arg0 != static_cast<int32_t>(TopHudMode::CleanTop) &&
        cmd.arg0 != static_cast<int32_t>(TopHudMode::ClassicTop)) {
        return false;
    }
    return setRequestedMode(static_cast<TopHudMode>(cmd.arg0), persist);
}

uint32_t HudModeController::hiddenElementMask(GamePhase phase) const {
    return computeTopHudHiddenMask(effectiveMode(), phase);
}

HudModeController& globalHudModeController() {
    static HudModeController instance;
    return instance;
}

}  // namespace eclipse_ds
