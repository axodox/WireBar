#pragma once
#include "DashboardView.g.h"
#include "DashboardModel.h"

namespace winrt::WireBar::implementation
{
  //The dashboard: the WireView's readings, coloured by their warning and limit, the power over the last minute, and
  //a summary of the settings. Shown in the window opened from the desktop, beside the settings.
  struct DashboardView : DashboardViewT<DashboardView>
  {
    DashboardView() = default;

    void InitializeComponent();

    void Refresh(::WireBar::LiveState const& state);

    //Side by side, or stacked in a narrow window
    void ShowColumns(bool isSingleColumn);

    void OnGraphSizeChanged(Windows::Foundation::IInspectable const& sender, Windows::UI::Xaml::SizeChangedEventArgs const& e);

  private:
    inline static const Axodox::Infrastructure::logger _logger{ "DashboardView" };

    //How much of the power the graph shows
    static constexpr std::chrono::seconds _graphSpan{ 60 };

    //A bar up to the limit, with a tick at the warning
    struct LevelBar
    {
      Windows::UI::Xaml::Controls::Grid Root{ nullptr };
      Windows::UI::Xaml::Controls::ColumnDefinition Filled{ nullptr };
      Windows::UI::Xaml::Controls::ColumnDefinition Empty{ nullptr };
      Windows::UI::Xaml::Controls::ColumnDefinition BeforeTick{ nullptr };
      Windows::UI::Xaml::Controls::ColumnDefinition AfterTick{ nullptr };
      Windows::UI::Xaml::Controls::Border Fill{ nullptr };
      Windows::UI::Xaml::Controls::Border Tick{ nullptr };
    };

    struct WireRow
    {
      Windows::UI::Xaml::Controls::TextBlock Voltage{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Current{ nullptr };
      LevelBar Bar;
    };

    struct TemperatureRow
    {
      Windows::UI::Xaml::Controls::TextBlock Name{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Value{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock NotFitted{ nullptr };
      LevelBar Bar;
    };

    struct ActionRow
    {
      Windows::UI::Xaml::Controls::FontIcon Icon{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Name{ nullptr };
      Windows::UI::Xaml::Controls::TextBlock Detail{ nullptr };
    };

    struct PowerSample
    {
      std::chrono::steady_clock::time_point Time;
      float Power;
    };

    std::array<WireRow, ::WireBar::Device::PinCount> _wires;
    Windows::UI::Xaml::Controls::TextBlock _spreadText{ nullptr };
    Windows::UI::Xaml::Controls::TextBlock _imbalanceLimitText{ nullptr };
    LevelBar _powerBar;
    LevelBar _currentBar;
    std::array<TemperatureRow, ::WireBar::Device::TemperatureSensorCount> _temperatures;
    Windows::UI::Xaml::Controls::TextBlock _fanText{ nullptr };
    Windows::UI::Xaml::Controls::TextBlock _supplyText{ nullptr };
    Windows::UI::Xaml::Controls::TextBlock _loggedFaultsText{ nullptr };
    std::array<Windows::UI::Xaml::Controls::TextBlock, 4> _warningTexts;
    std::array<ActionRow, 4> _actions;
    std::array<Windows::UI::Xaml::Controls::TextBlock, 4> _limitTexts;

    ::WireBar::DashboardModel _model;
    std::deque<PowerSample> _powerHistory;
    std::optional<uint32_t> _lastSequence;

    void CreateRows();
    void ShowModel();
    void RecordPower(::WireBar::LiveState const& state);
    void DrawGraph();
  };
}

namespace winrt::WireBar::factory_implementation
{
  struct DashboardView : DashboardViewT<DashboardView, implementation::DashboardView>
  {
  };
}
