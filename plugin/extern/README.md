# Vendored headers

Copied byte-for-byte from the upstream repos below (git blob SHAs match). Do not edit them here;
re-vendor from a newer commit instead and update this file.

| File | Upstream | Commit | Blob SHA |
| --- | --- | --- | --- |
| `DevBenchAPI.h` | `alandtse/devbench` `include/DevBenchAPI.h` | `294f40e5b24ff5e75cd77ebb74da0fc4e7d35262` (2026-11-23) | `fb2a762f` |
| `DevBenchAPI.cpp` | `alandtse/devbench` `include/DevBenchAPI.cpp` | same | `9318e2d9` |
| `DevBenchAPI.LICENSE.txt` | `alandtse/devbench` `include/DevBenchAPI.LICENSE.txt` | same | `239e7c1d` |
| `SKSEMenuFramework.h` | `QTR-Modding/SKSE-Menu-Framework-3-Example` `include/SKSEMenuFramework.h` | `aa8effa0fea681d89633541991072c7d4bbe6b93` (2026-09-17) | `8e20ae7e` |

Licences: `DevBenchAPI.*` are MIT (`DevBenchAPI.LICENSE.txt`; the devbench plugin itself is
GPL-3.0 and is not vendored). `SKSEMenuFramework.h` comes from an MIT-licensed repo
(`LICENSE` there, "Copyright (c) 2024 <Thiago Kaique>").

`DevBenchAPI.cpp` is compiled into `ClaudeChat.dll`. `SKSEMenuFramework.h` (SKSE Menu Framework 3)
has `#pragma once` but expects `<atomic>`, `<filesystem>` and CommonLibSSE's `RE::InputEvent` to be
declared before it; only `src/Window.cpp` and `src/Look.h` (so `src/Look.cpp` and `src/MarkdownView.cpp`)
include it.

## Why the SKSE Menu Framework 3 header

It replaced the SKSE Menu Framework 2 example header (`Thiago099/SKSE-Menu-Framework-2-Example`
`cd1f2772`), which cached the framework DLL's module handle in a namespace-scope static when
`ClaudeChat.dll` loads, before `SKSEMenuFramework.dll` is necessarily loaded (SKSE loads plugins in
file-name order), after which its ImGui wrappers would call through null.

In this header nothing is evaluated when the DLL loads:

- `GetMenuFrameworkModule()` looks the DLL up on first use and keeps retrying while it is null.
- The framework functions (`AddWindow` and the rest) cache their export in a function-local
  `static` on their first call.
- The `ImGuiMCP::` wrappers look their export up on every call (a few struct helpers cache it in a
  function-local `static`).

