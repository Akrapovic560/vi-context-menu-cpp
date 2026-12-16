#include "common.hpp"
#include <cstdarg>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <mutex>

static std::filesystem::path log_path() {
    wchar_t base[MAX_PATH]{};
    DWORD n = GetEnvironmentVariableW(L"APPDATA", base, MAX_PATH);
    std::filesystem::path dir = n ? std::filesystem::path(base) : std::filesystem::temp_directory_path();
    dir /= product::kFolder;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    return dir / "menu.log";
}

void log_line(const std::string& message) {
    static std::mutex lock;
    std::lock_guard guard(lock);
    auto path = log_path();
    std::error_code ec;
    if (std::filesystem::exists(path, ec) && std::filesystem::file_size(path, ec) > 200000) std::filesystem::remove(path, ec);
    std::ofstream file(path, std::ios::app);
    file << static_cast<long long>(std::time(nullptr)) << ' ' << message << '\n';
}

void log_linef(const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    vsnprintf(text, sizeof text, format, args);
    va_end(args);
    log_line(text);
}
