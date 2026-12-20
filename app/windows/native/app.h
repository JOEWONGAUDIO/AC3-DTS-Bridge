#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <d2d1_1.h>
#include <dwrite.h>
#include <dcomp.h>
#include <wincodec.h>
#include <wrl/client.h>
#include "platform.h"
#include "i18n.h"
#include <array>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ac3 {

struct Gfx;

struct Endpoint {
    std::wstring id, name, problem;
    int channels = 0, rate = 0;
    bool loopback = false, ac3 = false, dts = false;
    std::array<int, 6> mapping{0, 1, 2, 3, 4, 5};
};

struct UiEvent {
    enum class Type { Message, Connection, Error };
    Type type;
    json::Json message;
    bool connected = false;
    std::wstring error;
};

struct Theme {
    uint32_t rootTint = 0;
    uint32_t baseBackdrop = 0;
    uint32_t card = 0;
    uint32_t cardBorder = 0;
    uint32_t field = 0;
    uint32_t fieldBorder = 0;
    uint32_t text = 0;
    uint32_t muted = 0;
    uint32_t label = 0;
    uint32_t mint = 0;
    uint32_t mintHover = 0;
    uint32_t accentBg = 0;
    uint32_t accentBorder = 0;
    uint32_t inactiveBg = 0;
    uint32_t inactiveBorder = 0;
    uint32_t statePill = 0;
    uint32_t buttonBg = 0;
    uint32_t buttonBorder = 0;
    uint32_t trackBg = 0;
    uint32_t errorBg = 0;
    uint32_t errorBorder = 0;
    uint32_t warn = 0;
    uint32_t dialogBg = 0;
    uint32_t dialogBorder = 0;
    uint32_t dim = 0;
    uint32_t scrollThumb = 0;
    uint32_t soloOffBg = 0;
    uint32_t soloOffText = 0;
    uint32_t soloOnBg = 0;
    uint32_t soloOnText = 0;
    uint32_t primaryBg = 0;
    uint32_t primaryText = 0;
    uint32_t tooltipBg = 0;
    uint32_t tooltipBorder = 0;
    uint32_t captionGlyph = 0;
};

class App {
public:
    App(HINSTANCE instance, HANDLE showEvent);
    ~App();
    bool initialize(bool smoke, bool login, const std::wstring& testPipe, const std::wstring& testSettings,
        const std::wstring& smokeImage, bool testMinimized, bool testSwitch, bool minimizedPolicy);
    void shutdownAndClose();
    void restoreWindow();
    void showMinimized();
    HWND hwnd() const { return hwnd_; }
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

private:
    // Window and graphics
    HINSTANCE instance_ = nullptr;
    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    float width_ = 1160, height_ = 650;
    HANDLE showEvent_ = nullptr;
    HANDLE showWait_ = nullptr;
    UINT taskbarCreated_ = 0;
    bool trayAdded_ = false;
    HICON trayIcon_ = nullptr;
    bool trayIconOwned_ = false;
    HICON windowIcon_ = nullptr;
    NOTIFYICONDATAW trayData_{};
    bool graphicsReady_ = false;

    Microsoft::WRL::ComPtr<ID3D11Device> d3d_;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> swap_;
    Microsoft::WRL::ComPtr<ID2D1Factory1> d2dFactory_;
    Microsoft::WRL::ComPtr<ID2D1Device> d2dDevice_;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> d2dContext_;
    Microsoft::WRL::ComPtr<ID2D1Bitmap1> targetBitmap_;
    Microsoft::WRL::ComPtr<IDCompositionDevice> compDevice_;
    Microsoft::WRL::ComPtr<IDCompositionTarget> compTarget_;
    Microsoft::WRL::ComPtr<IDCompositionVisual> compVisual_;
    Microsoft::WRL::ComPtr<IDWriteFactory> dwrite_;
    Microsoft::WRL::ComPtr<IWICImagingFactory> wic_;
    std::unique_ptr<Gfx> frameGfx_;
    std::unordered_map<unsigned long long, Microsoft::WRL::ComPtr<IDWriteTextFormat>> formats_;
    std::unordered_map<unsigned long long, float> widthCache_;
    std::wstring iconFamily_ = L"Segoe Fluent Icons";
    bool backdropActive_ = false;
    bool light_ = false;
    Theme theme_;

