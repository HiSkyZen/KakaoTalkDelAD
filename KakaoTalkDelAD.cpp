#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>    // GET_X_LPARAM / GET_Y_LPARAM
#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <wrl/client.h>
#include <string>
#include <thread>
#include <vector>
#include "Resource.h"
#include "LegacyKakaoTalk.h"
#include "QtKakaoTalk.h"

#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")

using Microsoft::WRL::ComPtr;

// -----------------------------------------------------------------------------
// 컴파일-타임 상수
// -----------------------------------------------------------------------------
// 디자인 크기 (DIP 단위)
constexpr float CLIENT_W_DIP = 352.0f;
constexpr float CLIENT_H_DIP = 160.0f;
constexpr DWORD WIN_STYLE = WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
// Current monitor DPI. Updated at runtime from WM_CREATE/WM_DPICHANGED.
static float g_dpi = 96.0f;
static float g_scalePxToDip = 1.0f;
static float g_scaleDipToPx = 1.0f;
static bool g_micaEnabled = false;

static void UpdateDpi(float dpi)
{
    g_dpi = dpi;
    g_scalePxToDip = 96.0f / dpi;
    g_scaleDipToPx = dpi / 96.0f;
}

constexpr float MARGIN_DIP = 20.0f;
constexpr float LINE_HEIGHT_DIP = 32.0f;
constexpr float LINK_SPACING_DIP = 10.0f;

// -----------------------------------------------------------------------------
// 글로벌
// -----------------------------------------------------------------------------
static HWND                          g_hWnd = nullptr;
static ComPtr<ID2D1Factory>          g_d2Factory;
static ComPtr<ID2D1HwndRenderTarget> g_rt;
static ComPtr<ID2D1SolidColorBrush>  g_brAccent;
static ComPtr<ID2D1SolidColorBrush>  g_brGray;
static ComPtr<ID2D1SolidColorBrush>  g_brText;
static ComPtr<IDWriteFactory>        g_dwFactory;
static ComPtr<IDWriteTextFormat>     g_tfLeft;
static ComPtr<IDWriteTextFormat>     g_tfCenter;

static D2D1_RECT_F                   g_linkRectDip = {};

static int                           g_step = 0;
static constexpr UINT                WM_STEPCHANGE = WM_USER + 1;

// 단계별 텍스트
static const wchar_t* g_statusText[] = {
    L"1) 카카오톡 프로세스 찾는 중...",
    L"2) 광고 제거 중...",
    L"3) 완료! 5초 후 종료됩니다."
};

// -----------------------------------------------------------------------------
// 프로세스 명으로 PID 찾기
// -----------------------------------------------------------------------------
struct KakaoProcesses {
    std::vector<DWORD> qt;
    std::vector<DWORD> legacy;
};

