#include "settings.hpp"
#include "common.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <vector>

namespace {
struct Field {
    const char* name;
    enum Kind { Bool, Float, Int } kind;
    void* at;
};

std::vector<Field> fields() {
    Options& o = g_options;
    return {
        {"god", Field::Bool, &o.god}, {"no_ragdoll", Field::Bool, &o.no_ragdoll}, {"invisible", Field::Bool, &o.invisible},
        {"fast_run", Field::Bool, &o.fast_run}, {"frozen", Field::Bool, &o.frozen}, {"noclip", Field::Bool, &o.noclip},
        {"never_wanted", Field::Bool, &o.never_wanted}, {"police_blind", Field::Bool, &o.police_blind}, {"ignored", Field::Bool, &o.ignored},
        {"no_cops", Field::Bool, &o.no_cops}, {"infinite_ammo", Field::Bool, &o.infinite_ammo},
        {"noclip_speed", Field::Float, &o.noclip_speed}, {"run_rate", Field::Float, &o.run_rate}, {"opacity", Field::Float, &o.opacity},
        {"stars", Field::Float, &o.stars},
        {"tough_vehicle", Field::Bool, &o.tough_vehicle}, {"tough_tyres", Field::Bool, &o.tough_tyres}, {"auto_repair", Field::Bool, &o.auto_repair},
        {"stuck_on_bike", Field::Bool, &o.stuck_on_bike}, {"no_car_gravity", Field::Bool, &o.no_car_gravity}, {"enter_spawned", Field::Bool, &o.enter_spawned},
        {"boost", Field::Float, &o.boost},
        {"no_traffic", Field::Bool, &o.no_traffic}, {"no_peds", Field::Bool, &o.no_peds}, {"panic", Field::Bool, &o.panic},
        {"frozen_clock", Field::Bool, &o.frozen_clock}, {"hour", Field::Float, &o.hour}, {"game_speed", Field::Float, &o.game_speed},
        {"wind", Field::Float, &o.wind}, {"gravity", Field::Int, &o.gravity},
        {"esp_peds", Field::Bool, &o.esp_peds}, {"esp_vehicles", Field::Bool, &o.esp_vehicles}, {"esp_bones", Field::Bool, &o.esp_bones},
        {"esp_names", Field::Bool, &o.esp_names}, {"esp_dead", Field::Bool, &o.esp_dead}, {"esp_health", Field::Bool, &o.esp_health},
        {"esp_lines", Field::Bool, &o.esp_lines}, {"esp_range", Field::Float, &o.esp_range},
        {"radar", Field::Bool, &o.radar}, {"speedometer", Field::Bool, &o.speedometer}, {"compass", Field::Bool, &o.compass},
        {"coords", Field::Bool, &o.coords}, {"fps", Field::Bool, &o.fps}, {"crosshair", Field::Bool, &o.crosshair},
        {"radar_range", Field::Float, &o.radar_range}, {"radar_size", Field::Float, &o.radar_size}, {"crosshair_size", Field::Float, &o.crosshair_size},
        {"language", Field::Int, &o.language}, {"accent", Field::Int, &o.accent}, {"context_key", Field::Int, &o.context_key},
        {"sensitivity", Field::Float, &o.sensitivity}, {"ui_scale", Field::Float, &o.ui_scale}, {"panel_opacity", Field::Float, &o.panel_opacity},
        {"range", Field::Float, &o.range}, {"slow_motion", Field::Bool, &o.slow_motion}, {"info_card", Field::Bool, &o.info_card},
        {"ctx_peds", Field::Bool, &o.ctx_peds}, {"ctx_vehicles", Field::Bool, &o.ctx_vehicles}, {"ctx_objects", Field::Bool, &o.ctx_objects},
        {"ctx_world", Field::Bool, &o.ctx_world}, {"ctx_self", Field::Bool, &o.ctx_self},
    };
}

std::filesystem::path path() {
    wchar_t base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    std::filesystem::path dir = n ? std::filesystem::path(base) : std::filesystem::temp_directory_path();
    dir /= product::kFolder;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "settings_cpp.txt";
}

std::string dump() {
    std::ostringstream out;
    for (const Field& f : fields()) {
        out << f.name << '=';
        if (f.kind == Field::Bool) out << (*static_cast<bool*>(f.at) ? 1 : 0);
        else if (f.kind == Field::Int) out << *static_cast<int*>(f.at);
        else out << *static_cast<float*>(f.at);
        out << '\n';
    }
    return out.str();
}

std::string g_saved;
}  // namespace

namespace settings {
void load() {
    std::ifstream in(path());
    std::string line;
    auto list = fields();
    while (std::getline(in, line)) {
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string key = line.substr(0, eq), value = line.substr(eq + 1);
        for (const Field& f : list) {
            if (key != f.name) continue;
            if (f.kind == Field::Bool) *static_cast<bool*>(f.at) = value == "1";
            else if (f.kind == Field::Int) *static_cast<int*>(f.at) = atoi(value.c_str());
            else *static_cast<float*>(f.at) = static_cast<float>(atof(value.c_str()));
        }
    }
    g_saved = dump();
}

void save_if_changed() {
    std::string now = dump();
    if (now == g_saved) return;
    std::ofstream out(path(), std::ios::trunc);
    if (out << now) g_saved = now;
}

void reset() { g_options = Options{}; }
}  // namespace settings
