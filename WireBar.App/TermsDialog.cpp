#include "pch.h"
#include "TermsDialog.h"
#if __has_include("TermsDialog.g.cpp")
#include "TermsDialog.g.cpp"
#endif
#include "LiveLink.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace ::WireBar;
using namespace ::WireBar::Ipc;

namespace winrt::WireBar::implementation
{
  void TermsDialog::Prepare(bool isAccepted, bool isLinked)
  {
    _isAccepted = isAccepted;
    _isLinked = isLinked;
    _isAccepting = false;
    _canClose = isAccepted;

    //Read again, it is only closed; to be accepted, only Accept or Quit WireBar close it
    PrimaryButtonText(isAccepted ? L"" : L"Accept");
    SecondaryButtonText(isAccepted ? L"" : L"Quit WireBar");
    CloseButtonText(isAccepted ? L"Close" : L"");
    DefaultButton(isAccepted ? ContentDialogButton::Close : ContentDialogButton::Primary);

    AcceptPanel().Visibility(isAccepted ? Visibility::Collapsed : Visibility::Visible);
    AcceptedText().Visibility(isAccepted ? Visibility::Visible : Visibility::Collapsed);
    UpdateButtons();
  }

  void TermsDialog::SetLinked(bool isLinked)
  {
    if (isLinked == _isLinked) return;

    _isLinked = isLinked;
    if (!isLinked) _isAccepting = false;
    UpdateButtons();
  }

  bool TermsDialog::IsAccepting() const
  {
    return _isAccepting;
  }

  void TermsDialog::Dismiss()
  {
    _canClose = true;
    Hide();
  }

  void TermsDialog::OnOpened(ContentDialog const& /*sender*/, ContentDialogOpenedEventArgs const& /*e*/)
  {
    //The terms count as read once their scroll viewer reached its end, or when they fit whole
    TermsScroller().ChangeView(nullptr, 0.0, nullptr, true);
    _viewChangedRevoker = TermsScroller().ViewChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->CheckRead();
    });
    _sizeChangedRevoker = TermsScroller().SizeChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&) {
      if (auto self = weak.get()) self->CheckRead();
    });

    CheckRead();
  }

  void TermsDialog::OnClosing(ContentDialog const& /*sender*/, ContentDialogClosingEventArgs const& e)
  {
    //Before they are accepted, Escape does not close it: only Quit WireBar, or the tray app's answer to Accept
    if (!_canClose && e.Result() != ContentDialogResult::Secondary) e.Cancel(true);
  }

  void TermsDialog::OnAcceptCheckClicked(IInspectable const& /*sender*/, RoutedEventArgs const& /*e*/)
  {
    UpdateButtons();
  }

  void TermsDialog::OnAcceptClicked(ContentDialog const& /*sender*/, ContentDialogButtonClickEventArgs const& e)
  {
    //Kept open until the tray app has saved it and sent the settings back, which dismisses it
    e.Cancel(true);

    auto isChecked = AcceptCheckBox().IsChecked();
    if (!isChecked || !isChecked.Value() || _isAccepted || _isAccepting || !_isLinked) return;

    _logger.log(log_severity::information, "Terms accepted.");
    _isAccepting = true;
    UpdateButtons();
    dependencies.resolve<LiveLink>()->SendTermsCommand(TermsCommand::Accept);
  }

  void TermsDialog::OnQuitClicked(ContentDialog const& /*sender*/, ContentDialogButtonClickEventArgs const& /*e*/)
  {
    _logger.log(log_severity::information, "Quitting from the terms.");
    dependencies.resolve<LiveLink>()->SendTermsCommand(TermsCommand::Quit);
  }

  void TermsDialog::CheckRead()
  {
    auto scroller = TermsScroller();
    if (_isRead || scroller.ActualHeight() <= 0.0) return;

    //At its end, within a pixel, or with nothing to scroll at all; once is enough
    if (scroller.VerticalOffset() + 1.0 >= scroller.ScrollableHeight())
    {
      _isRead = true;
      _logger.log(log_severity::information, "The terms were {}.", scroller.ScrollableHeight() > 0.0 ? "scrolled to the end" : "shown whole");
      UpdateButtons();
    }
  }

  void TermsDialog::UpdateButtons()
  {
    AcceptCheckBox().IsEnabled(_isRead && !_isAccepting);
    ScrollHintText().Visibility(_isRead ? Visibility::Collapsed : Visibility::Visible);

    auto isChecked = AcceptCheckBox().IsChecked();
    IsPrimaryButtonEnabled(isChecked && isChecked.Value() && _isRead && _isLinked && !_isAccepting);
  }
}
