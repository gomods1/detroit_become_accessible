# NAV_RE — player pose, entity enumeration, go-to / pathfinding (exe sha256 ecf52321…, base 0x140000000)

Session 2026-11-25. RVA = VA − 0x140000000. "Verified" = observed in the running game (read-only RPM / Frida
Interceptor.attach ≤ 5 s). Everything else is static (Ghidra decompile in `re/decomp/<va>_*.c`) and labelled
HYPOTHESIS where the meaning is inferred. Probe tool: `python tools/entprobe.py [classid…]` (read-only).

Coordinates: world space, **Y is up** (characters stand at y≈0.0 on the apartment floor), metres.

## 1. Object model (COM-like) — needed by everything below

| What | RVA / data RVA | Layout / signature | Evidence |
|---|---|---|---|
| Class table | data 0x2a149c0 (`DAT_142a149c0`) | `ClassDesc* get(cid)`: bucket = tbl + (cid/1000)*0x10 {u32 count, ClassDesc** arr @+8}; arr[cid%1000] | FUN_1405665b0 (0x5665b0); live: 0x120d → "GAME_CONFIG_SERVICE" |
| ClassDesc | — | +0x10 char* name, +0x28 parent ClassDesc*, +0x40 u32 instance size, +0x48 u32 class id, **+0x200 Record** bucket array, **+0x208 u32 bucket count** (16/32/64) | FUN_140557e60 ctor; live dump; verified walk (below) |
| Handle record ("rec") | heap | +0x00 u32 flags (bit21 = object ready, bit29 = resolved), +0x04 u32 class id, +0x08 u32 objId, **+0x10 next / +0x18 prev in class bucket chain**, **+0x20 → {char* name}** (dev name, e.g. "Connor"), +0x30 object*, +0x38 database partition ("DynamicDatabase") | FUN_140579250 (resolve), FUN_140578f50, FUN_140765810 prints `"Character %s"` from `*(*(ent+0x10)+0x20)`; verified live |
| Object → its rec | — | object+0x10 = rec* | FUN_140579250 sets `obj+0x10 = rec` |
| Resolve handle | 0x579250 | `obj* Resolve(rec*, int, float, char, void*)`; fast path: `if (rec->flags>>29 & 1) obj = rec+0x30` | decompile |
| Script-entity classes | — | SCRIPT_ENTITY_ABC 0xfda ← CHARACTER **0xfa6**, SCRIPT_OBJECT 0xfa5, SCRIPT_LOCATOR 0x11da, SCRIPT_ZONE 0xfc5 (CAMERA_ZONE 0x106b), UI_MENU_ENTITY 0x1243; ADDRESS 0xfe8 (named positions), ARRIVAL_POSE 0x119d, NAV_MESH 0x36b0, NAVIGATION_MESH 0x82b | live class-table walk (scratch allcls.py) |
| Game service lookup by name | root data 0x2b43ee0 | hash table at root+0x165b0 (count root+0x165b8), ELF-hash of name, chain node {+0x10 next, +0x18 svc}, svc+0x58 = hash, **svc+0x160 = instance** | FUN_1407a6600 (GS_GAME_CONFIG), FUN_140902c20 (GS_ACTION_3D), FUN_1403c6fc0 (AI_CORE_SERVICE); live list of 34 services (GS_ACTION_3D, GS_TRIGGER_SERVICE, AI_CORE_SERVICE …) |
| Engine singleton registry | data 0x2a14c80 (count), 0x2a14c88 (entries, stride 0x88: char name[0x80], ptr) | MEM, COM_SERVICE, DATABASE_SERVICE, ACTION3D_MANAGER … | FUN_14053c420; live list |

## 2. Player entity, position, yaw, camera

| What | RVA / data RVA | Signature / offsets | Evidence |
|---|---|---|---|
| GS_GAME_CONFIG service (cached) | data 0x2a177b0 | `svc = *(0x142a177b0)`; inst = svc+0x160 | FUN_1407a6600; live 0x80381440 / inst 0x8589e970 |
| Current player index | inst+0x760 (u32, 0–3) | per-player block inst+0x128+i*0x150 ("Player0".. names at +0x88) | FUN_1407a6740 (GetPlayerEntity impl), FUN_140863f70; live idx 0 |
| **Player entity handle** | inst+0x248+i*0x150 (rec*) → rec+0x30 = CHARACTER* | set by GAME_CONFIG_SERVICE::SetPlayerEntity = FUN_1407b4080 (writes block+0x120, sets flag 0x40 on `*(*(ent+0x5c8)+0x30)+0x188`, calls FUN_140ba3240(DAT_142a10120, …)); ClearPlayerEntity = FUN_1407b42d0 | decompile. **Live: NULL** both in the main menu and during the prologue gameplay (Connor walking) → in this chapter the scripts did not set it. Lua does call `GAME_CONFIG_SERVICE:SetPlayerEntity` (extract/lua 0030a_30 etc.). Use only as first choice, with fallback |
| Entity → scene node | 0x8b11e0 `node* GetNode(ent)` | ent+0x5c8 rec (flag bit21) → obj; obj+0x148 → +0x30 = node | decompile; Frida: 6861 calls / 2.5 s |
| Node world matrix | node+0x80..0xbf (4 rows × float4: X axis, Y axis, Z axis, **translation +0xb0/+0xb4/+0xb8**) | if `!(node+0x120 & 2)` call FUN_14022b320(node) to refresh (game does this before reading) | FUN_140a19610 telemetry `PlayerPosX>%f…` reads +0xb0..b8; FUN_140763ea0 "Current pos" |
| Yaw | from node rows | Y row = (0,1,0) for characters; HYPOTHESIS forward = Z row (+0xa0): yaw = atan2(m[+0xa0], m[+0xa8]) | live: X=(0.947,0,0.322) Z=(-0.322,0,0.947); forward sign not yet tested |
| **Verified player pose (Connor, prologue)** | entity 0xb0d885d0 (class 0xfa6, oid 0xfffffff5, name "Connor") | reading 1 (Frida, ~04:55:40): (13.298, 0.001, 4.748); reading 2 (RPM, 04:56:09): (12.344, 0.001, 7.723), repeated 1.5 s later identical (standing) | the other session was walking Connor; y stays 0.001 (floor) |
| Camera position (HYPOTHESIS) | SCRIPT_LOCATOR (0x11da) named `CAMERA_DIRECTOR_ciGameplayTriggerEntity` and `SOUND_LISTENER_ciSoundTriggerEntity` | node translation | live (same frame as reading 1): both at (12.711, 1.61, 1.354) = 1.6 m high, ≈3.4 m behind Connor → camera/listener proxy. Orientation rows not yet checked |
| Player-motion target predictor | class PREDICT_MOTION_TARGET 0x101a (reg FUN_14075e520), container 0x101b | controlled character = `*(*(this+0x40)+0x88)` in FUN_14075da10 | HYPOTHESIS: alternative way to find the player character (not read live yet) |

