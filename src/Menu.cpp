#include "Menu.h"
#include "ScriptHookV.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
using gta::invoke;
struct Color { int r, g, b, a = 255; };
constexpr Color ink{12, 19, 28, 238};
constexpr Color white{245, 249, 251};
constexpr Color subtle{167, 186, 198};
constexpr Color mint{98, 237, 193};
constexpr Color warning{255, 185, 108};

// Layout in units of 1/1080 screen height, anchored to the user's HUD safe zone.
struct Panel {
    float width;
    float left;
    float top;

    void rect(float x, float y, float w, float h, Color color) const {
        invoke(0x3A618A217E5154F0, left + (x + w / 2) / width,
               top + (y + h / 2) / 1080, w / width, h / 1080,
               color.r, color.g, color.b, color.a, 0);
    }

    void text(float x, float y, const char* label, float size, Color color,
              bool right = false, int font = 4) const {
        const float position = left + x / width;
        invoke(0x66E0276CC5F6B9DA, font);                         // SET_TEXT_FONT
        invoke(0x07C837F9A01C34C9, 0.0f, size);                  // SET_TEXT_SCALE
        invoke(0xBE6B23FFA53FB442, color.r, color.g, color.b, color.a);
        invoke(0x4E096588B13FFECA, right ? 2 : 1);              // SET_TEXT_JUSTIFICATION
        invoke(0x63145D9C883A1A70, 0.0f, right ? position : 1.0f);
        invoke(0x25FBB336DF1804CB, "STRING");                   // BEGIN_TEXT_COMMAND_DISPLAY_TEXT
        invoke(0x6C188BE134E074AA, label);
        invoke(0xCD015E5BB0D96A57, position, top + y / 1080, 0);
    }

    void slider(float y, const char* label, int value, bool available, bool selected) const {
        const Color tint = selected ? mint : subtle;
        if (selected) {
            rect(0, y, 414, 81, {28, 50, 57, 250});
            rect(0, y, 4, 81, mint);
        }
        text(22, y + 8, label, 0.41f, available ? white : subtle);
        if (!available) {
            text(392, y + 10, "Unavailable", 0.35f, warning, true);
            return;
        }
        char number[24]{};
        if (value == 0) std::snprintf(number, sizeof number, "Default");
        else std::snprintf(number, sizeof number, "%+d deg", value);
        text(392, y + 8, number, 0.41f, tint, true);
        constexpr float unit = 366.0f / (Menu::maximum - Menu::minimum);
        constexpr float zero = 24 - Menu::minimum * unit;
        const float thumb = zero + value * unit;
        rect(24, y + 55, 366, 4, {70, 87, 98});
        rect(zero - 1, y + 51, 2, 12, subtle);
        if (value) rect(std::min(thumb, zero), y + 55, std::abs(thumb - zero), 4, tint);
        rect(thumb - 4, y + 49, 8, 16, tint);
    }
};
} // namespace

void Menu::selectOther() {
    if (available[1 - selected]) selected = 1 - selected;
}

bool Menu::change(int delta) {
    if (!available[selected]) return false;
    auto& current = degrees[selected];
    const int next = std::clamp(current + delta, minimum, maximum);
    if (next == current) return false;
    current = next;
    return true;
}

void Menu::draw(const char* closeLabel) const {
    const float ratio = invoke<float>(0xF1307EF624A80D87, 0);
    const float safe = invoke<float>(0xBAF107B6BB2C97F0);
    const float width = ratio >= 1 && ratio <= 6 ? 1080 * ratio : 1920;
    const float inset = safe >= 0.8f && safe <= 1 ? (1 - safe) / 2 : 0.04f;
    const Panel ui{width, inset + 24 / width, inset + 0.055f};

    ui.rect(4, 6, 414, 343, {0, 0, 0, 70});
    ui.rect(0, 0, 414, 343, ink);
    ui.rect(0, 0, 414, 4, mint);
    ui.text(22, 14, "FIRST PERSON", 0.29f, mint, false, 0);
    ui.text(22, 35, "Field of view", 0.61f, white);
    ui.rect(294, 26, 98, 35, {39, 55, 68});
    ui.text(382, 28, closeLabel, 0.32f, white, true);
    ui.slider(89, "On foot", degrees[0], available[0], selected == 0 && available[0]);
    ui.slider(171, "In vehicle", degrees[1], available[1], selected == 1 && available[1]);

    ui.rect(0, 252, 414, 1, {64, 81, 91});
    if (saveFailed) {
        ui.text(22, 261, "Save failed. Check folder permissions.", 0.33f, warning);
    } else if (!available[selected]) {
        ui.text(22, 261, "Check FovMenu.log for camera details.", 0.33f, warning);
    } else {
        const int ped = invoke<int>(0xD80958FC74E988A6);
        const bool driving = invoke<int>(0x997ABD671D25CA0B, ped, 0) != 0;
        const int mode = driving ? invoke<int>(0xA4FF579AC0E3AAAE) : invoke<int>(0x8D4D46230B2C353A);
        if (mode != 4) {
            ui.text(22, 261, "Switch to first person to preview", 0.34f, subtle);
        } else {
            const float fov = invoke<float>(0x65019750A0324133);
            char live[48]{};
            std::snprintf(live, sizeof live, "%.1f deg", fov);
            ui.text(22, 261, driving ? "Live vertical FOV  /  Vehicle" : "Live vertical FOV  /  Foot",
                    0.34f, subtle);
            ui.text(392, 261, live, 0.34f, mint, true);
        }
    }
    ui.rect(0, 300, 414, 43, {22, 32, 44, 250});
    ui.text(22, 306, "Up / Down   Select", 0.30f, white);
    ui.text(164, 306, "Left / Right   Adjust", 0.30f, white);
    ui.text(392, 306, "Del   Reset", 0.30f, white, true);
}
