#include "Camera.h"
#include "Menu.h"
#include "ScriptHookV.h"
#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <string>

namespace {
HMODULE plugin{};
Edition edition{};
Cameras cameras;

std::wstring directory() {
    wchar_t path[MAX_PATH]{};
    const DWORD length = GetModuleFileNameW(plugin, path, MAX_PATH);
    if (!length || length >= MAX_PATH) return {};
    std::wstring file(path);
    return file.substr(0, file.find_last_of(L"\\/") + 1);
}

int loadOffset(const std::wstring& path, const wchar_t* key) {
    wchar_t text[32]{};
    GetPrivateProfileStringW(L"FOV", key, L"0", text, 32, path.c_str());
    wchar_t* end{};
    const long value = std::wcstol(text, &end, 10);
    if (end == text || *end != L'\0') return 0;
    return static_cast<int>(std::clamp<long>(value, Menu::minimum, Menu::maximum));
}

struct ToggleKey {
    int code;
    std::string name;
};

ToggleKey loadToggleKey(const std::wstring& path) {
    wchar_t text[32]{};
    GetPrivateProfileStringW(L"Keybindings", L"ToggleMenu", L"F7", text, 32, path.c_str());
    if (text[0] >= L'a' && text[0] <= L'z') text[0] -= L'a' - L'A';
    if (!text[1] && ((text[0] >= L'A' && text[0] <= L'Z') || (text[0] >= L'0' && text[0] <= L'9'))) {
        return {text[0], std::string(1, static_cast<char>(text[0]))};
    }
    if (text[0] == L'F' && text[1] >= L'1' && text[1] <= L'9') {
        wchar_t* end{};
        const long number = std::wcstol(text + 1, &end, 10);
        if (!*end && number <= 24) {
            return {VK_F1 + static_cast<int>(number) - 1, "F" + std::to_string(number)};
        }
    }
    return {VK_F7, "F7"};
}

bool save(const std::wstring& path, const Menu& menu, const ToggleKey& toggle) {
    const auto temp = path + L".tmp";
    FILE* file{};
    if (_wfopen_s(&file, temp.c_str(), L"w")) return false;
    bool written = std::fprintf(file, "[FOV]\n") > 0;
    for (int i = 0; i < ViewCount; ++i)
        written &= std::fprintf(file, "%ls=%d\n", views[i].key, menu.degrees[i]) > 0;
    written &= std::fprintf(file, "\n[Keybindings]\nToggleMenu=%s\n", toggle.name.c_str()) > 0;
    const bool closed = std::fclose(file) == 0;
    if (written && closed && MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        return true;
    DeleteFileW(temp.c_str());
    return false;
}

struct Key {
    int code;
    bool held{};
    ULONGLONG repeatAt{};

    bool pressed(ULONGLONG now, bool repeat = false) {
        const bool down = (GetAsyncKeyState(code) & 0x8000) != 0;
        const bool trigger = down && (!held || (repeat && now >= repeatAt));
        if (trigger) repeatAt = now + (held ? 65 : 340);
        held = down;
        return trigger;
    }
};

bool focused() {
    DWORD process{};
    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    return process == GetCurrentProcessId();
}

void run() {
    const auto dir = directory();
    const auto path = dir + L"FovMenu.ini";
    const auto binding = loadToggleKey(path);
    const auto closeLabel = binding.name + "  Close";
    Menu menu;
    FILE* log{};
    if (!_wfopen_s(&log, (dir + L"FovMenu.log").c_str(), L"w"))
        std::fprintf(log, "FovMenu %s | %s | %s to toggle\n", FOVMENU_VERSION,
                     edition == Edition::Legacy ? "Legacy" : "Enhanced", binding.name.c_str());
    cameras.install(edition, gameCode(), log);
    if (log) std::fclose(log);
    for (int i = 0; i < ViewCount; ++i) {
        const auto view = static_cast<View>(i);
        menu.degrees[view] = loadOffset(path, views[view].key);
        menu.available[view] = cameras.available(view);
        cameras.setOffset(view, menu.degrees[view]);
    }
    if (!menu.available[Foot]) menu.select(1);

    Key toggle{binding.code}, up{VK_UP}, down{VK_DOWN}, left{VK_LEFT}, right{VK_RIGHT}, reset{VK_DELETE};
    ULONGLONG saveAt{};
    for (;;) {
        scriptWait(0);
        const auto now = GetTickCount64();
        const bool toggled = toggle.pressed(now);
        if (!focused() || gta::invoke<int>(0xB0034A223497FFCB)) {
            menu.open = false;
        } else if (toggled) {
            menu.open = !menu.open;
            if (!menu.open && menu.saveFailed) saveAt = now;
        }

        if (menu.open) {
            // Keep the arrows from opening the phone or navigating it under the menu.
            for (int control : {27, 172, 173, 174, 175, 187, 188, 189, 190}) {
                gta::invoke(0xFE99B66D079CF6BC, 0, control, 1);
            }
            const bool previous = up.pressed(now);
            const bool next = down.pressed(now);
            if (previous != next) menu.select(next ? 1 : -1);
            const bool decrease = left.pressed(now, true);
            const bool increase = right.pressed(now, true);
            const int delta = reset.pressed(now) ? -menu.degrees[menu.selected] : int(increase) - int(decrease);
            if (menu.change(delta)) {
                cameras.setOffset(menu.selected, menu.degrees[menu.selected]);
                saveAt = now + 350;
            }
        }
        if (saveAt && (!menu.open || now >= saveAt)) {
            menu.saveFailed = !save(path, menu, binding);
            saveAt = 0;
        }
        if (menu.open) menu.draw(closeLabel.c_str());
    }
}
} // namespace

BOOL WINAPI DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        wchar_t path[MAX_PATH]{};
        if (GetModuleFileNameW(nullptr, path, MAX_PATH) >= MAX_PATH) return FALSE;
        const auto* name = std::wcsrchr(path, L'\\');
        if (!name) return FALSE;
        if (_wcsicmp(name + 1, L"GTA5_Enhanced.exe") == 0) edition = Edition::Enhanced;
        else if (_wcsicmp(name + 1, L"GTA5.exe") == 0) edition = Edition::Legacy;
        else return FALSE;
        plugin = module;
        scriptRegister(module, run);
    } else if (reason == DLL_PROCESS_DETACH && plugin && !reserved) {
        scriptUnregister(module);
        cameras.restore();
    }
    return TRUE;
}
