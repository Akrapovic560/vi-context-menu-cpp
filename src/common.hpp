// Shared basics: the names of this program, the log, and small helpers.
#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <string>

namespace product {
inline constexpr const wchar_t* kName = L"VI Context Menu";
inline constexpr const char* kId = "VIContextMenu";
inline constexpr const char* kFolder = "vi_context_menu";
}  // namespace product

// Writes a line to %APPDATA%\vi_context_menu\menu.log (the same file as the launcher shows).
void log_line(const std::string& message);
void log_linef(const char* format, ...);
