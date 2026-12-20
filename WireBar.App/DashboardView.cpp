#include "pch.h"
#include "DashboardView.h"
#if __has_include("DashboardView.g.cpp")
#include "DashboardView.g.cpp"
#endif
#include "GridLayout.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace std::chrono;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::UI;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;
using namespace winrt::Windows::UI::Xaml::Media;
using namespace winrt::Windows::UI::Xaml::Shapes;
using namespace ::WireBar;

namespace
{
  constexpr Color MakeColor(uint32_t rgb, uint8_t alpha = 0xFF)
  {
    return Color{ alpha, uint8_t(rgb >> 16), uint8_t(rgb >> 8), uint8_t(rgb) };
  }

  //Values are white below their warning, yellow above it, and red above the limit; labels stay grey
  constexpr Color NormalColor = MakeColor(0xF2F2F2);
  constexpr Color WarningColor = MakeColor(0xFFD400);
  constexpr Color AlarmColor = MakeColor(0xFF8A80);
  constexpr Color LabelColor = MakeColor(0xA3A3A3);
  constexpr Color FaintColor = MakeColor(0x8B8B8B);
  constexpr Color TrackColor = MakeColor(0x3A3A3E);
  constexpr Color TickColor = MakeColor(0x6A6A70);
  constexpr Color GridColor = MakeColor(0x3D3D42);
  constexpr Color ProtectedColor = MakeColor(0x4CC2FF);

  //Segoe Fluent Icons, or Segoe MDL2 Assets on Windows 10
  constexpr wstring_view CheckMarkGlyph = L"\uE73E";
  constexpr wstring_view CancelGlyph = L"\uE711";
  constexpr wstring_view ShieldGlyph = L"\uEA18";
  constexpr wstring_view WarningGlyph = L"\uE7BA";

  constexpr double RowHeight = 26;
  constexpr double GraphLabelHeight = 15;

  Color GetLevelColor(AlertLevel level)
  {
    switch (level)
    {
    case AlertLevel::Warning:
      return WarningColor;
    case AlertLevel::Alarm:
      return AlarmColor;
    default:
      return NormalColor;
    }
  }

  SolidColorBrush MakeBrush(Color color)
  {
    return SolidColorBrush(color);
  }

  TextBlock MakeText(Color color, double fontSize = 13, HorizontalAlignment alignment = HorizontalAlignment::Left)
  {
    TextBlock result;
    result.Foreground(MakeBrush(color));
    result.FontSize(fontSize);
    result.HorizontalAlignment(alignment);
    result.VerticalAlignment(VerticalAlignment::Center);
    result.TextTrimming(TextTrimming::CharacterEllipsis);
    return result;
  }

  Grid MakeRow(initializer_list<double> widths, double spacing)
  {
    Grid result;
    result.Height(RowHeight);
    result.ColumnSpacing(spacing);
    for (auto width : widths)
    {
      ColumnDefinition column;
      column.Width(width > 0 ? GridLengthHelper::FromPixels(width) : GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
      result.ColumnDefinitions().Append(column);
    }
    return result;
  }

  void Place(Grid const& grid, FrameworkElement const& element, int32_t column)
  {
    Grid::SetColumn(element, column);
    grid.Children().Append(element);
  }

  //A label and its value, as in the summary cards and under the temperatures
  TextBlock AddValueRow(StackPanel const& panel, wstring_view label)
  {
    auto row = MakeRow({ 0, -1 }, 12);
    row.ColumnDefinitions().GetAt(1).Width(GridLengthHelper::Auto());
    auto name = MakeText(LabelColor);
    name.Text(label);
    Place(row, name, 0);

    auto value = MakeText(NormalColor);
    Place(row, value, 1);

    panel.Children().Append(row);
    return value;
  }

  void SetStar(ColumnDefinition const& column, double value)
  {
    column.Width(GridLengthHelper::FromValueAndType(value, GridUnitType::Star));
  }
}

namespace winrt::WireBar::implementation
{
  void DashboardView::InitializeComponent()
  {
    DashboardViewT::InitializeComponent();
    CreateRows();
  }

