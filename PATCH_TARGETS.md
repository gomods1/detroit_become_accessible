# PATCH_TARGETS (build exe sha256 ecf52321…, image base 0x140000000; RVA = VA − 0x140000000)

Verified = observed working in the running game (date). Everything else is labelled HYPOTHESIS.

## AS3 bridge (mod/src/game/as3bridge.cpp) — verified 2026-11-24

| What | RVA | Notes |
|---|---|---|
| Scaleform global heap pointer | data 0x29e9220 | `MemoryHeap*`; vtable +0x50 = Alloc(heap, size, flags), +0x60 = Free |
| DoABC tag loader | 0xfd2710 (FUN_140fd2710) | allocs `[hdr 0x28][abc]` (size + 0x2f), size at hdr+0x18, then reads |
| … its Alloc call return address | 0xfd27d8 | hook Alloc, filter on this RA, add spare room |
| Stream::ReadToBuffer(stream, dst, size) | 0x10c8fd0 | hook, filter RA 0xfd284a; patch ABC in place, write new size to hdr+0x18 and return it |
| AS3 `ExternalInterface.call` thunk | 0xf5d0b0 (FUN_140f5d0b0) | (classObj, Value* result, int argc, Value* argv). movie = `*(*(*(*(ctx+0x28)+0x98)+0x300)+0x10)`; handler ptr at movie+0x248 is **null in this game** → mod installs its own handler object {vtable{dtor, Callback(self, movie, name, args, argc)}, refcount} |
| AS2 `ExternalInterface.call` | 0xef96d0 | not used by the game's movies |
| GFx::Value | — | 0x30 bytes: pNext, pPrev, pObjectInterface(+0x10), type(+0x18; 0x40 managed; 6 string, 8 object, 10 display object), value(+0x20), aux(+0x28) |
| AS3 ObjectInterface vtable | data 0x19ff1d8 | verified 2026-11-25 (decompiled + used in game): +0x08 ObjectAddRef(oi, Value*, pdata) **links the Value into the list at oi+0x10** (held Values must not move), +0x10 ObjectRelease(oi, Value*, pdata) unlinks, +0x18 HasMember(oi, pdata, name, isdobj), +0x20 GetMember(oi, pdata, name, Value* out, isdobj), +0x28 SetMember, +0x30 Invoke(oi, pdata, Value* result, name, const Value* args, size_t n, isdobj). Base dtor (0x10419c0) does **not** invalidate held Values → hold only briefly. Managed string: data → node {char* +0, refcount +0x18} |
| AS3 MovieRoot | MovieImpl+0x18, vtable data 0x19fc9c0 | verified 2026-12-02: slot 47 (+0x178) = CreateObject FUN_14103cfe0 (root, Value* out, const char* "package.Class", const Value* args, unsigned n) ("Exception in CreateObject"). MovieImpl+0x58 is another object (vtable 0x19fe938). ObjectInterface +0x28 SetMember used for `targetID`, `x`, `y` |
| MovieImpl vtable | data 0x1a06e78 | +0xC0 = 0x10a88b0 `float Advance(movie, float dt, int catchUp, bool capture)` — per frame per movie on the UI thread (Frida call counts + decompile, 2026-11-25). Hooked by game/uiframe.cpp |

## AS3 injections (game/as3bridge.cpp, all verified in game 2026-11-25)

