#pragma once
#include "View.h"
#include <array>
#include <cstdint>
#include <span>
#include <cstdio>

class CameraPatch {
public:
    const char* install(const std::uint8_t* instruction, int reg, bool beforeStore);
    bool available() const { return site != nullptr; }
    void setOffset(int degrees);
    void restore();

private:
    std::uint8_t* site{};
    float* offset{};
    std::array<std::uint8_t, 8> original{};
    std::array<std::uint8_t, 8> redirect{};
};

std::span<const std::uint8_t> gameCode();

class Cameras {
public:
    void install(std::span<const std::uint8_t> code, FILE* log);
    bool available(View view) const;
    void setOffset(View view, int degrees);
    void restore();

private:
    std::array<CameraPatch, ViewCount> primary;
    CameraPatch sight;
};