  void DashboardView::CreateRows()
  {
    auto makeBar = [] {
      LevelBar bar;
      bar.Root = Grid();
      bar.Root.Height(8);
      bar.Root.VerticalAlignment(VerticalAlignment::Center);

      Border track;
      track.Height(4);
      track.CornerRadius(CornerRadiusHelper::FromUniformRadius(2));
      track.Background(MakeBrush(TrackColor));
      bar.Root.Children().Append(track);

      //Star columns split the bar at the value, and at the warning
      Grid fill;
      bar.Filled = ColumnDefinition();
      bar.Empty = ColumnDefinition();
      fill.ColumnDefinitions().Append(bar.Filled);
      fill.ColumnDefinitions().Append(bar.Empty);
      bar.Fill = Border();
      bar.Fill.Height(4);
      bar.Fill.CornerRadius(CornerRadiusHelper::FromUniformRadius(2));
      fill.Children().Append(bar.Fill);
      bar.Root.Children().Append(fill);

      Grid tick;
      bar.BeforeTick = ColumnDefinition();
      bar.AfterTick = ColumnDefinition();
      tick.ColumnDefinitions().Append(bar.BeforeTick);
      tick.ColumnDefinitions().Append(bar.AfterTick);
      bar.Tick = Border();
      bar.Tick.Width(1);
      bar.Tick.HorizontalAlignment(HorizontalAlignment::Left);
      bar.Tick.Background(MakeBrush(TickColor));
      Grid::SetColumn(bar.Tick, 1);
      tick.Children().Append(bar.Tick);
      bar.Root.Children().Append(tick);
      return bar;
    };

    //Wires
    auto wiresPanel = WiresPanel();
    for (size_t pin = 0; pin < _wires.size(); pin++)
    {
      auto& wire = _wires[pin];
      auto row = MakeRow({ 52, 60, 52, 0 }, 12);

      auto name = MakeText(LabelColor);
      name.Text(std::format(L"Wire {}", pin + 1));
      Place(row, name, 0);

      wire.Voltage = MakeText(LabelColor, 13, HorizontalAlignment::Right);
      Place(row, wire.Voltage, 1);

      wire.Current = MakeText(NormalColor, 13, HorizontalAlignment::Right);
      Place(row, wire.Current, 2);

      wire.Bar = makeBar();
      Place(row, wire.Bar.Root, 3);
      wiresPanel.Children().Append(row);
    }

    Grid imbalance;
    imbalance.Margin(ThicknessHelper::FromLengths(0, 4, 0, 0));
    _spreadText = MakeText(LabelColor, 12);
    imbalance.Children().Append(_spreadText);
    _imbalanceLimitText = MakeText(FaintColor, 12, HorizontalAlignment::Right);
    imbalance.Children().Append(_imbalanceLimitText);
    wiresPanel.Children().Append(imbalance);

    //Totals
    _powerBar = makeBar();
    PowerBarHost().Child(_powerBar.Root);
    _currentBar = makeBar();
    CurrentBarHost().Child(_currentBar.Root);

    //Temperatures
    auto temperaturesPanel = TemperaturesPanel();
    for (auto& temperature : _temperatures)
    {
      auto row = MakeRow({ 96, 64, 0 }, 10);

      temperature.Name = MakeText(LabelColor);
      Place(row, temperature.Name, 0);

      temperature.Value = MakeText(NormalColor, 13, HorizontalAlignment::Right);
      Place(row, temperature.Value, 1);

      temperature.Bar = makeBar();
      Place(row, temperature.Bar.Root, 2);

      temperature.NotFitted = MakeText(FaintColor, 12);
      temperature.NotFitted.Text(L"not fitted");
      Place(row, temperature.NotFitted, 2);
      temperaturesPanel.Children().Append(row);
    }

    Border separator;
    separator.Height(1);
    separator.Margin(ThicknessHelper::FromLengths(0, 6, 0, 6));
    separator.Background(MakeBrush(MakeColor(0x38383C)));
    temperaturesPanel.Children().Append(separator);

    _fanText = AddValueRow(temperaturesPanel, L"Fan");
    _supplyText = AddValueRow(temperaturesPanel, L"Device supply · Vdd");
    _loggedFaultsText = AddValueRow(temperaturesPanel, L"Logged faults");

    //Summary
    constexpr array<wstring_view, 4> quantities{ L"Power", L"Total current", L"Wire current", L"Temperature" };
    for (size_t index = 0; index < quantities.size(); index++)
    {
      _warningTexts[index] = AddValueRow(WarningsPanel(), quantities[index]);
      _limitTexts[index] = AddValueRow(LimitsPanel(), quantities[index]);
    }

    for (auto& action : _actions)
    {
      auto row = MakeRow({ 14, 0, -1 }, 10);
      row.ColumnDefinitions().GetAt(2).Width(GridLengthHelper::Auto());

      action.Icon = FontIcon();
      action.Icon.FontFamily(Media::FontFamily(L"Segoe Fluent Icons,Segoe MDL2 Assets"));
      action.Icon.FontSize(12);
      action.Icon.VerticalAlignment(VerticalAlignment::Center);
      Place(row, action.Icon, 0);

      action.Name = MakeText(LabelColor);
      Place(row, action.Name, 1);

      action.Detail = MakeText(NormalColor);
      Place(row, action.Detail, 2);
      ActionsPanel().Children().Append(row);
    }
  }

