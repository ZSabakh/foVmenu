#pragma once
#include "View.h"
#include <array>
#include <cstdint>
#include <span>
#include <cstdio>

enum class Edition { Enhanced, Legacy };

struct CameraSite {
    const std::uint8_t* instruction{};
    int reg{};
    bool beforeStore{};
    int length{8};
};

class CameraPatch {
public:
    const char* install(CameraSite target);
    bool available() const { return site != nullptr; }
    void setOffset(int degrees);
    void restore();

private:
    std::uint8_t* site{};
    int length{};
    float* offset{};
    std::array<std::uint8_t, 8> original{};
    std::array<std::uint8_t, 8> redirect{};
};

std::span<const std::uint8_t> gameCode();

class Cameras {
public:
    void install(Edition edition, std::span<const std::uint8_t> code, FILE* log);
    bool available(View view) const;
    void setOffset(View view, int degrees);
    void restore();

private:
    std::array<CameraPatch, ViewCount> primary;
    CameraPatch sight;
    CameraPatch vehicleTransition;
};
