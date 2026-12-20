#pragma once

namespace WireBar
{
  //Puts a grid's children side by side in equal columns, or stacks them in one column, for a narrow window
  void ArrangeColumns(winrt::Windows::UI::Xaml::Controls::Grid const& grid, bool isSingleColumn);
}
