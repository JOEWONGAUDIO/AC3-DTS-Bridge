#include "app.h"
#include "gfx.h"
#include <windowsx.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace ac3 {

namespace {
constexpr UINT kTimerId = 1;
constexpr UINT kMsgEvent = WM_APP + 1;
constexpr UINT kMsgShow = WM_APP + 2;
constexpr UINT kMsgTray = WM_APP + 86;
constexpr int kIconResource = 101;
constexpr float kTitleHeight = 36.0f;

unsigned long long nowMs() { return GetTickCount64(); }
} // namespace

App::App(HINSTANCE instance, HANDLE showEvent) : instance_(instance), showEvent_(showEvent) {}

App::~App() {
    if (showWait_) { UnregisterWaitEx(showWait_, INVALID_HANDLE_VALUE); showWait_ = nullptr; }
    removeTrayIcon();
    if (trayIcon_ && trayIconOwned_) DestroyIcon(trayIcon_);
    trayIcon_ = nullptr;
    if (windowIcon_) DestroyIcon(windowIcon_);
    windowIcon_ = nullptr;
    pipe_.dispose();
}

void App::updateThemeFromRegistry() {
    bool light = false;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0, KEY_READ, &key) == ERROR_SUCCESS) {
        DWORD value = 0, size = sizeof(value), type = 0;
        if (RegQueryValueExW(key, L"AppsUseLightTheme", nullptr, &type, reinterpret_cast<BYTE*>(&value), &size) == ERROR_SUCCESS && type == REG_DWORD)
            light = value != 0;
        RegCloseKey(key);
    }
    if (light != light_ || theme_.rootTint == 0) {
        light_ = light;
        applyTheme();
        updateDwmAttributes();
        if (hwnd_) { dirty_ = true; if (graphicsReady_) render(); }
    }
}

void App::applyTheme() {
    Theme t;
    if (!light_) {
        t.rootTint = 0x9E111D2B;
        t.baseBackdrop = 0xFF0D1723;
        t.card = 0xB52A3544;
        t.cardBorder = 0x183E5267;
        t.field = 0xDD101D2B;
        t.fieldBorder = 0x334F5E70;
        t.text = 0xFFF0F3FB;
        t.muted = 0xFF9BA9BF;
        t.label = 0xFFB9C6D8;
        t.mint = 0xFF81EDCB;
        t.mintHover = 0xFFA5F5DE;
        t.accentBg = 0xD5164544;
        t.accentBorder = 0x8181EDCB;
        t.inactiveBg = 0x503C4857;
        t.inactiveBorder = 0x204F5E70;
        t.statePill = 0x50384558;
        t.buttonBg = 0x2EFFFFFF;
        t.buttonBorder = 0x1FFFFFFF;
        t.trackBg = 0xFF0C1927;
        t.errorBg = 0xFF3A2E15;
        t.errorBorder = 0xFF6B5320;
        t.warn = 0xFFE9C778;
        t.dialogBg = 0xF41A2635;
        t.dialogBorder = 0x384F5E70;
        t.dim = 0x99000000;
        t.scrollThumb = 0x66FFFFFF;
        t.soloOffBg = 0xFF2A3544;
        t.soloOffText = 0xFFF0F3FB;
        t.soloOnBg = 0xFF307160;
        t.soloOnText = 0xFFF0F3FB;
        t.primaryBg = 0xFF81EDCB;
        t.primaryText = 0xFF10231F;
        t.tooltipBg = 0xF2202C3B;
        t.tooltipBorder = 0x554F5E70;
        t.captionGlyph = 0xFFF0F3FB;
    } else {
        t.rootTint = 0xB8F2F6FA;
        t.baseBackdrop = 0xFFEEF2F7;
        t.card = 0xE8FFFFFF;
        t.cardBorder = 0x263E5267;
        t.field = 0xF2FFFFFF;
        t.fieldBorder = 0x334F5E70;
        t.text = 0xFF14202C;
        t.muted = 0xFF5C6C7F;
        t.label = 0xFF4C5C6E;
        t.mint = 0xFF0B8A70;
        t.mintHover = 0xFF0A7660;
        t.accentBg = 0xCCD8F4EB;
        t.accentBorder = 0x990B8A70;
        t.inactiveBg = 0xB3FFFFFF;
        t.inactiveBorder = 0x264F5E70;
        t.statePill = 0xCCE3E9EF;
        t.buttonBg = 0xCCFFFFFF;
        t.buttonBorder = 0x263E5267;
        t.trackBg = 0xFFDCE6EF;
        t.errorBg = 0xFFFDF3E0;
        t.errorBorder = 0xFFE2B55A;
        t.warn = 0xFF9A6400;
        t.dialogBg = 0xF8F7F9FC;
        t.dialogBorder = 0x333E5267;
        t.dim = 0x66000000;
        t.scrollThumb = 0x55000000;
        t.soloOffBg = 0xFFDCE4EC;
        t.soloOffText = 0xFF33475B;
        t.soloOnBg = 0xFF307160;
        t.soloOnText = 0xFFF0F3FB;
        t.primaryBg = 0xFF0B8A70;
        t.primaryText = 0xFFFFFFFF;
        t.tooltipBg = 0xF7FFFFFF;
        t.tooltipBorder = 0x443E5267;
        t.captionGlyph = 0xFF14202C;
    }
    theme_ = t;
}

