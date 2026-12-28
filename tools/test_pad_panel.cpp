// c++ -std=c++17 -Iinclude -Isrc tools/test_pad_panel.cpp -o /tmp/test_pad_panel
#include "pad_panel.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace padpanel;
  Hud::State st;
  assert(!stickNavigation(st));
  assert(!st.virtualTheme());
  st.virtualSurface = true;
  assert(st.virtualTheme());
  st.virtualSurface = false;
  st.padLauncher.visible = st.padLauncher.vmGuide = true;
  assert(st.virtualTheme());
  st.padLauncher.visible = st.padLauncher.vmGuide = false;
  assert(!st.virtualTheme());
  st.controllerMenu = true;
  assert(stickNavigation(st));
  st.padPointer = true;
  assert(!stickNavigation(st));
  st.padPointer = false;
  st.panelKeyboard = true;
  assert(!stickNavigation(st));
  st.panelKeyboard = false;
  st.gamepadTesting = true;
  assert(!stickNavigation(st));
  st.controllerMenu = st.gamepadTesting = false;
  st.pestana = 5;
  st.pageFrom = -1;
  assert(back(st) == Back::Playback);
  for (int origin : {0, 1, 2, 3}) {
    st.pageFrom = origin;
    assert(back(st) == Back::Page);
    st.desplegado = 0;
    assert(back(st) == Back::Menu);
    st.desplegado = -1;
  }
  st.chipMenu = 1;
  assert(back(st) == Back::Menu);
  st.picker.on = true;
  assert(back(st) == Back::Picker);
  assert(!allows(st, Hud::HitPanelItem, 0));
  assert(!allows(st, Hud::HitPickerMain, 0));
  assert(!canActivate(st, Hud::HitPickerSkip, 0));
  st.picker.skip = "Later";
  assert(canActivate(st, Hud::HitPickerSkip, 0));
  st.picker.main = "Install";
  assert(allows(st, Hud::HitPickerMain, 0));
  st.picker.rows.resize(2);
  st.picker.rows[1].active = true;
  for (int row : {-1, 0, 2}) assert(!allows(st, Hud::HitPickerRow, row));
  assert(allows(st, Hud::HitPickerRow, 1));
  st.makoOffer.on = true;
  assert(back(st) == Back::Mako);
  assert(!allows(st, Hud::HitPickerMain, 0));
  assert(!allows(st, Hud::HitPanelPestana, 0));
  assert(allows(st, Hud::HitMakoInstall, 0));
  st.makoOffer.phase = Hud::State::MakoOffer::Downloading;
  assert(!allows(st, Hud::HitMakoInstall, 0));
  assert(allows(st, Hud::HitMakoSkip, 0));
  st.makoOffer.phase = Hud::State::MakoOffer::Installed;
  assert(!canActivate(st, Hud::HitMakoSkip, 0));
  assert(canActivate(st, Hud::HitMakoInstall, 0));
  assert(back(st) == Back::Mako);
  st.picker.on = st.makoOffer.on = false;
  st.chipMenu = -1;
  st.pestana = 3;
  assert(back(st) == Back::Normal);
  assert(allows(st, Hud::HitPanelPestana, 3));
  st.panel = st.marco = st.pad = true;
  assert(footerHeight(st, 1280, 720, true) > 0);
  assert(footerHeight(st, 1920, 1080, false) == 0);
  assert(footerHeight(st, 900, 620, true) == 0);
  st.padGuideCollapsed = true;
  assert(footerHeight(st, 1280, 720, true) == 0);
  st.padGuideCollapsed = st.pad = false;
  assert(footerHeight(st, 1280, 720, true) == 0);
  // The same sheet has a different parent when opened in the regular desktop.
  Hud::State sheet;
  sheet.pestana = 1;
  assert(launcherBack(sheet, true, 1, "", false, false));
  sheet.pestana = 6;
  assert(launcherBack(sheet, true, 6, "", false, false));
  assert(!launcherBack(sheet, false, 6, "", false, false));
  assert(!launcherBack(sheet, true, 3, "", false, false));
  sheet.pestana = 3;
  sheet.settingsSection = "interface";
  assert(launcherBack(sheet, true, 3, "interface", false, false));
  assert(!launcherBack(sheet, true, 3, "", false, false));
  sheet.reportPage = true;
  assert(!launcherBack(sheet, true, 3, "interface", false, false));
  sheet.reportPage = false;
  sheet.pestana = 5;
  sheet.pageFrom = 1;
  assert(launcherBack(sheet, true, -1, "", true, false));
  sheet.neuralPassEditor = true;
  assert(!launcherBack(sheet, true, -1, "", true, false));
  sheet.neuralPassEditor = false;
  sheet.backTo = "Games";
  assert(!launcherBack(sheet, true, -1, "", true, false));
  std::puts("PASS controller menus, modal isolation, hidden controls, effects return paths");
}
