#pragma once
#include "View.h"
#include <algorithm>
#include <array>

struct Menu {
    static constexpr int minimum = -10;
    static constexpr int maximum = 35;
    std::array<int, ViewCount> degrees{};
    std::array<bool, ViewCount> available{};
    View selected = Foot;
    bool open = false;
    bool saveFailed = false;

    void select(int direction) {
        auto candidate = selected;
        for (int i = 0; i < ViewCount; ++i) {
            candidate = static_cast<View>((candidate + direction + ViewCount) % ViewCount);
            if (available[candidate]) {
                selected = candidate;
                return;
            }
        }
    }

    bool change(int delta) {
        if (!available[selected]) return false;
        auto& current = degrees[selected];
        const int next = std::clamp(current + delta, minimum, maximum);
        if (next == current) return false;
        current = next;
        return true;
    }

    void draw(const char* closeLabel) const;
};
