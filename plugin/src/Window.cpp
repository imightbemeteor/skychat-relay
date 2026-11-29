#include "Window.h"

#include "EnterKey.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <string_view>

// The v3 header looks the framework DLL up on first use and caches each function pointer in a
// function-local static, so nothing in this file may call into it before kPostLoad.
#include <SKSEMenuFramework.h>

namespace ClaudeChat::Window
{
	namespace
	{
		namespace im = ImGuiMCP;
		using Clock = std::chrono::steady_clock;

		constexpr auto kTitle = "Claude Chat##ClaudeChat";
		constexpr std::size_t kInputBytes = 16 * 1024;
		constexpr int64_t kToggleDebounceMs = 300;
		constexpr auto kSnapshotInterval = std::chrono::milliseconds{ 100 };

		// Set once in Install (kPostLoad), read afterwards.
		ChatModel* g_model = nullptr;
		Bridge* g_bridge = nullptr;
		SKSEMenuFramework::Model::WindowInterface* g_window = nullptr;
		HotkeyConfig g_hotkey;
		im::ImGuiKey g_hotkeyKey = im::ImGuiKey_None;  // None: the hotkey cannot close the window from inside

		// Shared between the hotkey's input sink and the render function.
		std::atomic<bool> g_openRequested{ false };
		std::atomic<bool> g_closeRequested{ false };
		std::atomic<int64_t> g_lastToggleMs{ std::numeric_limits<int64_t>::min() / 2 };

		// Render thread only.
		struct InputState
		{
			bool sendOnEnter = false;  // the char filter saw a fresh Enter press
			bool captured = false;     // CallbackAlways moved the text out of the box
			bool cursorToEnd = false;  // Ctrl+Enter added a line; the box starts at 0 when refocused
			std::size_t capturedLen = 0;
			char capturedText[kInputBytes] = {};
		};
		char g_input[kInputBytes] = {};
		InputState g_inputState;
		int g_closeStage = 0;  // 0 open; 1 skip a frame; 2 close (see RenderFrame)
		bool g_hotkeyArmed = false;  // the hotkey went down while the window was open (CloseKeyPressed)
		bool g_justOpened = false;
		int g_focusFrames = 0;  // frames left in which to put keyboard focus on the input box
		bool g_scrollToBottom = false;
		bool g_snapshotDue = true;
		Clock::time_point g_lastSnapshot{};
		ChatModel::View g_view;
		bool g_renderErrorLogged = false;

		struct Actions
		{
			bool send = false;
			bool newline = false;
			bool close = false;
			int resendId = 0;
		};

		// Every framework export this file uses: AddWindow plus the export behind each ImGuiMCP::
		// wrapper called below (see plugin/extern/README.md, whose table must list the same names).
		// The wrappers call their export without a null check, so Install refuses to register the
		// window unless all of them exist. Keep this list in step with the im:: calls in this file.
		constexpr const char* kRequiredExports[] = {
			"AddWindow",
			"igBegin",
			"igBeginChild_Str",
			"igButton",
			"igEnd",
			"igEndChild",
			"igGetFrameHeight",
			"igGetFrameHeightWithSpacing",
			"igGetMainViewport",
			"igGetScrollMaxY",
			"igGetScrollY",
			"igInputTextMultiline",
			"igIsItemActive",
			"igIsKeyDown_Nil",
			"igIsKeyPressed_Bool",
			"igIsKeyReleased_Nil",
			"igPopID",
			"igPushID_Int",
			"igSameLine",
			"igSeparator",
			"igSetKeyboardFocusHere",
			"igSetNextWindowFocus",
			"igSetNextWindowPos",
			"igSetNextWindowSize",
			"igSetScrollHereY",
			"igSmallButton",
			"igSpacing",
			"igTextDisabledV",
			"igTextUnformatted",
			"igTextWrappedV",
		};

