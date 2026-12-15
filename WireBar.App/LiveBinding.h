#pragma once
#include "LiveLink.h"

namespace WireBar
{
  //Keeps a page in sync with the LiveLink: calls back on the page's UI thread on every change
  class LiveBinding
  {
  public:
    using RefreshHandler = std::function<void(bool isConnected, std::optional<Ipc::ReadingMessage> const& reading)>;
    using SnapshotHandler = std::function<void()>;

    LiveBinding(winrt::Windows::UI::Core::CoreDispatcher dispatcher, RefreshHandler refresh, SnapshotHandler snapshot);

    LiveBinding(const LiveBinding&) = delete;
    LiveBinding& operator=(const LiveBinding&) = delete;

  private:
    std::shared_ptr<LiveLink> _liveLink;
    winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
    RefreshHandler _refresh;
    SnapshotHandler _snapshot;
    Axodox::Infrastructure::event_subscription _connectionChangedSubscription;
    Axodox::Infrastructure::event_subscription _readingReceivedSubscription;
    Axodox::Infrastructure::event_subscription _snapshotRequestedSubscription;

    void PostRefresh();
  };
}
