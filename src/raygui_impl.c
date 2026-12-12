// raygui implementation and its "cyber" theme in their own translation unit,
// compiled without warnings (third party code)
#define RAYGUI_IMPLEMENTATION
#include "../ext/raygui-4.0/src/raygui.h"
#include "../ext/raygui-4.0/styles/cyber/style_cyber.h"

void
LoadGuiTheme (void)
{
  GuiLoadStyleCyber ();
  // A little more room around the text than the theme's defaults
  GuiSetStyle (DEFAULT, TEXT_LINE_SPACING, 18);
  GuiSetStyle (DROPDOWNBOX, DROPDOWN_ITEMS_SPACING, 2);
}