		// Names from kRequiredExports the loaded framework DLL does not export, comma-separated.
		std::string MissingExports()
		{
			std::string missing;
			for (const auto* name : kRequiredExports) {
				if (!GetMenuFrameworkFunction<FARPROC>(name)) {
					missing += missing.empty() ? "" : ", ";
					missing += name;
				}
			}
			return missing;
		}

		int64_t SteadyMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
		}

		// Both toggle paths (the input sink and the in-window check) go through this, so one key press
		// seen by both cannot open and then close the window.
		bool TakeToggleSlot()
		{
			const auto now = SteadyMs();
			const auto last = g_lastToggleMs.exchange(now);
			return now - last >= kToggleDebounceMs;
		}

		// ImGui's key for a DirectInput scan code, for the keys that cannot be typed into the input
		// box (so the hotkey never fires while typing). Mirrors SKSE Menu Framework's own mapping.
		im::ImGuiKey ToImGuiKey(uint32_t scanCode)
		{
			if (scanCode >= 0x3B && scanCode <= 0x44) {  // F1..F10
				return static_cast<im::ImGuiKey>(im::ImGuiKey_F1 + static_cast<int>(scanCode - 0x3B));
			}
			switch (scanCode) {
			case 0x57:
				return im::ImGuiKey_F11;
			case 0x58:
				return im::ImGuiKey_F12;
			case 0x46:
				return im::ImGuiKey_ScrollLock;
			case 0xC5:
				return im::ImGuiKey_Pause;
			default:
				return im::ImGuiKey_None;
			}
		}

		bool ModifierHeld(HotkeyConfig::Modifier modifier)
		{
			switch (modifier) {
			case HotkeyConfig::None:
				return true;
			case HotkeyConfig::Shift:
				return im::IsKeyDown(im::ImGuiMod_Shift);
			case HotkeyConfig::Ctrl:
				return im::IsKeyDown(im::ImGuiMod_Ctrl);
			case HotkeyConfig::Alt:
				return im::IsKeyDown(im::ImGuiMod_Alt);
			}
			return false;
		}

		// While the window is open the framework feeds the keyboard to ImGui instead of the game, so
		// the input sink never sees the hotkey; it is read here instead. The hotkey closes on its
		// key-up, and only if it went down while the window was open: closing on key-down let the
		// key-up reach the game and other plugins (Community Shaders toggles its performance overlay
		// on F10's key-up). Opening is on key-down, and the open window then keeps the key-up.
		bool CloseKeyPressed()
		{
			if (im::IsKeyPressed(im::ImGuiKey_Escape, false)) {
				return true;
			}
			if (g_hotkeyKey == im::ImGuiKey_None) {
				return false;
			}
			if (im::IsKeyPressed(g_hotkeyKey, false) && ModifierHeld(g_hotkey.modifier)) {
				g_hotkeyArmed = true;
			}
			if (g_hotkeyArmed && im::IsKeyReleased(g_hotkeyKey)) {
				g_hotkeyArmed = false;
				return TakeToggleSlot();
			}
			return false;
		}

		bool EnterPressed(bool repeat)
		{
			return im::IsKeyPressed(im::ImGuiKey_Enter, repeat) || im::IsKeyPressed(im::ImGuiKey_KeypadEnter, repeat);
		}

