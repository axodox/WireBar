#include "pch.h"
#include "IntroDialog.h"
#if __has_include("IntroDialog.g.cpp")
#include "IntroDialog.g.cpp"
#endif

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
namespace muxc = winrt::Microsoft::UI::Xaml::Controls;

namespace winrt::WireBar::implementation
{
  void IntroDialog::OnOpened(ContentDialog const& /*sender*/, ContentDialogOpenedEventArgs const& /*e*/)
  {
    //Always from the first page
    if (Pages().SelectedIndex() != 0) Pages().SelectedIndex(0);
    UpdatePage();
  }

  void IntroDialog::OnBackClicked(ContentDialog const& /*sender*/, ContentDialogButtonClickEventArgs const& e)
  {
    e.Cancel(true);
    ShowPage(Pages().SelectedIndex() - 1);
  }

  void IntroDialog::OnNextClicked(ContentDialog const& /*sender*/, ContentDialogButtonClickEventArgs const& e)
  {
    //On the last page it is Done, which closes it
    auto index = Pages().SelectedIndex();
    if (index + 1 >= PageCount())
    {
      _logger.log(log_severity::information, "The intro was read to its end.");
      return;
    }

    e.Cancel(true);
    ShowPage(index + 1);
  }

  void IntroDialog::OnCloseClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    _logger.log(log_severity::information, "The intro was closed on page {}.", Pages().SelectedIndex() + 1);
    Hide();
  }

  void IntroDialog::OnPageChanged(IInspectable const& /*sender*/, SelectionChangedEventArgs const& /*e*/)
  {
    UpdatePage();
  }

  void IntroDialog::OnPipChanged(muxc::PipsPager const& sender, muxc::PipsPagerSelectedIndexChangedEventArgs const& /*e*/)
  {
    ShowPage(sender.SelectedPageIndex());
  }

  int32_t IntroDialog::PageCount()
  {
    return int32_t(Pages().Items().Size());
  }

  void IntroDialog::ShowPage(int32_t index)
  {
    if (index < 0 || index >= PageCount() || index == Pages().SelectedIndex()) return;
    Pages().SelectedIndex(index);
  }

  void IntroDialog::UpdatePage()
  {
    //The FlipView selects its first page while the XAML loads, before the PipsPager after it exists
    if (!Pips() || !PageTitle()) return;

    auto index = Pages().SelectedIndex();
    if (index < 0) return;

    auto page = Pages().Items().GetAt(uint32_t(index)).as<FrameworkElement>();
    PageTitle().Text(unbox_value_or<hstring>(page.Tag(), L""));
    if (Pips().SelectedPageIndex() != index) Pips().SelectedPageIndex(index);

    auto isLast = index + 1 >= PageCount();
    IsPrimaryButtonEnabled(index > 0);
    SecondaryButtonText(isLast ? L"Done" : L"Next");
  }
}
