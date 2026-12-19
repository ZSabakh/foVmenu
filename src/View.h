#pragma once
#include <iterator>

enum View { Foot, Vehicle, Hipfire, ADS, ViewCount };

struct ViewInfo {
    const wchar_t* key;
    const char* label;
};
inline constexpr ViewInfo views[] = {
    {L"OnFoot", "On foot"}, {L"Vehicle", "In vehicle"},
    {L"Hipfire", "Hipfire"}, {L"ADS", "Aim down sights (ADS)"}
};
static_assert(std::size(views) == ViewCount);
