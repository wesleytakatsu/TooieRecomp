#include "tooie_dev_cheats.h"
#include "tooie_story_coop.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <fstream>
#include <mutex>
#include <sstream>
#include <system_error>

#include <json/json.hpp>

namespace tooie_dev_cheats {

namespace {

constexpr uint16_t kDpadMask = 0x0F00; // D-pad up/down/left/right

std::mutex settings_mutex;
Settings current_settings;
std::atomic<bool> unlocked{false};
std::array<std::array<std::atomic<bool>, kCheatCount>, kPlayerCount> requests{};
std::array<Chord, kPlayerCount> player_chords; // only touched by the input callback
std::array<Turbo, kControllerCount> controller_turbo; // only touched by the input callback

unsigned clamp_rate(unsigned rate) { return std::clamp(rate, kTurboRateMin, kTurboRateMax); }

// Banjo and Kazooie standing or walking: the states seen before a flight pad takeoff and before the game switched the
// Breegull Blaster on.
bool on_ground(uint32_t transform, uint32_t state) {
    return (transform == kTransformBanjoKazooie) && ((state == kStateIdle) || (state == 0x2) || (state == 0x4));
}

} // namespace

uint16_t direction_button(Direction direction) {
    switch (direction) {
    case Direction::Up:
        return 0x0800;
    case Direction::Down:
        return 0x0400;
    case Direction::Left:
        return 0x0200;
    case Direction::Right:
        return 0x0100;
    }

    return 0;
}

const char* direction_name(Direction direction) {
    switch (direction) {
    case Direction::Up:
        return "up";
    case Direction::Down:
        return "down";
    case Direction::Left:
        return "left";
    case Direction::Right:
        return "right";
    }

    return "up";
}

std::optional<Direction> direction_from_name(std::string_view name) {
    for (Direction direction : {Direction::Up, Direction::Down, Direction::Left, Direction::Right}) {
        if (name == direction_name(direction)) {
            return direction;
        }
    }

    return std::nullopt;
}

const char* cheat_key(Cheat cheat) {
    switch (cheat) {
    case Cheat::Fly:
        return "fly";
    case Cheat::Blaster:
        return "blaster";
    case Cheat::Count:
        break;
    }

    return "";
}

std::optional<uint32_t> fly_state(uint32_t transform, uint32_t state) {
    if (on_ground(transform, state)) {
        return kStateFlyLaunch;
    }

    return std::nullopt;
}

std::optional<uint32_t> blaster_state(uint32_t transform, uint32_t state) {
    if (on_ground(transform, state)) {
        return kStateBlasterEnter;
    }

    // The Blaster's own idle and movement states, seen between the game's enter and exit requests.
    const bool in_blaster_move = (state == 0xCA) || (state == 0xCC) || (state == 0xCE) || (state == 0xD1);
    if ((transform == kTransformBlaster) && in_blaster_move) {
        return kStateBlasterExit;
    }

    return std::nullopt;
}

uint16_t Chord::step(bool debug_held, uint16_t buttons) {
    const uint16_t dpad = buttons & kDpadMask;
    const uint16_t pressed = dpad & ~previous_dpad;
    previous_dpad = dpad;
    return debug_held ? pressed : 0;
}

uint16_t Turbo::step(bool turbo_held, uint16_t buttons, double seconds, unsigned rate) {
    const uint16_t target = turbo_held ? (buttons & kTurboButtons) : 0;
    if (target == 0) {
        active = 0;
        return buttons;
    }
    if ((active == 0) || !std::isfinite(seconds) || (seconds < start)) {
        start = seconds;
    }
    active = target;
    const double phase = (seconds - start) * double(clamp_rate(rate));
    const bool pressed = (phase - std::floor(phase)) < 0.5;
    return pressed ? buttons : uint16_t(buttons & ~target);
}

Settings settings() {
    std::lock_guard lock(settings_mutex);
    return current_settings;
}

void set_settings(const Settings& settings) {
    {
        std::lock_guard lock(settings_mutex);
        current_settings = settings;
        current_settings.turbo_rate = clamp_rate(settings.turbo_rate);
    }
    reset_requests();
}

void set_unlocked(bool value) {
    unlocked = value;
    if (!value) reset_requests();
}

bool is_unlocked() { return unlocked.load(); }

void on_player_input(int player, bool debug_held, uint16_t buttons) {
    if (player < 0 || player >= kPlayerCount) return;
    const uint16_t pressed = player_chords[player].step(debug_held, buttons);
    if ((pressed == 0) || !unlocked) {
        return;
    }

    const Settings current = settings();
    for (size_t i = 0; i < kCheatCount; i++) {
        const CheatSettings& cheat = current.cheats[i];
        if (cheat.enabled && ((pressed & direction_button(cheat.direction)) != 0)) {
            requests[player][i] = true;
        }
    }
}

uint16_t apply_turbo(int controller, bool turbo_held, uint16_t buttons, double seconds) {
    if (controller < 0 || controller >= kControllerCount) return buttons;
    const Settings current = settings();
    const bool on = unlocked && current.turbo;
    return controller_turbo[controller].step(on && turbo_held, buttons, seconds, current.turbo_rate);
}

bool take_request(int player, Cheat cheat) {
    if (player < 0 || player >= kPlayerCount || size_t(cheat) >= kCheatCount) return false;
    const bool pending = requests[player][size_t(cheat)].exchange(false);
    return pending && unlocked && settings()[cheat].enabled;
}

void reset_requests() {
    for (auto& player : requests) for (auto& request : player) request = false;
}

bool two_players_active() {
    return unlocked && settings().two_players;
}

bool two_players_map(int map) {
    return tooie_story_coop::original_map_allowed(unsigned(map));
}

Settings parse_settings(const std::string& json_text) {
    Settings result;
    const nlohmann::json root = nlohmann::json::parse(json_text, nullptr, false);
    if (!root.is_object()) {
        return result;
    }

    for (size_t i = 0; i < kCheatCount; i++) {
        const char* key = cheat_key(Cheat(i));
        if (!root.contains(key) || !root[key].is_object()) {
            continue;
        }

        const nlohmann::json& item = root[key];
        CheatSettings& cheat = result.cheats[i];
        if (item.contains("enabled") && item["enabled"].is_boolean()) {
            cheat.enabled = item["enabled"].get<bool>();
        }

        if (item.contains("direction") && item["direction"].is_string()) {
            cheat.direction = direction_from_name(item["direction"].get<std::string>()).value_or(cheat.direction);
        }
    }

    if (root.contains("two_players") && root["two_players"].is_boolean()) {
        result.two_players = root["two_players"].get<bool>();
    }
    if (root.contains("character_menu") && root["character_menu"].is_boolean()) {
        result.character_menu = root["character_menu"].get<bool>();
    }
    if (root.contains("character_menu_direction") && root["character_menu_direction"].is_string()) {
        result.character_menu_direction = direction_from_name(root["character_menu_direction"].get<std::string>())
            .value_or(result.character_menu_direction);
    }
    if (root.contains("turbo") && root["turbo"].is_boolean()) {
        result.turbo = root["turbo"].get<bool>();
    }
    if (root.contains("turbo_rate") && root["turbo_rate"].is_number_integer()) {
        result.turbo_rate = clamp_rate(unsigned(std::clamp<int64_t>(root["turbo_rate"].get<int64_t>(), 0, 1000)));
    }

    return result;
}

std::string serialize_settings(const Settings& settings) {
    nlohmann::json root = {{"version", 1}};
    for (size_t i = 0; i < kCheatCount; i++) {
        const CheatSettings& cheat = settings.cheats[i];
        root[cheat_key(Cheat(i))] = {{"enabled", cheat.enabled}, {"direction", direction_name(cheat.direction)}};
    }

    root["two_players"] = settings.two_players;
    root["character_menu"] = settings.character_menu;
    root["character_menu_direction"] = direction_name(settings.character_menu_direction);
    root["turbo"] = settings.turbo;
    root["turbo_rate"] = clamp_rate(settings.turbo_rate);
    return root.dump(2) + "\n";
}

Settings load_settings(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }

    std::stringstream text;
    text << file.rdbuf();
    return parse_settings(text.str());
}

bool save_settings(const std::filesystem::path& path, const Settings& settings) {
    // Write a temporary file and rename it, so a crash never leaves a half-written file.
    std::filesystem::path temporary = path;
    temporary += ".tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        if (!file) {
            return false;
        }

        file << serialize_settings(settings);
        if (!file) {
            return false;
        }
    }

    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    return !error;
}

} // namespace tooie_dev_cheats
