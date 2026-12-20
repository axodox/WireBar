#pragma once
#include "TermsDialog.g.h"

namespace winrt::WireBar::implementation
{
  //The terms, as a dialog: until they are accepted, the window and the settings widget show it and it cannot be
  //dismissed, and WireBar does not read the device nor act on anything. Once accepted, they can be read again from the
  //settings. Where the text scrolls, it must be scrolled to its end once before the box can be ticked.
  struct TermsDialog : TermsDialogT<TermsDialog>
  {
    TermsDialog() = default;

    //To be accepted, with Accept and Quit WireBar; or read again once they were, with Close
    void Prepare(bool isAccepted, bool isLinked);

    //Without the tray app they cannot be accepted
    void SetLinked(bool isLinked);

    bool IsAccepting() const;

    //Closes it also before they are accepted, e.g. once the tray app says they were
    void Dismiss();

    void OnOpened(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogOpenedEventArgs const& e);
    void OnClosing(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogClosingEventArgs const& e);
    void OnAcceptCheckClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnAcceptClicked(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogButtonClickEventArgs const& e);
    void OnQuitClicked(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogButtonClickEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "TermsDialog" };

    bool _isAccepted = false;
    bool _isLinked = false;
    bool _isAccepting = false; //sent, until the tray app's answer
    bool _isRead = false; //scrolled to the end once, or nothing to scroll
    bool _canClose = false;

    Windows::UI::Xaml::Controls::ScrollViewer::ViewChanged_revoker _viewChangedRevoker;
    Windows::UI::Xaml::FrameworkElement::SizeChanged_revoker _sizeChangedRevoker;

    void CheckRead();
    void UpdateButtons();
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct TermsDialog : TermsDialogT<TermsDialog, implementation::TermsDialog>
  {
  };
}
