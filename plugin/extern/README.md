# Vendored headers

Copied byte-for-byte from the upstream repos below (git blob SHAs match). Do not edit them here;
re-vendor from a newer commit instead and update this file.

| File | Upstream | Commit | Blob SHA |
| --- | --- | --- | --- |
| `DevBenchAPI.h` | `alandtse/devbench` `include/DevBenchAPI.h` | `294f40e5b24ff5e75cd77ebb74da0fc4e7d35262` (2026-11-23) | `fb2a762f` |
| `DevBenchAPI.cpp` | `alandtse/devbench` `include/DevBenchAPI.cpp` | same | `9318e2d9` |
| `DevBenchAPI.LICENSE.txt` | `alandtse/devbench` `include/DevBenchAPI.LICENSE.txt` | same | `239e7c1d` |
| `SKSEMenuFramework.h` | `Thiago099/SKSE-Menu-Framework-2-Example` `include/SKSEMenuFramework.h` | `cd1f277200b7f7a4740ab039115a6e629014a102` (2024-06-29) | `1f91bbeb` |

Licences: `DevBenchAPI.*` are MIT (`DevBenchAPI.LICENSE.txt`; the devbench plugin itself is
GPL-3.0 and is not vendored). `SKSEMenuFramework.h` comes from an MIT-licensed repo
(`LICENSE` there, "Copyright (c) 2024 Ege Yilmaz").

`DevBenchAPI.cpp` is compiled into `ClaudeChat.dll`. `SKSEMenuFramework.h` has no include guard
and expects `<atomic>` and `<filesystem>` to be included before it; include it from one
translation unit.

## Export check against the installed SKSE Menu Framework

Checked 2026-11-26 with `dumpbin /exports` (VS 2022 Build Tools) against
`C:\Games\Modding\NS3 PBR\mods\SKSE Menu Framework\SKSE\Plugins\SKSEMenuFramework.dll`
(MO2 mod version 3.23.0.0, Nexus 120352; the DLL's own version resource says 3.14.0.0;
1430 named exports).

The header resolves every function by name with `GetProcAddress`. Each function the plugin will
call, the export name its wrapper looks up, and whether the DLL exports it:

| Header function | Export looked up | In DLL (ordinal) |
| --- | --- | --- |
| `SKSEMenuFramework::AddWindow` | `AddWindow` | yes (2) |
| `ImGui::Begin` | `igBegin` | yes (504) |
| `ImGui::End` | `igEnd` | yes (694) |
| `ImGui::BeginChild(const char*, ...)` | `igBeginChild_Str` | yes (507) |
| `ImGui::EndChild` | `igEndChild` | yes (695) |
| `ImGui::TextWrapped` | `igTextWrappedV` | yes (1391) |
| `ImGui::InputTextMultiline` | `igInputTextMultiline` | yes (976) |
| `ImGui::SetKeyboardFocusHere` | `igSetKeyboardFocusHere` | yes (1196) |
| `ImGui::SetScrollHereY` | `igSetScrollHereY` | yes (1227) |
| `ImGui::Button` | `igButton` | yes (549) |
| `ImGui::SameLine` | `igSameLine` | yes (1157) |

Missing names: none. More broadly, all 1384 distinct names this header looks up are exported by
the installed DLL.

Notes for the code that calls these (Task 8):

- `ImGui::Begin(name, p_open, flags)` and `ImGui::InputTextMultiline(label, buf, size, sz,
  flags, callback, user_data)` have no default arguments in this header version; pass every
  argument.
- The header's module handle is a file-scope `static auto menuFramework =
  GetModuleHandle(L"SKSEMenuFramework")`, evaluated during static initialisation when
  `ClaudeChat.dll` is loaded. SKSE loads plugins in directory (file-name) order and
  `ClaudeChat.dll` sorts before `SKSEMenuFramework.dll`, so that handle can be null (not yet
  verified in game). The `ImGui::` wrappers call
  the looked-up pointer without a null check. Before the first call, the handle has to be valid
  (for example, reassign `menuFramework` at `kPostLoad`, in the one translation unit that includes
  the header). The SKSE Menu Framework 3 example header
  (`QTR-Modding/SKSE-Menu-Framework-3-Example`, `include/SKSEMenuFramework.h` at `aa8effa0`)
  looks the module up lazily, and every name it uses except `AddWindowWithView` is exported by the
  installed DLL. That header is the alternative if this one causes trouble.