void App::updateDwmAttributes() {
    if (!hwnd_) return;
    BOOL dark = light_ ? FALSE : TRUE;
    if (FAILED(DwmSetWindowAttribute(hwnd_, 20, &dark, sizeof(dark))))
        DwmSetWindowAttribute(hwnd_, 19, &dark, sizeof(dark));
}

void App::setupBackdrop() {
    // Windows 11 system backdrop: Mica primary, acrylic fallback. Older systems
    // fall back to an opaque painted gradient with identical layout and controls.
    int backdrop = 2; // DWMSBT_MAINWINDOW (Mica)
    HRESULT hr = DwmSetWindowAttribute(hwnd_, 38, &backdrop, sizeof(backdrop));
    if (FAILED(hr)) {
        int acrylic = 3; // DWMSBT_TRANSIENTWINDOW (Acrylic)
        hr = DwmSetWindowAttribute(hwnd_, 38, &acrylic, sizeof(acrylic));
    }
    backdropActive_ = SUCCEEDED(hr);
    Diagnostics::log(backdropActive_ ? L"DWM system backdrop enabled (Mica, Acrylic fallback)"
                                     : L"DWM system backdrop unavailable; using opaque fallback paint");
    int corner = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd_, 33, &corner, sizeof(corner));
    updateDwmAttributes();
}

void App::setupGraphics() {
    D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0};
    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
    HRESULT hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, 4,
        D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    if (FAILED(hr)) {
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, levels, 4,
            D3D11_SDK_VERSION, &d3d_, nullptr, nullptr);
    }
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法初始化 Direct3D 设备"));

    D2D1_FACTORY_OPTIONS options{};
    hr = D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory1), &options, &d2dFactory_);
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法初始化 Direct2D"));

    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
    d3d_.As(&dxgiDevice);
    hr = d2dFactory_->CreateDevice(dxgiDevice.Get(), &d2dDevice_);
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法创建 Direct2D 设备"));
    hr = d2dDevice_->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, &d2dContext_);
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法创建 Direct2D 上下文"));
    d2dContext_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    d2dContext_->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    hr = DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf()));
    if (FAILED(hr) || !dwrite_) throw AppError(i18n::tr(L"无法初始化 DirectWrite"));
    Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
    dwrite_->GetSystemFontCollection(&fonts, FALSE);
    if (fonts) {
        UINT32 index = 0; BOOL exists = FALSE;
        fonts->FindFamilyName(L"Segoe Fluent Icons", &index, &exists);
        if (!exists) iconFamily_ = L"Segoe MDL2 Assets";
    }

    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic_));
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法初始化 WIC 图像编码器"));

    Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
    dxgiDevice->GetAdapter(&adapter);
    Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
    adapter->GetParent(IID_PPV_ARGS(&factory));
    RECT client{};
    GetClientRect(hwnd_, &client);
    UINT w = UINT(std::max<LONG>(1, client.right - client.left));
    UINT h = UINT(std::max<LONG>(1, client.bottom - client.top));
    DXGI_SWAP_CHAIN_DESC1 desc{};
    desc.Width = w;
    desc.Height = h;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.Stereo = FALSE;
    desc.SampleDesc.Count = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.Scaling = DXGI_SCALING_STRETCH;
    desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.AlphaMode = DXGI_ALPHA_MODE_PREMULTIPLIED;
    hr = factory->CreateSwapChainForComposition(dxgiDevice.Get(), &desc, nullptr, &swap_);
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法创建 DirectComposition 交换链"));

    hr = DCompositionCreateDevice(dxgiDevice.Get(), IID_PPV_ARGS(&compDevice_));
    if (FAILED(hr)) throw AppError(i18n::tr(L"无法初始化 DirectComposition"));
    compDevice_->CreateTargetForHwnd(hwnd_, TRUE, &compTarget_);
    compDevice_->CreateVisual(&compVisual_);
    compVisual_->SetContent(swap_.Get());
    compTarget_->SetRoot(compVisual_.Get());
    compDevice_->Commit();

    graphicsReady_ = true;
    createTargetBitmap();
}

