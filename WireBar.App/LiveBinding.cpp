#include "pch.h"
#include "LiveBinding.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::UI::Core;
using namespace WireBar::Ipc;

namespace WireBar
{
  LiveBinding::LiveBinding(CoreDispatcher dispatcher, RefreshHandler refresh, SnapshotHandler snapshot) :
    _liveLink(dependencies.resolve<LiveLink>()),
    _dispatcher(move(dispatcher)),
    _refresh(move(refresh)),
    _snapshot(move(snapshot))
  {
    _stateChangedSubscription = _liveLink->StateChanged([this](LiveLink*) { PostRefresh(); });
    _readingReceivedSubscription = _liveLink->ReadingReceived([this](LiveLink*) { PostRefresh(); });
    _snapshotRequestedSubscription = _liveLink->SnapshotRequested([this](LiveLink*) {
      _dispatcher.RunAsync(CoreDispatcherPriority::Normal, [snapshot = _snapshot] { snapshot(); });
    });

    _refresh(_liveLink->State());
  }

  void LiveBinding::PostRefresh()
  {
    //The handlers capture copies, as the binding may be gone by the time they run
    _dispatcher.RunAsync(CoreDispatcherPriority::Normal, [refresh = _refresh, liveLink = _liveLink] {
      refresh(liveLink->State());
    });
  }
}
