#pragma once
#include "Ipc/PipeServer.h"

namespace WireBar
{
  //The notification area icon and its hidden window, which owns the pipe server and (for now) a stand-in data source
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
    static constexpr UINT_PTR _readingTimer = 1;
    static constexpr UINT_PTR _snapshotTimer = 2;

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
    UINT _taskbarCreatedMessage = 0;
    std::unique_ptr<Ipc::PipeServer> _server;
    Axodox::Infrastructure::event_subscription _clientConnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;
    uint32_t _sequence = 0;

    static LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    LRESULT HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

    void AddIcon();
    void RemoveIcon();
    void UpdateTip(std::wstring_view text);
    void ShowMenu();

    void OpenSettings();
    void RequestSnapshots();
    void SendReading();
    void OnMessageReceived(Ipc::PipeChannel* sender, std::span<const uint8_t> message);
  };
}
