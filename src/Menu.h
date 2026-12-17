#pragma once
#include "Camera.h"
#include <array>

struct Menu {
    static constexpr int minimum = -10;
    static constexpr int maximum = 35;
    std::array<int, 2> degrees{};
    std::array<bool, 2> available{};
    int selected = 0;
    bool open = false;
    bool saveFailed = false;

    void selectOther();
    bool change(int delta);
    void draw(const char* closeLabel) const;
};
