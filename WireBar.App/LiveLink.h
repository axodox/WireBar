#pragma once
#include "Ipc/Messages.h"
#include "Ipc/PipeClient.h"

namespace WireBar
{
  //What the app knows: whether it is linked to the tray app, the device's state, the last reading, and the settings
  struct LiveState
  {
    bool IsLinked = false;
    Device::DeviceState Device;
    std::optional<Ipc::ReadingMessage> Reading;
    Alerts::AlertState Alert;
    bool IsProtectedNoticeShown = false; //the splash screen when a game starts, in ambient mode

    //The defaults until the tray app sends them; the revision counts the times it did
    Settings::UserSettings Settings;
    uint32_t SettingsRevision = 0;
  };

  //The app's connection to the tray app, shared by every widget and window of the process
  class LiveLink
  {
    Axodox::Infrastructure::event_owner _events;

  public:
    LiveLink();

    //Connects, telling the tray app what this process is (e.g. GameBar or Window); later calls are ignored
    void Start(std::string_view role);

    LiveState State() const;

    //Sent to the tray app, which saves them and sends them back to every client; false if not linked
    bool ChangeSettings(const Settings::UserSettings& settings);

    //Has the tray app read the device's limits again
    void RequestLimits();

    //For the widget's buttons
    void SendAlertCommand(Alerts::AlertCommand command);

    //To show the terms, or for the terms' buttons
    void SendTermsCommand(Ipc::TermsCommand command);

    //All raised on the pipe's threads; StateChanged for the link and the device, ReadingReceived for each reading
    Axodox::Infrastructure::event_publisher<LiveLink*> StateChanged;
    Axodox::Infrastructure::event_publisher<LiveLink*> ReadingReceived;

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "LiveLink" };

    std::string _role;
    mutable std::mutex _mutex;
    LiveState _state;
    std::unique_ptr<Ipc::PipeClient> _client;
    Axodox::Infrastructure::event_subscription _connectedSubscription;
    Axodox::Infrastructure::event_subscription _disconnectedSubscription;
    Axodox::Infrastructure::event_subscription _messageReceivedSubscription;

    Ipc::PipeClient* Client() const;
    void OnConnected(Ipc::PipeClient* sender);
    void OnDisconnected(Ipc::PipeClient* sender);
    void OnMessageReceived(Ipc::PipeClient* sender, std::span<const uint8_t> message);
  };
}