    // Configuration and engine state
    Settings settings_;
    PipeClient pipe_;
    bool smoke_ = false, login_ = false, testMinimized_ = false, testSwitch_ = false;
    std::wstring smokeImage_, testPipe_, testSettingsPath_;
    bool autoEncode_ = false;
    bool autoLowLatencyRetry_ = false, autoLowLatencyRetryPending_ = false;
    unsigned long long autoStartTick_ = 0, autoLowLatencyRetryAt_ = 0;
    bool connected_ = false, active_ = false, pending_ = false, transitioning_ = false;
    bool closing_ = false, shuttingDown_ = false, autoAttempted_ = false, syncing_ = false;
    int state_ = 0;
    std::wstring mode_, currentCodec_, engineInfo_, runtimeStats_, lastError_;
    unsigned long long lastStateTick_ = 0, requestedAt_ = 0;
    double latencyMs_ = -1;
    bool ac3GamingRequested_ = false, ac3GamingActive_ = false, engineSupportsAc3Game_ = false;
    bool dtsAvailable_ = false, ac3Available_ = false;
    std::vector<Endpoint> inputs_, outputs_;
    int selectedInput_ = -1, selectedOutput_ = -1;
    bool errorVisible_ = false;
    bool outputView_ = false;
    unsigned soloMask_ = 0, outputClips_ = 0;
    double target_[6] = {-60, -60, -60, -60, -60, -60};
    double shown_[6] = {-60, -60, -60, -60, -60, -60};
    double outputTarget_[6] = {-60, -60, -60, -60, -60, -60};
    double outputShown_[6] = {-60, -60, -60, -60, -60, -60};
    bool solo_[6] = {false, false, false, false, false, false};
    bool mixInitialized_ = false, mixDirty_ = false, mixSending_ = false, mixSavePending_ = false;
    unsigned long long mixChangedAt_ = 0, lastMeterTick_ = 0;
    bool stopping_ = false, stopForCodec_ = false, stopResume_ = false;
    std::wstring stopCodec_;
    unsigned long long stopDeadline_ = 0;

    // Layout rectangles in DIPs
    D2D1_RECT_F titleBar_{}, minBtn_{}, maxBtn_{}, closeBtn_{}, dragRect_{};
    D2D1_RECT_F headerIcon_{}, statePill_{}, settingsBtn_{};
    D2D1_RECT_F codecCard_{}, ac3Btn_{}, dtsBtn_{};
    D2D1_RECT_F routingCard_{}, refreshBtn_{}, inputCombo_{}, outputCombo_{}, monitorBtn_{}, vbcLink_{};
    D2D1_RECT_F meterCard_{}, meterViewBtn_{}, startBtn_{};
    D2D1_RECT_F errorBar_{}, errorClose_{};
    D2D1_RECT_F trackRect_[6]{}, clipRect_[6]{}, soloRect_[6]{};
    float scrollY_ = 0, contentHeight_ = 0, viewportHeight_ = 0;
    bool scrollbarVisible_ = false;
    D2D1_RECT_F scrollTrack_{}, scrollThumb_{};
    bool draggingScroll_ = false;
    float scrollDragOffset_ = 0;

    // Combo overlay
    int openCombo_ = -1;
    float comboAnim_ = 0;
    int comboHover_ = -1;
    float comboScroll_ = 0;
    D2D1_RECT_F comboPopup_{};
    std::vector<D2D1_RECT_F> comboItemRects_;

