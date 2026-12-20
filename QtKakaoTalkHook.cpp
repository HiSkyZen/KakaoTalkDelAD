#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cmath>
#include <cstring>

// Qt 6.10 QList<T*> and value storage. All Qt calls run on KakaoTalk's UI thread.
struct PointerList { void* allocation; void** data; intptr_t size; };
struct alignas(8) Variant { unsigned char bytes[32]; };
struct alignas(8) String { unsigned char bytes[24]; };
static_assert(sizeof(PointerList) == 24 && sizeof(Variant) == 32 && sizeof(String) == 24);

template<class T> static T Resolve(HMODULE module, const char* name)
{ return module ? reinterpret_cast<T>(GetProcAddress(module, name)) : nullptr; }

struct Qt {
    PointerList* (*windows)(PointerList*){};
    uintptr_t (*winId)(void*){};
    void* (*content)(void*){};
    PointerList* (*children)(void*, PointerList*){};
    double (*height)(void*){};
    void* (*meta)(void*){};
    const char* (*className)(void*){};
    void* (*newDouble)(Variant*, double){};
    void* (*newBool)(Variant*, bool){};
    void (*deleteVariant)(Variant*){};
    String* (*newString)(String*, const char16_t*, intptr_t){};
    void (*deleteString)(String*){};
    bool (*write)(void*, const String*, const Variant*){};

    bool Load()
    {
        auto core = GetModuleHandleW(L"Qt6Core.dll");
        auto gui = GetModuleHandleW(L"Qt6Gui.dll");
        auto quick = GetModuleHandleW(L"Qt6Quick.dll");
        auto qml = GetModuleHandleW(L"Qt6Qml.dll");
        windows = Resolve<decltype(windows)>(gui, "?topLevelWindows@QGuiApplication@@SA?AV?$QList@PEAVQWindow@@@@XZ");
        winId = Resolve<decltype(winId)>(gui, "?winId@QWindow@@QEBA_KXZ");
        content = Resolve<decltype(content)>(quick, "?contentItem@QQuickWindow@@QEBAPEAVQQuickItem@@XZ");
        children = Resolve<decltype(children)>(quick, "?childItems@QQuickItem@@QEBA?AV?$QList@PEAVQQuickItem@@@@XZ");
        height = Resolve<decltype(height)>(quick, "?height@QQuickItem@@QEBANXZ");
        meta = Resolve<decltype(meta)>(quick, "?metaObject@QQuickItem@@UEBAPEBUQMetaObject@@XZ");
        className = Resolve<decltype(className)>(core, "?className@QMetaObject@@QEBAPEBDXZ");
        newDouble = Resolve<decltype(newDouble)>(core, "??0QVariant@@QEAA@N@Z");
        newBool = Resolve<decltype(newBool)>(core, "??0QVariant@@QEAA@_N@Z");
        deleteVariant = Resolve<decltype(deleteVariant)>(core, "??1QVariant@@QEAA@XZ");
        newString = Resolve<decltype(newString)>(core, "?fromUtf16@QString@@SA?AV1@PEBG_J@Z");
        deleteString = Resolve<decltype(deleteString)>(core, "??1QString@@QEAA@XZ");
        write = Resolve<decltype(write)>(qml, "?write@QQmlProperty@@SA_NPEAVQObject@@AEBVQString@@AEBVQVariant@@@Z");
        return windows && winId && content && children && height && meta && className &&
            newDouble && newBool && deleteVariant && newString && deleteString && write;
    }
    bool Set(void* object, const char16_t* key, double number, bool isBool) const
    {
        String name{};
        Variant value{};
        const char16_t* end = key;
        while (*end) ++end;
        newString(&name, key, end - key);
        if (isBool) newBool(&value, number != 0);
        else newDouble(&value, number);
        bool ok = write(object, &name, &value);
        deleteVariant(&value);
        deleteString(&name);
        return ok;
    }
};

struct Layout {
    void* banner{};
    void* wrapper{};
    void* wrapperParent{};
    void* stack{};
    void* separators[8]{};
    void* separatorParents[8]{};
    int banners{}, stacks{}, separatorCount{};
};