		// Enter sends; Ctrl+Enter adds a line (in DrawWindow). Not Shift+Enter: Community Shaders
		// (Effects 11 editor) and ENB open their menus on it, and CS then kept Enter's key-up from
		// reaching the window, so Enter looked held. ImGui's multi-line box inserts '\n' on Enter and
		// passes it through the char filter first, so the filter swallows it and marks the text for
		// sending, on a fresh press only (OnNewlineChar). Later in the same InputTextMultiline call,
		// CallbackAlways hands over the text and empties the box's own buffer: while the box is active
		// ImGui ignores changes to ours. Called from inside the framework's ImGui; must not throw.
		int InputCallback(im::ImGuiInputTextCallbackData* data)
		{
			auto* state = data ? static_cast<InputState*>(data->UserData) : nullptr;
			if (!state) {
				return 0;
			}
			if (data->EventFlag == im::ImGuiInputTextFlags_CallbackCharFilter) {
				if (data->EventChar != '\n') {
					return 0;
				}
				switch (OnNewlineChar(EnterPressed(true), EnterPressed(false))) {
				case NewlineAction::Send:
					state->sendOnEnter = true;
					return 1;  // discard the newline
				case NewlineAction::Drop:
					return 1;
				case NewlineAction::Keep:
					break;
				}
				return 0;
			}
			if (data->EventFlag == im::ImGuiInputTextFlags_CallbackAlways && state->cursorToEnd) {
				state->cursorToEnd = false;
				data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
			}
			if (data->EventFlag == im::ImGuiInputTextFlags_CallbackAlways && state->sendOnEnter && data->Buf) {
				state->sendOnEnter = false;
				const auto len = static_cast<std::size_t>(std::clamp(data->BufTextLen, 0, static_cast<int>(kInputBytes) - 1));
				std::memcpy(state->capturedText, data->Buf, len);
				state->capturedText[len] = '\0';
				state->capturedLen = len;
				state->captured = true;
				data->Buf[0] = '\0';
				data->BufTextLen = 0;
				data->BufDirty = true;
				data->CursorPos = data->SelectionStart = data->SelectionEnd = 0;
			}
			return 0;
		}

		const char* DeliveryLabel(Delivery delivery)
		{
			switch (delivery) {
			case Delivery::Sending:
				return "sending";
			case Delivery::SentToSession:
				return "sent to session";
			case Delivery::NotDelivered:
				return "not delivered";
			case Delivery::None:
				break;
			}
			return "";
		}

		void RefreshView()
		{
			const auto now = Clock::now();
			if (g_snapshotDue || now - g_lastSnapshot >= kSnapshotInterval) {
				g_view = g_model->Snapshot();
				g_lastSnapshot = now;
				g_snapshotDue = false;
			}
		}

