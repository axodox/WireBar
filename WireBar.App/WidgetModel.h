#pragma once
#include "LiveLink.h"

//What the widget shows for the live state, in both its views: the full one while Game Bar is open, and the compact
//strip when it is pinned over a game
namespace WireBar
{
  using Alerts::AlertLevel;

  //One of the three values: total power, the highest wire current, the highest temperature
  struct MetricModel
  {
    std::wstring Label;       //"CURRENT · I5"
    std::wstring Value;       //"8.3"
    std::wstring CompactValue; //"8.3", with fewer decimals where the strip has no room
    std::wstring Unit;        //"A"
    std::wstring Limit;       //"limit 10.5 A", or empty without limits
    float Ratio = 0.f;        //of the limit, 0..1
    AlertLevel Level = AlertLevel::Normal;
  };

  enum class BannerIcon : uint8_t
  {
    ProtectionOff,
    Warning,
    Alarm,
    Protected
  };

  //Takes the footer's place in the full view, and shows under the strip when pinned
  struct BannerModel
  {
    AlertLevel Level = AlertLevel::Warning;
    BannerIcon Icon = BannerIcon::Warning;
    std::wstring Title;
    std::vector<std::wstring> Lines;
  };

  struct WidgetModel
  {
    //The terms are not accepted yet: nothing is read, the full view asks to show them, and pinned it shows nothing
    bool NeedsTerms = false;

    bool HasMetrics = false;
    std::array<MetricModel, 3> Metrics;
    std::wstring Footer;       //"Connected · WireView Pro II"
    std::wstring FooterDetail; //"12.08 V · 48.0 A"
    std::optional<BannerModel> Banner;

    //Pinned: in ambient mode the strip shows only with a banner, which may be the protected splash screen
    bool IsPinnedShown = true;
    std::optional<BannerModel> PinnedBanner;

    //The alert's buttons, in the full view
    bool CanCloseNow = false;
    bool CanMute = false;
    bool CanDismiss = false;
  };

  WidgetModel BuildWidgetModel(const LiveState& state);
}
