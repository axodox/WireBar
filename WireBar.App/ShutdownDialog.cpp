#include "pch.h"
#include "ShutdownDialog.h"
#if __has_include("ShutdownDialog.g.cpp")
#include "ShutdownDialog.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

namespace winrt::WireBar::implementation
{
  void ShutdownDialog::OnOpened(ContentDialog const& /*sender*/, ContentDialogOpenedEventArgs const& /*e*/)
  {
    //Asked afresh each time
    UnderstandCheckBox().IsChecked(false);
    IsPrimaryButtonEnabled(false);
  }

  void ShutdownDialog::OnUnderstandClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    auto isChecked = UnderstandCheckBox().IsChecked();
    IsPrimaryButtonEnabled(isChecked && isChecked.Value());
  }
}