static KakaoProcesses FindProcesses()
{
    KakaoProcesses processes;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return processes;

    PROCESSENTRY32W pe{ sizeof(pe) };
    if (Process32FirstW(snap, &pe)) {
        do {
            if (!_wcsicmp(pe.szExeFile, L"KakaoTalkUI.exe"))
                processes.qt.push_back(pe.th32ProcessID);
            else if (!_wcsicmp(pe.szExeFile, L"KakaoTalk.exe"))
                processes.legacy.push_back(pe.th32ProcessID);
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return processes;
}

// -----------------------------------------------------------------------------
// Worker thread – 광고 제거 플로우
// -----------------------------------------------------------------------------
enum class Outcome { Complete, NoProcess, NoBanner, Failed };
static Outcome g_outcome = Outcome::Complete;

static void PostStep(int s, Outcome outcome = Outcome::Complete)
{
    PostMessageW(g_hWnd, WM_STEPCHANGE, s, static_cast<LPARAM>(outcome));
}

static DWORD WINAPI Worker(LPVOID)
{
    PostStep(1);
    const auto processes = FindProcesses();

    PostStep(2);
    Outcome outcome = Outcome::NoProcess;
    if (!processes.qt.empty()) {
        outcome = Outcome::NoBanner;
        for (DWORD pid : processes.qt) {
            auto result = QtKakaoTalk::HideOnce(pid);
            if (result == QtKakaoTalk::Result::Failed)
                outcome = Outcome::Failed;
            else if (result == QtKakaoTalk::Result::Applied && outcome == Outcome::NoBanner)
                outcome = Outcome::Complete;
        }
    }
    else if (!processes.legacy.empty()) {
        for (DWORD pid : processes.legacy) LegacyKakaoTalk::HideOnce(pid);
        outcome = Outcome::Complete;
    }
    PostStep(3, outcome);
    Sleep(5000);
    PostMessageW(g_hWnd, WM_CLOSE, 0, 0);
    return 0;
}

// -----------------------------------------------------------------------------
// Direct2D 헬퍼
// -----------------------------------------------------------------------------
static void EnsureRenderTarget()
{
    if (g_rt) return;

    // 1) current client pixel size
    RECT rc; GetClientRect(g_hWnd, &rc);
    D2D1_SIZE_U szPx = { UINT(rc.right - rc.left), UINT(rc.bottom - rc.top) };

    // 2) create RT using current DPI
    D2D1_RENDER_TARGET_PROPERTIES rtp =
        D2D1::RenderTargetProperties(
            D2D1_RENDER_TARGET_TYPE_DEFAULT,
            D2D1::PixelFormat(DXGI_FORMAT_UNKNOWN, D2D1_ALPHA_MODE_PREMULTIPLIED),
            g_dpi, g_dpi);

    g_d2Factory->CreateHwndRenderTarget(rtp,
        D2D1::HwndRenderTargetProperties(g_hWnd, szPx), &g_rt);

    // brushes
    g_rt->CreateSolidColorBrush(D2D1::ColorF(0x0078D4), &g_brAccent);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Gray, 0.6f), &g_brGray);
    g_rt->CreateSolidColorBrush(D2D1::ColorF(D2D1::ColorF::Black), &g_brText);
}

static void ClearWithSysControlColor(ID2D1RenderTarget* rt)
{
    // ① 시스템 색 가져오기 = SystemColors.Control
    COLORREF cr = GetSysColor(COLOR_BTNFACE);   // 0x00bbggrr 형식
    const float r = GetRValue(cr) / 255.0f;
    const float g = GetGValue(cr) / 255.0f;
    const float b = GetBValue(cr) / 255.0f;

    // ② Direct2D 색 구조로 변환하여 화면 지우기
    rt->Clear(D2D1::ColorF(r, g, b, 1.0f));
}

static void OnPaint()
{
    PAINTSTRUCT ps; BeginPaint(g_hWnd, &ps);
    EnsureRenderTarget();

    g_rt->BeginDraw();
    if (g_micaEnabled)
        g_rt->Clear(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.0f));
    else
        ClearWithSysControlColor(g_rt.Get());

    // 전체 크기 (DIP)
    D2D1_SIZE_F szDip = {
        CLIENT_W_DIP,
        CLIENT_H_DIP };

    for (int i = 0; i < 3; ++i) {
        // 상태 텍스트
        D2D1_RECT_F rcText = D2D1::RectF(
            MARGIN_DIP,
            MARGIN_DIP + i * LINE_HEIGHT_DIP,
            szDip.width - MARGIN_DIP,
            MARGIN_DIP + (i + 1) * LINE_HEIGHT_DIP);

        g_rt->DrawTextW(g_statusText[i], (UINT32)wcslen(g_statusText[i]),
            g_tfLeft.Get(), rcText, g_brText.Get());

        // 체크박스
        bool done = (g_step > i) && (g_outcome == Outcome::Complete ||
            (i == 0 && g_outcome != Outcome::NoProcess));
        std::wstring box = L"("; box += (done ? L"✓" : L" "); box += L")";
        D2D1_RECT_F rcIcon = D2D1::RectF(
            szDip.width - MARGIN_DIP - 40.0f,
            rcText.top,
            szDip.width - MARGIN_DIP,
            rcText.bottom);
        g_rt->DrawTextW(box.c_str(), (UINT32)box.size(),
            g_tfLeft.Get(), rcIcon, done ? g_brAccent.Get() : g_brGray.Get());
    }

    // GitHub 링크 (step ≥ 3)
    if (g_step >= 3) {
        float y = MARGIN_DIP + 3 * LINE_HEIGHT_DIP + LINK_SPACING_DIP;

        // layout the text centered, then restrict the clickable rect to just
        // the glyph area so the hitbox doesn't span the entire line
        ComPtr<IDWriteTextLayout> textLayout;
        g_dwFactory->CreateTextLayout(L"GitHub", 6, g_tfCenter.Get(),
            CLIENT_W_DIP, LINE_HEIGHT_DIP, &textLayout);
        textLayout->SetUnderline(TRUE, { 0, 6 });
        // the layout itself should be left-aligned since we manually position it
        textLayout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);

        DWRITE_TEXT_METRICS metrics{};
        textLayout->GetMetrics(&metrics);

        float left = (szDip.width - metrics.widthIncludingTrailingWhitespace) / 2.0f;
        g_linkRectDip = D2D1::RectF(
            left,
            y,
            left + metrics.widthIncludingTrailingWhitespace,
            y + metrics.height);

        g_rt->DrawTextLayout(D2D1::Point2F(left, y),
            textLayout.Get(), g_brAccent.Get());
    }

    g_rt->EndDraw();
    EndPaint(g_hWnd, &ps);
}

