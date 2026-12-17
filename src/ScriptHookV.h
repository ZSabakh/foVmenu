#pragma once
#include <windows.h>
#include <bit>
#include <cstdint>
#include <cstring>
#include <type_traits>

__declspec(dllimport) void scriptRegister(HMODULE, void (*)());
__declspec(dllimport) void scriptUnregister(HMODULE);
__declspec(dllimport) void scriptWait(DWORD);
__declspec(dllimport) void nativeInit(std::uint64_t);
__declspec(dllimport) void nativePush64(std::uint64_t);
__declspec(dllimport) std::uint64_t* nativeCall();

namespace gta {
inline std::uint64_t argument(float value) { return std::bit_cast<std::uint32_t>(value); }
inline std::uint64_t argument(int value) { return static_cast<std::uint32_t>(value); }
inline std::uint64_t argument(const char* value) { return reinterpret_cast<std::uint64_t>(value); }

// Only scalar results are used. Each argument occupies one zero-padded 64-bit slot.
template<typename Result = void, typename... Args>
Result invoke(std::uint64_t hash, Args... args) {
    nativeInit(hash);
    (nativePush64(argument(args)), ...);
    auto* slot = nativeCall();
    if constexpr (!std::is_void_v<Result>) {
        static_assert(sizeof(Result) <= sizeof(*slot));
        Result value{};
        if (slot) std::memcpy(&value, slot, sizeof value);
        return value;
    }
}
} // namespace gta