    // Settings dialog
    bool settingsOpen_ = false;
    float settingsAnim_ = 0, settingsScroll_ = 0, settingsMaxScroll_ = 0;
    bool setLogin_ = false, setMin_ = false, setAuto_ = false, setReconnect_ = false, setGaming_ = false;
    std::wstring pendingLanguage_ = L"system";
    std::wstring setNumText_[6];
    int setFocusNum_ = -1;
    std::wstring setNote_;
    D2D1_RECT_F dlgRect_{}, dlgBody_{}, dlgClose_{}, dlgSave_{}, dlgCancel_{};
    D2D1_RECT_F setToggleRects_[5]{};
    D2D1_RECT_F setButtonRects_[5]{};
    D2D1_RECT_F setNumberRects_[6]{};
    D2D1_RECT_F dlgScrollTrack_{}, dlgScrollThumb_{};
    bool dlgScrollVisible_ = false;
    bool draggingDlgScroll_ = false;
    struct SettingItem {
        int kind = 0; // 0 section, 1 paragraph, 2 toggle, 3 button, 4 number, 5 tools, 6 note, 7 language selector
        int index = 0;
        D2D1_RECT_F rect{};
        std::wstring text;
    };
    std::vector<SettingItem> settingsItems_;
    float settingsContentHeight_ = 0;

    // Interaction and animation
    enum Control {
        C_Min, C_Max, C_Close, C_Settings, C_VbcLink, C_Ac3, C_Dts, C_Refresh,
        C_InputCombo, C_OutputCombo, C_Monitor, C_MeterView, C_Start, C_ErrorClose,
        C_StatePill, C_MeterTitle,
        C_Clip0, C_Clip5 = C_Clip0 + 5, C_Solo0, C_Solo5 = C_Solo0 + 5, C_Fader0, C_Fader5 = C_Fader0 + 5,
        C_DlgClose, C_DlgSave, C_DlgCancel, C_DlgToggle0, C_DlgToggle4 = C_DlgToggle0 + 4,
        C_DlgButton0, C_DlgButton4 = C_DlgButton0 + 4, C_DlgNum0, C_DlgNum5 = C_DlgNum0 + 5,
        C_DlgLanguage, C_DlgScroll, C_MainScroll, C_Count
    };
    std::array<float, C_Count> hover_{}, press_{};
    float toggleAnim_[5] = {0, 0, 0, 0, 0};
    int hovered_ = -1, pressed_ = -1, draggingFader_ = -1, activeFader_ = -1;
    bool mouseTracked_ = false;
    float mouseX_ = -1, mouseY_ = -1;
    bool dirty_ = true;
    unsigned long long lastFrameTick_ = 0;
    int tooltipControl_ = -1;
    bool tooltipVisible_ = false;
    unsigned long long tooltipStart_ = 0;

    // Smoke / contract guidance
    bool smokeRunning_ = false;
    int smokeStep_ = 0;
    unsigned long long smokeStepStart_ = 0, smokeDeadline_ = 0, smokeInitialTick_ = 0;
    bool smokeStartupMinimized_ = false, smokeSwitchVerified_ = false, smokeMixerVerified_ = false;
    bool smokeAutoStarted_ = false;
    std::wstring smokeDesired_, smokeOriginal_;

    // Core lifecycle
    void setupGraphics();
    void createTargetBitmap();
    void setupBackdrop();
    void resizeSwapChain();
    void applyTheme();
    void updateThemeFromRegistry();
    void updateDwmAttributes();
    void loadIconAndTray();
    bool addTrayIcon();
    void removeTrayIcon();
    void destroyWindowQuietly();
    void trayMenu();
    void handleUiEvent(UiEvent* event);
    void onConnection(bool connected);
    void onMessage(const json::Json& message);
    void onError(const std::wstring& message);

