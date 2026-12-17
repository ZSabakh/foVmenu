#include "Camera.h"
#include "MemoryPatch.h"
#include "Pattern.h"
#include <windows.h>
#include <atomic>
#include <cstring>

namespace {
using Byte = std::uint8_t;

// Enhanced camera signatures adapted from paulopatine/GTAV.FirstPersonExtended
// (MIT, see vendor/FirstPersonExtended/LICENSE). Both locations are camera-specific.
constexpr auto footPattern =
    "F3 0F 2A 05 ?? ?? ?? ?? F3 0F 5E 05 ?? ?? ?? ?? F3 44 0F 10 05 ?? ?? ?? ?? 41 0F 28 C8 "
    "F3 0F 5D C8 F3 0F C2 C6 01 0F 55 C1 48 8B 86 ?? ?? ?? ?? F3 0F 10 48 ?? "
    "F3 0F 10 90 ?? ?? ?? ?? F3 0F 5C D1 F3 0F 59 D0 F3 0F 58 D1 F3 0F 11";
constexpr auto vehiclePattern =
    "F3 0F 10 8E ?? ?? ?? ?? F3 0F 5E C8 F3 0F 11 8E ?? ?? ?? ?? F3 0F 10 B6 ?? ?? ?? ?? "
    "0F 2E 35 ?? ?? ?? ?? 0F 82 ?? ?? ?? ?? F3 0F 10 05 ?? ?? ?? ?? 0F 2E C6 0F 28 C6 "
    "0F 82 ?? ?? ?? ?? F3 0F 11 86 ?? ?? ?? ??";

bool constantMatches(const Byte* instruction, int length, float expected) {
    const auto* value = Pattern::ResolveRip(instruction, length - 4, length);
    float actual{};
    return ReadProcessMemory(GetCurrentProcess(), value, &actual, sizeof actual, nullptr)
        && actual == expected;
}

// Keep the adjustable float in its own writable page. The adjacent code page is
// executable only after assembly, and never calls back into the ASI.
Byte* allocateNear(const Byte* target, DWORD pageSize, DWORD granularity) {
    auto origin = reinterpret_cast<std::uintptr_t>(target) & ~(std::uintptr_t(granularity) - 1);
    for (std::uintptr_t distance = granularity; distance < 0x7fff0000; distance += granularity) {
        for (auto address : {origin + distance, origin - distance}) {
            void* region = VirtualAlloc(reinterpret_cast<void*>(address), 2 * pageSize,
                                        MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (region) return static_cast<Byte*>(region);
        }
    }
    return nullptr;
}

void relative32(Byte* output, const Byte* next, const void* target) {
    auto delta = reinterpret_cast<std::intptr_t>(target) - reinterpret_cast<std::intptr_t>(next);
    auto displacement = static_cast<std::int32_t>(delta);
    std::memcpy(output, &displacement, sizeof displacement);
}
} // namespace

std::span<const Byte> gameCode() {
    const auto* base = reinterpret_cast<const Byte*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++section) {
        if (!(section->Characteristics & IMAGE_SCN_MEM_EXECUTE)) continue;
        auto* start = base + section->VirtualAddress;
        auto* end = start + section->Misc.VirtualSize;
        for (auto* p = start; p < end;) {
            MEMORY_BASIC_INFORMATION info{};
            if (!VirtualQuery(p, &info, sizeof info) || info.State != MEM_COMMIT ||
                (info.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return {};
            p = static_cast<const Byte*>(info.BaseAddress) + info.RegionSize;
        }
        return {start, section->Misc.VirtualSize};
    }
    return {};
}

const char* Camera::install(View view, std::span<const Byte> code) {
    if (available()) return "active";
    if (code.empty()) return "executable section unavailable";
    const bool foot = view == View::Foot;
    auto matches = Pattern::FindAll(code, foot ? footPattern : vehiclePattern);
    if (matches.empty()) return "signature missing or already modified";
    if (matches.size() != 1) return "ambiguous camera signature";
    const auto* match = matches.front();
    if (foot) {
        if (!constantMatches(match + 8, 8, 10.0f)) return "unexpected slider divisor";
    } else {
        if (!constantMatches(match + 28, 7, 1.0f) || !constantMatches(match + 41, 8, 130.0f))
            return "unexpected vehicle limits";
    }

    // On foot, replay the last two arithmetic instructions of the stock slider
    // interpolation. In a vehicle, replay the base FOV load before the stock clamp.
    auto* target = const_cast<Byte*>(match + (foot ? 65 : 20));
    std::memcpy(original.data(), target, original.size());
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    Byte* data = allocateNear(target, info.dwPageSize, info.dwAllocationGranularity);
    if (!data) return "nearby allocation failed";
    auto* degrees = new (data) float(0.0f);
    auto* stub = data + info.dwPageSize;
    std::memcpy(stub, original.data(), original.size());
    // addss xmm2 (foot) or xmm6 (vehicle), [rip + degrees]
    const Byte add[] = {0xf3, 0x0f, 0x58, static_cast<Byte>(foot ? 0x15 : 0x35)};
    std::memcpy(stub + 8, add, sizeof add);
    relative32(stub + 12, stub + 16, degrees);
    stub[16] = 0xe9;
    relative32(stub + 17, stub + 21, target + original.size());
    redirect = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    relative32(redirect.data() + 1, target + 5, stub);

    DWORD previous{};
    if (!VirtualProtect(stub, info.dwPageSize, PAGE_EXECUTE_READ, &previous) ||
        !FlushInstructionCache(GetCurrentProcess(), stub, 21) ||
        !MemoryPatch::Replace(target, original, redirect)) {
        VirtualFree(data, 0, MEM_RELEASE);
        return "camera patch refused";
    }
    site = target;
    offset = degrees;
    return "active";
}

void Camera::setOffset(int degrees) {
    if (offset) std::atomic_ref<float>(*offset).store(static_cast<float>(degrees));
}

void Camera::restore() {
    if (!site) return;
    setOffset(0);
    MemoryPatch::Replace(site, redirect, original);
    // An in-flight camera update may still be returning from the stub. Both pages
    // are self-contained and intentionally live until the game process exits.
    site = nullptr;
    offset = nullptr;
}
