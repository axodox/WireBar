#pragma once
#include "IntroDialog.g.h"

namespace winrt::WireBar::implementation
{
  //A short, paged intro: where the widget is, the tray icon, the actions to turn on and where to report problems.
  //Shown once right after the terms are accepted, and again from the settings.
  struct IntroDialog : IntroDialogT<IntroDialog>
  {
    IntroDialog() = default;

    void OnOpened(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogOpenedEventArgs const& e);
    void OnBackClicked(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogButtonClickEventArgs const& e);
    void OnNextClicked(Windows::UI::Xaml::Controls::ContentDialog const& sender, Windows::UI::Xaml::Controls::ContentDialogButtonClickEventArgs const& e);
    void OnCloseClicked(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::RoutedEventArgs const& e);
    void OnPageChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::Controls::SelectionChangedEventArgs const& e);
    void OnPipChanged(Microsoft::UI::Xaml::Controls::PipsPager const& sender, Microsoft::UI::Xaml::Controls::PipsPagerSelectedIndexChangedEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "IntroDialog" };

    int32_t PageCount();
    void ShowPage(int32_t index);
    void UpdatePage();
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct IntroDialog : IntroDialogT<IntroDialog, implementation::IntroDialog>
  {
  };
}
