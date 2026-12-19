#include "Camera.h"
#include "MemoryPatch.h"
#include "Pattern.h"
#include <windows.h>
#include <atomic>
#include <cstring>

namespace {
using Byte = std::uint8_t;

// First-person camera signatures adapted from paulopatine/GTAV.FirstPersonExtended
// (MIT, see vendor/FirstPersonExtended/LICENSE).
constexpr auto footPattern =
    "F3 0F 2A 05 ?? ?? ?? ?? F3 0F 5E 05 ?? ?? ?? ?? F3 44 0F 10 05 ?? ?? ?? ?? 41 0F 28 C8 "
    "F3 0F 5D C8 F3 0F C2 C6 01 0F 55 C1 48 8B 86 ?? ?? ?? ?? F3 0F 10 48 ?? "
    "F3 0F 10 90 ?? ?? ?? ?? F3 0F 5C D1 F3 0F 59 D0 F3 0F 58 D1 F3 0F 11";
constexpr auto vehiclePattern =
    "F3 0F 10 8E ?? ?? ?? ?? F3 0F 5E C8 F3 0F 11 8E ?? ?? ?? ?? F3 0F 10 B6 ?? ?? ?? ?? "
    "0F 2E 35 ?? ?? ?? ?? 0F 82 ?? ?? ?? ?? F3 0F 10 05 ?? ?? ?? ?? 0F 2E C6 0F 28 C6 "
    "0F 82 ?? ?? ?? ?? F3 0F 11 86 ?? ?? ?? ??";

constexpr auto hipPattern =
    "F3 0F 2A 15 ?? ?? ?? ?? F3 0F 5E 15 ?? ?? ?? ?? F3 0F 10 1D ?? ?? ?? ?? F3 0F 5D DA "
    "0F 57 E4 F3 0F C2 D4 01 0F 55 D3 F3 0F 5C C8 F3 0F 59 CA F3 0F 58 C8 0F 28 D1 "
    "F3 0F 11 96 ?? ?? ?? ??";
constexpr auto adsPattern =
    "80 B8 ?? ?? ?? ?? 00 74 ?? F3 0F 10 80 ?? ?? ?? ?? F3 0F 10 8E ?? ?? ?? ?? F3 0F 5C C1 "
    "F3 0F 59 80 ?? ?? ?? ?? F3 0F 58 C1 EB";
constexpr auto sightPattern =
    "F3 0F 10 86 ?? ?? ?? ?? 0F 2E 05 ?? ?? ?? ?? 0F 83 ?? ?? ?? ?? 48 8B 8E ?? ?? ?? ?? "
    "F3 0F 10 91";

constexpr auto legacyFootPattern =
    "48 8B ?? ?? ?? ?? ?? 48 8B CF E8 ?? ?? ?? ?? 48 8B D6 48 8B CF F3 0F 10 ?? ?? ?? ?? ?? "
    "F3 0F 5C ?? ?? F3 0F 59 C1 F3 0F 58 ?? ?? F3 0F 11";
constexpr auto legacyVehiclePattern =
    "F3 0F 10 ?? ?? ?? ?? ?? F3 0F 5E C8 F3 0F 11 ?? ?? ?? ?? ?? F3 0F 10 ?? ?? ?? ?? ?? "
    "F3 0F 10 0D ?? ?? ?? ?? 0F 2F 05 ?? ?? ?? ?? 72";
constexpr auto legacyHipPattern =
    "E8 ?? ?? ?? ?? F3 44 0F 5C C6 F3 41 0F 59 C0 F3 0F 58 C6 F3 0F 11 ?? ?? ?? ?? ?? F3 0F 10";
constexpr auto legacyAdsPattern =
    "80 B8 ?? ?? ?? ?? 00 74 ?? F3 0F 10 80 ?? ?? ?? ?? F3 0F 5C 02 F3 0F 59 80 ?? ?? ?? ?? "
    "F3 0F 58 02 EB";
constexpr auto legacySightPattern =
    "F3 0F 10 ?? ?? ?? ?? ?? 0F 2F 05 ?? ?? ?? ?? 72 ?? 8A ?? ?? ?? ?? ?? F3 0F 11 ?? ?? ?? ?? ?? A8 04";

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

namespace {
// The sight branch must write xmm0 to the same camera field as hip aim.
const Byte* sightStore(std::span<const Byte> code, const Byte* hipStore) {
    if (!hipStore) return nullptr;
    auto match = Pattern::FindUnique(code, sightPattern);
    if (!match || !constantMatches(*match + 8, 7, 1.0f)) return nullptr;
    std::int32_t displacement{};
    std::memcpy(&displacement, *match + 17, sizeof displacement);
    const auto index = (*match - code.data()) + 21 + displacement;
    if (index < 0 || static_cast<size_t>(index) > code.size() - 8) return nullptr;
    const auto* store = code.data() + index;
    if (std::memcmp(store, "\xf3\x0f\x11\x86", 4) || std::memcmp(store + 4, hipStore + 4, 4))
        return nullptr;
    return store;
}

struct CameraSites {
    CameraSite foot, vehicle, hip, ads, sight, transition;
};

CameraSites enhancedSites(std::span<const Byte> code) {
    // Resolve all sites before changing code. Hip aim and walking read the same game slider.
    auto foot = Pattern::FindUnique(code, footPattern);
    auto vehicle = Pattern::FindUnique(code, vehiclePattern);
    auto hip = Pattern::FindUnique(code, hipPattern);
    auto ads = Pattern::FindUnique(code, adsPattern);
    if (foot && !constantMatches(*foot + 8, 8, 10.0f)) foot.reset();
    if (vehicle && (!constantMatches(*vehicle + 28, 7, 1.0f) ||
                    !constantMatches(*vehicle + 41, 8, 130.0f))) vehicle.reset();
    if (hip && (!constantMatches(*hip + 8, 8, 10.0f) ||
                (foot && Pattern::ResolveRip(*hip, 4, 8) != Pattern::ResolveRip(*foot, 4, 8))))
        hip.reset();
    const auto* hipStore = hip ? *hip + 54 : nullptr;
    const auto* sightTarget = sightStore(code, hipStore);

    return {{foot ? *foot + 65 : nullptr, 2}, {vehicle ? *vehicle + 20 : nullptr, 6},
            {hipStore, 2, true}, {ads ? *ads + 9 : nullptr}, {sightTarget, 0, true}, {}};
}

bool movss(const Byte* p, Byte opcode) {
    // Only 8-byte memory operands with disp32 and no SIB can be replayed here.
    return p[0] == 0xf3 && p[1] == 0x0f && p[2] == opcode &&
           (p[3] & 0xc0) == 0x80 && (p[3] & 7) != 4;
}

const Byte* transitionLoad(const Byte* load, const Byte* end) {
    if (end - load < 0x60 + 8) return nullptr;
    const Byte* reload = nullptr;
    for (auto* p = load + 24; p < load + 0x60; ++p) {
        if (movss(p, 0x10) && (p[3] & 7) == (load[3] & 7) && !std::memcmp(p + 4, load + 4, 4)) {
            if (reload) return nullptr;
            reload = p;
            p += 7;
        }
        else if (reload && movss(p, 0x11) && p[3] == load[3]) return reload;
    }
    return nullptr;
}

CameraSites legacySites(std::span<const Byte> code) {
    CameraSites sites{};
    if (auto foot = Pattern::FindUnique(code, legacyFootPattern)) {
        // The final addss uses the same metadata minimum as the preceding subss.
        // Replay exactly this five-byte instruction after the stock interpolation.
        const auto* load = *foot + 21;
        if (movss(load, 0x10) && !(load[3] & 0x38) && load[11] == load[3] - 0x40 &&
            !std::memcmp(load + 11, load + 20, 2))
            sites.foot = {load + 17, 0, false, 5};
    }
    if (auto vehicle = Pattern::FindUnique(code, legacyVehiclePattern)) {
        const auto* load = *vehicle + 20;
        // Legacy reloads the same field for transitions. Require both paths.
        if (movss(load, 0x10) && !(load[3] & 0x38) && constantMatches(load + 8, 8, 130.0f) &&
            constantMatches(load + 16, 7, 1.0f)) {
            if (auto* reload = transitionLoad(load, code.data() + code.size())) {
                sites.vehicle = {load};
                sites.transition = {reload, (reload[3] >> 3) & 7};
            }
        }
    }
    if (auto ads = Pattern::FindUnique(code, legacyAdsPattern))
        sites.ads = {*ads + 9};
    if (auto hip = Pattern::FindUnique(code, legacyHipPattern)) {
        const auto* store = *hip + 19;
        if (!movss(store, 0x11) || (store[3] & 0x38)) return sites;
        sites.hip = {store, 0, true};
        // Legacy writes the sight FOV inline to the hip aim target field.
        if (auto sight = Pattern::FindUnique(code, legacySightPattern)) {
            const auto* load = *sight;
            const auto* target = load + 23;
            if (movss(load, 0x10) && !(load[3] & 0x38) && constantMatches(load + 8, 7, 1.0f) &&
                movss(target, 0x11) && target[3] == load[3] && !std::memcmp(target + 4, store + 4, 4))
                sites.sight = {target, 0, true};
        }
    }
    return sites;
}
} // namespace

void Cameras::install(Edition edition, std::span<const Byte> code, FILE* log) {
    const auto sites = edition == Edition::Legacy ? legacySites(code) : enhancedSites(code);
    auto apply = [log](CameraPatch& patch, const char* name, CameraSite site) {
        const char* status = patch.install(site);
        if (log) std::fprintf(log, "%s: %s\n", name, status);
    };
    apply(primary[Foot], "On foot", sites.foot);
    apply(primary[Vehicle], "Vehicle", sites.vehicle);
    if (edition == Edition::Legacy && primary[Vehicle].available()) {
        apply(vehicleTransition, "Vehicle transition", sites.transition);
        if (!vehicleTransition.available()) {
            primary[Vehicle].restore();
            if (log) std::fprintf(log, "Vehicle disabled after transition patch failure.\n");
        }
    }
    apply(primary[Hipfire], "Hipfire", sites.hip);
    apply(primary[ADS], "ADS", sites.ads);
    apply(sight, "ADS through sight", sites.sight);
}

bool Cameras::available(View view) const {
    return primary[view].available() || (view == ADS && sight.available());
}

void Cameras::setOffset(View view, int degrees) {
    primary[view].setOffset(degrees);
    if (view == Vehicle) vehicleTransition.setOffset(degrees);
    if (view == ADS) sight.setOffset(degrees);
}

void Cameras::restore() {
    for (auto& patch : primary) patch.restore();
    sight.restore();
    vehicleTransition.restore();
}

const char* CameraPatch::install(CameraSite spec) {
    const auto [instruction, reg, beforeStore, size] = spec;
    if (available()) return "active";
    if (!instruction) return "signature missing, ambiguous or invalid";
    auto* target = const_cast<Byte*>(instruction);
    if ((size != 5 && size != 8) || reg < 0 || reg > 7) return "invalid camera instruction";
    length = size;
    std::memcpy(original.data(), target, length);
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    Byte* data = allocateNear(target, info.dwPageSize, info.dwAllocationGranularity);
    if (!data) return "nearby allocation failed";
    auto* degrees = new (data) float(0.0f);
    auto* stub = data + info.dwPageSize;
    // Adjust target loads after replay, and final stores before replay.
    std::memcpy(stub + (beforeStore ? 8 : 0), original.data(), length);
    auto* add = stub + (beforeStore ? 0 : length);
    add[0] = 0xf3; add[1] = 0x0f; add[2] = 0x58;
    add[3] = static_cast<Byte>(0x05 | (reg << 3)); // addss xmmN,[rip+degrees]
    relative32(add + 4, add + 8, degrees);
    auto* jump = stub + length + 8;
    jump[0] = 0xe9;
    relative32(jump + 1, jump + 5, target + length);
    redirect = {0xe9, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    relative32(redirect.data() + 1, target + 5, stub);

    DWORD previous{};
    if (!VirtualProtect(stub, info.dwPageSize, PAGE_EXECUTE_READ, &previous) ||
        !FlushInstructionCache(GetCurrentProcess(), stub, length + 13) ||
        !MemoryPatch::Replace(target, std::span(original).first(length), std::span(redirect).first(length))) {
        VirtualFree(data, 0, MEM_RELEASE);
        return "camera patch refused";
    }
    site = target;
    offset = degrees;
    return "active";
}

void CameraPatch::setOffset(int degrees) {
    if (offset) std::atomic_ref<float>(*offset).store(static_cast<float>(degrees));
}

void CameraPatch::restore() {
    if (!site) return;
    setOffset(0);
    MemoryPatch::Replace(site, std::span(redirect).first(length), std::span(original).first(length));
    // An in-flight camera update may still be returning from the stub. Both pages
    // are self-contained and intentionally live until the game process exits.
    site = nullptr;
    offset = nullptr;
}