    // Actions
    bool canUseCodec(const std::wstring& codec) const;
    bool canStart() const;
    void startSession(bool monitor);
    void selectCodec(const std::wstring& codec);
    void toggleStart();
    void toggleMonitor();
    void command(const std::wstring& name, const json::Json* payload = nullptr);
    void sendMixer();
    void finishStop(bool ok, const std::wstring& error);
    void showError(const std::wstring& message);
    void saveSettings();
    void onGainChanged(int channel);
    void onSoloChanged(int channel);
    void clearOutputClip(int channel);
    void selectInput(int index);
    void selectOutput(int index);
    void copyDiagnostics();
    void openPath(const std::wstring& path);

    // Settings dialog
    void openSettings(bool focusVbCable = false);
    void closeSettings();
    void saveSettingsDialog();
    void layoutSettings();
    std::wstring languageLabel() const;
    void openLanguageMenu();

    // Layout / rendering
    std::wstring stateText() const;
    std::wstring inputInfoText() const;
    std::wstring outputInfoText() const;
    std::wstring startLabelText() const;
    std::wstring startDetailText() const;
    std::wstring gainText(int channel) const;
    void layout();
    void layoutTitleBar();
    D2D1_RECT_F dlgContentRect() const;
    void render();
    void drawFrame(Gfx& gfx, bool offscreen);
    void drawTitleBar(Gfx& gfx);
    void drawHeader(Gfx& gfx);
    void drawCodecCard(Gfx& gfx);
    void drawRoutingCard(Gfx& gfx);
    void drawMeterCard(Gfx& gfx);
    void drawStartButton(Gfx& gfx);
    void drawErrorBar(Gfx& gfx);
    void drawComboPopup(Gfx& gfx);
    void drawSettingsOverlay(Gfx& gfx);
    void drawFaderCap(Gfx& gfx, const D2D1_RECT_F& rect, int channel, bool disabled);
    void drawButtonBase(Gfx& gfx, const D2D1_RECT_F& rect, int controlId, bool enabled, float radius);
    void drawSwitch(Gfx& gfx, const D2D1_RECT_F& rect, bool on, bool enabled, int controlId);
    bool controlEnabled(int id) const;
    void drawScrollbar(Gfx& gfx, const D2D1_RECT_F& track, float thumbY, float thumbH, uint32_t color);
    void drawTooltip(Gfx& gfx);
    void saveWindowImage(const std::wstring& path);
    void writeSmokeEvidence();

    // Text
    IDWriteTextFormat* format(float size, int weight, DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign, bool wrap, int family = 0);
    float measureWidth(const std::wstring& text, float size, int weight, int family = 0);
    float measureHeight(const std::wstring& text, float size, int weight, float width, int family = 0);
    void drawText(Gfx& gfx, const std::wstring& text, const D2D1_RECT_F& rect, float size, int weight, uint32_t color,
        DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT valign = DWRITE_PARAGRAPH_ALIGNMENT_NEAR,
        bool wrap = false, int family = 0, float opacity = 1.0f);
    void drawIcon(Gfx& gfx, const std::wstring& glyph, const D2D1_RECT_F& rect, float size, uint32_t color, float opacity = 1.0f);

    // Input handling
    int controlAt(float x, float y) const;
    void onMouseMove(float x, float y);
    void onMouseDown(float x, float y, bool doubleClick, bool rightButton);
    void onMouseUp(float x, float y);
    void onMouseWheel(float delta);
    void onKeyDown(WPARAM key);
    void onChar(wchar_t ch);
    void handleControlClick(int id);
    void updateFaderDrag(float y);
    void tick();

    // Smoke
    void startSmoke();
    void updateSmoke();
    void smokeFail(const std::wstring& message);
    bool smokeOnTick();

    // Window internals
    LRESULT handleMessage(UINT message, WPARAM wParam, LPARAM lParam);
    void registerShowWait();
};

void CALLBACK showWaitCallback(PVOID context, BOOLEAN timedOut);

} // namespace ac3