| Method (trait name) | Callback | Use |
|---|---|---|
| `onFocus` (any class) | DBHA_focus(this) | focused menu component; background menus also focus while hidden → filtered by IsShown |
| `QDF_show` (screen document classes; MENU_FIRST_BOOT calls it per page) | DBHA_show(this) | screen texts, read 500 ms later |
| `onPadUp` / `onPadDown` (MenuComponentSelection) | DBHA_value(this) | value change of choice list / slider / checkbox; only when `this` is the focused component |
| `QDPopup.show` (class-filtered) | DBHA_popup(this) | popup title + message |
| `SurveyPopup.show` | DBHA_popup(this) | CyberLife survey questions 2..N (QDF_next -> displayPopup); verified 2026-11-28 |
| `MainDisplay.show(instant)` (POLICEWORKS_INTERFACE_01) | DBHA_pwpage(this, instant) | 03C case file page; instant=true during the scan-all animation (ignored); verified 2026-11-28 |
| `UpdatableListEntry.show` | DBHA_pwscan(this) | 03C "scan all files" entry (hold the shown key); verified 2026-11-28 |
| `MENU_OPTIONS_01.QDF_onShow(vars)` + member `_menu` (chained: DBHA_trace too) | DBHA_optinit | the player opens Options: mod settings page created + `addPage` + `setInitVars({})` (features/settings); verified 2026-12-02. (First built at MENU_OPTIONS_PC.QDF_OnInitialize, i.e. during level loads: moved after a hang, see STATUS session 28) |
| `MenuMainOptions.show` + `_list`, `_menuButtons`, `_onButtonValidate` | DBHA_optmain | "DETROIT ACCESS" button in the options list (once per movie); verified 2026-12-02 |
| `MenuOptionsPage.setInitVars` + `_list`, `_container` | DBHA_optpage | the page's controls (only on page id 14, called by the mod itself); verified 2026-12-02 |
| `MenuChoicesList_v2._changeChoice(index)` + `_data` | DBHA_choice | a setting's new value; `_data` also lends the mod a typed Vector.<MenuChoiceData>; verified 2026-12-02 |

Members (abc::Injection::members) are read in the injected prologue with `getlocal0; getproperty <trait QName>`, the
trait's own (protected/private) QName from the class or a superclass in the same ABC: AVM2 checks namespaces only.

Calls arrive at method entry; screens/features read one or more frames later from uiframe.

## Game UI glue (static, not hooked yet)

| What | RVA | Notes |
|---|---|---|
| AS3→C++ binding dispatcher | 0xbc9340 | switch(id): 0 SendEvent(name, data), 1 Play, 2 Pause, 3 Kill, 4 KeepAlive, 8 Translate, 9 GetVariable … (ids from 0xbc8bc0) |
| Binding table builder | 0xbc8bc0 | names `QDF_*Impl` → ids |
| Subtitle create/destroy | 0xbcc820 | calls AS3 `QDF_createText` with params character/distance/txtInput |
| C++→AS3 call (subtitle movie) | 0xbcce70 | via interface at wrapper+0xb8, vtable+0x38 = CallFunction(name, params) |
| `{*TC:` subtitle timing parser | 0xbcad20 | |
| GFx LoadProcess BeginSWFLoading | 0x1097ab0 | SWF header check |

## World / navigation (game/world.cpp, features/autowalk.cpp) — details and evidence in re/NAV_RE.md

| What | RVA | Status |
|---|---|---|
| Class table ptr | data 0x2a149c0 | verified (entity lists) |
| GS_GAME_CONFIG → player entity | data 0x2a177b0 → +0x160 inst, idx +0x760, rec inst+0x248+i*0x150 | verified 2026-11-25 (prologue, after the first cutscene; NULL before) |
| Node of entity, world matrix +0x80, pos +0xb0 | chain ent+0x5c8 → +0x30 → +0x148 → +0x30 | verified; **Z row (+0xa0) = forward**, right = (−fz, fx) (walking/strafing test) |
| Go-to: heap 0x2a14c70 alloc 0x5a45c0, req ctor 0xc64c20, getLoco 0xc60f50(ch,1,1), speed 0x75c7c0, submit 0xc616e0, status 0x75c810, error 0x75c8a0 | | verified 2026-11-25: called from uiframe (main thread); activate=1 required (+0x38 == 1); status 2 while walking, 0 at the end |

## Objectives (game/objectives.cpp) — hook installed 2026-11-28, firing NOT yet observed

