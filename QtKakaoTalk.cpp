#include "QtKakaoTalk.h"
#include "Resource.h"
#include <cwchar>
#include <string>

namespace {
    bool ClassIs(HWND window, const wchar_t* wanted)
    {
        wchar_t name[128]{};
        return GetClassNameW(window, name, 128) && wcscmp(name, wanted) == 0;
    }
    bool TitleIs(HWND window, const wchar_t* wanted)
    {
        wchar_t title[128]{};
        return GetWindowTextW(window, title, 128) && wcscmp(title, wanted) == 0;
    }
    bool IsQt(HWND window)
    {
        wchar_t name[128]{};
        if (!GetClassNameW(window, name, 128) || wcsncmp(name, L"Qt6", 3)) return false;
        const wchar_t* suffix = name + 3 + wcsspn(name + 3, L"0123456789");
        return wcscmp(suffix, L"QWindowIcon") == 0;
    }
    struct Search { DWORD pid; HWND main{}; int count{}; };
    BOOL CALLBACK FindMain(HWND window, LPARAM arg)
    {
        auto& search = *reinterpret_cast<Search*>(arg);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == search.pid && IsQt(window) && !GetWindow(window, GW_OWNER) &&
            IsWindowVisible(window) && !IsIconic(window) &&
            (TitleIs(window, L"카카오톡") || TitleIs(window, L"KakaoTalk"))) {
            search.main = window;
            ++search.count;
        }
        return TRUE;
    }
    bool HasAdvert(HWND window)
    {
        struct State { bool found{}; } state;
        EnumChildWindows(window, [](HWND child, LPARAM arg) -> BOOL {
            if (ClassIs(child, L"Chrome_WidgetWin_1") &&
                (TitleIs(child, L"AdFit NAS Advertisement") || TitleIs(child, L"MOMENT 광고"))) {
                *reinterpret_cast<bool*>(arg) = true;
                return FALSE;
            }
            return TRUE;
        }, reinterpret_cast<LPARAM>(&state.found));
        return state.found;
    }
    struct AdSearch { HWND main; DWORD pid; bool hidden{}; };
    BOOL CALLBACK HideOwnedAd(HWND window, LPARAM arg)
    {
        auto& search = *reinterpret_cast<AdSearch*>(arg);
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid == search.pid && GetWindow(window, GW_OWNER) == search.main &&
            IsQt(window) && TitleIs(window, L"KakaoTalkUI") && HasAdvert(window) &&
            IsWindowVisible(window)) {
            ShowWindow(window, SW_HIDE);
            search.hidden = true;
        }
        return TRUE;
    }
    bool ApplyRuntime(HWND main)
    {
#ifndef _WIN64
        return false;
#else
        HMODULE self = GetModuleHandleW(nullptr);
        HRSRC resource = FindResourceW(self, MAKEINTRESOURCEW(IDR_QT_HOOK), RT_RCDATA);
        if (!resource) return false;
        HGLOBAL loaded = LoadResource(self, resource);
        const void* bytes = loaded ? LockResource(loaded) : nullptr;
        const DWORD length = SizeofResource(self, resource);
        if (!bytes || !length) return false;
        wchar_t tempDir[MAX_PATH]{};
        wchar_t modulePath[MAX_PATH]{};
        if (!GetTempPathW(MAX_PATH, tempDir) ||
            !GetTempFileNameW(tempDir, L"KAD", 0, modulePath)) return false;
        HANDLE file = CreateFileW(modulePath, GENERIC_WRITE, 0, nullptr,
            TRUNCATE_EXISTING, FILE_ATTRIBUTE_TEMPORARY, nullptr);
        DWORD written = 0;
        const bool saved = file != INVALID_HANDLE_VALUE &&
            WriteFile(file, bytes, length, &written, nullptr) && written == length;
        if (file != INVALID_HANDLE_VALUE) CloseHandle(file);
        if (!saved) { DeleteFileW(modulePath); return false; }
        HMODULE dll = LoadLibraryW(modulePath);
        if (!dll) { DeleteFileW(modulePath); return false; }
        auto callback = reinterpret_cast<HOOKPROC>(GetProcAddress(dll, "QtRuntimeHook"));
        if (!callback) { FreeLibrary(dll); DeleteFileW(modulePath); return false; }
        DWORD pid = 0;
        DWORD thread = GetWindowThreadProcessId(main, &pid);
        if (!thread || !SetPropW(main, L"KakaoTalkDelAD.Qt6.Command", reinterpret_cast<HANDLE>(1))) {
            FreeLibrary(dll);
            DeleteFileW(modulePath);
            return false;
        }
        RemovePropW(main, L"KakaoTalkDelAD.Qt6.Result");
        HHOOK hook = SetWindowsHookExW(WH_GETMESSAGE, callback, dll, thread);
        if (!hook) {
            RemovePropW(main, L"KakaoTalkDelAD.Qt6.Command");
            FreeLibrary(dll);
            DeleteFileW(modulePath);
            return false;
        }
        int result = 0;
        for (int i = 0; i < 40 && result != 1 && result != 2 && result != 3; ++i) {
            RemovePropW(main, L"KakaoTalkDelAD.Qt6.Result");
            PostMessageW(main, WM_NULL, 0, 0);
            Sleep(50);
            result = static_cast<int>(reinterpret_cast<intptr_t>(
                GetPropW(main, L"KakaoTalkDelAD.Qt6.Result")));
        }
        UnhookWindowsHookEx(hook);
        RemovePropW(main, L"KakaoTalkDelAD.Qt6.Command");
        RemovePropW(main, L"KakaoTalkDelAD.Qt6.Result");
        FreeLibrary(dll);
        for (int i = 0; i < 20 && !DeleteFileW(modulePath); ++i) Sleep(50);
        return result == 1 || result == 2;
#endif
    }
}

QtKakaoTalk::Result QtKakaoTalk::HideOnce(DWORD uiPid)
{
    Search search{ uiPid };
    EnumWindows(FindMain, reinterpret_cast<LPARAM>(&search));
    if (search.count != 1) return search.count ? Result::Failed : Result::NotFound;
    AdSearch ads{ search.main, uiPid };
    EnumWindows(HideOwnedAd, reinterpret_cast<LPARAM>(&ads));
    if (ads.hidden) Sleep(100); // Let Qt process the popup visibility change.
    if (!ApplyRuntime(search.main)) return Result::Failed;
    return Result::Applied;
}
