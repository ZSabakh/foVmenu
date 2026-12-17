#pragma once
#include <array>
#include <cstdint>
#include <span>

enum class View { Foot, Vehicle };

class Camera {
public:
    // Called on the game's script thread, after the Enhanced executable has loaded.
    const char* install(View view, std::span<const std::uint8_t> code);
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
