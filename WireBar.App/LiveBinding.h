#pragma once
#include "LiveLink.h"

namespace WireBar
{
  //Keeps a page in sync with the LiveLink: calls back on the page's UI thread on every change
  class LiveBinding
  {
  public:
    using RefreshHandler = std::function<void(LiveState const& state)>;

    LiveBinding(winrt::Windows::UI::Core::CoreDispatcher dispatcher, RefreshHandler refresh);

    LiveBinding(const LiveBinding&) = delete;
    LiveBinding& operator=(const LiveBinding&) = delete;

  private:
    std::shared_ptr<LiveLink> _liveLink;
    winrt::Windows::UI::Core::CoreDispatcher _dispatcher;
    RefreshHandler _refresh;
    Axodox::Infrastructure::event_subscription _stateChangedSubscription;
    Axodox::Infrastructure::event_subscription _readingReceivedSubscription;

    void PostRefresh();
  };
}
