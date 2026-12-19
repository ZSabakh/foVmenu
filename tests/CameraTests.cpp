#ifdef NDEBUG
#undef NDEBUG // Keep fixture checks enabled in Release.
#endif
#include "Camera.h"
#include "Menu.h"
#include "Pattern.h"
#include <array>
#include <cassert>
#include <cstring>
#include <cstdlib>

// Synthetic instruction fragments, independent of any installed game or loader.
using Byte = std::uint8_t;
using Image = std::array<Byte, 1024>;

void put(Byte* out, const char* hex) {
    while (*hex) {
        char* next{};
        auto value = std::strtoul(hex, &next, 16);
        assert(next != hex && value <= 255);
        *out++ = static_cast<Byte>(value);
        hex = next;
    }
}

void linkTo(Byte* next, Byte* destination) {
    auto displacement = static_cast<int>(destination - next);
    std::memcpy(next - 4, &displacement, 4);
}

void checkMenu() {
    Menu menu;
    menu.select(1);
    assert(menu.selected == Foot && !menu.change(1));
    menu.available = {true, false, true, true};
    menu.select(1);
    assert(menu.selected == Hipfire && menu.change(50));
    menu.select(1);
    assert(menu.selected == ADS && menu.change(-50));
    assert(menu.degrees[Hipfire] == 35 && menu.degrees[ADS] == -10);
    assert(menu.change(-menu.degrees[ADS]) && menu.degrees[ADS] == 0);
    menu.select(1);
    assert(menu.selected == Foot);
    menu.select(-1);
    assert(menu.selected == ADS);
    menu.select(-1);
    menu.select(-1);
    assert(menu.selected == Foot && menu.degrees[Hipfire] == 35);
}

int main() {
    checkMenu();
    Image image{};
    auto* foot = image.data();
    auto* vehicle = foot + 128;
    auto* hip = foot + 288;
    auto* ads = foot + 384;
    auto* sight = foot + 512;
    auto* constants = foot + 768;
    float limits[] = {1, 130, 10};
    std::memcpy(constants, limits, sizeof limits);
    put(foot, "F3 0F 2A 05 00 00 00 00 F3 0F 5E 05 00 00 00 00 F3 44 0F 10 05 00 00 00 00 "
              "41 0F 28 C8 F3 0F 5D C8 F3 0F C2 C6 01 0F 55 C1 48 8B 86 00 00 00 00 "
              "F3 0F 10 48 70 F3 0F 10 90 80 00 00 00 F3 0F 5C D1 F3 0F 59 D0 F3 0F 58 D1 F3 0F 11");
    linkTo(foot + 16, constants + 8);
    put(vehicle, "F3 0F 10 8E 00 01 00 00 F3 0F 5E C8 F3 0F 11 8E 00 01 00 00 "
                 "F3 0F 10 B6 00 02 00 00 0F 2E 35 00 00 00 00 0F 82 00 00 00 00 "
                 "F3 0F 10 05 00 00 00 00 0F 2E C6 0F 28 C6 0F 82 00 00 00 00 F3 0F 11 86 00 03 00 00");
    linkTo(vehicle + 35, constants);
    linkTo(vehicle + 49, constants + 4);
    put(hip, "F3 0F 2A 15 00 00 00 00 F3 0F 5E 15 00 00 00 00 F3 0F 10 1D 00 00 00 00 "
             "F3 0F 5D DA 0F 57 E4 F3 0F C2 D4 01 0F 55 D3 F3 0F 5C C8 F3 0F 59 CA "
             "F3 0F 58 C8 0F 28 D1 F3 0F 11 96 00 03 00 00");
    put(ads, "80 B8 80 00 00 00 00 74 21 F3 0F 10 80 90 00 00 00 F3 0F 10 8E 00 03 00 00 "
             "F3 0F 5C C1 F3 0F 59 80 94 00 00 00 F3 0F 58 C1 EB");
    put(sight, "F3 0F 10 86 80 02 00 00 0F 2E 05 00 00 00 00 0F 83 00 00 00 00 "
               "48 8B 8E 00 01 00 00 F3 0F 10 91");
    linkTo(sight + 21, sight + 64);
    put(sight + 64, "F3 0F 11 86 00 03 00 00");
    linkTo(foot + 8, constants + 12);
    linkTo(hip + 8, constants + 12);
    linkTo(hip + 16, constants + 8);
    linkTo(sight + 15, constants);
    const auto original = image;
    Cameras cameras;
    cameras.install(image, stdout);
    for (View v : {Foot, Vehicle, Hipfire, ADS}) {
        assert(cameras.available(v));
        cameras.setOffset(v, v * 5 - 10);
    }
    cameras.setOffset(Hipfire, 35);
    auto verify = [&](Byte* site, int reg, float expected, bool before, int length = 8) {
        assert(*site == 0xe9);
        auto* stub = Pattern::ResolveRip(site, 1, 5);
        auto* add = stub + (before ? 0 : length);
        assert(!std::memcmp(stub + (before ? 8 : 0), original.data() + (site - foot), length));
        assert(!std::memcmp(add, "\xf3\x0f\x58", 3) && add[3] == 5 + reg * 8);
        float actual{};
        std::memcpy(&actual, Pattern::ResolveRip(add, 4, 8), 4);
        assert(actual == expected);
        assert(Pattern::ResolveRip(stub + length + 8, 1, 5) == site + length);
    };
    verify(foot + 65, 2, -10, false);
    verify(vehicle + 20, 6, -5, false);
    verify(hip + 54, 2, 35, true);
    verify(ads + 9, 0, 5, false);
    verify(sight + 64, 0, 5, true);
    cameras.restore();
    assert(image == original);
    // Ambiguous ADS and mismatched sight field must leave the other sliders functional.
    std::memcpy(foot + 832, ads, 48);
    sight[64 + 4] = 4;
    cameras.install(image, nullptr);
    assert(!cameras.available(ADS) && cameras.available(Hipfire));
    cameras.restore();
    image = original;
    linkTo(hip + 8, constants + 16);
    cameras.install(image, nullptr);
    assert(!cameras.available(Hipfire) && cameras.available(ADS));
    assert(cameras.available(Foot) && cameras.available(Vehicle));
    cameras.restore();
}