**Recommended player lookup:** (1) GS_GAME_CONFIG handle if non-null; else (2) CHARACTER instance whose name is a
playable dev name ("Connor", "Kara", "Markus"; verify per chapter), else (3) PREDICT_MOTION_TARGET's character
(next step to verify).

## 3. Entity enumeration (names + positions)

| What | How | Evidence |
|---|---|---|
| All instances of a class | `desc = get(cid)`; for j < desc+0x208: for rec = desc+0x200[j]; rec; rec = rec+0x10 → name = `*(char**)(rec+0x20)`, obj = rec+0x30 (only if flags bit21) | verified: prologue CHARACTER table listed HeliSniper, Hostage, Android, DeadCop01/02, HurtCop01, Sniper01–08, Swat01–13, SwatCaptain, Connor, Curtain, TVSpeakerVO, Parasol …; main menu: Chloe, Alice Doll, Connor Coin … |
| Positions | node_of(obj) → +0xb0 (section 2) | verified (Frida + RPM): Hostage (-4.795, 0.022, -25.319), Android (-5.024, 0.022, -25.271), DeadCop01 (-0.774, 0, -0.486), Swat07 (-1.3, 0, -5.364) … |
| Useful classes | CHARACTER 0xfa6 (people and many props/guns, named), SCRIPT_OBJECT 0xfa5, SCRIPT_LOCATOR 0x11da (ambience sounds `AdSound*`, many "local CATTLocator" = anim locators → filter), SCRIPT_ZONE 0xfc5, ADDRESS 0xfe8 (named points: `AdMagazine`, `AdFromChloe` …; position: addr+0x138 → +0x88 → +0x120 → +0x30 node, fallback addr+0x40 — from FUN_140763ea0) | live |
| Names are **developer names** (English, not localized: "Swat04", "DeadCop02"). For speech use the interaction prompt label (Scaleform, already hooked) or map known names → loc keys; filter `local CATTLocator`, `Gun`, `z*Wind*`, `GM *` | |
| Interactions | classes ACTION3D_CONFIG 0x122a, ACTION3D_CONTEXT 0x1228 (14 / 3 instances in menu); GS_ACTION_3D service (FUN_140902c20), ACTION3D_MANAGER (DAT_142b43fc0, ctor FUN_140870de0). Action fields: ActivationLocation +0x5d8, ActivationRadius +0x5e8, AngleStart/End +0x5ec/+0x5f0, UseGameCurrentPlayerEntity +0x5c9 (FUN_140af4a50) | static; NEXT: link an action to its label and position |

Cheap fallback used for discovery: Frida/MinHook on GetNode 0x8b11e0 collects every entity the engine touches per
frame (85 unique in 2.5 s incl. Connor, all SWAT, hostage, sounds, camera locator).

## 4. Go-to / pathfinding

Script layer (what Lua uses): COM controller classes, all `GAME_CONTROLLER` children:

| Class | cid | desc fn | reg fn | instance vtable / ctor | Properties |
|---|---|---|---|---|---|
| CONTROLLER_ENTITY_GOTO_ABC | 0xfd2 | 0x763230 | 0x762b80 | 0x1e145f0 / FUN_1407624b0 | ScriptEntity (+0x178 rec*), ArrivalPose (+0x180), RetryFrequency (+0x188), StopAtDestination, WalkAtDestination, IgnoreDestinationOrient, CheckDestinationMargin (+0x280), StandAtStart, MotionGraphResetTags, UseNavMesh, UseCityGraph; request struct embedded at **+0x190**, destination matrix at +0x1b0; flags +0x290 pathFindError, +0x291, +0x292, +0x293; events Start, OnArrival, OnPathFindError, OnDestinationInvalid, OnBlend, OnPreempted |
| CONTROLLER_ENTITY_GOTO_ADDRESS | 0xfd4 | 0x7641d0 | 0x763d30 | 0x1e13c68 / FUN_1407642e0 | Address (+0x298 rec*, class ADDRESS), DisableCollisionOnArrival |
| CONTROLLER_ENTITY_GOTO_ENTITY | 0x1211 | 0x764c00 | 0x764ab0 | 0x1e13fa8 / FUN_140764d10 | EntityDest (+0x298), Proximity (+0x2a0) |
| CONTROLLER_ENTITY_GOTO_ZONE | — | 0x765560 | — | — | zone (+0x298), target pos +0x2d4 |
| CONTROLLER_AGENT_GOTO_* (AI agents) | — | registered in FUN_1407fd9f0 | — | — | crowd/AI agents, not used for characters |