A first call before the framework DLL is loaded would cache a null for good, so the plugin makes no
call into the header before `kPostLoad`. The `ImGuiMCP::` wrappers call the looked-up pointer
without a null check (they only run inside the framework's own render call, so the DLL is there),
and `SKSEMenuFramework::AddWindow` dereferences the framework's result without one; `Window.cpp`
therefore looks `AddWindow` up itself, through the header's `GetMenuFrameworkFunction`, and checks
both pointers. It does the same for `RegisterHudElement` (the header's `HudElement` class hides the
id and unregisters in its destructor), so it can keep the id, and for `IsAnyBlockingWindowOpened`.
Before registering anything, `Window::Install` also checks that the framework DLL is loaded and that
every export in its `kRequiredExports` array (the export column of the table below) exists; if not,
it logs the missing names and the plugin stays inert. The array is the one list for the whole DLL
(`Window.cpp`, `Look.cpp` and `MarkdownView.cpp`). The array and the table must list the same names.

## Export check against the installed SKSE Menu Framework

Checked 2026-11-26 with `dumpbin /exports` (VS 2022 Build Tools, read-only) against
`C:\Games\Modding\NS3 PBR\mods\SKSE Menu Framework\SKSE\Plugins\SKSEMenuFramework.dll`
(MO2 mod version 3.23.0.0, Nexus 120352; the DLL's own version resource says 3.14.0.0, as does
`CMakeLists.txt` in the framework source, `QTR-Modding/SKSE-Menu-Framework-3` at `59a14ce1`;
1430 named exports). The framework is built with Dear ImGui 1.90.8 (16-bit `ImWchar`).

The header resolves every function by name with `GetProcAddress`. Each function `Window.cpp`,
`Look.cpp` and `MarkdownView.cpp` call, the export it looks up, and whether the DLL exports it:

| Header function | Export looked up | In DLL (ordinal) |
| --- | --- | --- |
| `GetMenuFrameworkFunction<AddWindowFunction>("AddWindow")` | `AddWindow` | yes (2) |
| `GetMenuFrameworkFunction<RegisterHudElementFuction>("RegisterHudElement")` | `RegisterHudElement` | yes (484) |
| `GetMenuFrameworkFunction<IsAnyBlockingWindowOpenedFuction>("IsAnyBlockingWindowOpened")` | `IsAnyBlockingWindowOpened` | yes (471) |
| `SKSEMenuFramework::PushFont(std::string)` | `PushFont` | yes (478) |
| `SKSEMenuFramework::IsInstalled` | none (checks that the DLL file exists) | n/a |
| `ImGuiMCP::Begin` | `igBegin` | yes (504) |
| `ImGuiMCP::BeginChild(const char*, ...)` | `igBeginChild_Str` | yes (507) |
| `ImGuiMCP::BeginDisabled` | `igBeginDisabled` | yes (512) |
| `ImGuiMCP::BeginTable` | `igBeginTable` | yes (536) |
| `ImGuiMCP::CalcTextSize` | `igCalcTextSize` | yes (555) |
| `ImGuiMCP::Dummy` | `igDummy` | yes (693) |
| `ImGuiMCP::End` | `igEnd` | yes (694) |
| `ImGuiMCP::EndChild` | `igEndChild` | yes (695) |
| `ImGuiMCP::EndDisabled` | `igEndDisabled` | yes (699) |
| `ImGuiMCP::EndTable` | `igEndTable` | yes (712) |
| `ImGuiMCP::GetContentRegionAvail` | `igGetContentRegionAvail` | yes (757) |
| `ImGuiMCP::GetCursorPosX` | `igGetCursorPosX` | yes (767) |
| `ImGuiMCP::GetCursorScreenPos` | `igGetCursorScreenPos` | yes (769) |
| `ImGuiMCP::GetFont` | `igGetFont` | yes (776) |
| `ImGuiMCP::GetFontSize` | `igGetFontSize` | yes (777) |
| `ImGuiMCP::GetFrameHeight` | `igGetFrameHeight` | yes (783) |
| `ImGuiMCP::GetIO` | `igGetIO` | yes (791) |
| `ImGuiMCP::GetItemRectMax` | `igGetItemRectMax` | yes (795) |
| `ImGuiMCP::GetMainViewport` | `igGetMainViewport` | yes (807) |
| `ImGuiMCP::GetScrollMaxY` | `igGetScrollMaxY` | yes (817) |
| `ImGuiMCP::GetScrollY` | `igGetScrollY` | yes (819) |
| `ImGuiMCP::GetStyle` | `igGetStyle` | yes (822) |
| `ImGuiMCP::GetWindowDrawList` | `igGetWindowDrawList` | yes (842) |
| `ImGuiMCP::GetWindowPos` | `igGetWindowPos` | yes (844) |
| `ImGuiMCP::GetWindowSize` | `igGetWindowSize` | yes (849) |
| `ImGuiMCP::ImDrawListManager::AddCircle` | `ImDrawList_AddCircle` | yes (46) |
| `ImGuiMCP::ImDrawListManager::AddCircleFilled` | `ImDrawList_AddCircleFilled` | yes (47) |
| `ImGuiMCP::ImDrawListManager::AddLine` | `ImDrawList_AddLine` | yes (56) |
| `ImGuiMCP::ImDrawListManager::AddRect` | `ImDrawList_AddRect` | yes (62) |
| `ImGuiMCP::ImDrawListManager::AddRectFilled` | `ImDrawList_AddRectFilled` | yes (63) |
| `ImGuiMCP::ImDrawListManager::AddText(ImDrawList*, ImVec2, ImU32, const char*, const char*)` | `ImDrawList_AddText_Vec2` | yes (66) |
| `ImGuiMCP::ImDrawListManager::AddText(ImDrawList*, const ImFont*, float, ImVec2, ImU32, const char*, const char*, float, const ImVec4*)` | `ImDrawList_AddText_FontPtr` | yes (65) |
| `ImGuiMCP::ImGuiIOManager::ClearInputKeys` | `ImGuiIO_ClearInputKeys` | yes (214) |
| `ImGuiMCP::InputTextMultiline` | `igInputTextMultiline` | yes (976) |
| `ImGuiMCP::InvisibleButton` | `igInvisibleButton` | yes (978) |
| `ImGuiMCP::IsItemActive` | `igIsItemActive` | yes (990) |
| `ImGuiMCP::IsItemHovered` | `igIsItemHovered` | yes (996) |
| `ImGuiMCP::IsKeyDown(ImGuiKey)` | `igIsKeyDown_Nil` | yes (1003) |
| `ImGuiMCP::IsKeyPressed(ImGuiKey, bool)` | `igIsKeyPressed_Bool` | yes (1004) |
| `ImGuiMCP::IsKeyReleased(ImGuiKey)` | `igIsKeyReleased_Nil` | yes (1007) |
| `ImGuiMCP::IsRectVisible(ImVec2, ImVec2)` | `igIsRectVisible_Vec2` | yes (1029) |
| `ImGuiMCP::PopClipRect` | `igPopClipRect` | yes (1100) |
| `ImGuiMCP::PopFont` | `igPopFont` | yes (1103) |
| `ImGuiMCP::PopID` | `igPopID` | yes (1104) |
| `ImGuiMCP::PopStyleColor` | `igPopStyleColor` | yes (1107) |
| `ImGuiMCP::PopStyleVar` | `igPopStyleVar` | yes (1108) |
| `ImGuiMCP::PushClipRect` | `igPushClipRect` | yes (1113) |
| `ImGuiMCP::PushFont(ImFont*)` | `igPushFont` | yes (1117) |
| `ImGuiMCP::PushID(int)` | `igPushID_Int` | yes (1118) |
| `ImGuiMCP::PushStyleColor(ImGuiCol, ImVec4)` | `igPushStyleColor_Vec4` | yes (1127) |
| `ImGuiMCP::PushStyleVar(ImGuiStyleVar, float)` | `igPushStyleVar_Float` | yes (1128) |
| `ImGuiMCP::PushStyleVar(ImGuiStyleVar, ImVec2)` | `igPushStyleVar_Vec2` | yes (1129) |
| `ImGuiMCP::SameLine` | `igSameLine` | yes (1157) |
| `ImGuiMCP::SetCursorScreenPos` | `igSetCursorScreenPos` | yes (1186) |
| `ImGuiMCP::SetKeyboardFocusHere` | `igSetKeyboardFocusHere` | yes (1196) |
| `ImGuiMCP::SetNextWindowFocus` | `igSetNextWindowFocus` | yes (1215) |
| `ImGuiMCP::SetNextWindowPos` | `igSetNextWindowPos` | yes (1216) |
| `ImGuiMCP::SetNextWindowSize` | `igSetNextWindowSize` | yes (1219) |
| `ImGuiMCP::SetScrollHereY` | `igSetScrollHereY` | yes (1227) |
| `ImGuiMCP::SmallButton` | `igSmallButton` | yes (1284) |
| `ImGuiMCP::TableNextColumn` | `igTableNextColumn` | yes (1350) |
| `ImGuiMCP::TableNextRow` | `igTableNextRow` | yes (1351) |
| `ImGuiMCP::TextDisabled` | `igTextDisabledV` | yes (1386) |
| `ImGuiMCP::TextUnformatted` | `igTextUnformatted` | yes (1388) |
| `ImGuiMCP::TextWrapped` | `igTextWrappedV` | yes (1391) |

Missing names: none. (The `RegisterHudElement` and `IsAnyBlockingWindowOpened` rows were added
2026-11-29, checked the same way against the same DLL, still 1430 named exports; so were the
`BeginDisabled`, `EndDisabled`, `CalcTextSize`, `GetCursorPosX`, `GetIO`, `ClearInputKeys`, `GetWindowPos` and `GetWindowSize` rows, later that day. The `PushFont`, `GetFont`, `PopFont`, `PushFont(ImFont*)`,
`PushStyleColor`, `PopStyleColor`, `PushStyleVar` and `PopStyleVar` rows were added 2026-11-30 for
`Look.cpp`, checked the same way against the same DLL, still 1430 named exports; the
`SetNextWindowBgAlpha` row went then, since `Look::ThemeScope` now sets the watching alpha. The `BeginTable`, `Dummy`, `EndTable`,
`GetContentRegionAvail`, `GetCursorScreenPos`, `GetFontSize`, `GetItemRectMax`, `GetWindowDrawList`,
`IsRectVisible`, `PopClipRect`, `PushClipRect`, `SetCursorScreenPos`, `TableNextColumn`, `TableNextRow`
and the five `ImDrawListManager` rows were added 2026-12-01 for `MarkdownView.cpp`, checked the same
way against the same DLL, still 1430 named exports. The `InvisibleButton`, `IsItemHovered`,
`ImDrawListManager::AddRect` and `ImDrawListManager::AddText(ImDrawList*, const ImFont*, ...)` rows were
added 2026-12-01 for the history's answer chips and user boxes, checked the same way against the same
DLL, still 1430 named exports; the `Separator` and `Spacing` rows went then, since the status line and
the old history layout that used them are gone. The `GetStyle` row was added 2026-12-01 for the
prompt box (the wrap width and the footer's measures), checked the same way against the same DLL,
still 1430 named exports; the `Button` and `GetFrameHeightWithSpacing` rows went then, since the
Send and Close buttons and the old footer that used them are gone.) More broadly, of the 1401 distinct names this
header looks up, the installed DLL exports all but `AddWindowWithView`, which the plugin does not
use.

Struct layouts the plugin reads or writes through this header must match ImGui 1.90.8 as the
framework builds it: `ImGuiInputTextCallbackData` (the input box's callback) and `ImGuiViewport`
(`Pos`, `Size`). Both match the framework's `imgui/imgui.h` field for field. `Window.cpp` also reads
`ImGuiStyle`'s `FramePadding`, `ItemSpacing` and `ScrollbarSize` (through `GetStyle()`, for the prompt
box); the header's `ImGuiStyle` matches Dear ImGui v1.90.8's `imgui.h` field for field from `Alpha`
through `ScrollbarSize`, on both the `v1.90.8` and `v1.90.8-docking` tags (checked 2026-12-01). `MarkdownView.cpp` also
reads `ImFont`'s `FontSize` and `Ascent` (through `GetFont()`, to put runs of different faces on one
baseline); the header's `ImFont` matches Dear ImGui v1.90.8's `imgui.h` field for field (checked
2026-12-01 against the `v1.90.8` tag).
