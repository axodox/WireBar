#pragma once
#include "pch.h"

namespace WireBar
{
  //Renders an element to LocalState\<name>.png, which works where screen capture does not, e.g. inside Game Bar.
  //Call on the element's UI thread.
  winrt::Windows::Foundation::IAsyncAction SaveSnapshotAsync(winrt::Windows::UI::Xaml::UIElement element, std::wstring name);
}
