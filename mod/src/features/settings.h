#pragma once

// The mod's settings (template rule 18): a "Detroit Access" page in the game's own Options menu, made of the game's
// own controls, so it looks, sounds and navigates like the other options pages. The values are stored in
// dbh_access\settings.txt (key=value; storage only, players never edit it) and apply at once.
//
// How the page is built (extract/as3/MENU_OPTIONS_PC, read 2026-12-02; all calls in the options movie's own AS3 calls,
// movie affinity): three injected calls (game/as3bridge) hand the mod the protected objects it needs:
//   MENU_OPTIONS_01.QDF_onShow(vars) + its _menu (the player opens Options; never during a level load): a
//     MenuOptionsPage (id kPageId) is created, added to the page manager (MenuManager.addPage), and given
//     setInitVars({}), whose injected call hands over the page's _list and _container: one MenuChoicesList_v2 per
//     setting and a description text;
//   MenuMainOptions.show + its _list, _menuButtons, _onButtonValidate (inside QDF_onShow): a MenuButton_v2 for the
//     page joins the main list, wired like the game's own buttons (VALIDATE -> CHANGE_PAGE).
// Each is done once per options movie (pause menus build their own).
// A change is caught at MenuChoicesList_v2._changeChoice(index) (keys, wheel, clicks). The controls are added with
// ListMenuComponents.addComponent (not addComponentWithEvent): no engine event, no "apply changes?" popup.
// Page id 14: ScreenButton2D's per-page button bar has entries 0..13 (13 is the video page's apply bar); 14 reads
// undefined -> CONF_BACKONLY, the Difficulty page's bar.
namespace dbha::settings {

void Init();  // loads settings.txt, applies the values, registers the AS3 handlers; before hooks::EnableAll

}  // namespace dbha::settings