| What | RVA | Signature / behaviour | Evidence |
|---|---|---|---|
| GOTO_ABC::Start (vtable +0x2e8) | 0x7626c0 | checks ScriptEntity is CHARACTER (0xfa6 or subclass); `loco = FUN_140c60f50(ch, 1)` must have loco+0x38 == 1; copies ArrivalPose; `vtbl+0x308(this, this+0x1b0)` fills destination matrix; registers character with AI core (FUN_140bff790(aicore_inst+0x1a0, &rec)); **`FUN_140c616e0(loco, this+0x190)`** | decompile |
| GOTO_ABC::Update (vtable +0x2e0) | 0x7628b0 | `(this, float dt)`: polls loco; events 0x53 OnPathFindError (FUN_14075c8a0), 0x54 arrival (loco+0x432 == 0), 0x55, 0x56 preempted (loco+0x3d8 != this+0x190), 0x52; FUN_1405908d0(this, evt) fires script event | decompile |
| GOTO_ADDRESS dest fill (vtable +0x308) | 0x763c80 | copies ADDRESS 4×4 matrix via FUN_140745ce0 | decompile |
| Debug text (vtable +0x2b8) | 0x763ea0 / 0x765810 | "Going to (%.2f,…) - State: Walking/PathFindError", "Remaining distance" | decompile |
| **Get locomotion component** | 0xc60f50 | `CPN_LOCOMOTION* (CHARACTER* ch, bool create, bool activate)`; walks component list ch+0x1f8 (node {comp, ?, next@+0x10}, type via comp vtbl+0x60 == id("CPN_LOCOMOTION")); create = alloc 0x1310 + FUN_140c60710 | decompile |
| **GoTo request ctor** | 0xc64c20 | `Req* (Req* mem)` — mem = 0x100 bytes from the engine heap `FUN_1405a45c0(DAT_142a14c70, 0x100, 0)` (call FUN_1405a4520 first if DAT_142a14c70 is 0) | FUN_140871e60 |
| GoTo request layout | — | +0x20..+0x5f destination 4×4 matrix (**translation +0x50/+0x54/+0x58**), +0x60 string (motion-graph tags), +0xb0..+0xdb arrival-pose data, +0xdc has-arrival-pose, **+0xdd done/PAUSE** (writing 1 freezes the character mid-step with the request still at loco+0x3d8 and player input ignored; clearing it resumes the walk — verified 2026-11-25; never use it to cancel), +0xdf, +0xe1 require-valid-destination, +0xe2 (= GoToEnableRadar, HYPOTHESIS), **+0xe3 UseNavMesh** (HYPOTHESIS: from config+0x31 = "GoToUseNavMesh"), +0xe4 UseCityGraph (HYPOTHESIS), +0xe5, +0xf4 | FUN_140871e60, FUN_140c616e0, FUN_14075c810 |
| **Submit go-to** | 0xc616e0 | `void (CPN_LOCOMOTION* loco, Req* req)`; requires loco+0x38 == 1; stores req at **loco+0x3d8** (request must stay alive), copies dest to loco+0x3f0..0x42f; if req+0xe3/e4 projects dest on navmesh (FUN_140bfdee0); sets up path follower (loco+0x4c0 FUN_140c8bd30(dest), loco+0x570 FUN_140c03640(start)) | decompile; 13 callers incl. ACTION3D and PREDICT_MOTION_TARGET |
| Speed / prep | 0x75c7c0 | `(loco, float speed)` writes loco+0x3b0, flag loco+0x3d0 | decompile |
| **Stop go-to** | 0xc61e00 | `void (CPN_LOCOMOTION* loco, bool flag)`: notifies the request (vtbl +0x18), resets the path follower (loco+0x4c0), clears **loco+0x3d8**, sets loco+0x432 = 1. Called by GOTO_ABC (0x762b65) and ACTION3D (0x87263e) with flag = req+0xdf, by 0x75dc6b with 0. The mod's autowalk uses it (flag 0) on the main thread | disasm 2026-11-25 |
| Status | 0x75c810 | `int (loco)`: 0 = no/finished request (req+0xdd), 1 = path state 2 (walking), 2 = state 3 + arrival-pose done, 3 = not active / failed. State int at loco+0xf00 (direct) or loco+0xf98 (city graph) | decompile (meaning of 1/2 HYPOTHESIS) |
| Path-find error | 0x75c8a0 | `bool (loco)`: state == 4, or path not started (loco+0x431 == 0) | decompile |
| **Engine's own recipe (player walks to an interaction)** | ACTION3D_BEHAVIOR_GOTO 0x871e60 (config class ACTION3D_BEHAVIOR_GOTO_CONFIG_CI 0x125a, reg 0x87d740: GoToCharacter, GoToTargetList, GoToEnableRadar, GoToUseNavMesh, GoToNoLocomotionDistance) | `req = ctor(alloc(0x100)); req+0x20 = target matrix; req+0xe2/e3 = cfg+0x30/0x31; req+0xe5 = 0; req+0xdc = has pose; loco = FUN_140c60f50(ch,1); FUN_14075c7c0(loco, speed); FUN_140c616e0(loco, req); st = FUN_14075c810(loco)` | decompile — this is applied to the **player character** by the game when an interaction needs a walk-up, so commanding the player is plausible |
| Player motion-target go-to | 0x75da10 | same submit on `*(*(this+0x40)+0x88)` (the controlled character) with a prebuilt request at target+0x70 | decompile (PREDICT_MOTION_TARGET) |
| **Navmesh nearest-point query** | 0xbfdee0 | `bool (NavWorld* nw, float4* pos, NavPoint* out, int flags)`; nw = AI_CORE_SERVICE inst+0x1a0 (`*(FUN_1403c6fc0()+0x160)+0x1a0`); iterates navmeshes nw+0xf0 (next +0x10, mesh +0x50), FUN_140c11cb0(mesh, pos, radius, &proj, …) → polygon index (polys 0x80 bytes at mesh+0x241a0); out: +0 poly, +4 region, +0x10..+0x1c projected pos, +0x20 dist², +0x24 flag | decompile |
| Path A→B | HYPOTHESIS: path follower at loco+0x4c0 (FUN_140c8bd30) / loco+0xf30 (FUN_140c8b250); classes PATH_FINDER, NAVIGATION_MESH, PATHFINDING registered in FUN_1401a0980 | not decompiled yet |