| What | RVA | Notes |
|---|---|---|
| SetTaskText(task, state, const QDString* text, bool markPending, bool silent) | 0x91d120 (FUN_14091d120) | text slot task+0xf8+state*0x50; QDString = char* +0x00, int length +0x48; markPending sets task+0x2ea ("show this unlock text"), consumed by the HUD list update FUN_140b72060 (runs only while MP_TASK_LIST exists: 0 calls in 3 s with the list hidden, Frida 2026-11-28). Callers: FUN_140ab58c0, FUN_140b562c0, FUN_140b56620 (no direct callers: bound). |
| HUD task list update | 0xb72060 (FUN_140b72060) | hud+0x1e8 = task list; tasks vector list+0xe8, count list+0xf0 >> 1; per task id +0xe0, state +0xf0, flags +0x2e9/+0x2ea/+0x2eb; calls FUN_140b6e480 = QDF_setUnlockText(id, text) |

## Cinematics and videos (game/sequences.cpp) - verified 2026-11-28

| What | RVA | Notes |
|---|---|---|
| Sequence event (Twitch feed) | 0x715ce0 (FUN_140715ce0) | (twitch, uint32** movieHandle, const char* event); called by StartMovie FUN_140824530, StopMovie FUN_140825de0, action result FUN_140715bc0; Twitch gate (+0x1ec) inside. obj = (flags bit29 ? *(h+0x30) or FUN_140578f50() : FUN_140579250(h, 0, *(u32*)0x1e9d6c4, 0, 0)); movie name = **(*(obj+0x10)+0x20); sequence name = **(*(*(obj+0x1b8)+0x10)+0x20) ("Detroit_0401K_ON_THE_RUN_sMHankGoToRoom"). tools/frida/seqevents.js |
| Movie update | 0x826440 (FUN_140826440) | (movie, float dt seconds), once a frame per playing movie (caller FUN_1408284d0). movie = sequence-event handle - 0xd0. +0x294 flags (bit 0 playing, bit 4 held: advance 0), +0x1f8 speed, +0x1e4 current time ms. game/sequences.cpp SetHold / moviewatch. re/NAV_RE.md 9d. Verified 2026-12-04 |
| Bink | bink2w64.dll exports | BinkOpen(name, flags): flags 0x04000000 (from memory) -> name points at the "KB2j" header; BinkNextFrame per handle; BinkClose |
| AS3 GC collector (Scaleform RefCountCollector::Collect) | 0x1053f00 (FUN_141053f00) | (collector, int gen, char, stats*). Collector: root lists {head +0x10/+0x20/+0x30, count +0x18/+0x28/+0x38} null-terminated; circular working list around the sentinel node at +0x58 (next +0x68, prev +0x70); +0x80 insertion cursor; +0x94 flags (bit 4 collecting, bit 8 scanning: root pushes suppressed). Final kill loop at 0x1410543a0 (does not unlink: reads next, destroys) = crash site of the load crash. Node: +0 vtable (4 slots: ForEachChild(visitor), ?, Finalize?, Destroy), +8 flags (refcount = low 22 bits, colour bits 28-30, 0x01000000 in a list, 0x08000000 destroyed last, 0x80000000 buffered), +0x10 next, +0x18 prev, +0x20 collector \| generation (low 2 bits). Verified 2026-11-28 (decompiled + crash dumps). |
| AS3 GC node release (after decrement) | 0xe695f0 (FUN_140e695f0) | (node). refcount != 0, colour != 3, flags & 0x81000000 == 0, collector not scanning -> push onto root list gen (next = head, prev = 0, flags = 0xb0000000 \| low bits); refcount 0 and in a list -> mark 0x800000 (delayed); else free (FUN_140e69570). The only root push outside the collector (byte scan "0d 00 00 00 b0"). game/gcwatch.cpp watches it: during a collection (+0x94 bit 4) every push not made by the collector's own call (0x1054319, return 0x105431e) is skipped (session 10: the old linked test read freed nodes in the final loop). |

## Camera director (game/world.cpp CinematicCameraLayers, features/control.cpp) - verified 2026-12-01