  void DashboardView::Refresh(LiveState const& state)
  {
    _model = BuildDashboardModel(state);
    RecordPower(state);
    ShowModel();
    DrawGraph();
  }

  void DashboardView::ShowColumns(bool isSingleColumn)
  {
    ArrangeColumns(ReadoutGrid(), isSingleColumn);
    ArrangeColumns(SummaryGrid(), isSingleColumn);

    auto device = DeviceText();
    Grid::SetRow(device, isSingleColumn ? 1 : 0);
    Grid::SetColumn(device, isSingleColumn ? 1 : 2);
    Grid::SetColumnSpan(device, isSingleColumn ? 2 : 1);
  }

  void DashboardView::OnGraphSizeChanged(IInspectable const& /*sender*/, SizeChangedEventArgs const& /*e*/)
  {
    DrawGraph();
  }

  void DashboardView::ShowModel()
  {
    auto& model = _model;

    auto showText = [](TextBlock const& text, wstring_view value) {
      if (wstring_view(text.Text()) != value) text.Text(value);
    };

    //A value in its level's colour, bold once it is above its warning
    auto showValue = [&](TextBlock const& text, GaugeModel const& gauge) {
      showText(text, gauge.Value);
      text.Foreground(MakeBrush(GetLevelColor(gauge.Level)));
      text.FontWeight(gauge.Level == AlertLevel::Normal ? Text::FontWeights::Normal() : Text::FontWeights::SemiBold());
    };

    auto showBar = [](LevelBar const& bar, GaugeModel const& gauge) {
      SetStar(bar.Filled, gauge.Ratio);
      SetStar(bar.Empty, 1.0 - gauge.Ratio);
      bar.Fill.Background(MakeBrush(GetLevelColor(gauge.Level)));
      bar.Fill.Visibility(gauge.Ratio > 0.f ? Visibility::Visible : Visibility::Collapsed);

      auto hasTick = gauge.WarningRatio > 0.f;
      SetStar(bar.BeforeTick, gauge.WarningRatio);
      SetStar(bar.AfterTick, 1.0 - gauge.WarningRatio);
      bar.Tick.Visibility(hasTick ? Visibility::Visible : Visibility::Collapsed);
    };

    //Status
    showText(StatusText(), model.Status);
    StatusText().Foreground(MakeBrush(model.IsProtected ? LabelColor : GetLevelColor(model.StatusLevel)));
    StatusIcon().Glyph(model.IsProtected ? ShieldGlyph : WarningGlyph);
    StatusIcon().Foreground(MakeBrush(model.IsProtected ? ProtectedColor : GetLevelColor(model.StatusLevel)));
    showText(DeviceText(), model.Device);

    //Wires
    showText(WireLimitText(), model.WireLimit);
    for (size_t pin = 0; pin < _wires.size(); pin++)
    {
      auto& row = _wires[pin];
      auto& wire = model.Wires[pin];
      showText(row.Voltage, wire.Voltage);
      showValue(row.Current, wire.Current);
      showBar(row.Bar, wire.Current);
    }

    showText(_spreadText, model.Spread);
    _spreadText.Foreground(MakeBrush(model.ImbalanceLevel == AlertLevel::Normal ? LabelColor : GetLevelColor(model.ImbalanceLevel)));
    showText(_imbalanceLimitText, model.ImbalanceLimit);

    //Totals
    auto showTotal = [&](TotalModel const& total, Documents::Run const& value, Documents::Run const& unit, TextBlock const& limit, LevelBar const& bar) {
      value.Text(total.Value);
      value.Foreground(MakeBrush(GetLevelColor(total.Gauge.Level)));
      unit.Text(L"\u2009" + total.Unit);
      showText(limit, total.Limit);
      showBar(bar, total.Gauge);
    };
    showTotal(model.Power, PowerValueRun(), PowerUnitRun(), PowerLimitText(), _powerBar);
    showTotal(model.Current, CurrentValueRun(), CurrentUnitRun(), CurrentLimitText(), _currentBar);

    //Temperatures
    showText(TemperatureLimitText(), model.TemperatureLimit);
    for (size_t index = 0; index < _temperatures.size(); index++)
    {
      auto& row = _temperatures[index];
      auto& temperature = model.Temperatures[index];

      showText(row.Name, temperature.Name);
      row.Name.Foreground(MakeBrush(temperature.IsFitted ? LabelColor : FaintColor));
      showValue(row.Value, temperature.Gauge);
      if (!temperature.IsFitted) row.Value.Foreground(MakeBrush(FaintColor));
      showBar(row.Bar, temperature.Gauge);
      row.Bar.Root.Visibility(temperature.IsFitted ? Visibility::Visible : Visibility::Collapsed);
      row.NotFitted.Visibility(temperature.IsFitted ? Visibility::Collapsed : Visibility::Visible);
    }

    showText(_fanText, model.Fan);
    showText(_supplyText, model.Supply);
    showText(_loggedFaultsText, model.LoggedFaults);

    //Summary
    for (size_t index = 0; index < _warningTexts.size(); index++)
    {
      showText(_warningTexts[index], model.Warnings[index]);
      showText(_limitTexts[index], model.Limits[index]);
    }

    for (size_t index = 0; index < _actions.size(); index++)
    {
      auto& row = _actions[index];
      auto& action = model.Actions[index];
      row.Icon.Glyph(action.IsOn ? CheckMarkGlyph : CancelGlyph);
      row.Icon.Foreground(MakeBrush(action.IsOn ? NormalColor : FaintColor));
      showText(row.Name, action.Name);
      row.Name.Foreground(MakeBrush(action.IsOn ? LabelColor : FaintColor));
      showText(row.Detail, action.Detail);
    }
  }

