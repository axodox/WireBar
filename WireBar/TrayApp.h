#pragma once
#include "Device/DeviceMonitor.h"
#include "Ipc/PipeServer.h"
#include "Settings/SettingsStore.h"

namespace WireBar
{
  //The notification area icon and its hidden window, which owns the device monitor and the pipe server, and passes the
  //device's state and readings on to the widget and the settings
  class TrayApp
  {
  public:
    static constexpr wchar_t WindowClassName[] = L"WireBar.Tray";

    //Posted to the running instance by a second one, to open the settings
    static constexpr UINT OpenSettingsMessage = WM_APP + 2;

    //Posted by a second instance started with /snapshot: the widget and settings save PNGs of themselves (debugging)
    static constexpr UINT SnapshotMessage = WM_APP + 3;

    explicit TrayApp(bool isUserLaunch);
    ~TrayApp();

    TrayApp(const TrayApp&) = delete;
    TrayApp& operator=(const TrayApp&) = delete;

    int Run();

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "TrayApp" };
    static constexpr UINT _iconMessage = WM_APP + 1;
    static constexpr UINT _deviceStateMessage = WM_APP + 4;
    static constexpr UINT _readingMessage = WM_APP + 5;
    static constexpr UINT _settingsMessage = WM_APP + 6;
    static constexpr UINT_PTR _snapshotTimer = 1;

    //Leaves time to open Game Bar, which hides the tray while it is open
    static constexpr UINT _snapshotDelay = 10000;

    enum class MenuCommand : UINT
    {
      None,
      Settings,
      Snapshot,
      DelayedSnapshot,
      Exit
    };

    HWND _window = nullptr;
    Settings::SettingsStore _settingsStore;
    UINT _taskbarCreatedMessage = 0;
    std::unique_ptr<Device::DeviceMonitor> _monitor;
    std::unique_ptr<Ipc::PipeServer> _server;
    Axodox::Infrastructure::event_subscription _stateChangedSubscription;
    Axodox::Infrastructure::event_subscription _readingReceivedSubscription;
    Axodox::Infrastructure::event_subscription _clientConnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;
    std::atomic<uint32_t> _sequence = 0;
    std::chrono::steady_clock::time_point _lastReadingBroadcast;

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

    void AddIcon();
    void RemoveIcon();
    void UpdateTip(std::wstring_view text);
    void ShowMenu();

    void OpenSettings();
    void RequestSnapshots();
    void OnDeviceStateChanged();
    void OnReadingReceived();
    void UpdateTip();
    void OnSettingsChanged();
    void ApplySettings(const Settings::UserSettings& settings);
    void OnMessageReceived(Ipc::PipeChannel* sender, std::span<const uint8_t> message);
  };
}