void App::createTargetBitmap() {
    if (!swap_ || !d2dContext_) return;
    targetBitmap_.Reset();
    d2dContext_->SetTarget(nullptr);
    Microsoft::WRL::ComPtr<IDXGISurface> surface;
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&surface)))) return;
    D2D1_BITMAP_PROPERTIES1 props = D2D1::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        float(dpi_), float(dpi_));
    d2dContext_->CreateBitmapFromDxgiSurface(surface.Get(), &props, &targetBitmap_);
    d2dContext_->SetTarget(targetBitmap_.Get());
    // The device context keeps its own DPI when targeting a DXGI surface; it
    // does not inherit the bitmap DPI. Without this the live window draws every
    // DIP as a physical pixel on high-DPI displays (content shrinks into the
    // top-left corner of a correctly sized window).
    d2dContext_->SetDpi(float(dpi_), float(dpi_));
}

void App::resizeSwapChain() {
    if (!graphicsReady_ || !swap_) return;
    RECT client{};
    GetClientRect(hwnd_, &client);
    UINT w = UINT(std::max<LONG>(1, client.right - client.left));
    UINT h = UINT(std::max<LONG>(1, client.bottom - client.top));
    d2dContext_->SetTarget(nullptr);
    targetBitmap_.Reset();
    if (FAILED(swap_->ResizeBuffers(0, w, h, DXGI_FORMAT_UNKNOWN, 0))) return;
    createTargetBitmap();
}

void App::loadIconAndTray() {
    windowIcon_ = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kIconResource), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0));
    if (smoke_) return;
    std::wstring iconPath = exeDirectory() + L"\\Assets\\Bridge.ico";
    HICON icon = static_cast<HICON>(LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON, 0, 0, LR_LOADFROMFILE | LR_DEFAULTSIZE));
    if (icon) trayIconOwned_ = true;
    else icon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kIconResource), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    if (!icon) { showError(i18n::tr(L"系统托盘不可用，将保留任务栏入口：无法加载托盘图标")); return; }
    trayIcon_ = icon;
    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");
    trayData_ = {};
    trayData_.cbSize = sizeof(trayData_);
    trayData_.hWnd = hwnd_;
    trayData_.uID = 1;
    trayData_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    trayData_.uCallbackMessage = kMsgTray;
    trayData_.hIcon = trayIcon_;
    wcscpy_s(trayData_.szTip, L"AC3-DTS Bridge");
    if (!addTrayIcon()) showError(i18n::tr(L"系统托盘不可用，将保留任务栏入口：无法添加托盘图标"));
}

bool App::addTrayIcon() {
    if (!trayData_.hWnd) return trayAdded_;
    if (!Shell_NotifyIconW(NIM_ADD, &trayData_)) return false;
    trayAdded_ = true;
    trayData_.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &trayData_);
    return true;
}

