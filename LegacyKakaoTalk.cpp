#include "LegacyKakaoTalk.h"
#include <cwchar>
#include <utility>
#include <vector>

namespace {
struct AdHiderContext {
    std::vector<std::pair<HWND, HWND>> candidates;
    HWND mainParent = nullptr;
    RECT winRect = {};
};

BOOL CALLBACK EnumChildProc(HWND child, LPARAM arg)
{
    auto& ctx = *reinterpret_cast<AdHiderContext*>(arg);
    wchar_t cls[128] = {};
    wchar_t txt[256] = {};
    GetClassNameW(child, cls, _countof(cls));
    GetWindowTextW(child, txt, _countof(txt));
    HWND parent = GetParent(child);

    if (wcscmp(cls, L"EVA_ChildWindow") == 0) {
        if (!*txt) ctx.candidates.emplace_back(child, parent);
        else if (wcsncmp(txt, L"OnlineMainView", 14) == 0) ctx.mainParent = parent;
    }
    if (wcscmp(cls, L"BannerAdWnd") == 0 || wcscmp(cls, L"BannerAdContainer") == 0) {
        HWND target = wcscmp(cls, L"BannerAdContainer") == 0 ? parent : child;
        ShowWindow(target, SW_HIDE);
        MoveWindow(target, 0, 0, 0, 0, TRUE);
    }
    if (wcsncmp(txt, L"LockModeView", 12) == 0) {
        const int width = ctx.winRect.right - ctx.winRect.left;
        const int height = ctx.winRect.bottom - ctx.winRect.top;
        SetWindowPos(child, nullptr, 0, 0, width, height, SWP_NOMOVE);
    }
    if (wcsncmp(txt, L"OnlineMainView", 14) == 0) {
        const int width = ctx.winRect.right - ctx.winRect.left;
        const int height = ctx.winRect.bottom - ctx.winRect.top - 31;
        if (height > 0) SetWindowPos(child, nullptr, 0, 0, width, height, SWP_NOMOVE);
    }
    if (wcscmp(cls, L"AdFitWebView") == 0) {
        SendMessageW(parent, WM_CLOSE, 0, 0);
        ShowWindow(parent, SW_HIDE);
        MoveWindow(parent, 0, 0, 0, 0, TRUE);
        SendMessageW(child, WM_CLOSE, 0, 0);
        ShowWindow(child, SW_HIDE);
        MoveWindow(child, 0, 0, 0, 0, TRUE);
    }
    return TRUE;
}

void HideAdsInWindow(HWND window)
{
    AdHiderContext ctx;
    GetWindowRect(window, &ctx.winRect);
    EnumChildWindows(window, EnumChildProc, reinterpret_cast<LPARAM>(&ctx));
    if (ctx.mainParent) {
        for (const auto& candidate : ctx.candidates) {
            if (candidate.second == ctx.mainParent) {
                ShowWindow(candidate.first, SW_HIDE);
                MoveWindow(candidate.first, 0, 0, 0, 0, TRUE);
                break;
            }
        }
    }
}
}

void LegacyKakaoTalk::HideOnce(DWORD pid)
{
    EnumWindows([](HWND window, LPARAM arg) -> BOOL {
        DWORD windowPid = 0;
        GetWindowThreadProcessId(window, &windowPid);
        if (windowPid == static_cast<DWORD>(arg)) HideAdsInWindow(window);
        return TRUE;
    }, static_cast<LPARAM>(pid));
}
