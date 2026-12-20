#include "pch.h"
#include "GridLayout.h"

using namespace winrt;
using namespace winrt::Windows::UI::Xaml;
using namespace winrt::Windows::UI::Xaml::Controls;

namespace WireBar
{
  void ArrangeColumns(Grid const& grid, bool isSingleColumn)
  {
    grid.ColumnDefinitions().Clear();
    grid.RowDefinitions().Clear();

    auto count = grid.Children().Size();
    for (uint32_t index = 0; index < count; index++)
    {
      if (isSingleColumn)
      {
        RowDefinition row;
        row.Height(GridLengthHelper::Auto());
        grid.RowDefinitions().Append(row);
      }
      else
      {
        ColumnDefinition column;
        column.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        grid.ColumnDefinitions().Append(column);
      }

      auto child = grid.Children().GetAt(index).as<FrameworkElement>();
      Grid::SetColumn(child, isSingleColumn ? 0 : index);
      Grid::SetRow(child, isSingleColumn ? index : 0);
    }
  }
}
