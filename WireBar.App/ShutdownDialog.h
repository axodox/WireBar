#pragma once
#include "ShutdownDialog.g.h"

namespace winrt::WireBar::implementation
{
  //Asked each time the automatic shutdown is turned on: Turn on works only once its box is ticked, and Keep it off is
  //the default, so Enter and Esc both leave it off.
  struct ShutdownDialog : ShutdownDialogT<ShutdownDialog>
  {
    ShutdownDialog() = default;

    void OnOpened(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogOpenedEventArgs const& e);
    void OnUnderstandClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct ShutdownDialog : ShutdownDialogT<ShutdownDialog, implementation::ShutdownDialog>
  {
  };
}