		// Between Begin and End only ImGui calls and reads of g_view: nothing that can throw, so End
		// is always reached.
		void DrawWindow(Actions& actions)
		{
			const float inputHeight = im::GetFrameHeight() * 3.0f;
			const float footerHeight = inputHeight + im::GetFrameHeightWithSpacing() * 2.0f;

			// First use: centred, 45% x 60% of the screen (the framework's font is large by default).
			if (const auto viewport = im::GetMainViewport()) {
				const im::ImVec2 size{ viewport->Size.x * 0.45f, viewport->Size.y * 0.6f };
				const im::ImVec2 centre{ viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f };
				im::SetNextWindowPos(centre, im::ImGuiCond_FirstUseEver, im::ImVec2{ 0.5f, 0.5f });
				im::SetNextWindowSize(size, im::ImGuiCond_FirstUseEver);
			}
			if (g_justOpened) {
				im::SetNextWindowFocus();
			}
			bool open = true;
			if (im::Begin(kTitle, &open, im::ImGuiWindowFlags_NoCollapse)) {
				im::TextDisabled("Status:");
				im::SameLine(0.0f, -1.0f);
				im::TextUnformatted(g_view.status.c_str(), nullptr);
				im::Separator();

				if (im::BeginChild("##history", im::ImVec2{ 0.0f, -footerHeight }, im::ImGuiChildFlags_Border, im::ImGuiWindowFlags_None)) {
					int index = 0;
					for (const auto& entry : g_view.entries) {
						im::PushID(index++);
						if (entry.kind == EntryKind::User) {
							im::TextDisabled("You (%s)", DeliveryLabel(entry.delivery));
							if (entry.delivery == Delivery::NotDelivered) {
								im::SameLine(0.0f, -1.0f);
								if (im::SmallButton("Resend")) {
									actions.resendId = entry.id;
								}
							}
						} else {
							im::TextDisabled("Claude");
						}
						im::TextWrapped("%s", entry.text.c_str());
						im::Spacing();
						im::PopID();
					}
					// Follow new entries while the view is at the bottom (ImGui's console-demo pattern).
					if (g_scrollToBottom || im::GetScrollY() >= im::GetScrollMaxY()) {
						im::SetScrollHereY(1.0f);
					}
				}
				im::EndChild();

				if (g_focusFrames > 0) {
					im::SetKeyboardFocusHere(0);  // takes effect a frame later, so it is repeated until the box is active
				}
				// EnterReturnsTrue: InputTextMultiline returns true for Ctrl+Enter, which adds a line,
				// and a gamepad "validate", which sends. Plain Enter is handled in InputCallback.
				const im::ImGuiInputTextFlags flags = im::ImGuiInputTextFlags_EnterReturnsTrue |
				                                      im::ImGuiInputTextFlags_CallbackCharFilter |
				                                      im::ImGuiInputTextFlags_CallbackAlways;
				if (im::InputTextMultiline("##message", g_input, sizeof g_input, im::ImVec2{ -FLT_MIN, inputHeight }, flags,
						&InputCallback, &g_inputState)) {
					if (im::IsKeyDown(im::ImGuiMod_Ctrl)) {
						actions.newline = true;
					} else {
						actions.send = true;
					}
				}
				g_inputState.sendOnEnter = false;
				if (im::IsItemActive()) {
					g_focusFrames = 0;
				} else if (g_focusFrames > 0) {
					--g_focusFrames;
				}

				if (im::Button("Send", im::ImVec2{ 0.0f, 0.0f })) {
					actions.send = true;
				}
				im::SameLine(0.0f, -1.0f);
				if (im::Button("Close", im::ImVec2{ 0.0f, 0.0f })) {
					actions.close = true;
				}
				im::SameLine(0.0f, -1.0f);
				im::TextDisabled("Enter sends, Ctrl+Enter adds a line");
			}
			im::End();

			if (!open) {
				actions.close = true;  // the title bar's close button
			}
			g_justOpened = false;
			g_scrollToBottom = false;
		}

		void SendText(std::string_view text)
		{
			if (const auto out = g_model->Send(text)) {
				g_bridge->Emit(*out);
				g_snapshotDue = true;
				g_scrollToBottom = true;
			}
		}

		void Apply(const Actions& actions)
		{
			if (g_inputState.captured) {  // Enter: the box kept focus and is already empty
				g_inputState.captured = false;
				SendText(std::string_view{ g_inputState.capturedText, g_inputState.capturedLen });
			}
			if (actions.send) {  // Send button, gamepad validate: the box has lost focus, so ours is the text
				SendText(std::string_view{ g_input, std::strlen(g_input) });
				g_input[0] = '\0';
				g_focusFrames = 3;
			}
			if (actions.newline) {  // Ctrl+Enter validated the box, so it lost focus: add the line to ours
				if (const auto len = std::strlen(g_input); len + 1 < sizeof g_input) {
					g_input[len] = '\n';
					g_input[len + 1] = '\0';
				}
				g_focusFrames = 3;
				g_inputState.cursorToEnd = true;  // applied by CallbackAlways once the box is active again
			}
			if (actions.resendId != 0) {
				if (const auto out = g_model->Resend(actions.resendId)) {
					g_bridge->Emit(*out);
					g_snapshotDue = true;
					g_scrollToBottom = true;
				}
				g_focusFrames = 3;  // the button took focus; give it back to the input box
			}
			if (actions.close && g_closeStage == 0) {
				g_closeStage = 1;
			}
		}

