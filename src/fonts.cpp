#include "fonts.hpp"
#include "embedded.hpp"

void fonts::load(float pixels, ImFont** body, ImFont** title) {
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();
    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;  // the data lives in the program
    config.OversampleH = 2;
    config.OversampleV = 2;
    config.PixelSnapH = false;
    // Inter is drawn a little larger than Segoe UI at the same size.
    float size = pixels * 0.94f;
    *body = io.Fonts->AddFontFromMemoryTTF(const_cast<char*>(embedded::inter_regular.data), static_cast<int>(embedded::inter_regular.size), size, &config);
    *title = io.Fonts->AddFontFromMemoryTTF(const_cast<char*>(embedded::inter_semibold.data), static_cast<int>(embedded::inter_semibold.size), size * 1.24f, &config);
    io.Fonts->Build();
}