## 5. Mod plan (in order) and open questions

1. **Read pose** each frame on the game thread: player = GS_GAME_CONFIG handle or CHARACTER named "Connor"/"Kara"/
   "Markus"; position node+0xb0; yaw from node rows (test sign: walk forward, compare Δpos with Z row).
2. **Scanner**: walk CHARACTER / SCRIPT_OBJECT / SCRIPT_LOCATOR / ADDRESS tables, filter dev-noise names, sort by
   distance. Records can be freed on scene change — re-walk every scan, never cache object pointers across loads,
   check flags bit21 and `obj+0x10 == rec`.
3. **Autowalk**: replicate the ACTION3D recipe from the game thread (per-frame hook already exists): build a
   request with a translation-only matrix (identity rotation), +0xe3 = 1 (navmesh), keep it alive until
   FUN_14075c810 returns 0/3, cancel by setting req+0xdd = 1 (HYPOTHESIS) or by a new request. Optionally snap the
   destination with FUN_140bfdee0 first. Risks: pad input may preempt the request; loco+0x38 must be 1 on the
   player (unverified); must run on the thread that updates locomotion (HYPOTHESIS: game/world thread, not the UI
   thread — check with a Frida thread-id log on FUN_140c616e0 when an interaction walk happens).
4. Unverified/next: player handle in other chapters; PREDICT_MOTION_TARGET → character; camera locator
   orientation; link ACTION3D_CONFIG instances to labels + ActivationLocation (done: section 6); locomotion thread.

## 6. Interactions (ACTION3D)

