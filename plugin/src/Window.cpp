#include "Window.h"

#include "ChatMode.h"
#include "EnterKey.h"
#include "LockUndo.h"
#include "Look.h"
#include "Placement.h"
#include "Working.h"

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

// The v3 header looks the framework DLL up on first use and caches each function pointer in a
// function-local static, so nothing in this file may call into it before kPostLoad. (Look.h
// includes it too.)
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
		im::ImGuiKey g_hotkeyKey = im::ImGuiKey_None;  // None: the hotkey cannot leave typing from inside

		// Shared between the hotkey's input sink and the render function.
		std::atomic<bool> g_openRequested{ false };
		std::atomic<bool> g_focusRequested{ false };  // the hotkey while watching: switch to typing
		std::atomic<int64_t> g_lastToggleMs{ std::numeric_limits<int64_t>::min() / 2 };

		// Render thread only.
		struct InputState
		{
			bool sendOnEnter = false;  // the char filter saw a fresh Enter press
			bool captured = false;     // CallbackAlways moved the text out of the box
			bool cursorToEnd = false;  // Ctrl+Enter added a line, or typing began again; the box starts at 0 when refocused
			std::size_t capturedLen = 0;
			char capturedText[kInputBytes] = {};
		};
		char g_input[kInputBytes] = {};
		InputState g_inputState;
		// What is drawn. Can go stale when the framework closes the window itself, which this code
		// never sees; the open request resets it. The input sink reads the framework's flags instead.
		Mode g_mode = Mode::Closed;
		int g_leaveStage = 0;  // leaving typing: 0 not; 1 skip a frame; 2 apply g_leaveEvent (see RenderFrame)
		ModeEvent g_leaveEvent = ModeEvent::Close;
		bool g_hotkeyArmed = false;  // the hotkey went down while typing (LeaveKeyPressed)
		bool g_typingEntered = false;  // SwitchMode entered typing this frame: the hotkey cannot arm yet
		bool g_focusWindow = false;  // bring the window to the front: it has just switched to typing
		int g_focusFrames = 0;  // frames left in which to put keyboard focus on the input box
		bool g_scrollToBottom = false;
		bool g_snapshotDue = true;
		Clock::time_point g_lastSnapshot{};
		ChatModel::View g_view;
		// Where the window was last left (Placement.h), in ClaudeChat.window.ini next to the log:
		// outside the game's Data folder, so a mod manager never sees it.
		std::filesystem::path g_placementPath;
		std::optional<Placement> g_savedPlacement;
		PlacementSaver g_placementSaver{ std::nullopt };
		bool g_placementErrorLogged = false;
		// The working line (Working.h): when this window first saw "Claude is working", and the verb seed.
		constexpr std::string_view kWorkingStatus = "Claude is working";  // the relay's status text
		bool g_working = false;
		int64_t g_workingSince = 0;
		std::uint32_t g_workingSeed = 0;
		bool g_renderErrorLogged = false;

		// Undoing the framework's pause and blur while typing (LockUndo.h). Render thread only: the
		// HUD-element callback and the window's render both run inside the framework's frame.
		LockUndo g_lockUndo;
		int64_t g_hudElementId = 0;  // kept, never unregistered: the window lives as long as the game
		bool g_hudErrorLogged = false;
		// HudFrame counts its frames; RenderFrame checks the count moved since its last render. If
		// it did not, a frame ran without HudFrame, so neither its give-back nor its sample happened,
		// and the take and give-back may no longer balance.
		std::uint64_t g_hudFrames = 0;
		std::uint64_t g_hudFramesAtRender = 0;
		bool g_hudSkippedLogged = false;
		bool g_noMainLogged = false;
		bool g_noBlurManagerLogged = false;
		// What HudFrame saw before this frame's SetState.
		struct HudSample
		{
			bool valid = false;  // both singletons were there
			bool freezeTime = false;
			std::uint32_t blurCount = 0;
		};
		HudSample g_hudSample;
		// What the take took this stretch of typing; the give-back restores only that.
		struct Taken
		{
			bool freeze = false;
			bool blur = false;
		};
		Taken g_taken;
		SKSEMenuFramework::Model::IsAnyBlockingWindowOpenedFuction g_isAnyBlockingWindowOpened = nullptr;

		struct Actions
		{
			bool send = false;
			bool newline = false;
			bool close = false;
			int resendId = 0;
		};

		// Every framework export the DLL uses: AddWindow, RegisterHudElement,
		// IsAnyBlockingWindowOpened, the framework's PushFont, and the export behind each ImGuiMCP::
		// wrapper called below, in Look.cpp and in MarkdownView.cpp (see plugin/extern/README.md,
		// whose table must list the same names). The wrappers call their export without a null
		// check, so Install refuses to register the window unless all of them exist. Keep this list
		// in step with the framework calls in those files.
		constexpr const char* kRequiredExports[] = {
			"AddWindow",
			"igBegin",
			"igBeginChild_Str",
			"igBeginDisabled",
			"igBeginTable",
			"igButton",
			"igCalcTextSize",
			"igDummy",
			"igEnd",
			"igEndChild",
			"igEndDisabled",
			"igEndTable",
			"igGetContentRegionAvail",
			"igGetCursorPosX",
			"igGetCursorScreenPos",
			"igGetFont",
			"igGetFontSize",
			"igGetFrameHeight",
			"igGetFrameHeightWithSpacing",
			"igGetIO",
			"igGetItemRectMax",
			"igGetMainViewport",
			"igGetScrollMaxY",
			"igGetScrollY",
			"igGetWindowDrawList",
			"igGetWindowPos",
			"igGetWindowSize",
			"igInputTextMultiline",
			"igIsItemActive",
			"igIsKeyDown_Nil",
			"igIsKeyPressed_Bool",
			"igIsKeyReleased_Nil",
			"igIsRectVisible_Vec2",
			"igPopClipRect",
			"igPopFont",
			"igPopID",
			"igPopStyleColor",
			"igPopStyleVar",
			"igPushClipRect",
			"igPushFont",
			"igPushID_Int",
			"igPushStyleColor_Vec4",
			"igPushStyleVar_Float",
			"igPushStyleVar_Vec2",
			"igSameLine",
			"igSeparator",
			"igSetCursorScreenPos",
			"igSetKeyboardFocusHere",
			"igSetNextWindowFocus",
			"igSetNextWindowPos",
			"igSetNextWindowSize",
			"igSetScrollHereY",
			"igSmallButton",
			"igSpacing",
			"igTableNextColumn",
			"igTableNextRow",
			"igTextDisabledV",
			"igTextUnformatted",
			"igTextWrappedV",
			"ImDrawList_AddCircle",
			"ImDrawList_AddCircleFilled",
			"ImDrawList_AddLine",
			"ImDrawList_AddRectFilled",
			"ImDrawList_AddText_Vec2",
			"ImGuiIO_ClearInputKeys",
			"IsAnyBlockingWindowOpened",
			"PushFont",
			"RegisterHudElement",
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

		// Both hotkey paths (the input sink and the in-window check) go through this, so one key press
		// seen by both cannot switch to typing and straight back to watching.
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

		// While typing the framework feeds the keyboard to ImGui instead of the game, so the input
		// sink never sees the hotkey; it is read here instead. Escape closes. The hotkey switches to
		// watching on its key-up, and only if it went down while typing: leaving on key-down let the
		// key-up reach the game and other plugins (Community Shaders toggles its performance overlay
		// on F10's key-up). Opening and the switch to typing are on key-down, seen by the sink, and
		// the typing window then keeps the key-up. mayArm is false on the frame that entered typing:
		// ImGui can see that same press as fresh then, and arming on it would make its key-up switch
		// straight back to watching once the debounce has run out (a hold of over 300 ms).
		std::optional<ModeEvent> LeaveKeyPressed(bool mayArm)
		{
			if (im::IsKeyPressed(im::ImGuiKey_Escape, false)) {
				return ModeEvent::Close;
			}
			if (g_hotkeyKey == im::ImGuiKey_None) {
				return std::nullopt;
			}
			if (mayArm && im::IsKeyPressed(g_hotkeyKey, false) && ModifierHeld(g_hotkey.modifier)) {
				g_hotkeyArmed = true;
			}
			if (g_hotkeyArmed && im::IsKeyReleased(g_hotkeyKey)) {
				g_hotkeyArmed = false;
				if (TakeToggleSlot()) {
					return ModeEvent::Hotkey;
				}
			}
			return std::nullopt;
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

		const char* ModeName(Mode mode)
		{
			switch (mode) {
			case Mode::Closed:
				return "closed";
			case Mode::Typing:
				return "typing";
			case Mode::Watching:
				return "watching";
			}
			return "?";
		}

		const char* EventName(ModeEvent event)
		{
			switch (event) {
			case ModeEvent::Hotkey:
				return "hotkey";
			case ModeEvent::Sent:
				return "sent";
			case ModeEvent::Close:
				return "close";
			}
			return "?";
		}

		// Moves g_mode on by `event` and logs it, so the mode history can be read from the log.
		void StepMode(ModeEvent event, const char* reason)
		{
			const auto from = g_mode;
			g_mode = NextMode(from, event);
			spdlog::info("Mode: {} -> {} ({})", ModeName(from), ModeName(g_mode), reason);
		}

		// StepMode, then makes the framework's flags agree with the new mode. BlockUserInput is true
		// only while typing: false lets the game run and hands it the keyboard, mouse and controller,
		// and the input sink then sees the hotkey again (Toggle). The framework re-reads the flag
		// every frame.
		void SwitchMode(ModeEvent event)
		{
			StepMode(event, EventName(event));
			switch (g_mode) {
			case Mode::Typing:
				g_window->BlockUserInput = true;
				g_hotkeyArmed = false;  // the press that switched to typing does not count
				g_typingEntered = true;  // nor may it arm this frame (LeaveKeyPressed)
				// A draft kept through watching or a close: the box would otherwise start at 0 when
				// refocused, and the next key would land before the text.
				g_inputState.cursorToEnd = true;
				g_focusWindow = true;
				g_focusFrames = 3;
				g_scrollToBottom = true;
				g_snapshotDue = true;
				break;
			case Mode::Watching:
				g_window->BlockUserInput = false;
				// From here the framework stops feeding the keyboard to ImGui, so a key still down
				// (Enter, which sent on its key-down) never gets its key-up there. ImGui then kept
				// Enter held: back in typing it auto-repeated a newline every 50 ms, each dropped as
				// not fresh, and the first real Enter only released it (found 2026-11-29 from the
				// Enter diagnostics: "it takes two Enters to send"). The framework does the same
				// when the last window closes (GameLock::SetState, Unlocked).
				if (auto* io = im::GetIO()) {
					im::ImGuiIOManager::ClearInputKeys(io);
				}
				break;
			case Mode::Closed:
				g_window->IsOpen = false;
				g_window->BlockUserInput = false;
				g_model->SetWindowOpen(g_window->IsOpen.load());
				break;
			}
		}

		// Leaving typing goes through the frame without the box (RenderFrame); a later request while
		// one is pending is dropped.
		void RequestLeave(ModeEvent event)
		{
			if (g_leaveStage == 0) {
				g_leaveStage = 1;
				g_leaveEvent = event;
			}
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

		// Placement file I/O. Never throws; a failure is logged once and the window carries on.
		void LoadPlacement()
		{
			try {
				if (const auto directory = SKSE::log::log_directory()) {
					g_placementPath = *directory / "ClaudeChat.window.ini";
					std::ifstream in(g_placementPath, std::ios::binary);
					if (in) {
						std::stringstream text;
						text << in.rdbuf();
						g_savedPlacement = ParsePlacement(text.str());
					}
				}
			} catch (...) {
				g_savedPlacement.reset();
			}
			g_placementSaver = PlacementSaver{ g_savedPlacement };
			if (g_savedPlacement) {
				spdlog::info("Window placement loaded: {:.0f},{:.0f} {:.0f}x{:.0f}", g_savedPlacement->x, g_savedPlacement->y,
					g_savedPlacement->width, g_savedPlacement->height);
			}
		}

		void SavePlacement(const Placement& placement)
		{
			if (g_placementPath.empty()) {
				return;
			}
			try {
				std::ofstream out(g_placementPath, std::ios::binary | std::ios::trunc);
				out << FormatPlacement(placement);
				if (out) {
					return;
				}
			} catch (...) {
			}
			if (!g_placementErrorLogged) {
				g_placementErrorLogged = true;
				spdlog::error("Could not save the window placement (logged once)");
			}
		}

		// Between Begin and End only ImGui calls and reads of g_view: nothing that can throw, so End
		// is always reached. Watching draws the same window see-through and the same size,
		// with the footer greyed out and read-only: the framework gives ImGui no input then, and the
		// flags keep the window from taking clicks or focus should it get some, so nothing in it could be used.
		void DrawWindow(Actions& actions)
		{
			// First, while the framework's default font (the one with the icons) is still current.
			Look::BeginFrame();
			const bool watching = g_mode == Mode::Watching;

			// First use: centred, 45% x 60% of the screen (the framework's font is large by default).
			// Later launches: where it was last left, fitted onto the screen.
			if (const auto viewport = im::GetMainViewport()) {
				if (g_savedPlacement) {
					const auto p = FitPlacement(*g_savedPlacement, viewport->Pos.x, viewport->Pos.y, viewport->Size.x, viewport->Size.y);
					im::SetNextWindowPos(im::ImVec2{ p.x, p.y }, im::ImGuiCond_FirstUseEver, im::ImVec2{ 0.0f, 0.0f });
					im::SetNextWindowSize(im::ImVec2{ p.width, p.height }, im::ImGuiCond_FirstUseEver);
				} else {
					const im::ImVec2 size{ viewport->Size.x * 0.45f, viewport->Size.y * 0.6f };
					const im::ImVec2 centre{ viewport->Pos.x + viewport->Size.x * 0.5f, viewport->Pos.y + viewport->Size.y * 0.5f };
					im::SetNextWindowPos(centre, im::ImGuiCond_FirstUseEver, im::ImVec2{ 0.5f, 0.5f });
					im::SetNextWindowSize(size, im::ImGuiCond_FirstUseEver);
				}
			}
			if (g_focusWindow) {
				im::SetNextWindowFocus();
			}
			im::ImGuiWindowFlags windowFlags = im::ImGuiWindowFlags_NoCollapse;
			im::ImGuiWindowFlags historyFlags = im::ImGuiWindowFlags_None;
			if (watching) {
				// The see-through background (Look::kWatchingBgAlpha) comes from the ThemeScope below.
				windowFlags |= im::ImGuiWindowFlags_NoInputs | im::ImGuiWindowFlags_NoFocusOnAppearing |
				               im::ImGuiWindowFlags_NoBringToFrontOnFocus;
				historyFlags = im::ImGuiWindowFlags_NoInputs;  // a child window does not inherit NoInputs
			}
			bool open = true;
			// The theme wraps Begin and End and is popped after End; the body font is pushed inside
			// Begin and popped before End (the scopes' destruction order). Same pushes in both modes.
			const Look::ThemeScope theme{ watching };
			// No p_open while watching: no X, since nothing in the window can be clicked then.
			const bool shown = im::Begin(kTitle, watching ? nullptr : &open, windowFlags);
			Look::ProbeFaces();  // the first frame only: which fonts loaded (inside the window, before any face)
			{
				const Look::FaceScope body{ Look::Face::Body };
				// Measured in the body font and the theme's frame padding, which the footer is drawn in.
				const float inputHeight = im::GetFrameHeight() * 3.0f;
				// The same in both modes, so the history does not move when typing starts or stops.
				const float footerHeight = inputHeight + im::GetFrameHeightWithSpacing() * 2.0f;
				{
					const auto pos = im::GetWindowPos();
					const auto size = im::GetWindowSize();
					const Placement current{ pos.x, pos.y, size.x, size.y };
					if (g_placementSaver.Observe(current, SteadyMs())) {
						SavePlacement(current);
					}
				}
				if (shown) {
					im::TextDisabled("Status:");
					im::SameLine(0.0f, -1.0f);
					im::TextUnformatted(g_view.status.c_str(), nullptr);
					im::Separator();

					const bool working = g_view.status == kWorkingStatus;
					if (working && !g_working) {
						g_workingSince = SteadyMs();
						g_workingSeed = static_cast<std::uint32_t>(g_workingSince / 7);
					}
					g_working = working;
					if (im::BeginChild("##history", im::ImVec2{ 0.0f, -footerHeight }, im::ImGuiChildFlags_Border, historyFlags)) {
						int index = 0;
						for (const auto& entry : g_view.entries) {
							im::PushID(index++);
							if (entry.kind == EntryKind::User) {
								im::TextDisabled("You (%s)", DeliveryLabel(entry.delivery));
								if (!watching && entry.delivery == Delivery::NotDelivered) {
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
						if (working) {
							// The dots sit in a slot as wide as three, so the seconds after them stay still.
							const auto parts = Working(SteadyMs() - g_workingSince, g_workingSeed);
							im::TextDisabled("%s", parts.verb.c_str());
							im::SameLine(0.0f, 0.0f);
							const float dotsX = im::GetCursorPosX();
							im::TextDisabled("%s", parts.dots.c_str());
							im::SameLine(dotsX + im::CalcTextSize("...").x + im::CalcTextSize(" ").x, -1.0f);
							im::TextDisabled("%s", parts.seconds.c_str());
						}
						// Follow new entries while the view is at the bottom (ImGui's console-demo pattern).
						// Always while watching, which cannot scroll.
						if (watching || g_scrollToBottom || im::GetScrollY() >= im::GetScrollMaxY()) {
							im::SetScrollHereY(1.0f);
						}
					}
					im::EndChild();

					if (watching) {
						// The typing footer, greyed out and read-only, with the draft in the box. A different
						// id from the typing box, so ImGui's state for that one is not touched.
						im::BeginDisabled(true);
						im::InputTextMultiline("##draft", g_input, sizeof g_input, im::ImVec2{ -FLT_MIN, inputHeight },
							im::ImGuiInputTextFlags_ReadOnly, nullptr, nullptr);
						im::Button("Send", im::ImVec2{ 0.0f, 0.0f });
						im::SameLine(0.0f, -1.0f);
						im::Button("Close", im::ImVec2{ 0.0f, 0.0f });
						im::EndDisabled();
						im::SameLine(0.0f, -1.0f);
						im::TextDisabled("Shift+F10 to type");
					} else {
						if (g_focusFrames > 0) {
							im::SetKeyboardFocusHere(0);  // takes effect a frame later, so it is repeated until the box is active
						}
						// EnterReturnsTrue: InputTextMultiline returns true for Ctrl+Enter, which adds a line,
						// and a gamepad "validate", which sends. Plain Enter is handled in InputCallback.
						const im::ImGuiInputTextFlags flags = im::ImGuiInputTextFlags_EnterReturnsTrue |
						                                      im::ImGuiInputTextFlags_CallbackCharFilter |
						                                      im::ImGuiInputTextFlags_CallbackAlways;
						if (im::InputTextMultiline("##message", g_input, sizeof g_input, im::ImVec2{ -FLT_MIN, inputHeight },
								flags, &InputCallback, &g_inputState)) {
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
						im::TextDisabled("Enter sends, Ctrl+Enter adds a line, Shift+F10 watches");
					}
				}
			}
			im::End();

			if (!open) {
				actions.close = true;  // the title bar's close button
			}
			g_focusWindow = false;
			g_scrollToBottom = false;
		}

		// True if the message went out (an empty or blank box sends nothing).
		bool SendText(std::string_view text)
		{
			const auto out = g_model->Send(text);
			if (out) {
				g_bridge->Emit(*out);
				g_snapshotDue = true;
				g_scrollToBottom = true;
			}
			return out.has_value();
		}

		void Apply(const Actions& actions)
		{
			bool sent = false;
			if (g_inputState.captured) {  // Enter: the box kept focus and is already empty
				g_inputState.captured = false;
				sent |= SendText(std::string_view{ g_inputState.capturedText, g_inputState.capturedLen });
			}
			if (actions.send) {  // Send button, gamepad validate: the box has lost focus, so ours is the text
				sent |= SendText(std::string_view{ g_input, std::strlen(g_input) });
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
					sent = true;
				}
				g_focusFrames = 3;  // the button took focus; give it back to the input box
			}
			// A sent message goes back to watching, so the reply can be read while playing. If nothing
			// went out the window stays typing, and the focus frames above put the cursor back.
			if (actions.close) {
				RequestLeave(ModeEvent::Close);
			} else if (sent) {
				RequestLeave(ModeEvent::Sent);
			}
		}

		// The framework pauses and blurs the game while a window that blocks user input is open; this
		// window blocks it only while typing, and cancels the blur then (and the pause too, with
		// kCancelPause on; it is off, so typing pauses). SKSE Menu
		// Framework 3 does this each frame, in order (src/Hooks.cpp, src/GameLock.cpp):
		//   1. ImGui::NewFrame
		//   2. HudManager::Render: every HUD-element callback, so HudFrame below
		//   3. GameLock::SetState: Locked if an open window blocks input, Resume if a window is open
		//      but none blocks, Unlocked if none is open. It acts only on a change: into Locked it sets
		//      Main::freezeTime if its Freeze Time setting is on, and calls IncrementBlurCount once if
		//      its Blur Background setting is on; out of Locked it undoes only what it did.
		//   4. the windows' render functions, so RenderFrame
		// HudFrame records the blur count and the freeze before SetState runs. The take
		// (TakePauseAndBlur, in RenderFrame, after SetState) takes only what SetState put on this
		// frame: a decrement only if the count rose, an unfreeze only if the freeze went from off to
		// on. So with Blur Background off nothing is decremented (the count floors at 0, and the
		// give-back would then leave a blur nothing removes), and if another framework window (such as
		// the F1 menu) locked first, nothing rose and nothing is taken: that window keeps its pause and
		// blur while ours types. The give-back (GiveBack, in HudFrame) runs before SetState unlocks,
		// on the first frame that is not typing, and restores only what was taken: the framework's
		// decrement then cancels the increment. LockUndo decides when; g_taken says what.

		// Main and UIBlurManager are the game's own singletons (Address Library), not the
		// framework's. A null one is logged once and the adjustment skipped.
		template <class T>
		T* GameSingleton(const char* name, bool& logged)
		{
			auto* singleton = T::GetSingleton();
			if (!singleton && !logged) {
				logged = true;
				spdlog::error("{} is not available; the framework's pause and blur are left alone (logged once)", name);
			}
			return singleton;
		}

		// Main::freezeTime at the running game's offset. This build supports SE, AE and VR at once,
		// so the fork's Main.h uses the VR layout (one event-sink base, freezeTime at 0x0E). On SE
		// and AE, Main has a second event-sink base and freezeTime sits at 0x16. The framework uses
		// GetRuntimeData(), which resolves the same way. Reading main->freezeTime directly read a
		// byte of the second vtable pointer on AE: always false, so the freeze was never taken
		// (found in game 2026-11-29: the log said "pause not set" while the world stood still).
		bool& FreezeTime(RE::Main* a_main)
		{
			return REL::RelocateMember<bool>(a_main, 0x16, 0x0E);
		}

		// Whether typing also cancels the framework's pause. Off since 2026-11-29: tried in game,
		// typing with the world frozen is fine, since sending drops to watching and the game runs
		// again; only the blur is unwanted. True brings back the unpaused typing that passed in game
		// the same day (with the FreezeTime offset fix).
		constexpr bool kCancelPause = false;

		// Called at the top of RenderFrame, after the framework's lock. Takes only the rise since
		// HudFrame's sample this frame; a missing sample (a null singleton) takes nothing.
		void TakePauseAndBlur()
		{
			if (!g_lockUndo.InWindow()) {
				return;
			}
			auto* main = GameSingleton<RE::Main>("Main", g_noMainLogged);
			auto* blur = GameSingleton<RE::UIBlurManager>("UIBlurManager", g_noBlurManagerLogged);
			if constexpr (kCancelPause) {
				if (main && g_hudSample.valid && !g_hudSample.freezeTime && FreezeTime(main)) {
					FreezeTime(main) = false;
					g_taken.freeze = true;
				}
			}
			if (blur && g_hudSample.valid && blur->blurCount > g_hudSample.blurCount) {
				blur->DecrementBlurCount();
				g_taken.blur = true;
			}
			if (g_taken.freeze || g_taken.blur) {
				spdlog::info("Pause and blur cancelled (pause {}, blur {})",
					g_taken.freeze ? "taken" : (kCancelPause ? "not set" : "left on"), g_taken.blur ? "taken" : "not added");
			} else {
				spdlog::info("Pause and blur not cancelled: the framework added neither this frame");
			}
		}

		// Called from HudFrame, before SetState, when LockUndo says typing has ended. The blur goes
		// back if it was taken; the freeze goes back if it was taken and another framework window
		// still blocks input (our flags already say not typing, so the export leaves ours out), since
		// SetState then stays Locked and would not freeze again. Its later unlock clears the freeze.
		// Always logs one line, so each "Pause and blur (not) cancelled" line at the start of a
		// stretch of typing pairs with exactly one "Typing ended" line at its end.
		void GiveBack()
		{
			const auto taken = g_taken;
			g_taken = {};
			bool blurBack = false;
			bool pauseBack = false;
			if (taken.blur) {
				if (auto* blur = GameSingleton<RE::UIBlurManager>("UIBlurManager", g_noBlurManagerLogged)) {
					blur->IncrementBlurCount();
					blurBack = true;
				}
			}
			if (taken.freeze && g_isAnyBlockingWindowOpened && g_isAnyBlockingWindowOpened()) {
				if (auto* main = GameSingleton<RE::Main>("Main", g_noMainLogged)) {
					FreezeTime(main) = true;
					pauseBack = true;
				}
			}
			spdlog::info("Typing ended; gave back blur: {}, pause: {}", blurBack ? "yes" : "no", pauseBack ? "yes" : "no");
		}

		void LogHudError(const char* what)
		{
			if (!g_hudErrorLogged) {
				g_hudErrorLogged = true;
				spdlog::error("Chat window HUD callback failed: {} (logged once)", what);
			}
		}

		// The HUD-element callback: runs every frame before the framework's SetState, the window
		// closed or not, so a close the framework makes itself while typing gets back what was taken
		// on the next frame. "Typing" is what SetState will see: open and blocking input. Called from
		// inside the framework's frame; must not throw.
		void __stdcall HudFrame()
		{
			try {
				++g_hudFrames;
				if (!g_window) {
					return;
				}
				const bool typing = g_window->IsOpen.load() && g_window->BlockUserInput.load();
				if (g_lockUndo.FrameStart(typing)) {
					GiveBack();
				}
				// After any give-back, so the sample is what SetState starts from.
				auto* main = GameSingleton<RE::Main>("Main", g_noMainLogged);
				auto* blur = GameSingleton<RE::UIBlurManager>("UIBlurManager", g_noBlurManagerLogged);
				g_hudSample.valid = main && blur;
				g_hudSample.freezeTime = main && FreezeTime(main);
				g_hudSample.blurCount = blur ? blur->blurCount : 0;
			} catch (const std::exception& e) {
				LogHudError(e.what());
			} catch (...) {
				LogHudError("unknown exception");
			}
		}

		void RenderFrame()
		{
			if (!g_window || !g_model || !g_bridge) {
				return;
			}
			// HudFrame runs every frame, the window open or not, so the count has moved by the first
			// render after an open too.
			if (g_hudFrames == g_hudFramesAtRender && !g_hudSkippedLogged) {
				g_hudSkippedLogged = true;
				spdlog::warn("HUD callback skipped: a frame rendered the chat window without it, so the pause and "
				             "blur taken and given back may drift out of balance (logged once)");
			}
			g_hudFramesAtRender = g_hudFrames;
			// First, before the mode logic: the framework has locked by now (see above), and a frame
			// that leaves typing below still counts as typing to SetState until the next frame.
			TakePauseAndBlur();
			// The framework's flag, not our own bookkeeping, says whether the window is open; it stays
			// true while watching, where the reply is on screen and needs no notice.
			g_model->SetWindowOpen(g_window->IsOpen.load());
			if (g_openRequested.exchange(false)) {
				if (g_mode != Mode::Closed) {
					StepMode(ModeEvent::Close, "closed by the framework");  // a close this code never saw
				}
				g_leaveStage = 0;
				g_focusRequested.store(false);
				SwitchMode(ModeEvent::Hotkey);
			}
			if (g_focusRequested.exchange(false) && g_mode == Mode::Watching) {
				SwitchMode(ModeEvent::Hotkey);
			}

			// Leaving typing takes two frames, whether closing or switching to watching. The first
			// draws nothing, so the input box is gone and ImGui stops asking for text input; the
			// framework then turns the game's text entry off while the window still counts as open and
			// takes the keyboard (builds before SKSE Menu Framework 3's 2026-11-04 fix only do it then).
			// The second applies the pending event: a close closes, a switch to watching hands the
			// input back and draws the see-through window. Skipping the box also keeps ImGui from
			// treating Escape as "revert", so a draft survives Escape.
			const bool typingEntered = std::exchange(g_typingEntered, false);
			if (g_mode == Mode::Typing && g_leaveStage == 0) {
				if (const auto event = LeaveKeyPressed(!typingEntered)) {
					RequestLeave(*event);
				}
			}
			if (g_leaveStage == 1) {
				g_leaveStage = 2;
				return;
			}
			if (g_leaveStage == 2) {
				g_leaveStage = 0;
				SwitchMode(g_leaveEvent);
				if (g_mode == Mode::Closed) {
					return;
				}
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
		// Looked up directly too: the header's HudElement class hides the id and its destructor
		// unregisters. Without the HUD callback typing would pause and blur the game, or leave the
		// blur on, so the window is not registered either.
		using SKSEMenuFramework::Model::RegisterHudElementFuction;  // sic: the header's spelling
		const auto registerHudElement = GetMenuFrameworkFunction<RegisterHudElementFuction>("RegisterHudElement");
		if (!registerHudElement) {
			spdlog::error("SKSE Menu Framework lacks export(s) RegisterHudElement; the chat window is not available");
			return false;
		}
		using SKSEMenuFramework::Model::IsAnyBlockingWindowOpenedFuction;
		const auto isAnyBlockingWindowOpened =
			GetMenuFrameworkFunction<IsAnyBlockingWindowOpenedFuction>("IsAnyBlockingWindowOpened");
		if (!isAnyBlockingWindowOpened) {
			spdlog::error("SKSE Menu Framework lacks export(s) IsAnyBlockingWindowOpened; the chat window is not available");
			return false;
		}
		g_model = &model;
		g_bridge = &bridge;
		g_hotkey = hotkey;
		g_isAnyBlockingWindowOpened = isAnyBlockingWindowOpened;
		g_hotkeyKey = ToImGuiKey(hotkey.key);
		LoadPlacement();
		const auto window = addWindow(&Render);
		if (!window) {
			spdlog::error("SKSE Menu Framework returned no window; the chat window is not available");
			return false;
		}
		window->BlockUserInput = false;  // closed; Toggle sets it as it opens the window for typing
		g_window = window;
		// After g_window is set, which HudFrame reads; the window is closed, so the first frames
		// see nothing to undo.
		g_hudElementId = registerHudElement(&HudFrame);
		spdlog::info("Registered window \"{}\" and HUD element {} with SKSE Menu Framework", kTitle, g_hudElementId);
		if (g_hotkeyKey == im::ImGuiKey_None) {
			spdlog::info("Hotkey 0x{:02X} is not an F-key, Pause or Scroll Lock, so it opens the window and switches "
			             "it to typing but cannot switch back to watching; sending does, and Escape or the Close "
			             "button closes it",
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
		if (!g_window || !g_model) {
			return;
		}
		// The framework's own flags, not g_mode (render thread): open and not blocking input is
		// watching. While typing the framework keeps the keyboard from this sink, and the window reads
		// the hotkey's key-up itself (LeaveKeyPressed); a call here then is ignored and does not take
		// the toggle slot that key-up needs.
		const bool open = g_window->IsOpen.load();
		if (open && g_window->BlockUserInput.load()) {
			return;
		}
		if (!TakeToggleSlot()) {
			return;
		}
		if (open) {
			g_focusRequested.store(true);
			return;
		}
		g_openRequested.store(true);
		g_window->BlockUserInput = true;  // before IsOpen, so the framework never sees it open and watching
		g_window->IsOpen = true;
		g_model->SetWindowOpen(g_window->IsOpen.load());
	}
}