static void Find(const Qt& qt, void* item, void* parent, void* grandparent,
                 int depth, int& seen, Layout& layout)
{
    if (!item || depth > 15 || ++seen > 3000) return;
    const char* cls = qt.className(qt.meta(item));
    if (!cls) return;
    if (strncmp(cls, "AdBanner_QMLTYPE_", strlen("AdBanner_QMLTYPE_")) == 0) {
        layout.banner = item;
        layout.wrapper = parent;
        layout.wrapperParent = grandparent;
        ++layout.banners;
    }
    if (strncmp(cls, "StackView_QMLTYPE_", strlen("StackView_QMLTYPE_")) == 0) {
        layout.stack = item;
        ++layout.stacks;
    }
    if (strncmp(cls, "HorizontalSeperator_QMLTYPE_", strlen("HorizontalSeperator_QMLTYPE_")) == 0) {
        if (layout.separatorCount < 8) {
            layout.separators[layout.separatorCount] = item;
            layout.separatorParents[layout.separatorCount] = parent;
        }
        ++layout.separatorCount;
    }
    PointerList children{};
    qt.children(item, &children);
    if (children.size < 0 || children.size > 10000 || !children.data) return;
    for (intptr_t i = 0; i < children.size; ++i)
        Find(qt, children.data[i], item, parent, depth + 1, seen, layout);
}

static int Apply(const Qt& qt, void* window, bool pending)
{
    void* root = qt.content(window);
    if (!root) return 3;
    Layout layout;
    int seen = 0;
    Find(qt, root, nullptr, nullptr, 0, seen, layout);
    if (layout.banners != 1 || layout.stacks != 1 || !layout.wrapperParent || seen > 3000)
        return 3;
    void* separator = nullptr;
    int matches = 0;
    for (int i = 0; i < layout.separatorCount && i < 8; ++i)
        if (layout.separatorParents[i] == layout.wrapperParent) {
            separator = layout.separators[i];
            ++matches;
        }
    if (matches != 1 || !separator) return 3;
    const double full = qt.height(root), stack = qt.height(layout.stack);
    const double ad = qt.height(layout.banner), wrapper = qt.height(layout.wrapper);
    const double line = qt.height(separator);
    if (full < 400 || full > 3000 || stack < 200 || stack > full ||
        ad < 0 || ad > 200 || wrapper < 0 || wrapper > 200 || line < 0 || line > 4)
        return 3;
    if (fabs(full - stack) < 0.5 && ad < 0.5 && wrapper < 0.5 && line < 0.5)
        return pending ? 1 : 2;
    // The first write can trigger another QML layout pass. Its intermediate
    // geometry no longer matches the original banner-plus-separator gap.
    if (!pending && fabs(full - stack - ad - line) > 4 &&
        fabs(full - stack - wrapper - line) > 4)
        return 3;
    bool ok = qt.Set(layout.banner, u"height", 0, false);
    ok = qt.Set(layout.wrapper, u"height", 0, false) && ok;
    ok = qt.Set(separator, u"height", 0, false) && ok;
    ok = qt.Set(separator, u"visible", 0, true) && ok;
    ok = qt.Set(layout.stack, u"height", full, false) && ok;
    // 4 means "written, verify after the UI thread processes another event".
    return ok ? 4 : 3;
}

extern "C" __declspec(dllexport) LRESULT CALLBACK QtRuntimeHook(int code, WPARAM wp, LPARAM lp)
{
    static HWND pendingWindow = nullptr;
    // This hook runs before dispatch. Qt can restore the ad layout on a later
    // dispatch, so require several clean observations before reporting success.
    static int stableChecks = 0;
    if (code == HC_ACTION) {
        Qt qt;
        if (qt.Load()) {
            PointerList windows{};
            qt.windows(&windows);
            if (windows.data && windows.size > 0 && windows.size < 1000)
                for (intptr_t i = 0; i < windows.size; ++i) {
                    HWND main = reinterpret_cast<HWND>(qt.winId(windows.data[i]));
                    if (GetPropW(main, L"KakaoTalkDelAD.Qt6.Command") != reinterpret_cast<HANDLE>(1))
                        continue;
                    wchar_t title[128]{};
                    GetWindowTextW(main, title, 128);
                    DWORD pid = 0;
                    GetWindowThreadProcessId(main, &pid);
                    int result = pid == GetCurrentProcessId() &&
                        (wcscmp(title, L"카카오톡") == 0 || wcscmp(title, L"KakaoTalk") == 0)
                        ? Apply(qt, windows.data[i], pendingWindow == main) : 3;
                    if (result == 1 && ++stableChecks < 3) result = 4;
                    else if (result != 1) stableChecks = 0;
                    SetPropW(main, L"KakaoTalkDelAD.Qt6.Result",
                             reinterpret_cast<HANDLE>(static_cast<intptr_t>(result)));
                    if (result == 4) pendingWindow = main;
                    else {
                        pendingWindow = nullptr;
                        RemovePropW(main, L"KakaoTalkDelAD.Qt6.Command");
                    }
                    break;
                }
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}
#pragma comment(lib, "user32.lib")