void App::removeTrayIcon() {
    if (!trayAdded_) return;
    Shell_NotifyIconW(NIM_DELETE, &trayData_);
    trayAdded_ = false;
}

void App::trayMenu() {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    AppendMenuW(menu, MF_STRING, 1, i18n::tr(L"打开 AC3-DTS Bridge"));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, 2, i18n::tr(L"退出"));
    POINT point{};
    GetCursorPos(&point);
    SetForegroundWindow(hwnd_);
    UINT command = UINT(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, point.x, point.y, hwnd_, nullptr));
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(menu);
    if (command == 1) restoreWindow();
    else if (command == 2) shutdownAndClose();
}

void App::showMinimized() {
    if (!smoke_ && trayAdded_) ShowWindow(hwnd_, SW_HIDE);
    else ShowWindow(hwnd_, SW_SHOWMINNOACTIVE);
}

void App::restoreWindow() {
    if (shuttingDown_) return;
    ShowWindow(hwnd_, SW_SHOW);
    ShowWindow(hwnd_, SW_RESTORE);
    SetForegroundWindow(hwnd_);
    dirty_ = true;
    if (graphicsReady_) render();
}

void CALLBACK showWaitCallback(PVOID context, BOOLEAN) {
    auto* app = static_cast<App*>(context);
    if (app && app->hwnd()) PostMessageW(app->hwnd(), kMsgShow, 0, 0);
}

void App::registerShowWait() {
    if (!showEvent_ || showWait_) return;
    RegisterWaitForSingleObject(&showWait_, showEvent_, showWaitCallback, this, INFINITE, 0);
}

void App::shutdownAndClose() {
    if (shuttingDown_) return;
    shuttingDown_ = true;
    smokeRunning_ = false;
    if (hwnd_) KillTimer(hwnd_, kTimerId);
    if (mixSavePending_) {
        mixSavePending_ = false;
        try { settings_.save(); } catch (const std::exception& ex) { Diagnostics::log(L"Save on exit: " + json::utf8ToWide(ex.what())); }
    }
    if (pipe_.connected()) {
        try { pipe_.send(L"shutdown"); } catch (...) {}
        unsigned long long deadline = nowMs() + 5000;
        while (pipe_.connected() && nowMs() < deadline) {
            MSG msg{};
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            Sleep(5);
        }
    }
    pipe_.dispose();
    removeTrayIcon();
    closing_ = true;
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    PostQuitMessage(0);
}