  void DashboardView::RecordPower(LiveState const& state)
  {
    auto now = steady_clock::now();

    //Without readings the line breaks off, rather than joining across the gap
    if (!_model.PowerReading)
    {
      _powerHistory.clear();
      _lastSequence.reset();
      return;
    }

    //Each reading once: the page is also refreshed for other changes
    auto sequence = state.Reading->Sequence;
    if (sequence != _lastSequence)
    {
      _lastSequence = sequence;
      _powerHistory.push_back({ now, *_model.PowerReading });
    }

    //One sample before the graph's start is kept, so the line reaches its left edge
    while (_powerHistory.size() > 1 && now - _powerHistory[1].Time > _graphSpan) _powerHistory.pop_front();
  }

  void DashboardView::DrawGraph()
  {
    auto canvas = GraphCanvas();
    auto labels = GraphLabels();
    canvas.Children().Clear();
    labels.Children().Clear();

    auto width = canvas.ActualWidth();
    auto height = canvas.ActualHeight();
    auto labelWidth = labels.ActualWidth();
    if (width <= 0 || height <= 0) return;

    //Only the samples older than the graph are cut off, not the labels above its top line
    RectangleGeometry clip;
    clip.Rect(Rect(0, -GraphLabelHeight, float(width), float(height + 2 * GraphLabelHeight)));
    canvas.Clip(clip);

    //From 0 W to the limit, or to the highest power if above it, in steps that keep the grid readable
    auto& model = _model;
    auto top = max({ model.PowerLimit, model.PowerWarning, 100.f });
    for (auto& sample : _powerHistory) top = max(top, sample.Power);
    auto step = top <= 800.f ? 100.f : top <= 1600.f ? 200.f : 500.f;
    auto scaleMax = ceil(top / step) * step;
    auto toY = [&](float power) { return height * (1.0 - power / scaleMax); };

    auto addLine = [&](float power, Color color, bool isDashed) {
      Line line;
      line.X1(0);
      line.X2(width);
      line.Y1(toY(power));
      line.Y2(toY(power));
      line.Stroke(MakeBrush(color));
      line.StrokeThickness(1);
      if (isDashed)
      {
        DoubleCollection dashes;
        dashes.Append(4);
        dashes.Append(3);
        line.StrokeDashArray(dashes);
      }
      canvas.Children().Append(line);
    };

    //A label beside a line: above it, below it, or centred on it, kept inside the graph
    auto addLabel = [&](Canvas const& target, wstring_view text, float power, Color color, int placement, double left, double boxWidth) {
      auto block = MakeText(color, 11);
      block.Text(hstring(text));
      block.LineHeight(GraphLabelHeight);
      block.LineStackingStrategy(LineStackingStrategy::BlockLineHeight);
      if (boxWidth > 0)
      {
        block.Width(boxWidth);
        block.TextAlignment(TextAlignment::Right);
      }

      //Names on the graph keep the grid lines from striking through them, while the power still shows under them
      Border box;
      box.Child(block);
      if (target == canvas)
      {
        box.Background(MakeBrush(MakeColor(0x2A2A2E, 0xC0)));
        box.Padding(ThicknessHelper::FromLengths(2, 0, 3, 0));
      }

      auto y = toY(power);
      auto labelTop = placement < 0 ? y - GraphLabelHeight : placement > 0 ? y : y - GraphLabelHeight / 2;
      Canvas::SetTop(box, clamp(labelTop, -GraphLabelHeight / 2, height - GraphLabelHeight / 2));
      Canvas::SetLeft(box, left);
      target.Children().Append(box);
    };

    //Grid lines, valued as often as there is room for; a value next to the warning's or the limit's gives way to it
    auto labelStep = step;
    while (labelStep < scaleMax && height * labelStep / scaleMax < GraphLabelHeight * 1.6) labelStep += step;

    auto isNear = [&](float power, float other) { return other > 0.f && abs(toY(power) - toY(other)) < GraphLabelHeight; };
    for (auto power = 0.f; power <= scaleMax + 0.5f; power += step)
    {
      addLine(power, GridColor, false);

      auto isLabeled = fmod(power + 0.5f, labelStep) < 1.f;
      if (isLabeled && !isNear(power, model.PowerLimit) && !isNear(power, model.PowerWarning))
      {
        addLabel(labels, std::format(L"{:.0f} W", power), power, FaintColor, 0, 0, labelWidth);
      }
    }

    //The warning and the limit, named on the left and valued on the right: the limit's above its line, the warning's
    //below, so the two never overlap
    if (model.PowerWarning > 0.f)
    {
      addLine(model.PowerWarning, MakeColor(0xFFD400, 0xB3), true);
      addLabel(canvas, L"warning", model.PowerWarning, WarningColor, 1, 0, 0);
      addLabel(labels, std::format(L"{:.0f} W", model.PowerWarning), model.PowerWarning, WarningColor, 1, 0, labelWidth);
    }

    if (model.PowerLimit > 0.f)
    {
      addLine(model.PowerLimit, MakeColor(0xFF8A80, 0xCC), true);
      addLabel(canvas, L"limit", model.PowerLimit, AlarmColor, -1, 0, 0);
      addLabel(labels, std::format(L"{:.0f} W", model.PowerLimit), model.PowerLimit, AlarmColor, -1, 0, labelWidth);
    }

    //The power, its time from the right edge
    if (_powerHistory.empty()) return;

    auto now = steady_clock::now();
    auto span = duration_cast<duration<double>>(_graphSpan).count();
    Polyline trace;
    for (auto& sample : _powerHistory)
    {
      auto age = duration_cast<duration<double>>(now - sample.Time).count();
      trace.Points().Append(Point(float(width * (1.0 - age / span)), float(toY(sample.Power))));
    }
    trace.Stroke(MakeBrush(NormalColor));
    trace.StrokeThickness(1.75);
    trace.StrokeLineJoin(PenLineJoin::Round);
    canvas.Children().Append(trace);
  }
}