Session 2026-11-25 (2nd). Probe: `python tools/actprobe.py [--all]` (read-only; `--all` also lists the 42
"local CATTLocator" movement actions). The other session was replaying the Hostage chapter meanwhile, so objects
were re-created several times (addresses are examples only). Engine arrays here are `{T* data; u32 n<<1|flag;
u32 cap}`, so **count = u32 >> 1** (also for the manager's context list).

### 6.1 Where the interactions live

| What | RVA / offsets | Evidence | Status |
|---|---|---|---|
| ACTION3D_MANAGER | `mgr = *(0x142b43fc0)`; vtable 0x1e392e0; per-frame job FUN_1408711d0 (pointer stored by ctor 0x870de0) → FUN_14086e780(ctx, force) per context | ctor, xref | verified (live mgr, contexts) |
| Context list | mgr+0x18 (ctx* array), count mgr+0x20 >> 1 | FUN_14086f040 (serializer); live: 3–4 contexts (CATTs, sl* exploration ×2, dialog) | verified |
| Visible / interactive lists | mgr+0x28 = visible actions, mgr+0x38 = interactive actions (exclusive actions compete here by score A+0x5d8) | FUN_14086c6f0 (push/remove +0x28), FUN_14086d3a0 (+0x38) | verified (42 CATT actions in both) |
| Active visibility tags | mgr+0x48, stride 0x58: {char* name at +0, …, +0x50 u32 hash}; mgr+0x58 = tag filter on | FUN_14086ee90; live: Dialog, AlwaysVisible, Mpar, Par, Exploration | verified |
| Context (runtime, vtable 0x1e39358) | +0x88 Interactive u8, +0xc8 Active, +0xc9/+0xca flags, **+0xb0 first group** | FUN_14086f040 ("Actions/Active/Interactive"), FUN_14086e780 | verified |
| Group (vtable 0x1e39350) | +0x10 next group, +0x18 tag string obj (char* at +0x18, e.g. "Exploration"), +0x68 u32 tag hashes (n = +0x70 >> 1), **+0x78 first action** | FUN_14086f040, FUN_14086ee90 | verified |
| **Action** (vtable 0x1e393c0) | +0x10 next action in group; **+0x190 locator rec*** (SCRIPT_LOCATOR 0x11da; name = rec+0x20 → char*, e.g. `slTerraceDoor`, `slLivingMagazine`, `slA3DTV`; position = locator node +0xb0); +0x568 ctx*; **+0x570 state flags**: bit0 interactive, bit1 visible, bit6 quiet (skips debug log), bit7 hidden by user; **+0x560 activation cfg*** (null = no activation attached → cannot become interactive) | FUN_14086d730 debug print `Context>%lld|Action3D>%lld|Id>%s|LocatorName>%s|State>%s`, FUN_14086c6f0, FUN_14086d3a0; live: 15 sl* actions in the Hostage apartment with plausible positions (slTerraceDoor (−1.851, 1.266, −5.537), slA3DExamineFish (14.801, 0.02, 3.79), slA3DCaptainTalk (−5.789, 1.5, 8.8)) | verified |
| Per-frame computed fields | +0x574 computed-this-frame, +0x575 on screen, **+0x578 distance camera→anchor** (= UI `fDistance`), **+0x580/+0x584 screen pos (−1..1)**, **+0x590 anchor world pos** (locator node, or nearest entry of target list +0x5e0, or UI location +0x670), +0x5b0 locator pos, +0x5c0 unit dir camera→anchor, +0x5d8 activation score | FUN_14086b0f0 (projection FUN_14085c090, camera FUN_1408417a0 → FUN_1401e80b0, pos +0x30) | static; only valid while +0x574 = 1 |
| Visibility config (copy of ACTION3D_CONFIG 0x122a data) | A+0x1a8: +0 u32 VisibilityMode (bit0 primary, bit1 alt; ≥ 4 → 7), +4 DualModeRadiusOverride; A+0x1b8 VisibilityTag string; **primary block A+0x2e0, alt block A+0x308**: {+0 character handle (= player rec), +8 radius, +0xc gameplay-locked u8, +0xd screen-check u8, +0x10/+0x14 screen safe zone X/Y, +0x18 resolved character matrix*} | FUN_14088b200 / FUN_14088b310 / FUN_14088b3e0; live sl* actions: mode 2, alt radius 15 m (captain talk 100 m), safe zone 0.6 | values verified, semantics static |
| **Activation cfg (runtime, 0x128 bytes)** | +0x00 Exclusive, +0x01 UseGameCurrentPlayerEntity, +0x08 ActivationCharacter handle, **+0x20 ActivationRadius** (≤ 0 = off), +0x24/+0x28 AngleStart/End (rad), +0x2c NoAngleRadius, +0x30 ActivationBone (string obj), +0x80 ScreenZoneEnabled, +0x81 UseDisplayPosForScreenTests, +0x84/+0x88 zone centre X/Y, +0x8c/+0x90 zone half width/height, +0x98 TextLocContainer handle, **+0xa0 label key (char*; length u32 +0xe8)**, +0xf0 labelSide (1,2,3,4 → 1,−1,−2,2), +0x100 angle range, **+0x104 cos threshold** (−1 = off), **+0x108 reference character matrix*** (row +0x20 = forward, +0x30 = position), +0x110 InputConfig* (type u32 at +8; 5 = no prompt), +0x118 BehaviorConfig*, +0x120 resolved flag | attach FUN_14086ae10(action, srcData) (alloc 0x128, copy FUN_140889fd0), detach FUN_14086aec0; COM class ACTION3D_ACTIVATION_CONFIG 0x122b (desc 0x875820, data at obj+0x30); label read by FUN_140901e20 (prepends `$` when missing) | **verified** live: a dialog action had `GUI_ACTION_KNEELDOWN` at cfg+0xa0 (input type 9); freed heap blocks holding `GUI_ACTION_GOOUT` had 0.3/0.3 at +0x8c/+0x90 (= same layout) |
| Who attaches the activation (makes a prompt possible) | ACTION3D_CONTROLLER (class **0x1229**, size 0x250, desc 0x880b20: +0xe0 Context, +0xe8 Locator, +0xf0 ActivationConfig, +0x248 action*; Start FUN_1408800d0 → FUN_14086e5b0(ctx, locator) finds the action → FUN_140875790 → FUN_14086ae10; events OnInit/OnInteractive/OnNotInteractive/OnStarted/OnCanceled/OnDone/OnUnregistered); gameplay Mpar component FUN_140b015b0 (creates its own `local CATTLocator` action); dialog choices FUN_140b88880 | decompile; class table had **0** live 0x1229 instances in this session; Lua graphs call `GM_fA3DMpar` nodes | static; HYPOTHESIS: exploration prompts come from short-lived controllers / graph nodes |
| UI glue (GLOBAL_ACTION prompt) | UI object: +0x88 movie wrapper (+0xb8 iface, vtbl+0x38 = Invoke(name, params)), **+0x90 action***, +0x98 ready, +0xf8 initialised; init FUN_1409006b0 → FUN_140902410 (`QDF_initInteraction`; FUN_140901430 input fields from cfg+0x110, FUN_140901e20 txt + labelSide); per frame FUN_1409005e0 → FUN_140902300 `QDF_update(fDistance = A+0x578, fPosX/fPosY = clamp(A+0x580/+0x584))`; clear FUN_140902500 from state machine FUN_1408fec40 (state at +0x144) | decompile | static |

**Live observation (verified, 2026-11-25):** the 15 `sl…` exploration actions never had an activation cfg (they are
the long-lived points of interest: name + position, visible/icon only). When Connor stood 2 m from slParentsBullets, a
**separate action appeared in a new context (group tag `Mpar`, locator rec null, mode 3)** at (−3.98, 0.255, 6.786),
visible + interactive, label `GUI_ACTION_ANALYZE`, input type 9, radius 0, no angle limit, camDist 5.0, screen
(−0.57, −0.43). So the prompt that can actually be used is a short-lived Mpar action created by the gameplay Mpar
component (FUN_140b015b0) near a point of interest; match it to the nearest `sl…` action by position to name it.

**Enumerate (what actprobe.py does):** mgr → contexts (+0x18) → groups (+0xb0, next +0x10) → actions (+0x78, next
+0x10). Label = `*(char**)(cfg+0xa0)` when `cfg = *(A+0x560)` is not null (add `$` for Scaleform; look it up in the
loc table without it); otherwise the action has no activation now, so there is no label and it cannot be used. Position
= locator node translation (or A+0x590 when A+0x574 = 1). Owner = locator name (`sl…` = script locator; filter
`local CATTLocator` = engine-made movement/CATT actions). Visible = A+0x570 bit1, interactive = bit0. Re-walk every
time; objects are freed when the chapter reloads.

### 6.2 Visibility and activation rules (static: FUN_14086e780 → FUN_14086b050 / FUN_14086c8b0)

Per frame, per action:
1. **Visible** (bit1) = all group tags active in mgr+0x48, AND not hidden by user, AND visibility test
   (FUN_14088b200). For each enabled block (mode bit0 primary, bit1 alt): (a) **horizontal** (x/z, y ignored) distance
   locator↔character ≤ radius (radius − 0.1 m while not yet visible); (b) if screen check: action projected in front
   of the camera and |screenX| < safeX, |screenY| < safeY (each − 0.05 while not yet visible). The alt block also needs
   the player-control / game-camera state (FUN_140a88780()+0xf40 ≠ 0). Exploration sl* actions use alt, 15 m, 0.6 →
   **icon visible within 15 m when the object is in the middle ~60 % of the screen**.
2. **Interactive** (bit0) = visible AND context Interactive AND activation cfg attached AND FUN_14086b870:
   - character = cfg+0x108 (player); d = horizontal distance anchor (A+0x590) ↔ character;
   - radius (cfg+0x20) > 0: fail if d > radius (radius − 0.1 m while not yet interactive);
   - cos threshold (cfg+0x104) > −1 and d ≥ NoAngleRadius (cfg+0x2c): fail if dot(character forward (Z row),
     horizontal unit vector character→anchor, rotated to the centre of the angle window) < cfg+0x104, so the
     **player character must face the object** (the rotation term is HYPOTHESIS);
   - screen zone enabled (cfg+0x80) and half sizes > 0: fail if |screenX − cx| > hw or |screenY − cy| > hh
     (− 0.05 while not yet interactive), so the **camera must frame the object**;
   - score = (1 − d/radius) × zone centrality; an Exclusive action loses to a better-scoring one in mgr+0x38;
   - behaviour ready (A+0x5f8 vtbl+0x28).
3. The UI `fDistance` is the **camera** distance (A+0x578), not the player's: the 6.5 m in the test was camera→door.
   The GOOUT prompt clearing at the glass while the camera turned fits the screen tests (object left the frame
   centre) or the facing test. That it never came back, and slTerraceDoor later had cfg = 0, suggests its activation
   was detached (controller stopped or unregistered). HYPOTHESIS.
   **For the mod:** walk to the anchor until d < radius − 1 m (radius known only once cfg is attached; otherwise
   ~1 m), turn the character to yaw = atan2(dx, dz) of anchor − player, and keep the camera on it.

### 6.3 Performing an interaction (documentation only, never called)

| What | RVA | Notes | Status |
|---|---|---|---|
| Input object | A+0x5f0, made when the action turns interactive: FUN_140870320(action), then FUN_140870780 (init) | +0x08 action*, +0x10/+0x14 progress, +0x18 elapsed; vtbl+0x18 = "input satisfied" for the input type; FUN_140870a30(input) adds dt and honours InputStartDelay (inputCfg+0x18) | static |
| Behaviour object | A+0x5f8, FUN_140870070 (via FUN_14086c290); its signals bind to the action's event slots A+0xd8, A+0x108, A+0x138 | vtbl +0x08 try-start, +0x10 cancel, +0x18 finish, +0x28 ready, +0x30 running | static |
| **Fire on completed input** | in FUN_14086e780: interactive and `FUN_140870a30(A+0x5f0)` true and behaviour vtbl+0x08 accepts → `beh[0xe] = 0; FUN_14086db20(beh)` (starts the behaviour job) and `FUN_14016f260(beh+8, beh)` (raises "started" → ACTION3D_CONTROLLER OnStarted / graph) | `void FUN_14086db20(Behaviour*)`, `void FUN_14016f260(Signal*, void* sender)`; main thread inside the A3D update | HYPOTHESIS (static only) |
| Safer route | press the pad button the input type expects while bit0 is set; the game runs the above itself | input type cfg+0x110 (+8); device/prompt fields from FUN_140901430 | suggestion |


## 7. Script zones (SCRIPT_ZONE 0xfc5) — verified 2026-11-27 (01MB)

| What | Where | Evidence |
|---|---|---|
| Shape list | zone object +0x958: node {+0 rec, +0x10 next}; rec+0x30 = shape object, rec+8 = id | FUN_1408ccc90 (random point in zone, used by CONTROLLER_ENTITY_GOTO_ZONE Start 0x764fa0) |
| Shape node | shape+0x148 handle (bit 29 = resolved) -> +0x30 scene node; world matrix at node+0x80 (translation +0xb0) | FUN_1401b1a90; tools/zoneprobe.py live |
| Shape virtuals | vtbl+0x3d8 area (float), vtbl+0x3d0(shape, &pt, 1) random point inside | FUN_1408ccc90 (static) |
| GOTO_ZONE | instance vtable 0x141e13928 (+0x2e8 Start 0x764fa0, +0x2e0 Update 0x765370); 20 random points projected on the navmesh (FUN_140bfdee0), keeps one | decompile |

Zone extents (box sizes) are not read yet: shape node scale reads 1.0, so sizes live in the shape object.
Zones are the level scripts' triggers (zStudioPlaceCarl: the wheelchair entering it starts the studio scene).

## 8. Go-to failure modes (2026-11-27)

- Target off the floor (bed, table top): FUN_140bfdee0 snaps it onto an isolated navmesh island; the path fails
  (status 3, FUN_14075c8a0 true within ~170 ms). Lowering the target 1.3 m makes it snap to the floor beside it.
- Closed door between the player and the target: same symptom; a go-to to a point on the player's side works.

## 9. Timed actions: difficulty factors and the choice countdown (2026-12-02, session 26)

- GAME_CONFIG inst (svc+0x160) holds the difficulty block at +0x128 (same layout as the save state loaded by
  FUN_1407b36a0): +0x760 CurrentPlayer, +0x764 DifficultyVarId (hash), ActionSettings at +0x768: PAR timer factor 0..2
  (+0x768/+0x76c/+0x770), Dialog timer factor 0..2 (+0x774..+0x77c), MashFrequencyFactor 0..2 (+0x780..+0x788),
  VisibilityHelpDistance 0..2 (+0x78c..+0x794); ScriptTimerFactor 0..2 (+0x7a8..+0x7b0); CurrentDifficulty +0x7b4
  (0 in the test save). Config command handlers 0x1407a6990.. clamp PAR / dialog to [0.1, 1.0], script to [0.1, 2.0].
  ActionSettings loader FUN_1407aaf70(float* block, data*) runs at every chapter / checkpoint load.
- Live: main menu PAR 1/1/1, dialog 1/1/1, mash 0.75/1/1.25, script 1/0.8/0.8; after loading 02C: PAR 1/1/1,
  dialog 1/1/0.8, mash 1/1/1. The game's maximum QTE / choice time is 1.0 at every difficulty.
- MEASURED: the 02C car choice (PACIENTE / FIRME / DIPLOMATICO) times out in 5.2 s with dialog factors 1, 3 or 0.5
  (written by the loader hook, before the chapter's actions start): these factors do not drive that countdown.
- Choice countdown: FUN_140b604e0 (choice group update) sets group+0x514 = timerObj+0x204 * c / duration and calls
  FUN_140b6f160 -> AS3 QDF_setTimerValue (queued, drawn on the UI thread: exe+bc7cf4 / bc7f44 / bc2b02).
  duration = FUN_140b63c10 = smallest option data +0x108 (display only; its sole caller is FUN_140b604e0).
  timerObj = FUN_140b64190 (from the current player record, inst+0x128 + player*0x150, +0x128 ...); where +0x204
  advances and where the timeout fires is NOT found yet. Next: the writers of +0x204, or the engine time scale
  (strings "GameTime_NoTimeScale" FUN_140767a50, "TimescaleControl", "If enabled, will ignore game options altering
  time (ex:timescale)") to slow the clock while a timed choice / QTE is drawn.

### 9b. The engine clock and the timed-actions assist (2026-12-02, session 27)

- Engine clock: exe global 0x142a171e0 -> object (vtable exe+1df63d0). Tick FUN_1405c6010(clock), once a frame from
  FUN_1405c5e30: elapsed = real ms since last tick (+0xc8); +0xa0 raw clock += elapsed; +0xa8 scaled clock +=
  elapsed * (+0xec * +0xe4); +0xd8 += +0xd4 * scaled advance; +0xb8 frame time (ms, double) = clamped advance of +0xa0
  (consumers multiply by 0.001). +0xe4 float = time scale: SetTimeScale command (handler 0x140698cf0), sequences'
  TimescaleControl (FUN_140a893b0 eases to +0x2a0 over +0x29c, every frame; FUN_140a891b0 resets 1.0), pause 0
  (FUN_14017dc80), level reset 1.0 (FUN_140a08620). ~200 systems read +0xe4 * +0xb8.
- FUN_14017d7c0 (an application frame that saves the time scale on entry and restores it on exit) is NOT called in
  play (hooked: never ran).
- Choice countdown (FUN_140b5fcd0): dt = +0xec * +0xe4 * +0xb8. MEASURED: time scale 0.5 (dev "timescale 0.5")
  -> 02C car choice 11.8 s (5.7 s at 1.0).
- Fight QTE prompt widget FUN_1409008f0(widget): action A = *(widget+0x90); countdown = *(A+0x5f8)+0x70 (0..1, a new
  timer object per prompt, vtable exe+1e38f88) when A+0x544. Timers flagged IgnoreTimeScale use +0xb8 alone
  (sibling class FUN_140873b80: action config +0x118 type 2 and +0x1c set -> raw dt). MEASURED (06CB warehouse fight,
  unanswered): the QTEs inside the fight's own slow motion (time scale 0.55-0.79) last 1.0-1.3 s whatever +0xe4 is.
- Assist (features/assists): hook FUN_1405c6010; while a timed choice / fight prompt is drawn, the advance of +0xa0,
  +0xa8, +0xd8 and +0xb8 is divided by the factor. MEASURED x2: car choice 11.7 s; fight QTEs 1.31/1.51 -> 2.51/2.72,
  slow-motion QTEs 1.0/1.0/1.3/1.2 -> 1.94/2.01/2.51/2.41, mash 1.78 -> 3.49, two-option QTE 5.25 -> 10.96.
- Game config commands SetTimescaleActionDifficultyFactor / MinLength (handlers 0x1407cb090 / 0x1407cb280) send
  messages 0xc8 / 0xc9 to service 0x1078: the game's own slow motion for actions (not used by the mod).

### 9c. Script messages and the 02C investigation time limit (2026-12-04, session 29)

- 02C time limit = Hank's "agenda" (Lua template fHankAgenda, extract/lua/0040d_10): stages are GM_fNPCAction
  objects (template 405e8e52…, extract/lua/00031_0) that play sequences through SEQUENCE_CONTROLLER_PLAY
  (Pause / Resume are engine messages registered in FUN_140710c10). Measured with no analysis (game in front):
  A +12 s after "INVESTIGA LA ESCENA DEL CRIMEN", B +20 s (voice chain, 38 s), C +72 s, D +95 s,
  0201C_sHouseHankLeave at D +158..171 s: about 4.4 minutes of free play in all. D lasted 222 s when Connor spent
  ~60 s in the inscriptions close-up (and 300+ s in earlier runs with analyses): **the game holds the stage during
  close-ups / analyses**, and that hold sent no HANK.* script message (all script messages logged).
- Script messages: CppCall(MESSAGE_SERVICE, "DispatchMessage", name) -> handler FUN_1404509c0(service, args):
  name string record at *(args+0x40)+0x10 (char* +0, length +0x48); record = FUN_14059b910(service+0x128, &name)
  (CRC32 of the bytes; find-or-create FUN_14059bb90, refcount +0x90 raised; records without listeners are freed on
  release); fire FUN_14059b770(record, &DAT_142b1a938, 0) calls the listener list +0x78; refcount -1; release
  FUN_14059bae0(service+0x128, record). Subscribe = FUN_14059b9a0(table, &name, listener) (6 native callers only).
- The service: FUN_1404368c0() returns a registry entry, NOT the service: the service is *(entry+0x160) (as the
  MESSAGE_CONTROLLER sender FUN_1407fc8c0 uses it); captured at runtime as the handler's `this` (verified equal).
  Using entry+0x128 as the table hung the game (a "lock" that never frees).
- Threads: sending from the engine clock tick (main thread, frame start) hung; sending inside the script
  DispatchMessage hook or the sequence-event hook (after the original) works (no hang, 2 runs).
- HANK.AGENDA.PAUSE had **no listener** from D's start to +20 s (retried at every safe point). The script senders
  (extract/lua/00410_*, 00411_*, 003a8_* with bHankAgendaPaused) are Hank scene scripts, not the analyses. So the
  agenda's PAUSE pair is not listening while D plays freely: the mod cannot hold D with that message.
- D's clip object, sequence instance (obj+0x1b8) and handle do not change at all over time or between free play
  and a close-up (dev seqwatch / seqdump, 0x600 bytes each): the playback clock and the hold flag live elsewhere.
- Next leads: what holds a stage during a close-up (a SEQUENCE_CONTROLLER_PLAY "Pause" message raised by native
  code? the global PauseSequencesForAutomations command FUN_1407ce810?); find the SEQUENCE_CONTROLLER_PLAY instance
  (class 0x10c2, size 0x250) whose Sequence is D and its message switch.
- Frida hooks on the clock tick / script dispatch / sequence event together stalled the game (resumed on detach):
  use mod-side hooks for this area.

### 9d. Live movies and the close-up hold (2026-12-04, session 30)

- The sequence-event handle is **movie + 0xd0**: StartMovie FUN_140824530(movie, ...) and StopMovie
  FUN_140825de0(movie) pass `movie + 0xd0` to FUN_140715ce0. *handle resolves to the clip **resource** (static data:
  name +0x10, sequence +0x1b8), which is why session 29's dumps never changed. Movie objects are pooled: Hank's
  agenda A and then B played on the same object.
- Movie update: FUN_1408284d0 walks the playing movies (list at +0x38) and calls **FUN_140826440(movie, float dt)**
  (dt = clock +0xec * +0xe4 * +0xb8 * 0.001: scaled seconds; FUN_1408263d0 does the same for one movie). Body:
  +0x294 bit 0 playing; bit 4 set -> FUN_140825650(movie, 0) and return (held); else
  FUN_140825650(movie, dt * speed(+0x1f8 float, 1.0) * 1000) then end checks (StopMovie when +0x229 and +0x70 and
  +0x1e4 <= 0). **+0x1e4 = the movie's current time (ms)**.
- MEASURED (02C, dev seqwatch/moviewatch): stage D's movie in free play: flags 0x1, speed 1.0, +0x1e4 +1000 per
  second; the inscriptions close-up (Enter on EXAMINAR) -> flags **0x11** at once, +0x1e4 frozen (32164 ms for
  23+ s). That is the game's hold of Hank's agenda during close-ups (no script message involved).
- Mod (sequences::SetHold, assists "investigation_time"): hook FUN_140826440; the clip of a listed timer stage gets
  dt 0 while flags & 0x11 == 0x1, for the setting's minutes of game time; never writes game memory.
- Other leads seen on the way (not used): a "time ratio" sequence brick (FUN_140ae6dd0 registers FadeInTime /
  FadeOutTime / RatioTarget / UseSystemTime / RatioVariable; runtime FUN_140ae6ae0, vtable 0x141e70d80);
  SEQUENCE_CONTROLLER_PLAY vtable 0x141e09800 (ctor FUN_14070fca0); config commands PauseSequences /
  PauseSequencesForAutomations / PauseAllSequence are debug-console registrations (FUN_1407ce810, FUN_1407bd790).