bool App::initialize(bool smoke, bool login, const std::wstring& testPipe, const std::wstring& testSettings,
    const std::wstring& smokeImage, bool testMinimized, bool testSwitch, bool minimizedPolicy) {
    smoke_ = smoke;
    login_ = login;
    testPipe_ = smoke ? testPipe : L"";
    testSettingsPath_ = (smoke && !testPipe_.empty()) ? testSettings : L"";
    smokeImage_ = smokeImage;
    testMinimized_ = testMinimized;
    testSwitch_ = testSwitch;

    updateThemeFromRegistry();
    if (theme_.rootTint == 0) applyTheme();

    std::wstring settingsPath;
    if (smoke_) {
        if (!testSettingsPath_.empty()) settingsPath = testSettingsPath_;
        else {
            wchar_t temp[MAX_PATH]{};
            GetTempPathW(MAX_PATH, temp);
            wchar_t file[64]{};
            std::swprintf(file, std::size(file), L"ac3bridge-smoke-%llx.json", (unsigned long long)GetTickCount64());
            settingsPath = std::wstring(temp) + file;
        }
    }
    if (!testPipe_.empty()) pipe_.setName(testPipe_);
    settings_ = Settings::load(settingsPath);
    i18n::setLanguage(settings_.language);
    autoEncode_ = StartupPolicy::resolve(settings_, login_, smoke_ && testPipe_.empty()).autoEncode;
    outputView_ = settings_.outputMeter;

    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &App::wndProc;
    wc.hInstance = instance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kIconResource), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance_, MAKEINTRESOURCEW(kIconResource), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    wc.lpszClassName = L"AC3DTSBridgeNativeWindow";
    RegisterClassExW(&wc);

    UINT sysDpi = GetDpiForSystem();
    if (!sysDpi) sysDpi = 96;
    float scale = float(sysDpi) / 96.0f;
    HMONITOR monitor = MonitorFromPoint(POINT{0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(monitor, &mi);
    int workW = std::max(1, int(mi.rcWork.right - mi.rcWork.left));
    int workH = std::max(1, int(mi.rcWork.bottom - mi.rcWork.top));
    int winW = std::max(320, std::min(int(std::lround(1160.0f * scale)), workW - 32));
    int winH = std::max(240, std::min(int(std::lround(650.0f * scale)), workH - 48));
    int winX = mi.rcWork.left + (workW - winW) / 2;
    int winY = mi.rcWork.top + (workH - winH) / 2;
    hwnd_ = CreateWindowExW(WS_EX_NOREDIRECTIONBITMAP | WS_EX_APPWINDOW, L"AC3DTSBridgeNativeWindow", L"AC3-DTS Bridge",
        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, winX, winY, winW, winH, nullptr, nullptr, instance_, this);
    if (!hwnd_) throw AppError(i18n::tf(L"无法创建主窗口：{0}", {formatWin32Error(GetLastError())}));
    dpi_ = GetDpiForWindow(hwnd_);
    if (!dpi_) dpi_ = sysDpi;
    // Size in physical pixels from the window's actual monitor DPI, not the
    // system DPI cached before window creation (which can be stale on HiDPI).
    scale = float(dpi_) / 96.0f;
    monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTOPRIMARY);
    mi = {};
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfoW(monitor, &mi)) {
        workW = std::max(1, int(mi.rcWork.right - mi.rcWork.left));
        workH = std::max(1, int(mi.rcWork.bottom - mi.rcWork.top));
        winW = std::max(320, std::min(int(std::lround(1160.0f * scale)), workW - 32));
        winH = std::max(240, std::min(int(std::lround(650.0f * scale)), workH - 48));
        winX = mi.rcWork.left + (workW - winW) / 2;
        winY = mi.rcWork.top + (workH - winH) / 2;
        SetWindowPos(hwnd_, nullptr, winX, winY, winW, winH, SWP_NOZORDER | SWP_NOACTIVATE);
        UINT actualDpi = GetDpiForWindow(hwnd_);
        if (actualDpi) dpi_ = actualDpi;
    }

    try {
        setupGraphics();
    } catch (...) {
        destroyWindowQuietly();
        throw;
    }
    setupBackdrop();

    RECT client{};
    GetClientRect(hwnd_, &client);
    width_ = float(client.right - client.left) * 96.0f / float(dpi_);
    height_ = float(client.bottom - client.top) * 96.0f / float(dpi_);

    pipe_.onMessage = [this](const json::Json& message) {
        auto* event = new UiEvent{UiEvent::Type::Message, message, false, L""};
        if (!PostMessageW(hwnd_, kMsgEvent, 0, reinterpret_cast<LPARAM>(event))) delete event;
    };
    pipe_.onConnection = [this](bool value) {
        auto* event = new UiEvent{UiEvent::Type::Connection, json::Json(), value, L""};
        if (!PostMessageW(hwnd_, kMsgEvent, 0, reinterpret_cast<LPARAM>(event))) delete event;
    };
    pipe_.onError = [this](const std::wstring& error) {
        auto* event = new UiEvent{UiEvent::Type::Error, json::Json(), false, error};
        if (!PostMessageW(hwnd_, kMsgEvent, 0, reinterpret_cast<LPARAM>(event))) delete event;
    };
    pipe_.onLog = [](const std::wstring& message) { Diagnostics::log(message); };

    loadIconAndTray();
    registerShowWait();

    layout();
    dirty_ = true;
    render();

    pipe_.start();
    if (settings_.loadError.empty()) {
        // nothing
    } else {
        showError(settings_.loadError);
    }
    SetTimer(hwnd_, kTimerId, 16, nullptr);
    lastFrameTick_ = lastMeterTick_ = nowMs();
    if (minimizedPolicy) showMinimized();
    else {
        ShowWindow(hwnd_, SW_SHOWNORMAL);
        SetForegroundWindow(hwnd_);
    }
    if (smoke_ && !smokeImage_.empty()) startSmoke();
    return true;
}