// -----------------------------------------------------------------------------
// 윈도우 프로시저
// -----------------------------------------------------------------------------
static LRESULT CALLBACK WndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        // Direct2D/Write factories
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, g_d2Factory.ReleaseAndGetAddressOf());

        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
            __uuidof(IDWriteFactory), (IUnknown**)&g_dwFactory);

        // Text formats
        g_dwFactory->CreateTextFormat(L"Segoe UI", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 18.0f, L"", &g_tfLeft);
        g_tfLeft->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
        g_tfLeft->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

        g_dwFactory->CreateTextFormat(L"Segoe UI", nullptr,
            DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, 16.0f, L"", &g_tfCenter);
        g_tfCenter->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
        g_tfCenter->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);

        // rounded corners (Win11)
        const DWORD pref = 2; // DWM_WINDOW_CORNER_PREFERENCE_ROUND
        DwmSetWindowAttribute(wnd, 33, &pref, sizeof(pref));

        // Windows 11 22H2+: draw Mica behind the entire window. Older Windows
        // rejects the attribute and keeps the existing solid client background.
        const DWORD mica = 2; // DWMSBT_MAINWINDOW
        if (SUCCEEDED(DwmSetWindowAttribute(wnd, 38, &mica, sizeof(mica)))) {
            const MARGINS margins{ -1, -1, -1, -1 };
            g_micaEnabled = SUCCEEDED(DwmExtendFrameIntoClientArea(wnd, &margins));
        }

        // ensure non-client area also scales with the window DPI
        EnableNonClientDpiScaling(wnd);

        // set initial DPI scaling and resize if it differs from system default
        UINT dpi = GetDpiForWindow(wnd);
        UpdateDpi((float)dpi);

        RECT wr = { 0, 0,
            (LONG)(CLIENT_W_DIP * g_scaleDipToPx),
            (LONG)(CLIENT_H_DIP * g_scaleDipToPx) };
        AdjustWindowRectExForDpi(&wr, WIN_STYLE, FALSE, 0, dpi);
        SetWindowPos(wnd, nullptr, 0, 0,
            wr.right - wr.left, wr.bottom - wr.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);

        g_hWnd = wnd;
        CreateThread(nullptr, 0, Worker, nullptr, 0, nullptr);
        return 0;
    }

    case WM_DPICHANGED:
    {
        // 1) 전체 창 위치/크기 재배치
        RECT* prcWindow = reinterpret_cast<RECT*>(lp);
        SetWindowPos(
            wnd,
            nullptr,
            prcWindow->left, prcWindow->top,
            prcWindow->right - prcWindow->left,
            prcWindow->bottom - prcWindow->top,
            SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED
        );

        // 2) 새 DPI 값 가져오기
        UINT dpiX = LOWORD(wp);   // X축 DPI
        UINT dpiY = HIWORD(wp);   // Y축 DPI
        UpdateDpi((float)dpiX);

        // 3) 클라이언트 영역 크기 구하고 렌더 타겟 갱신
        RECT rcClient;
        GetClientRect(wnd, &rcClient);
        UINT  width = rcClient.right - rcClient.left;
        UINT  height = rcClient.bottom - rcClient.top;

        if (g_rt) {
            // DPI 먼저 설정
            g_rt->SetDpi((FLOAT)dpiX, (FLOAT)dpiY);
            // 클라이언트 픽셀 크기로 리사이즈
            g_rt->Resize(D2D1::SizeU(width, height));
        }

        // 4) 강제 리페인트
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;
    }

    case WM_STEPCHANGE:
        g_step = (int)wp;
        g_outcome = static_cast<Outcome>(lp);
        switch (g_outcome) {
        case Outcome::NoProcess: g_statusText[2] = L"3) 카카오톡을 실행해 주세요."; break;
        case Outcome::NoBanner:  g_statusText[2] = L"3) 광고를 찾지 못했습니다."; break;
        case Outcome::Failed:    g_statusText[2] = L"3) 광고 숨김에 실패했습니다."; break;
        default: break;
        }
        InvalidateRect(wnd, nullptr, FALSE);
        return 0;

    case WM_MOUSEMOVE: {
        if (g_step < 3) break;
        int px = GET_X_LPARAM(lp);
        int py = GET_Y_LPARAM(lp);
        float dipX = px * g_scalePxToDip;
        float dipY = py * g_scalePxToDip;

        bool over = (dipX >= g_linkRectDip.left && dipX <= g_linkRectDip.right &&
            dipY >= g_linkRectDip.top && dipY <= g_linkRectDip.bottom);
        SetCursor(LoadCursor(nullptr, over ? IDC_HAND : IDC_ARROW));
        return 0;
    }

    case WM_LBUTTONUP: {
        if (g_step < 3) break;
        int px = GET_X_LPARAM(lp);
        int py = GET_Y_LPARAM(lp);
        float dipX = px * g_scalePxToDip;
        float dipY = py * g_scalePxToDip;
        if (dipX >= g_linkRectDip.left && dipX <= g_linkRectDip.right &&
            dipY >= g_linkRectDip.top && dipY <= g_linkRectDip.bottom)
        {
            ShellExecuteW(nullptr, L"open",
                L"https://github.com/HiSkyZen/KakaoTalkDelAD",
                nullptr, nullptr, SW_SHOWNORMAL);
        }
        return 0;
    }

    case WM_SIZE:
        if (g_rt) {
            RECT rc; GetClientRect(wnd, &rc);
            g_rt->Resize(D2D1::SizeU(rc.right - rc.left, rc.bottom - rc.top));
        }
        return 0;

    case WM_PAINT:
        OnPaint();
        return 0;

    case WM_CLOSE:
        DestroyWindow(wnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(wnd, msg, wp, lp);
}

