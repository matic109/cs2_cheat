// Built by Olivia — https://discord.gg/TuYdwURgMH
#include "Common.h"
#include "Aim.h"
#include <cerrno>
#include <limits>

namespace cs2 {
static std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}
bool readIni(const std::wstring& path, Ini& values, std::string& error) {
    values.clear();
    error.clear();
    FILE* file = _wfopen(path.c_str(), L"rb");
    if (!file) { error = "Configuration file could not be opened."; return false; }
    std::array<char, 65537> bytes{};
    const auto size = std::fread(bytes.data(), 1, bytes.size(), file);
    const bool failed = std::ferror(file) != 0;
    std::fclose(file);
    if (failed || size == bytes.size()) { error = "Configuration is unreadable or exceeds 64 KiB."; return false; }
    std::string content(bytes.data(), size);
    if (content.compare(0, 3, "\xEF\xBB\xBF") == 0) content.erase(0, 3);
    std::size_t start = 0;
    while (start < content.size()) {
        auto end = content.find('\n', start);
        if (end == std::string::npos) end = content.size();
        const auto line = trim(content.substr(start, end - start));
        start = end + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        const auto separator = line.find('=');
        if (separator == std::string::npos) { error = "Malformed configuration line."; return false; }
        const auto key = trim(line.substr(0, separator)), value = trim(line.substr(separator + 1));
        if (key.empty() || key.size() > 96 || value.empty() || value.size() > 256 || !values.emplace(key, value).second) {
            error = "Duplicate, empty or oversized configuration field.";
            return false;
        }
    }
    return true;
}
static bool number(const std::string& text, std::uint32_t& result) {
    if (text.empty() || text[0] == '-' || text[0] == '+') return false;
    errno = 0;
    char* end{};
    const int base = text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X') ? 16 : 10;
    const auto value = std::strtoull(text.c_str(), &end, base);
    if (errno || end == text.c_str() || *end != '\0' || value > UINT32_MAX) return false;
    result = static_cast<std::uint32_t>(value);
    return true;
}
static bool list(const Ini& ini, const char* key, std::vector<std::uint32_t>& result) {
    result.clear();
    const auto found = ini.find(key);
    if (found == ini.end()) return false;
    std::size_t start = 0;
    do {
        auto end = found->second.find(',', start);
        if (end == std::string::npos) end = found->second.size();
        std::uint32_t value{};
        if (!number(trim(found->second.substr(start, end - start)), value)) return false;
        result.push_back(value);
        if (result.size() > 128) return false;
        start = end + 1;
    } while (start <= found->second.size());
    return true;
}
bool loadOffsets(const std::wstring& path, Offsets& result, std::string& error) {
    Ini ini;
    if (!readIni(path, ini, error)) return false;
    Offsets candidate{};
    struct Field { const char* name; std::uint32_t* value; };
    Field fields[] = {
        {"dwEntityList", &candidate.entityList}, {"dwLocalPlayerPawn", &candidate.localPawn},
        {"dwLocalPlayerController", &candidate.localController}, {"dwViewMatrix", &candidate.viewMatrix},
        {"dwViewAngles", &candidate.viewAngles},
        {"m_hPlayerPawn", &candidate.playerPawn}, {"m_hController", &candidate.controller},
        {"m_iHealth", &candidate.health}, {"m_iMaxHealth", &candidate.maxHealth}, {"m_iTeamNum", &candidate.team},
        {"m_lifeState", &candidate.life}, {"m_pGameSceneNode", &candidate.scene}, {"m_vecAbsOrigin", &candidate.origin},
        {"m_bDormant", &candidate.dormant}, {"m_iszPlayerName", &candidate.name}, {"m_pCollision", &candidate.collision},
        {"m_vecMins", &candidate.mins}, {"m_vecMaxs", &candidate.maxs}, {"m_modelState", &candidate.modelState},
        {"bone_array_offset", &candidate.boneArray}, {"bone_stride", &candidate.boneStride},
        {"m_entitySpottedState", &candidate.spotted}, {"m_bSpottedByMask", &candidate.spottedBy},
        {"m_flFlashOverlayAlpha", &candidate.flashOverlayAlpha}, {"m_flFlashScreenshotAlpha", &candidate.flashScreenshotAlpha},
        {"entity_chunk_offset", &candidate.chunkOffset}
    };
    for (std::size_t i = 0; i < std::size(fields); ++i) {
        const auto found = ini.find(fields[i].name);
        if (found == ini.end() || !number(found->second, *fields[i].value) ||
            *fields[i].value > (i < 5 ? 0x20000000U : 0x100000U) || (i < 5 && *fields[i].value == 0)) {
            error = std::string("Missing or invalid offset: ") + fields[i].name;
            return false;
        }
    }
    if (!candidate.flashOverlayAlpha || !candidate.flashScreenshotAlpha) {
        error = "Missing flash visibility offsets; refresh offsets."; return false;
    }
    std::uint32_t count{};
    const auto found = ini.find("max_players");
    std::vector<std::uint32_t> joints;
    if (found == ini.end() || !number(found->second, count) || count < 1 || count > 128 ||
        candidate.chunkOffset > 256 || candidate.chunkOffset % 8 != 0 ||
        candidate.boneStride < 12 || candidate.boneStride > 64 || candidate.boneStride % 4 != 0 ||
        !list(ini, "entity_stride_candidates", candidate.strides) || candidate.strides.empty() || candidate.strides.size() > 4 ||
        !list(ini, "bone_indices", joints) || joints.size() != JointCount) {
        error = "Invalid entity or bone layout bounds.";
        return false;
    }
    for (const auto stride : candidate.strides) if (stride < 16 || stride > 512 || stride % 8 != 0) {
        error = "Invalid entity stride."; return false;
    }
    for (std::size_t i = 0; i < joints.size(); ++i) {
        if (joints[i] > 127) { error = "Invalid bone index."; return false; }
        candidate.joints[i] = joints[i];
    }
    candidate.maxPlayers = static_cast<int>(count);
    result = std::move(candidate);
    return true;
}
static bool flag(const Ini& ini, const char* key, bool fallback) {
    const auto found = ini.find(key);
    if (found == ini.end()) return fallback;
    std::string value = found->second;
    for (char& ch : value) if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
    if (value == "true") return true;
    if (value == "false") return false;
    return fallback;
}
static int bounded(const Ini& ini, const char* key, int fallback, int minimum, int maximum) {
    const auto found = ini.find(key);
    std::uint32_t value{};
    return found != ini.end() && number(found->second,value) && value >= static_cast<std::uint32_t>(minimum) &&
        value <= static_cast<std::uint32_t>(maximum) ? static_cast<int>(value) : fallback;
}
Settings loadSettings(const std::wstring& path) {
    Settings result;
    Ini ini;
    std::string error;
    if (!readIni(path, ini, error)) return result;
    result.enabled = flag(ini, "enabled", true);
    result.boxes = flag(ini, "boxes", true);
    result.names = flag(ini, "names", true);
    result.health = flag(ini, "health", true);
    result.distances = flag(ini, "distances", true);
    result.teammates = flag(ini, "teammates", false);
    result.glow = flag(ini, "glow", true);
    result.spottingColors = flag(ini, "spotting_colors", true);
    result.streamerMode = flag(ini, "streamer_mode", false);
    const auto range = ini.find("max_distance_m");
    std::uint32_t distance{};
    if (range != ini.end() && number(range->second, distance) && distance <= 1000) result.maxDistance = static_cast<int>(distance);
    result.aim.enabled = flag(ini,"aim_enabled",false);
    result.aim.wallCheck = flag(ini,"aim_wall_check",true);
    result.aim.teamCheck = flag(ini,"aim_team_check",true);
    result.aim.toggle = flag(ini,"aim_toggle",false);
    result.aim.drawFov = flag(ini,"aim_draw_fov",true);
    result.aim.parts = static_cast<std::uint32_t>(bounded(ini,"aim_parts",1,0,static_cast<int>(AimAllParts)));
    result.aim.key = bounded(ini,"aim_key",VK_RBUTTON,1,254);
    if (!aimKeyAllowed(result.aim.key)) result.aim.key = VK_RBUTTON;
    result.aim.fov = bounded(ini,"aim_fov_px",120,10,600);
    result.aim.smoothing = bounded(ini,"aim_smoothing",8,1,30);
    return result;
}
bool saveSettings(const std::wstring& path, const Settings& s) {
    const std::wstring temp = path + L".internal.tmp";
    FILE* file = _wfopen(temp.c_str(), L"wb");
    if (!file) return false;
    const auto b = [](bool value) { return value ? "True" : "False"; };
    const int written = std::fprintf(file,
        "# Built by Olivia — https://discord.gg/TuYdwURgMH\n"
        "enabled=%s\nboxes=%s\nnames=%s\nhealth=%s\ndistances=%s\nteammates=%s\nmax_distance_m=%d\nglow=%s\nspotting_colors=%s\nstreamer_mode=%s\n"
        "aim_enabled=%s\naim_wall_check=%s\naim_team_check=%s\naim_toggle=%s\naim_draw_fov=%s\n"
        "aim_parts=%u\naim_key=%d\naim_fov_px=%d\naim_smoothing=%d\n",
        b(s.enabled), b(s.boxes), b(s.names), b(s.health), b(s.distances), b(s.teammates), s.maxDistance,
        b(s.glow), b(s.spottingColors), b(s.streamerMode), b(s.aim.enabled),b(s.aim.wallCheck),b(s.aim.teamCheck),b(s.aim.toggle),
        b(s.aim.drawFov),s.aim.parts,s.aim.key,s.aim.fov,s.aim.smoothing);
    const bool flushed = std::fflush(file) == 0;
    const bool closed = std::fclose(file) == 0;
    if (written < 0 || !flushed || !closed || !MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(temp.c_str());
        return false;
    }
    return true;
}
}