void App::destroyWindowQuietly() {
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
    hwnd_ = nullptr;
}

LRESULT CALLBACK App::wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    App* app = nullptr;
    if (message == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        app = static_cast<App*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
        if (app) app->hwnd_ = hwnd;
        return TRUE;
    }
    app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!app) return DefWindowProcW(hwnd, message, wParam, lParam);
    return app->handleMessage(message, wParam, lParam);
}

LRESULT App::handleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_NCCALCSIZE: {
            if (!wParam) {
                GetWindowRect(hwnd_, reinterpret_cast<RECT*>(lParam));
                return 0;
            }
            if (IsZoomed(hwnd_)) {
                auto* params = reinterpret_cast<NCCALCSIZE_PARAMS*>(lParam);
                const UINT dpi = dpi_ ? dpi_ : 96;
                const int frameX = GetSystemMetricsForDpi(SM_CXFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                const int frameY = GetSystemMetricsForDpi(SM_CYFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
                params->rgrc[0].left += frameX;
                params->rgrc[0].right -= frameX;
                params->rgrc[0].top += frameY;
                params->rgrc[0].bottom -= frameY;
            }
            return 0;
        }
        case WM_GETMINMAXINFO: {
            auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
            float scale = float(dpi_) / 96.0f;
            mmi->ptMinTrackSize.x = LONG(940 * scale);
            mmi->ptMinTrackSize.y = LONG(560 * scale);
            HMONITOR monitor = MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST);
            MONITORINFO mi{}; mi.cbSize = sizeof(mi);
            if (GetMonitorInfoW(monitor, &mi)) {
                mmi->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
                mmi->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
                mmi->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
                mmi->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
            }
            return 0;
        }
        case WM_NCHITTEST: {
            POINT pt{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            ScreenToClient(hwnd_, &pt);
            float x = float(pt.x) * 96.0f / float(dpi_);
            float y = float(pt.y) * 96.0f / float(dpi_);
            bool maximized = IsZoomed(hwnd_) != FALSE;
            if (!maximized) {
                float edge = 7.0f;
                bool left = x < edge, right = x > width_ - edge, top = y < edge, bottom = y > height_ - edge;
                if (top && left) return HTTOPLEFT;
                if (top && right) return HTTOPRIGHT;
                if (bottom && left) return HTBOTTOMLEFT;
                if (bottom && right) return HTBOTTOMRIGHT;
                if (left) return HTLEFT;
                if (right) return HTRIGHT;
                if (top) return HTTOP;
                if (bottom) return HTBOTTOM;
            }
            if (inside(minBtn_, x, y) || inside(maxBtn_, x, y) || inside(closeBtn_, x, y)) return HTCLIENT;
            if (y < kTitleHeight) return HTCAPTION;
            return HTCLIENT;
        }
        case WM_NCMOUSEMOVE:
        case WM_NCMOUSELEAVE:
            if (hovered_ == C_Min || hovered_ == C_Max || hovered_ == C_Close) {
                hovered_ = -1;
                dirty_ = true;
            }
            break;
        case WM_SIZE:
            if (wParam == SIZE_MINIMIZED) return 0;
            if (!graphicsReady_) return 0;
            {
                RECT client{};
                GetClientRect(hwnd_, &client);
                width_ = float(client.right - client.left) * 96.0f / float(dpi_);
                height_ = float(client.bottom - client.top) * 96.0f / float(dpi_);
                int corner = IsZoomed(hwnd_) ? 1 : 2; // DWMWCP_DONOTROUND when maximized
                DwmSetWindowAttribute(hwnd_, 33, &corner, sizeof(corner));
                resizeSwapChain();
                layout();
                dirty_ = true;
                render();
            }
            return 0;
        case WM_DPICHANGED: {
            dpi_ = HIWORD(wParam);
            auto* suggested = reinterpret_cast<RECT*>(lParam);
            SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, suggested->right - suggested->left,
                suggested->bottom - suggested->top, SWP_NOZORDER | SWP_NOACTIVATE);
            updateDwmAttributes();
            resizeSwapChain();
            RECT client{};
            GetClientRect(hwnd_, &client);
            width_ = float(client.right - client.left) * 96.0f / float(dpi_);
            height_ = float(client.bottom - client.top) * 96.0f / float(dpi_);
            layout();
            dirty_ = true;
            render();
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd_, &ps);
            if (graphicsReady_) { dirty_ = true; render(); }
            EndPaint(hwnd_, &ps);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_MOUSEMOVE: {
            float x = float(GET_X_LPARAM(lParam)) * 96.0f / float(dpi_);
            float y = float(GET_Y_LPARAM(lParam)) * 96.0f / float(dpi_);
            if (!mouseTracked_) {
                TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, hwnd_, 0};
                TrackMouseEvent(&track);
                mouseTracked_ = true;
            }
            onMouseMove(x, y);
            return 0;
        }
        case WM_MOUSELEAVE:
            mouseTracked_ = false;
            mouseX_ = mouseY_ = -1;
            hovered_ = -1;
            comboHover_ = -1;
            dirty_ = true;
            return 0;
        case WM_LBUTTONDOWN:
        case WM_LBUTTONDBLCLK: {
            SetFocus(hwnd_);
            SetCapture(hwnd_);
            float x = float(GET_X_LPARAM(lParam)) * 96.0f / float(dpi_);
            float y = float(GET_Y_LPARAM(lParam)) * 96.0f / float(dpi_);
            onMouseDown(x, y, message == WM_LBUTTONDBLCLK, false);
            return 0;
        }
        case WM_RBUTTONDOWN: {
            float x = float(GET_X_LPARAM(lParam)) * 96.0f / float(dpi_);
            float y = float(GET_Y_LPARAM(lParam)) * 96.0f / float(dpi_);
            onMouseDown(x, y, false, true);
            return 0;
        }
        case WM_LBUTTONUP: {
            if (GetCapture() == hwnd_) ReleaseCapture();
            float x = float(GET_X_LPARAM(lParam)) * 96.0f / float(dpi_);
            float y = float(GET_Y_LPARAM(lParam)) * 96.0f / float(dpi_);
            onMouseUp(x, y);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            onMouseWheel(float(GET_WHEEL_DELTA_WPARAM(wParam)) / 120.0f);
            return 0;
        }
        case WM_KEYDOWN:
            onKeyDown(wParam);
            return 0;
        case WM_CHAR:
            onChar(wchar_t(wParam));
            return 0;
        case WM_TIMER:
            if (wParam == kTimerId) tick();
            return 0;
        case WM_SETTINGCHANGE:
            if (lParam && wcsstr(reinterpret_cast<const wchar_t*>(lParam), L"ImmersiveColorSet"))
                updateThemeFromRegistry();
            return 0;
        case WM_THEMECHANGED:
            updateThemeFromRegistry();
            return 0;
        case kMsgEvent: {
            auto* event = reinterpret_cast<UiEvent*>(lParam);
            if (!event) return 0;
            if (shuttingDown_) { delete event; return 0; }
            handleUiEvent(event);
            delete event;
            return 0;
        }
        case kMsgShow:
            restoreWindow();
            return 0;
        case WM_CLOSE:
            if (shuttingDown_) return 0;
            if (smoke_) shutdownAndClose();
            else showMinimized();
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam && !shuttingDown_) shutdownAndClose();
            return 0;
        case WM_DESTROY:
            KillTimer(hwnd_, kTimerId);
            removeTrayIcon();
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    if (taskbarCreated_ && message == taskbarCreated_) {
        if (!smoke_) addTrayIcon();
        return 0;
    }
    if (message == kMsgTray) {
        UINT action = LOWORD(lParam);
        if (action == NIN_SELECT || action == NIN_KEYSELECT || action == WM_LBUTTONDBLCLK) restoreWindow();
        else if (action == WM_CONTEXTMENU || action == WM_RBUTTONUP) trayMenu();
        return 0;
    }
    return DefWindowProcW(hwnd_, message, wParam, lParam);
}

} // namespace ac3