| What | RVA / id | Notes |
|---|---|---|
| CAMERA_DIRECTOR class | cid 0x106c, size 0x1620, ctor FUN_1409cd6d0 | one record per level ("CameraDirector_1"); FUN_1409d1350 names its locator `CAMERA_DIRECTOR_ciGameplayTriggerEntity` (handle at +0x1590). The locator follows the **rendered** camera, cinematic shots included (06CB car exit: 15 m cut). |
| Camera layers | director +0x530, 4 x 0x78 | per layer: +0 int (-1 idle), +8 owner*, **+0x10 camera object a sequence pushed**, +0x18 floats (blend), then a 4x4 matrix. All four +0x10 null = gameplay camera system has the view. Set during 06CB intro / car wait (SALIR prompt) / car exit, 02K intro, 06CB crime-scene argument; null in free play, mind palace / Connor scan (O), pause menu. A load's first seconds can run in the gameplay camera before the intro takes the view (06CB date card, ~6.5 s). |
| Player input flag | director +0x894 (byte; same value at +0xa9c) | 1 while the player has the gameplay camera and the character; 0 through cinematics and while scripts still hold the player after the camera came back (02K: 7.5 s, Kara's line; 02C: the 3.5 s gap between the two bar-intro cinematics; 06CB car exit ~3 s). Writer not decompiled (meaning from behaviour). +0x4d0 (pointer) sets earlier (02K: 3 s after the camera, Kara still locked): not a control signal. Rejected too: CHARACTER+0x148 list (count +0x158, sequence animations on the character): empty in the 02C gap. |
| Rejected leads | | GS-like singleton FUN_140a88780 (DAT_142a19468) +0xf40 stays 0 in cinematics; PLAYER_INPUT_CONTROLLER (0x1241) records are button listeners; THIRD_PERSON_GAMEPLAY_CONTROLLER (0x10a9) has no records; GC_CAMERA_SYSTEM service (DAT_142a19488) is a registration record only. Sequence events: generic raise FUN_14057a230 / event ctor FUN_1405991f0 (rcx evt, rdx = &rec*, r8 id): movie class 0xfbf StartMovie 0x52 / StopMovie 0x53. |

## Screen selection views (game/selection.cpp) - static 2026-11-28, hook built (session 10)

| What | RVA | Notes |
|---|---|---|
| SCREEN_SELECTION_CONTROLLER class | cid 0xfe4, reg 0xb49eb0, props 0xb49590 / 0xb474b0 | config object (= controller rec+0x30): +0x30 GameplayMode, +0x4c ScreenMode, +0x80 SelectionMode (1: nearest only), **+0x84 SelectionRadius**, **+0x88 SelectionDelay**, +0x90 SelectWithScreenQuad, +0xa4/+0xa8 aperture camera/player tests, +0xac Locator_MinPlayerDist, +0x120 occlusion test. Events OnSelectable / OnNotSelectable / OnFiltered (SCRIPT_LOCATOR 0x11da arg) |
| Scanner update | 0xb425e0 (FUN_140b425e0) | (scanner): reticle input, then scan, then vtbl+0x40 |
| **Scan** (hooked) | 0xb44fc0 (FUN_140b44fc0) | (scanner). scanner +0xc8 controller rec*, +0xe4 reticle x,y (+0x1ec0 in quad mode), +0x16f0 entry* array, +0x16f8 count<<1, +0x172c x min, +0x1730 y max, +0x173c x max, +0x1740 y min, +0x1810 aspect, +0x17f0 camera pos, +0x1800 camera dir. Entry: +0 locator rec*, **+0xc distance** (FLT_MAX off screen), **+0x10/+0x14 screen x,y**, +0x20 on screen, +0x22/+0x23 flags |
| Distance | 0xb442a0 (FUN_140b442a0) | projects the locator node translation (FUN_14085c090 with scanner+0x1790), sqrt(dx^2 + (dy/aspect)^2) when inside the rect |
| 05M QR graffiti scripts | Lua extract/lua/00157_0 (zQrCode01), _2 (zQrCode02) | events OnQRDecypherStart / OnQRDecypher / OnQRDecypherFail of template 1d4b3c4e-…; FX object GO_8f16aa59c8cf0b0a (Evt_ANALYSE_RED_TO_YELLOW_01 …). tools/luadis.py lists Lua 5.1 chunks |