// -----------------------------------------------------------------------------
// 프로그램 시작점
// -----------------------------------------------------------------------------
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE, PWSTR, int nShow)
{
    // enable per-monitor DPI scaling for the entire process including the
    // window frame so it follows the monitor DPI
    SetProcessDpiAwarenessContext(
        DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

    WNDCLASSW wc{};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hIcon = LoadIcon(wc.hInstance, MAKEINTRESOURCE(IDI_SMALL));
    wc.lpszClassName = L"KakaoTalkDelAD";

    RegisterClassW(&wc);

    // 초기 모니터 DPI 기준으로 창 크기 계산
    UINT dpi = GetDpiForSystem();
    UpdateDpi((float)dpi);

    RECT wr = { 0, 0,
        (LONG)(CLIENT_W_DIP * g_scaleDipToPx),
        (LONG)(CLIENT_H_DIP * g_scaleDipToPx) };

    AdjustWindowRectExForDpi(&wr, WIN_STYLE, FALSE, 0, dpi);

    int winW = wr.right - wr.left;
    int winH = wr.bottom - wr.top;

    HWND wnd = CreateWindowW(wc.lpszClassName, L"KakaoTalkDelAD",
        WIN_STYLE, CW_USEDEFAULT, CW_USEDEFAULT, winW, winH,
        nullptr, nullptr, hInst, nullptr);

    ShowWindow(wnd, nShow);

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(g_outcome);
}
