#include "pch.h"
#include "Snapshot.h"

using namespace Axodox::Infrastructure;
using namespace std;
using namespace winrt;
using namespace winrt::Windows::Foundation;
using namespace winrt::Windows::Graphics::Display;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Media::Imaging;

namespace
{
  const logger _logger{ "Snapshot" };
}

namespace WireBar
{
  IAsyncAction SaveSnapshotAsync(UIElement element, wstring name)
  {
    try
    {
      RenderTargetBitmap bitmap;
      co_await bitmap.RenderAsync(element);
      auto pixels = co_await bitmap.GetPixelsAsync();
      auto dpi = DisplayInformation::GetForCurrentView().LogicalDpi();

      auto folder = ApplicationData::Current().LocalFolder();
      auto file = co_await folder.CreateFileAsync(name + L".png", CreationCollisionOption::ReplaceExisting);
      auto stream = co_await file.OpenAsync(FileAccessMode::ReadWrite);

      auto encoder = co_await BitmapEncoder::CreateAsync(BitmapEncoder::PngEncoderId(), stream);
      encoder.SetPixelData(
        BitmapPixelFormat::Bgra8,
        BitmapAlphaMode::Premultiplied,
        uint32_t(bitmap.PixelWidth()),
        uint32_t(bitmap.PixelHeight()),
        dpi,
        dpi,
        array_view<const uint8_t>(pixels.data(), pixels.data() + pixels.Length()));
      co_await encoder.FlushAsync();

      _logger.log(log_severity::information, L"Saved {}.png ({}x{}).", name, bitmap.PixelWidth(), bitmap.PixelHeight());
    }
    catch (...)
    {
      _logger.log(log_severity::error, L"Saving {}.png failed: {}.", name, to_message().c_str());
    }
  }
}