		void RenderFrame()
		{
			if (!g_window || !g_model || !g_bridge) {
				return;
			}
			// The framework's flag, not our own bookkeeping, says whether the window is open.
			g_model->SetWindowOpen(g_window->IsOpen.load());
			if (g_openRequested.exchange(false)) {
				g_closeStage = 0;
				g_closeRequested.store(false);
				g_hotkeyArmed = false;  // the press that opened it does not count
				g_justOpened = true;
				g_focusFrames = 3;
				g_scrollToBottom = true;
				g_snapshotDue = true;
			}

			// Closing takes two frames. The first draws nothing, so the input box is gone and ImGui
			// stops asking for text input; the framework then turns the game's text entry off while
			// the window still counts as open (builds before SKSE Menu Framework 3's 2026-11-04 fix
			// only do it then). The second frame closes. Skipping the box also keeps ImGui from
			// treating Escape as "revert", so a draft survives Escape.
			if (g_closeStage == 0 && (g_closeRequested.exchange(false) || CloseKeyPressed())) {
				g_closeStage = 1;
			}
			if (g_closeStage == 1) {
				g_closeStage = 2;
				return;
			}
			if (g_closeStage == 2) {
				g_closeStage = 0;
				g_window->IsOpen = false;
				g_model->SetWindowOpen(g_window->IsOpen.load());
				return;
			}

			RefreshView();
			Actions actions;
			DrawWindow(actions);
			Apply(actions);
		}

		void LogRenderError(const char* what)
		{
			if (!g_renderErrorLogged) {
				g_renderErrorLogged = true;
				spdlog::error("Chat window render failed: {} (logged once)", what);
			}
		}

		void __stdcall Render()
		{
			try {
				RenderFrame();
			} catch (const std::exception& e) {
				LogRenderError(e.what());
			} catch (...) {
				LogRenderError("unknown exception");
			}
		}
	}

	bool FrameworkInstalled()
	{
		try {
			return SKSEMenuFramework::IsInstalled();
		} catch (...) {
			return false;
		}
	}

	bool Install(ChatModel& model, Bridge& bridge, const HotkeyConfig& hotkey)
	{
		if (!GetMenuFrameworkModule()) {
			spdlog::error("SKSEMenuFramework.dll is installed but not loaded; the chat window is not available");
			return false;
		}
		if (const auto missing = MissingExports(); !missing.empty()) {
			spdlog::error("SKSE Menu Framework lacks export(s) {}; the chat window is not available", missing);
			return false;
		}
		// The header's AddWindow dereferences the framework's result without a check; look the
		// export up through the header's own helper and check both pointers instead.
		using SKSEMenuFramework::Model::AddWindowFunction;
		const auto addWindow = GetMenuFrameworkFunction<AddWindowFunction>("AddWindow");
		if (!addWindow) {
			spdlog::error("SKSE Menu Framework lacks export(s) AddWindow; the chat window is not available");
			return false;
		}
		g_model = &model;
		g_bridge = &bridge;
		g_hotkey = hotkey;
		g_hotkeyKey = ToImGuiKey(hotkey.key);
		const auto window = addWindow(&Render);
		if (!window) {
			spdlog::error("SKSE Menu Framework returned no window; the chat window is not available");
			return false;
		}
		window->BlockUserInput = true;  // keyboard goes to the window, not the game
		g_window = window;
		spdlog::info("Registered window \"{}\" with SKSE Menu Framework", kTitle);
		if (g_hotkeyKey == im::ImGuiKey_None) {
			spdlog::info("Hotkey 0x{:02X} is not an F-key, Pause or Scroll Lock, so it only opens the window; "
			             "close it with Escape or its Close button",
				hotkey.key);
		}
		return true;
	}

	bool IsOpen()
	{
		return g_window && g_window->IsOpen.load();
	}

	void Toggle()
	{
		if (!g_window || !g_model || !TakeToggleSlot()) {
			return;
		}
		if (g_window->IsOpen.load()) {
			g_closeRequested.store(true);
			return;
		}
		g_openRequested.store(true);
		g_window->IsOpen = true;
		g_model->SetWindowOpen(g_window->IsOpen.load());
	}
}
