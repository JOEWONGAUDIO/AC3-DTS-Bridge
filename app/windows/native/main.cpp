#include "app.h"
#include <objbase.h>
#include <shellapi.h>
#include <string>

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);

    bool login = false, smoke = false, testMinimized = false, testSwitch = false;
    std::wstring smokeImage, testPipe, testSettings;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            std::wstring arg = argv[i];
            if (arg == L"--login") login = true;
            else if (arg == L"--smoke-test" && i + 1 < argc) { smoke = true; smokeImage = argv[++i]; }
            else if (arg == L"--test-minimized") testMinimized = true;
            else if (arg == L"--test-switch") testSwitch = true;
            else if (arg == L"--test-pipe" && i + 1 < argc) testPipe = argv[++i];
            else if (arg == L"--test-settings" && i + 1 < argc) testSettings = argv[++i];
        }
        LocalFree(argv);
    }

    int exitCode = 0;
    HANDLE mutex = nullptr;
    HANDLE showEvent = nullptr;
    try {
        std::wstring key = ac3::PipeClient::userKey();
        std::wstring mutexName = L"Local\\AC3DTSBridge.GUI." + key;
        mutex = CreateMutexW(nullptr, TRUE, mutexName.c_str());
        if (mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
            if (!login) {
                std::wstring showName = L"Local\\AC3DTSBridge.Show." + key;
                HANDLE existing = OpenEventW(EVENT_MODIFY_STATE, FALSE, showName.c_str());
                if (existing) { SetEvent(existing); CloseHandle(existing); }
            }
            CloseHandle(mutex);
            CoUninitialize();
            return 0;
        }
        std::wstring showName = L"Local\\AC3DTSBridge.Show." + key;
        showEvent = CreateEventW(nullptr, FALSE, FALSE, showName.c_str());

        ac3::Settings publicSettings = ac3::Settings::load();
        ac3::i18n::setLanguage(publicSettings.language);
        ac3::StartupPolicy publicPolicy = ac3::StartupPolicy::resolve(publicSettings, login, smoke);
        bool startMinimized = publicPolicy.minimized || (smoke && testMinimized);

        {
            ac3::App app(instance, showEvent);
            try {
                app.initialize(smoke, login, testPipe, testSettings, smokeImage, testMinimized, testSwitch, startMinimized);
            } catch (const ac3::AppError& error) {
                MessageBoxW(nullptr, error.message().c_str(), L"AC3-DTS Bridge", MB_ICONERROR | MB_OK);
                if (mutex) CloseHandle(mutex);
                if (showEvent) CloseHandle(showEvent);
                CoUninitialize();
                return 1;
            }
            MSG message{};
            while (GetMessageW(&message, nullptr, 0, 0) > 0) {
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            exitCode = int(message.wParam);
        }
    } catch (const ac3::AppError& error) {
        MessageBoxW(nullptr, error.message().c_str(), L"AC3-DTS Bridge", MB_ICONERROR | MB_OK);
        exitCode = 1;
    } catch (const std::exception& error) {
        std::wstring text = ac3::json::utf8ToWide(error.what());
        MessageBoxW(nullptr, text.c_str(), L"AC3-DTS Bridge", MB_ICONERROR | MB_OK);
        exitCode = 1;
    }
    if (showEvent) CloseHandle(showEvent);
    if (mutex) CloseHandle(mutex);
    CoUninitialize();
    return exitCode;
}
