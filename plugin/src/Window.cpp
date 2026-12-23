#include "Window.h"

#include "ChatMode.h"
#include "Clock.h"
#include "Command.h"
#include "EnterKey.h"
#include "HotkeyHold.h"
#include "LockUndo.h"
#include "Look.h"
#include "MarkdownView.h"
#include "Placement.h"
#include "SoftWrap.h"
#include "Title.h"
#include "Welcome.h"
#include "Working.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

// The v3 header looks the framework DLL up on first use and caches each function pointer in a
// function-local static, so nothing in this file may call into it before kPostLoad. (Look.h
// includes it too.)
#include <SKSEMenuFramework.h>

#include <windows.h>

namespace SkyChat::Window
{
  namespace
  {
    namespace im = ImGuiMCP;
    using Clock = std::chrono::steady_clock;

    constexpr std::size_t kInputBytes = std::size_t{ 16 } * 1024;
    constexpr int64_t kToggleDebounceMs = 300;
    constexpr auto kSnapshotInterval = std::chrono::milliseconds{ 100 };

    // Set once in Install (kPostLoad), read afterwards.
    ChatModel* g_model = nullptr;
    Link* g_link = nullptr;
    SKSEMenuFramework::Model::WindowInterface* g_window = nullptr;
    HotkeyConfig g_hotkey;
    im::ImGuiKey g_hotkeyKey = im::ImGuiKey_None; // None: the hotkey cannot leave typing from inside

    // Shared between the hotkey's input sink and the render function.
    std::atomic<bool> g_openRequested{ false };
    std::atomic<bool> g_focusRequested{ false }; // the hotkey while watching: switch to typing
    std::atomic<int64_t> g_lastToggleMs{ std::numeric_limits<int64_t>::min() / 2 };

    // Render thread only.
    struct InputState
    {
      bool sendOnEnter = false; // the char filter saw a fresh Enter press
      bool captured = false;    // the frame's callback moved the text out of the box
      bool cursorToEnd = false; // Ctrl+Enter added a line, or typing began again; the box starts at 0 when refocused
      std::size_t capturedLen = 0;
      char capturedText[kInputBytes] = {}; // as the last re-flow left it, soft breaks and all
      // The soft wrap (spec section 6): the box's text width in the body face, set each frame
      // before the box is drawn, and whether the next re-flow must redo every line (the font
      // changed, so the same width measures differently).
      float wrapWidth = 1.0f;
      bool forceReflow = true;
    };
    char g_input[kInputBytes] = {};
    InputState g_inputState;
    // The draft's soft breaks (SoftWrap.h). Re-flowed in InputCallback while the box is active
    // (ImGui edits its own copy of the text then) and on g_input directly while it is not.
    SoftWrap g_softWrap;
    bool g_boxActive = false; // the typing box was active at the end of the last frame it was drawn
    // The body face the draft was last wrapped in; a change forces a re-flow.
    float g_wrapFontSize = -1.0f;
    const void* g_wrapFont = nullptr;
    // What is drawn. Can go stale when the framework closes the window itself, which this code
    // never sees; the open request resets it. The input sink reads the framework's flags instead.
    Mode g_mode = Mode::Closed;
    int g_leaveStage = 0; // leaving typing: 0 not; 1 skip a frame; 2 apply g_leaveEvent (see RenderFrame)
    ModeEvent g_leaveEvent = ModeEvent::Close;
    std::optional<ModeEvent> g_commandLeave; // /close or /return: leave once the send key is up (LeaveKeyPressed)
    HotkeyHold g_hotkeyHold;                 // whether the hotkey's key-up hides the window (LeaveKeyPressed)
    bool g_focusWindow = false;              // bring the window to the front: it has just switched to typing
    int g_focusFrames = 0;                   // frames left in which to put keyboard focus on the input box
    bool g_scrollToBottom = false;
    // The history pane at the end of the last frame it was drawn: its height, and whether it was
    // at (or sent to) the bottom. A change of height keeps a view that was at the bottom there.
    float g_historyHeight = -1.0f;
    bool g_historyAtBottom = true;
    bool g_historyEmpty = true; // it had no entries then: the first one is scrolled to
    bool g_snapshotDue = true;
    Clock::time_point g_lastSnapshot{};
    ChatModel::View g_view;
    std::string g_title = WindowTitle(std::nullopt); // made with each snapshot
    // The connection request the request banner shows (the link's gate), taken with each
    // snapshot, and the banner's text; empty with no request.
    std::optional<LinkGate::Request> g_request;
    std::string g_requestText;
    // Where the window was last left (Placement.h), in SkyChat.window.ini next to the log:
    // outside the game's Data folder, so a mod manager never sees it.
    std::filesystem::path g_placementPath;
    std::optional<Placement> g_savedPlacement;
    PlacementSaver g_placementSaver{ std::nullopt };
    int g_fontPercent = kDefaultFontPercent; // saved with the placement
    bool g_placementErrorLogged = false;
    // The working line (Working.h): when this window first saw "Claude is working", the verb
    // seed, and this frame's parts (made in UpdateWorking, before Begin, since they allocate).
    constexpr std::string_view kWorkingStatus = "Claude is working"; // the relay's status text
    bool g_working = false;
    int64_t g_workingSince = 0;
    std::uint32_t g_workingSeed = 0;
    WorkingParts g_workingParts;
    bool g_renderErrorLogged = false;
    // The welcome above the history and /help below it (Welcome.h). The help shows while the entry it was
    // asked under is the last one (LastEntryKey), so the next message takes its place.
    std::vector<HelpRow> g_helpRows; // made in Install, for the configured hotkey
    std::optional<int> g_helpAfter;
    bool g_helpAsked = false;  // /help was sent: the next snapshot says which entry it comes after
    bool g_helpScroll = false; // and this frame scrolls to its end

    // The history's drawing state, made in RefreshView (outside Begin/End) when a snapshot is
    // taken, so the render path only reads it and never allocates.
    // Each entry's time label ("11:17 PM"), or empty for no time row: above every user message and
    // above the first reply of a turn. Parallel to g_view.entries (empty if it could not be made).
    std::vector<std::string> g_times;
    // The reply ids in g_view, ascending: the replies that leave the history are diffed out of it,
    // and their Markdown layouts forgotten.
    std::vector<int> g_replyIds;
    // A measured height that is not a Markdown layout: a user box's text (key: the message id) and
    // a reply's answer chips (key: minus the reply id). RefreshView adds a key for each in the
    // view and drops the rest, so the render path only finds and writes. A height of -1 is unknown.
    struct Measured
    {
      float width = -1.0f;
      float fontSize = -1.0f;
      float height = -1.0f;
    };
    std::unordered_map<int, Measured> g_measured;
    MarkdownView g_markdown;

    // Undoing the framework's blur while typing (LockUndo.h). Render thread only: the
    // HUD-element callback and the window's render both run inside the framework's frame.
    LockUndo g_lockUndo;
    int64_t g_hudElementId = 0; // kept, never unregistered: the window lives as long as the game
    bool g_hudErrorLogged = false;
    // HudFrame counts its frames; RenderFrame checks the count moved since its last render. If
    // it did not, a frame ran without HudFrame, so neither its give-back nor its sample happened,
    // and the take and give-back may no longer balance.
    std::uint64_t g_hudFrames = 0;
    std::uint64_t g_hudFramesAtRender = 0;
    bool g_hudSkippedLogged = false;
    bool g_noBlurManagerLogged = false;
    // What HudFrame saw before this frame's SetState.
    struct HudSample
    {
      bool valid = false; // the blur manager was there
      std::uint32_t blurCount = 0;
    };
    HudSample g_hudSample;
    bool g_blurTaken = false; // the blur was taken this stretch of typing, so it is given back

    struct Actions
    {
      bool send = false;
      bool newline = false;
      bool close = false;
      int resendId = 0;
      struct Choice
      {
        int replyId = 0; // 0: no answer chip was clicked (reply ids start at 1)
        std::size_t option = 0;
      } choose;
      int decision = 0; // the request banner: 1 Allow, -1 Refuse, 0 neither clicked
    };

    // Every framework export the DLL uses: AddWindow, RegisterHudElement, the framework's PushFont, and the export behind each ImGuiMCP::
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
      "igGetIO",
      "igGetItemRectMax",
      "igGetMainViewport",
      "igGetScrollMaxY",
      "igGetScrollY",
      "igGetStyle",
      "igGetWindowDrawList",
      "igGetWindowPos",
      "igGetWindowSize",
      "igInputTextMultiline",
      "igInvisibleButton",
      "igIsItemActive",
      "igIsItemHovered",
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
      "igSetCursorScreenPos",
      "igSetKeyboardFocusHere",
      "igSetNextWindowFocus",
      "igSetNextWindowPos",
      "igSetNextWindowSize",
      "igSetScrollHereY",
      "igSmallButton",
      "igTableNextColumn",
      "igTableNextRow",
      "igTextDisabledV",
      "igTextUnformatted",
      "igTextWrappedV",
      "ImDrawList_AddCircle",
      "ImDrawList_AddCircleFilled",
      "ImDrawList_AddLine",
      "ImDrawList_AddRect",
      "ImDrawList_AddRectFilled",
      "ImDrawList_AddText_FontPtr",
      "ImDrawList_AddText_Vec2",
      "ImGuiIO_ClearInputKeys",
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
    // seen by both cannot open the window and hide it straight away.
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
      if (scanCode >= 0x3B && scanCode <= 0x44) { // F1..F10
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

    // Whether the hotkey is physically down now, for the keys ToImGuiKey knows. Not from ImGui,
    // which hears of a key-down a frame or more late.
    bool HotkeyDown()
    {
      int key = 0;
      if (g_hotkey.key >= 0x3B && g_hotkey.key <= 0x44) { // F1..F10
        key = VK_F1 + static_cast<int>(g_hotkey.key - 0x3B);
      } else if (g_hotkey.key == 0x57) {
        key = VK_F11;
      } else if (g_hotkey.key == 0x58) {
        key = VK_F12;
      } else if (g_hotkey.key == 0x46) {
        key = VK_SCROLL;
      } else if (g_hotkey.key == 0xC5) {
        key = VK_PAUSE;
      }
      return key != 0 && (GetAsyncKeyState(key) & 0x8000) != 0;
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
    // sink never sees the hotkey; it is read here instead. Escape switches to watching. The hotkey
    // hides the window, on its key-up, and only if it went down while typing (HotkeyHold.h says
    // why). Opening and the switch to typing are on key-down, seen by the sink, and the typing
    // window then keeps the key-up. A command that leaves waits for the key-up of what sent it
    // (Enter, or on a gamepad ImGui's two sending buttons, A and Y) in the same way, so that the
    // game does not see that key.
    std::optional<ModeEvent> LeaveKeyPressed()
    {
      if (im::IsKeyPressed(im::ImGuiKey_Escape, false)) {
        return ModeEvent::Escape;
      }
      if (g_commandLeave && !im::IsKeyDown(im::ImGuiKey_Enter) && !im::IsKeyDown(im::ImGuiKey_KeypadEnter) &&
          !im::IsKeyDown(im::ImGuiKey_GamepadFaceDown) && !im::IsKeyDown(im::ImGuiKey_GamepadFaceUp)) {
        return std::exchange(g_commandLeave, std::nullopt);
      }
      if (g_hotkeyKey == im::ImGuiKey_None) {
        return std::nullopt;
      }
      const bool pressed = im::IsKeyPressed(g_hotkeyKey, false) && ModifierHeld(g_hotkey.modifier);
      if (g_hotkeyHold.Step(HotkeyDown(), pressed, im::IsKeyReleased(g_hotkeyKey)) && TakeToggleSlot()) {
        return ModeEvent::Hotkey;
      }
      return std::nullopt;
    }

    // Ctrl+Up and Ctrl+Down, repeating while held. In the box ImGui only scrolls a long draft on them.
    void StepFontSize()
    {
      if (!im::IsKeyDown(im::ImGuiMod_Ctrl)) {
        return;
      }
      const bool up = im::IsKeyPressed(im::ImGuiKey_UpArrow, true);
      if (!up && !im::IsKeyPressed(im::ImGuiKey_DownArrow, true)) {
        return;
      }
      g_fontPercent = StepFontPercent(g_fontPercent, up);
      g_scrollToBottom = g_scrollToBottom || g_historyAtBottom; // the history changes height
    }

    bool EnterPressed(bool repeat)
    {
      return im::IsKeyPressed(im::ImGuiKey_Enter, repeat) || im::IsKeyPressed(im::ImGuiKey_KeypadEnter, repeat);
    }

    // The width of a run of the draft in the current font, which is the face the box draws with.
    float MeasureRun(std::string_view run)
    {
      return im::CalcTextSize(run.data(), run.data() + run.size(), false, -1.0f).x;
    }

    // Re-flows the draft text[0, length) in place at state.wrapWidth (SoftWrap.h): swaps only ' '
    // and soft '\n', so the length, cursor and selection stay valid. True if any byte changed. A
    // forced re-flow (the font changed) first unwraps at an unbounded width, since Reflow skips a
    // text and width it has just seen. Never throws: a failure leaves the rest of the text as it is.
    bool ReflowDraft(char* text, std::size_t length, InputState& state) noexcept
    {
      bool changed = false;
      try {
        const SoftWrap::Measure measure{ &MeasureRun };
        const std::span<char> span{ text, length };
        if (state.forceReflow) {
          changed = g_softWrap.Reflow(span, std::numeric_limits<float>::infinity(), measure);
          state.forceReflow = false;
        }
        changed = g_softWrap.Reflow(span, state.wrapWidth, measure) || changed;
      } catch (...) {}
      return changed;
    }

    // Enter sends; Shift+Enter adds a line at the cursor, and Ctrl+Enter one at the end (Apply).
    // Community Shaders opens its Effects 11 editor on Shift+Enter; KeyGuard keeps typed keys from
    // it. ImGui's multi-line box inserts '\n' on Enter and passes it through the char filter first,
    // so without Shift the filter swallows it and marks the text for sending. Both act on a fresh
    // press only (OnNewlineChar). Later in the same InputTextMultiline call,
    // the frame's callback re-flows the text, then hands it over and empties the box's own buffer:
    // while the box is active ImGui ignores changes to ours. Called from inside the framework's
    // ImGui; must not throw.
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
        switch (OnNewlineChar(EnterPressed(true), EnterPressed(false), im::IsKeyDown(im::ImGuiMod_Shift))) {
        case NewlineAction::Send:
          state->sendOnEnter = true;
          return 1; // discard the newline
        case NewlineAction::Drop:
          return 1;
        case NewlineAction::Keep:
          break;
        }
        return 0;
      }
      // While the box is active ImGui 1.90.8 calls back once a frame after the keys: with
      // CallbackEdit on a frame that edited the text, CallbackAlways on any other. Both do the
      // frame's work.
      if ((data->EventFlag != im::ImGuiInputTextFlags_CallbackAlways &&
              data->EventFlag != im::ImGuiInputTextFlags_CallbackEdit) ||
          !data->Buf) {
        return 0;
      }
      if (state->cursorToEnd) {
        state->cursorToEnd = false;
        data->CursorPos = data->SelectionStart = data->SelectionEnd = data->BufTextLen;
      }
      // The soft wrap, on ImGui's copy of the text. When bytes changed ImGui must re-read the
      // buffer; the cursor and selection offsets it hands back stay valid.
      const int length = std::clamp(data->BufTextLen, 0, std::max(data->BufSize - 1, 0));
      if (ReflowDraft(data->Buf, static_cast<std::size_t>(length), *state)) {
        data->BufDirty = true;
      }
      if (state->sendOnEnter) {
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
      case ModeEvent::Escape:
        return "escape";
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
      g_commandLeave.reset();
      g_boxActive = false; // a switch goes through a frame without the box, which ImGui then deactivates
      switch (g_mode) {
      case Mode::Typing:
        g_window->BlockUserInput = true;
        g_hotkeyHold.Entered(); // the press that switched to typing does not count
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
        // (Escape, which switches on its key-down) never gets its key-up there, and ImGui
        // keeps it held. Seen with a held Enter on 2026-11-29: back in typing it
        // auto-repeated a newline every 50 ms, each dropped as not fresh, and the first real
        // Enter only released it. The framework does the same when the last window closes
        // (GameLock::SetState, Unlocked).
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

    // Makes the history's drawing state for a new snapshot (see g_times). Outside Begin/End; a
    // failure leaves the history without time rows and with nothing forgotten this time.
    void PrepareHistory() noexcept
    {
      try {
        const auto& entries = g_view.entries;
        g_times.assign(entries.size(), std::string{});
        std::vector<int> replyIds;
        std::vector<int> keys; // g_measured's keys for this view, ascending once sorted
        replyIds.reserve(entries.size());
        keys.reserve(entries.size());
        for (std::size_t i = 0; i < entries.size(); ++i) {
          const auto& entry = entries[i];
          if (entry.kind == EntryKind::User) {
            g_times[i] = ClockLabel(entry.at);
            keys.push_back(entry.id);
            continue;
          }
          if (i == 0 || entries[i - 1].kind == EntryKind::User) {
            g_times[i] = ClockLabel(entry.at); // the first reply of a turn
          }
          replyIds.push_back(entry.id);
          if (!entry.options.empty()) {
            keys.push_back(-entry.id);
          }
        }
        std::ranges::sort(replyIds);
        std::ranges::sort(keys);
        // The replies that left the 200-entry history.
        std::vector<int> gone;
        std::ranges::set_difference(g_replyIds, replyIds, std::back_inserter(gone));
        for (const int id : gone) {
          g_markdown.Forget(id);
        }
        g_replyIds = std::move(replyIds);
        std::erase_if(g_measured, [&](const auto& item) { return !std::ranges::binary_search(keys, item.first); });
        for (const int key : keys) {
          g_measured.try_emplace(key);
        }
      } catch (...) {
        g_times.clear();
      }
    }

    // A message's id, minus a reply's (both from 1), or 0 with no history: the last entry's.
    int LastEntryKey()
    {
      if (g_view.entries.empty()) {
        return 0;
      }
      const auto& last = g_view.entries.back();
      return last.kind == EntryKind::User ? last.id : -last.id;
    }

    void RefreshView()
    {
      const auto now = Clock::now();
      if (g_snapshotDue || now - g_lastSnapshot >= kSnapshotInterval) {
        g_view = g_model->Snapshot();
        g_title = WindowTitle(g_view.connected ? g_link->Gate().AllowedName() : std::nullopt);
        g_request = g_link->Gate().Pending();
        g_requestText.clear();
        if (g_request) {
          g_requestText = g_request->replaces.empty() ? "A Claude session wants to connect: " + g_request->name :
                                                        g_request->name + " wants to take over from " + g_request->replaces;
        }
        g_lastSnapshot = now;
        g_snapshotDue = false;
        if (std::exchange(g_helpAsked, false)) {
          g_helpAfter = LastEntryKey();
          g_helpScroll = true;
        }
        PrepareHistory();
      }
    }

    // The working line's state and parts for this frame. Outside Begin/End: Working allocates.
    void UpdateWorking()
    {
      const bool working = g_view.status == kWorkingStatus;
      if (working && !g_working) {
        g_workingSince = SteadyMs();
        g_workingSeed = static_cast<std::uint32_t>(g_workingSince / 7);
      }
      g_working = working;
      if (working) {
        g_workingParts = Working(SteadyMs() - g_workingSince, g_workingSeed);
      }
    }

    // Placement file I/O. Never throws; a failure is logged once and the window carries on.
    void LoadPlacement()
    {
      try {
        if (const auto directory = SKSE::log::log_directory()) {
          g_placementPath = *directory / "SkyChat.window.ini";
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
        g_fontPercent = g_savedPlacement->fontPercent;
        spdlog::info("Window placement loaded: {:.0f},{:.0f} {:.0f}x{:.0f}, text at {}%", g_savedPlacement->x,
            g_savedPlacement->y, g_savedPlacement->width, g_savedPlacement->height, g_fontPercent);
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
      } catch (...) {}
      if (!g_placementErrorLogged) {
        g_placementErrorLogged = true;
        spdlog::error("Could not save the window placement (logged once)");
      }
    }

    // ---------------------------------------------------------------------------------------
    // The history (spec section 3): user boxes, replies on a timeline, answer chips and the
    // working line. Render path: ImGui calls and reads of g_view and the state RefreshView made.
    // ---------------------------------------------------------------------------------------

    class ColourScope
    {
    public:
      explicit ColourScope(const im::ImVec4& colour) noexcept { im::PushStyleColor(im::ImGuiCol_Text, colour); }
      ~ColourScope() { im::PopStyleColor(1); }
      ColourScope(const ColourScope&) = delete;
      ColourScope& operator=(const ColourScope&) = delete;
    };

    class IdScope
    {
    public:
      explicit IdScope(int id) noexcept { im::PushID(id); }
      ~IdScope() { im::PopID(); }
      IdScope(const IdScope&) = delete;
      IdScope& operator=(const IdScope&) = delete;
    };

    constexpr const char* kStar = "\xEF\x81\xA9"; // FontAwesome's asterisk, U+F069, in the Icons face

    // Measures in multiples of the body face's size, so they follow the font; "px" ones are pixels.
    constexpr float kGutter = 1.1f; // the replies' text and the working verb, right of the timeline
    constexpr float kDotX = 0.4f;   // the timeline's dots and the star, from the pane's left
    constexpr float kDotRadius = 0.12f;
    constexpr float kTimelinePx = 1.5f; // the line joining consecutive replies' dots
    constexpr float kBoxPad = 0.4f;     // inside a user box
    constexpr float kRoundingPx = 6.0f; // user boxes and chips
    constexpr float kEntryGap = 0.35f;  // below each entry
    constexpr float kRowGap = 0.6f;     // the least room between a delivery state and the time
    constexpr float kChipPadX = 0.45f;
    constexpr float kChipPadY = 0.2f;
    constexpr float kChipGap = 0.3f;      // between chips, across and down
    constexpr float kChipBorderPx = 1.5f; // the chosen chip's accent border
    constexpr int64_t kPulseMs = 1200;    // the star's pulse
    constexpr float kPanelPad = 0.6f;     // inside the welcome and the help
    constexpr float kPanelGap = 0.5f;     // between their parts and columns, and below them
    constexpr float kPanelWhatMin = 8.0f; // the least width for the descriptions beside the keys
    constexpr float kPanelBorderPx = 1.5f;

    im::ImU32 U32(const im::ImVec4& colour)
    {
      return Look::ToU32(colour);
    }

    // A box in the history (the user's own message, an answer button): see-through while watching,
    // like the window behind it, so it does not stand out solid over the game. Render thread;
    // g_watchingFrame is set at the top of each frame.
    bool g_watchingFrame = false;
    im::ImU32 Fill(im::ImVec4 colour)
    {
      if (g_watchingFrame) {
        colour.w *= Look::kWatchingBgAlpha;
      }
      return Look::ToU32(colour);
    }

    bool Visible(im::ImVec2 min, float width, float height)
    {
      return im::IsRectVisible(min, im::ImVec2{ min.x + width, min.y + height });
    }

    // The row above a user message or the first reply of a turn: the time right-aligned in dim
    // text and, for a user message, its delivery state on the left, with Resend while typing if it
    // was not delivered. As tall as one line of text, drawn or not.
    void DrawTimeRow(const Entry& entry, const char* time, float width, bool watching, Actions& actions) noexcept
    {
      const float lineHeight = im::GetFontSize();
      const auto start = im::GetCursorScreenPos();
      const bool user = entry.kind == EntryKind::User;
      const bool resend = user && !watching && entry.delivery == Delivery::NotDelivered;
      if (!resend && !Visible(start, width, lineHeight)) {
        im::Dummy(im::ImVec2{ 0.0f, lineHeight });
        return;
      }
      const float startLocalX = im::GetCursorPosX();
      const char* delivery = user ? DeliveryLabel(entry.delivery) : "";
      const bool left = *delivery != '\0';
      float leftEnd = start.x;
      if (left) {
        im::TextDisabled("%s", delivery); // TextDisabled is kDim in the theme
        if (resend) {
          im::SameLine(0.0f, -1.0f);
          if (im::SmallButton("Resend")) {
            actions.resendId = entry.id;
          }
        }
        leftEnd = im::GetItemRectMax().x;
      }
      if (*time == '\0') {
        if (!left) {
          im::Dummy(im::ImVec2{ 0.0f, lineHeight });
        }
        return;
      }
      const float timeWidth = im::CalcTextSize(time, nullptr, false, -1.0f).x;
      float x = std::max(start.x + width - timeWidth, start.x);
      if (left) {
        x = std::max(x, leftEnd + std::floor(kRowGap * lineHeight));
        im::SameLine(startLocalX + (x - start.x), 0.0f);
      } else {
        im::SetCursorScreenPos(im::ImVec2{ x, start.y });
      }
      im::TextDisabled("%s", time);
    }

    // A user message: a full-width rounded box with its text wrapped inside. The text's height is
    // kept in g_measured; off screen the box is a Dummy of the last known height.
    void DrawUserBox(const Entry& entry, float width) noexcept
    {
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const float pad = std::floor(kBoxPad * body);
      const float textWidth = std::max(width - 2.0f * pad, 1.0f);
      const auto found = g_measured.find(entry.id);
      Measured* const measured = found != g_measured.end() ? &found->second : nullptr;
      float textHeight = measured ? measured->height : -1.0f;
      if (textHeight >= 0.0f && !Visible(top, width, textHeight + 2.0f * pad)) {
        im::Dummy(im::ImVec2{ width, textHeight + 2.0f * pad });
        return;
      }
      const char* begin = entry.text.data();
      const char* end = begin + entry.text.size();
      if (!measured || measured->height < 0.0f || measured->width != width || measured->fontSize != body) {
        textHeight = im::CalcTextSize(begin, end, false, textWidth).y;
        if (measured) {
          *measured = Measured{ width, body, textHeight };
        }
      }
      const float height = textHeight + 2.0f * pad;
      auto* const list = im::GetWindowDrawList();
      im::ImDrawListManager::AddRectFilled(
          list, top, im::ImVec2{ top.x + width, top.y + height }, Fill(Look::kBox), kRoundingPx, 0);
      // Wrapped as CalcTextSize measured it (the same word wrap), in the body face.
      im::ImDrawListManager::AddText(
          list, im::GetFont(), body, im::ImVec2{ top.x + pad, top.y + pad }, U32(Look::kText), begin, end, textWidth, nullptr);
      im::Dummy(im::ImVec2{ width, height });
    }

    // A reply: no label; a dim dot in the gutter at its first line, a line up to the previous
    // reply's dot when the entry before was a reply too, and the text past the gutter, drawn by
    // the Markdown view (plain if it did not parse). Off screen it is a Dummy of its cached height,
    // or of the last built height after a resize; only a visible or never-built reply is drawn.
    // Returns the dot's y.
    float DrawReply(const Entry& entry, float width, std::optional<float> previousDot) noexcept
    {
      auto* const list = im::GetWindowDrawList();
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const float gutter = std::floor(kGutter * body);
      const float textWidth = std::floor(std::max(width - gutter, 1.0f));
      const float radius = kDotRadius * body;
      const im::ImVec2 dot{ std::floor(top.x + kDotX * body) + 0.5f, std::floor(top.y + 0.5f * body) + 0.5f };
      // The dot and the line up from it, only when the span from the previous dot (or the dot
      // alone) is on screen: a long history then adds nothing to the draw list for them. With
      // one end on screen both are drawn whole and clipped, so the line still joins up.
      const float halfWidth = std::max(radius, 0.5f * kTimelinePx);
      const float spanTop = (previousDot ? *previousDot : dot.y) - radius;
      if (im::IsRectVisible(im::ImVec2{ dot.x - halfWidth, spanTop }, im::ImVec2{ dot.x + halfWidth, dot.y + radius })) {
        if (previousDot) {
          im::ImDrawListManager::AddLine(list, im::ImVec2{ dot.x, *previousDot + radius }, im::ImVec2{ dot.x, dot.y - radius },
              U32(Look::kPanel), kTimelinePx);
        }
        im::ImDrawListManager::AddCircleFilled(list, dot, radius, U32(Look::kDim), 0);
      }
      im::SetCursorScreenPos(im::ImVec2{ top.x + gutter, top.y });
      if (entry.doc) {
        float height = g_markdown.CachedHeight(entry.id, textWidth);
        if (height < 0.0f) {
          height = g_markdown.EstimatedHeight(entry.id);
        }
        if (height >= 0.0f && !Visible(top, width, height)) {
          im::Dummy(im::ImVec2{ textWidth, height });
        } else {
          g_markdown.Draw(entry.id, *entry.doc, entry.text, textWidth);
        }
      } else {
        im::TextWrapped("%s", entry.text.c_str());
      }
      return dot.y;
    }

    // A reply's answer chips: rounded boxes in a row that wraps, under the reply and past the
    // gutter. Drawn only on the last entry or a reply with a choice (DrawHistory decides, so the
    // row is there or not alike on and off screen). Clickable only when `enabled` (typing, the
    // last entry, nothing chosen); a click sets actions.choose. The chosen chip keeps an accent
    // border; disabled chips' text goes dim. Off screen (and not enabled) the row is a Dummy of
    // its height as last measured at this width and font size, so it is as tall as the row
    // drawn; otherwise it is drawn, which measures it again.
    void DrawChips(const Entry& entry, float width, bool enabled, Actions& actions) noexcept
    {
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const auto found = g_measured.find(-entry.id);
      Measured* const measured = found != g_measured.end() ? &found->second : nullptr;
      if (!enabled && measured && measured->height >= 0.0f && measured->width == width && measured->fontSize == body &&
          !Visible(top, width, measured->height)) {
        im::Dummy(im::ImVec2{ width, measured->height });
        return;
      }
      auto* const list = im::GetWindowDrawList();
      const im::ImFont* font = im::GetFont();
      const float gutter = std::floor(kGutter * body);
      const float left = top.x + gutter;
      const float right = std::max(top.x + width, left + 1.0f);
      const float padX = std::floor(kChipPadX * body);
      const float padY = std::floor(kChipPadY * body);
      const float chipHeight = body + 2.0f * padY;
      const float gap = std::floor(kChipGap * body);
      float x = left;
      float y = top.y;
      for (std::size_t i = 0; i < entry.options.size(); ++i) {
        const auto& label = entry.options[i];
        const char* begin = label.data();
        const char* end = begin + label.size();
        // A label too long for the pane is clipped at the chip's padding.
        const float chipWidth =
            std::clamp(std::ceil(im::CalcTextSize(begin, end, false, -1.0f).x) + 2.0f * padX, 1.0f, right - left);
        if (x > left && x + chipWidth > right) {
          x = left;
          y += chipHeight + gap;
        }
        const im::ImVec2 min{ x, y };
        const im::ImVec2 max{ x + chipWidth, y + chipHeight };
        im::SetCursorScreenPos(min);
        bool hovered = false;
        if (enabled) {
          const IdScope id{ static_cast<int>(i) };
          if (im::InvisibleButton("##chip", im::ImVec2{ chipWidth, chipHeight }, 0)) {
            actions.choose = Actions::Choice{ entry.id, i };
          }
          hovered = im::IsItemHovered(0);
        } else {
          im::Dummy(im::ImVec2{ chipWidth, chipHeight });
        }
        const bool chosen = entry.chosen >= 0 && static_cast<std::size_t>(entry.chosen) == i;
        im::ImDrawListManager::AddRectFilled(list, min, max, Fill(hovered ? Look::kBoxHover : Look::kBox), kRoundingPx, 0);
        if (chosen) {
          im::ImDrawListManager::AddRect(list, min, max, U32(Look::kAccent), kRoundingPx, 0, kChipBorderPx);
        }
        const im::ImVec4 clip{ min.x + padX, min.y, max.x - padX, max.y };
        im::ImDrawListManager::AddText(list, font, body, im::ImVec2{ min.x + padX, min.y + padY },
            U32(enabled || chosen ? Look::kText : Look::kDim), begin, end, 0.0f, &clip);
        x += chipWidth + gap;
      }
      const float height = y + chipHeight - top.y;
      if (measured) {
        *measured = Measured{ width, body, height };
      }
      // One item for the row, as tall as the Dummy drawn for it off screen.
      im::SetCursorScreenPos(top);
      im::Dummy(im::ImVec2{ width, height });
    }

    // The working line: the accent star in the gutter, pulsing, then the verb in bold and the
    // seconds in faint text (g_workingParts, made in UpdateWorking).
    void DrawWorkingLine() noexcept
    {
      auto* const list = im::GetWindowDrawList();
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      {
        const Look::FaceScope icons{ Look::Face::Icons };
        const float starWidth = im::CalcTextSize(kStar, nullptr, false, -1.0f).x;
        const float starHeight = im::GetFontSize();
        const float phase = static_cast<float>(SteadyMs() % kPulseMs) / static_cast<float>(kPulseMs);
        const float pulse = 0.5f + 0.5f * std::sin(phase * 2.0f * std::numbers::pi_v<float>);
        auto colour = Look::kAccent;
        colour.w = 0.45f + 0.55f * pulse;
        im::ImDrawListManager::AddText(list,
            im::ImVec2{ std::floor(top.x + kDotX * body - starWidth * 0.5f), std::floor(top.y + (body - starHeight) * 0.5f) },
            U32(colour), kStar, nullptr);
      }
      im::SetCursorScreenPos(im::ImVec2{ top.x + std::floor(kGutter * body), top.y });
      {
        const Look::FaceScope bold{ Look::Face::Bold };
        // The body face is current here, so not pushed means the bold face did not load: fall
        // back to brighter text (spec section 3).
        std::optional<ColourScope> bright;
        if (!bold.pushed()) {
          bright.emplace(Look::kBright);
        }
        im::TextUnformatted(g_workingParts.verb.c_str(), nullptr);
      }
      im::SameLine(0.0f, -1.0f);
      const ColourScope faint{ Look::kFaint };
      im::TextUnformatted(g_workingParts.seconds.c_str(), nullptr);
    }

    // Text wrapped at `width`, in the current face. Returns its height.
    float DrawWrapped(im::ImVec2 at, float width, const im::ImVec4& colour, std::string_view text) noexcept
    {
      const char* begin = text.data();
      const char* end = begin + text.size();
      const float room = std::max(width, 1.0f);
      im::ImDrawListManager::AddText(
          im::GetWindowDrawList(), im::GetFont(), im::GetFontSize(), at, U32(colour), begin, end, room, nullptr);
      return im::CalcTextSize(begin, end, false, room).y;
    }

    // A bordered panel: a title, `lines` under it, then the keys and commands in columns. The
    // welcome, above the history, and /help, below it.
    void DrawPanel(
        float width, std::string_view title, std::span<const std::string_view> lines, const im::ImVec4& border) noexcept
    {
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const float pad = std::floor(kPanelPad * body);
      const float gap = std::floor(kPanelGap * body);
      const float left = top.x + pad;
      const float inner = std::max(width - 2.0f * pad, 1.0f);
      float y = top.y + pad;
      {
        const Look::FaceScope bold{ Look::Face::Bold };
        y += DrawWrapped(im::ImVec2{ left, y }, inner, Look::kBright, title);
      }
      if (!lines.empty()) {
        y += gap;
        for (const auto line : lines) {
          y += DrawWrapped(im::ImVec2{ left, y }, inner, Look::kText, line);
        }
      }
      y += gap;
      const auto widest = [](auto HelpRow::* column) {
        float most = 0.0f;
        for (const auto& row : g_helpRows) {
          most = std::max(most, MeasureRun(row.*column));
        }
        return most;
      };
      const float shortX = std::ceil(widest(&HelpRow::key)) + gap;
      const float whatX = shortX + std::ceil(widest(&HelpRow::shortForm)) + 2.0f * gap;
      // A narrow window or large text: no room beside the keys, so each description goes under its own.
      const bool under = inner - whatX < kPanelWhatMin * body;
      for (const auto& row : g_helpRows) {
        DrawWrapped(im::ImVec2{ left, y }, inner, Look::kText, row.key);
        DrawWrapped(im::ImVec2{ left + shortX, y }, inner, Look::kText, row.shortForm);
        if (under) {
          y += body;
          y += DrawWrapped(im::ImVec2{ left, y }, inner, Look::kDim, row.what) + gap;
        } else {
          y += std::max(DrawWrapped(im::ImVec2{ left + whatX, y }, inner - whatX, Look::kDim, row.what), body);
        }
      }
      const float height = y + pad - top.y;
      im::ImDrawListManager::AddRect(
          im::GetWindowDrawList(), top, im::ImVec2{ top.x + width, top.y + height }, U32(border), kRoundingPx, 0, kPanelBorderPx);
      im::Dummy(im::ImVec2{ width, height });
      im::Dummy(im::ImVec2{ 0.0f, gap });
    }

    // Every entry, top to bottom, at the full width of the pane (less its scrollbar).
    void DrawHistory(bool watching, Actions& actions) noexcept
    {
      const auto& entries = g_view.entries;
      const float width = std::floor(std::max(im::GetContentRegionAvail().x, 1.0f));
      const float gap = std::floor(kEntryGap * im::GetFontSize());
      const bool haveTimes = g_times.size() == entries.size();
      std::optional<float> previousDot; // the dot of the entry before, if it was a reply
      for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& entry = entries[i];
        const bool user = entry.kind == EntryKind::User;
        // Keyed by the entry, not its index, which shifts as the history drops its oldest:
        // message ids positive, reply ids negative (both start at 1).
        const IdScope id{ user ? entry.id : -entry.id };
        const char* time = haveTimes ? g_times[i].c_str() : "";
        if (user || *time != '\0') {
          DrawTimeRow(entry, time, width, watching, actions);
        }
        if (user) {
          DrawUserBox(entry, width);
          previousDot.reset();
        } else {
          previousDot = DrawReply(entry, width, previousDot);
          // Chips only on the latest reply, or on one answered by a click (it stays on
          // record); an older reply's unanswered chips are gone, drawn or off screen alike.
          const bool last = i + 1 == entries.size();
          if (!entry.options.empty() && (last || entry.chosen >= 0)) {
            const bool enabled = !watching && last && entry.chosen < 0;
            DrawChips(entry, width, enabled, actions);
          }
        }
        im::Dummy(im::ImVec2{ 0.0f, gap });
      }
    }

    // ---------------------------------------------------------------------------------------
    // The footer (spec section 3): the status banner, then the prompt box with the draft, its
    // placeholder and a toolbar (the mode chip and the send button). Render path.
    // ---------------------------------------------------------------------------------------

    class StyleColour
    {
    public:
      StyleColour(im::ImGuiCol index, const im::ImVec4& colour) noexcept { im::PushStyleColor(index, colour); }
      ~StyleColour() { im::PopStyleColor(1); }
      StyleColour(const StyleColour&) = delete;
      StyleColour& operator=(const StyleColour&) = delete;
    };

    class StyleVar
    {
    public:
      StyleVar(im::ImGuiStyleVar index, float value) noexcept { im::PushStyleVar(index, value); }
      StyleVar(im::ImGuiStyleVar index, const im::ImVec2& value) noexcept { im::PushStyleVar(index, value); }
      ~StyleVar() { im::PopStyleVar(1); }
      StyleVar(const StyleVar&) = delete;
      StyleVar& operator=(const StyleVar&) = delete;
    };

    // BeginDisabled(false) is balanced by EndDisabled too, so the scope pushes the same in both modes.
    class DisabledScope
    {
    public:
      explicit DisabledScope(bool disabled) noexcept { im::BeginDisabled(disabled); }
      ~DisabledScope() { im::EndDisabled(); }
      DisabledScope(const DisabledScope&) = delete;
      DisabledScope& operator=(const DisabledScope&) = delete;
    };

    // EndChild is called whatever BeginChild returned, as ImGui requires.
    class ChildScope
    {
    public:
      ChildScope(
          const char* id, const im::ImVec2& size, im::ImGuiChildFlags childFlags, im::ImGuiWindowFlags windowFlags) noexcept :
        open_{ im::BeginChild(id, size, childFlags, windowFlags) }
      {}
      ~ChildScope() { im::EndChild(); }
      ChildScope(const ChildScope&) = delete;
      ChildScope& operator=(const ChildScope&) = delete;

      bool open() const { return open_; }

    private:
      bool open_;
    };

    // The relay's status when nothing needs attention; the working line shows kWorkingStatus.
    constexpr std::string_view kReadyStatus = "ready";
    constexpr const char* kArrowUpIcon = "\xEF\x81\xA2";   // FontAwesome's arrow-up, U+F062, in the Icons face
    constexpr const char* kArrowDownIcon = "\xEF\x81\xA3"; // and arrow-down, U+F063
    constexpr const char* kSendIcon = kArrowUpIcon;
    // The placeholders; the watching one names the configured hotkey (HotkeyText) and is made in Install.
    constexpr const char* kTypingHint = "Enter sends, Shift+Enter adds a line, Esc returns to the game, /help lists the commands";
    std::string g_watchingHint = "Shift+F10 to type";

    // Measures in multiples of the body face's size, as for the history; "px" ones are pixels.
    constexpr float kBannerPadX = 0.5f;
    constexpr float kBannerPadY = 0.3f;
    constexpr float kPromptPad = 0.25f;  // inside the prompt box, around the input and the toolbar
    constexpr float kToolbarGap = 0.15f; // between the input and the toolbar
    constexpr float kSendSide = 1.25f;   // the send button, square; the toolbar's height
    constexpr float kModeChipPadX = 0.35f;
    constexpr float kModeChipPadY = 0.1f;
    constexpr float kHintScale = 0.7f;      // the font size hint, against the body
    constexpr float kHintGap = 0.6f;        // on both sides of it
    constexpr float kHintMinPx = 10.0f;     // smaller than this it is left out
    constexpr float kPromptBorderPx = 1.5f; // the accent border while typing
    constexpr float kInputLines = 3.0f;     // the input's height, in frame heights (as before)
    // Not in the palette: the send button hovered, a step lighter than the accent.
    constexpr im::ImVec4 kSendHover = Look::Rgb(0xe3896b);

    // No banner for "ready" (nothing to say) or "Claude is working" (the working line says it).
    bool ShowsBanner(std::string_view status)
    {
      return !status.empty() && status != kReadyStatus && status != kWorkingStatus;
    }

    // Blank as ChatModel::Send judges it: nothing but white space, so sending would do nothing.
    bool IsBlankDraft(const char* text)
    {
      for (; *text != '\0'; ++text) {
        if (std::isspace(static_cast<unsigned char>(*text)) == 0) {
          return false;
        }
      }
      return true;
    }

    // The footer's measures, made before the history child, which takes the height left over.
    // The same in both modes, so the history does not move when typing starts or stops; the
    // banner adds its height whenever the status needs attention.
    struct Footer
    {
      float width = 1.0f;
      float requestHeight = 0.0f;     // 0: no request banner
      float requestTextHeight = 0.0f; // its text, wrapped
      float bannerHeight = 0.0f;      // 0: no banner
      float pad = 0.0f;               // the prompt box's padding
      float inputHeight = 0.0f;
      float toolbarHeight = 0.0f;
      float boxHeight = 0.0f;
      float height = 0.0f; // below the history: spacing, banners and spacing, box
    };

    Footer MeasureFooter() noexcept
    {
      const auto& style = *im::GetStyle();
      const float body = im::GetFontSize();
      Footer footer;
      footer.width = std::floor(std::max(im::GetContentRegionAvail().x, 1.0f));
      footer.pad = std::floor(kPromptPad * body);
      footer.inputHeight = std::floor(im::GetFrameHeight() * kInputLines);
      footer.toolbarHeight = std::floor(kSendSide * body);
      footer.boxHeight = 2.0f * footer.pad + footer.inputHeight + std::floor(kToolbarGap * body) + footer.toolbarHeight;
      footer.height = style.ItemSpacing.y + footer.boxHeight;
      if (g_request) {
        const float padX = std::floor(kBannerPadX * body);
        const float padY = std::floor(kBannerPadY * body);
        const float textWidth = std::max(footer.width - 2.0f * padX, 1.0f);
        const std::string& text = g_requestText;
        footer.requestTextHeight = im::CalcTextSize(text.data(), text.data() + text.size(), false, textWidth).y;
        const float chipHeight = body + 2.0f * std::floor(kChipPadY * body);
        footer.requestHeight = footer.requestTextHeight + std::floor(kChipGap * body) + chipHeight + 2.0f * padY;
        footer.height += footer.requestHeight + style.ItemSpacing.y;
      }
      const std::string& status = g_view.status;
      if (ShowsBanner(status)) {
        const float textWidth = std::max(footer.width - 2.0f * std::floor(kBannerPadX * body), 1.0f);
        const float textHeight = im::CalcTextSize(status.data(), status.data() + status.size(), false, textWidth).y;
        footer.bannerHeight = textHeight + 2.0f * std::floor(kBannerPadY * body);
        footer.height += footer.bannerHeight + style.ItemSpacing.y;
      }
      return footer;
    }

    // The status banner: a rounded strip with the status wrapped inside, as MeasureFooter measured it.
    void DrawBanner(const Footer& footer) noexcept
    {
      const std::string& status = g_view.status;
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const float padX = std::floor(kBannerPadX * body);
      const float padY = std::floor(kBannerPadY * body);
      auto* const list = im::GetWindowDrawList();
      im::ImDrawListManager::AddRectFilled(
          list, top, im::ImVec2{ top.x + footer.width, top.y + footer.bannerHeight }, U32(Look::kBannerBg), kRoundingPx, 0);
      im::ImDrawListManager::AddText(list, im::GetFont(), body, im::ImVec2{ top.x + padX, top.y + padY }, U32(Look::kBannerText),
          status.data(), status.data() + status.size(), std::max(footer.width - 2.0f * padX, 1.0f), nullptr);
      im::Dummy(im::ImVec2{ footer.width, footer.bannerHeight });
    }

    // The request banner (a session asks to connect, or to take over): a strip like the status
    // banner, above it, with the request wrapped inside and an Allow and a Refuse chip under it.
    // While watching the chips are greyed out like the answer chips (DrawChips), and not buttons.
    void DrawRequestBanner(const Footer& footer, bool watching, Actions& actions) noexcept
    {
      const std::string& text = g_requestText;
      const float body = im::GetFontSize();
      const auto top = im::GetCursorScreenPos();
      const float padX = std::floor(kBannerPadX * body);
      const float padY = std::floor(kBannerPadY * body);
      auto* const list = im::GetWindowDrawList();
      const im::ImFont* font = im::GetFont();
      im::ImDrawListManager::AddRectFilled(
          list, top, im::ImVec2{ top.x + footer.width, top.y + footer.requestHeight }, U32(Look::kBannerBg), kRoundingPx, 0);
      im::ImDrawListManager::AddText(list, font, body, im::ImVec2{ top.x + padX, top.y + padY }, U32(Look::kBannerText),
          text.data(), text.data() + text.size(), std::max(footer.width - 2.0f * padX, 1.0f), nullptr);
      const float chipPadX = std::floor(kChipPadX * body);
      const float chipPadY = std::floor(kChipPadY * body);
      const float chipHeight = body + 2.0f * chipPadY;
      const float gap = std::floor(kChipGap * body);
      const float y = top.y + padY + footer.requestTextHeight + gap;
      const bool enabled = !watching;
      struct Choice
      {
        const char* label;
        const char* id;
        int decision;
      };
      constexpr Choice kChoices[] = { { "Allow", "##allow", 1 }, { "Refuse", "##refuse", -1 } };
      float x = top.x + padX;
      for (const auto& choice : kChoices) {
        const float chipWidth = std::ceil(im::CalcTextSize(choice.label, nullptr, false, -1.0f).x) + 2.0f * chipPadX;
        const im::ImVec2 min{ x, y };
        const im::ImVec2 max{ x + chipWidth, y + chipHeight };
        im::SetCursorScreenPos(min);
        bool hovered = false;
        if (enabled) {
          if (im::InvisibleButton(choice.id, im::ImVec2{ chipWidth, chipHeight }, 0)) {
            actions.decision = choice.decision;
          }
          hovered = im::IsItemHovered(0);
        } else {
          im::Dummy(im::ImVec2{ chipWidth, chipHeight });
        }
        im::ImDrawListManager::AddRectFilled(list, min, max, U32(hovered ? Look::kBoxHover : Look::kBox), kRoundingPx, 0);
        im::ImDrawListManager::AddText(list, font, body, im::ImVec2{ min.x + chipPadX, min.y + chipPadY },
            U32(enabled ? Look::kText : Look::kDim), choice.label, nullptr, 0.0f, nullptr);
        x += chipWidth + gap;
      }
      // One item for the banner, as MeasureFooter measured it.
      im::SetCursorScreenPos(top);
      im::Dummy(im::ImVec2{ footer.width, footer.requestHeight });
    }

    // The draft box itself, inside the prompt box at the cursor: transparent, so the prompt box
    // shows through. Typing: the live box (focus frames, Enter, Ctrl+Enter, gamepad validate).
    // Watching: a read-only copy under another id, so ImGui's state for the live one is untouched.
    void DrawInput(const Footer& footer, bool watching, Actions& actions) noexcept
    {
      const StyleColour frame{ im::ImGuiCol_FrameBg, im::ImVec4{ 0.0f, 0.0f, 0.0f, 0.0f } };
      const StyleColour border{ im::ImGuiCol_Border, im::ImVec4{ 0.0f, 0.0f, 0.0f, 0.0f } };
      // The theme's grab is the box colour, which would not show on the prompt box.
      const StyleColour grab{ im::ImGuiCol_ScrollbarGrab, Look::kBoxHover };
      const StyleColour grabHovered{ im::ImGuiCol_ScrollbarGrabHovered, Look::kDim };
      const StyleColour grabActive{ im::ImGuiCol_ScrollbarGrabActive, Look::kDim };
      const im::ImVec2 size{ -FLT_MIN, footer.inputHeight };
      if (watching) {
        im::InputTextMultiline("##draft", g_input, sizeof g_input, size, im::ImGuiInputTextFlags_ReadOnly, nullptr, nullptr);
        g_boxActive = false;
        return;
      }
      if (g_focusFrames > 0) {
        im::SetKeyboardFocusHere(0); // takes effect a frame later, so it is repeated until the box is active
      }
      // EnterReturnsTrue: InputTextMultiline returns true for Ctrl+Enter, which adds a line,
      // and a gamepad "validate", which sends. Enter and Shift+Enter are handled in InputCallback.
      // NoUndoRedo (spec section 6): ImGui 1.90.8 records each re-flow as an undo step and flushes
      // redo (InputTextReconcileUndoStateAfterUserCallback), so Ctrl+Z would re-wrap and stick.
      const im::ImGuiInputTextFlags flags = im::ImGuiInputTextFlags_EnterReturnsTrue |
                                            im::ImGuiInputTextFlags_CallbackCharFilter | im::ImGuiInputTextFlags_CallbackAlways |
                                            im::ImGuiInputTextFlags_CallbackEdit | im::ImGuiInputTextFlags_NoUndoRedo;
      if (im::InputTextMultiline("##message", g_input, sizeof g_input, size, flags, &InputCallback, &g_inputState)) {
        if (im::IsKeyDown(im::ImGuiMod_Ctrl)) {
          actions.newline = true;
        } else {
          actions.send = true;
        }
      }
      g_inputState.sendOnEnter = false;
      g_boxActive = im::IsItemActive();
      if (g_boxActive) {
        g_focusFrames = 0;
      } else if (g_focusFrames > 0) {
        --g_focusFrames;
      }
    }

    // The font size hint, faint and small, centred on `midY` and shrunk to fit between `left` and
    // `right`; left out when that would make it unreadable. The arrows are icons: the text face has none.
    void DrawFontHint(float left, float right, float midY) noexcept
    {
      struct Piece
      {
        const char* text;
        bool icon;
      };
      constexpr Piece kPieces[] = { { "Use Ctrl + ", false }, { kArrowUpIcon, true }, { " / ", false }, { kArrowDownIcon, true },
        { " to adjust font size", false } };
      const float body = im::GetFontSize();
      float widths[std::size(kPieces)]{};
      float total = 0.0f;
      for (std::size_t i = 0; i < std::size(kPieces); ++i) {
        const Look::FaceScope face{ kPieces[i].icon ? Look::Face::Icons : Look::Face::Body };
        // At the body's size, whatever size the icons' own font has.
        widths[i] = im::CalcTextSize(kPieces[i].text, nullptr, false, -1.0f).x * body / std::max(im::GetFontSize(), 1.0f);
        total += widths[i];
      }
      const float scale = std::min(kHintScale, (right - left) / std::max(total, 1.0f));
      const float size = std::floor(body * scale);
      if (size < kHintMinPx) {
        return;
      }
      float x = left;
      const float y = std::floor(midY - size * 0.5f);
      for (std::size_t i = 0; i < std::size(kPieces); ++i) {
        const Look::FaceScope face{ kPieces[i].icon ? Look::Face::Icons : Look::Face::Body };
        im::ImDrawListManager::AddText(im::GetWindowDrawList(), im::GetFont(), size, im::ImVec2{ x, y }, U32(Look::kFaint),
            kPieces[i].text, nullptr, 0.0f, nullptr);
        x += widths[i] * size / body;
      }
    }

    // The toolbar along the prompt box's bottom edge: the mode chip on the left, the font size hint
    // while typing, the send button on the right. The button is greyed out, and not a button, while watching or with a blank draft.
    void DrawToolbar(const Footer& footer, im::ImVec2 inputTop, float inputWidth, bool watching, Actions& actions) noexcept
    {
      const auto& style = *im::GetStyle();
      auto* const list = im::GetWindowDrawList();
      const float body = im::GetFontSize();
      const float top = inputTop.y + footer.inputHeight + std::floor(kToolbarGap * body);
      const float side = footer.toolbarHeight;

      // The chip's text lines up with the draft's.
      const char* label = watching ? "watching" : "typing";
      const float padX = std::floor(kModeChipPadX * body);
      const float padY = std::floor(kModeChipPadY * body);
      const im::ImVec2 chipSize{ std::ceil(im::CalcTextSize(label, nullptr, false, -1.0f).x) + 2.0f * padX, body + 2.0f * padY };
      const im::ImVec2 chip{ inputTop.x + std::max(style.FramePadding.x - padX, 0.0f),
        top + std::floor((side - chipSize.y) * 0.5f) };
      im::SetCursorScreenPos(chip);
      im::Dummy(chipSize);
      im::ImDrawListManager::AddRectFilled(
          list, chip, im::ImVec2{ chip.x + chipSize.x, chip.y + chipSize.y }, U32(Look::kBoxHover), kRoundingPx, 0);
      im::ImDrawListManager::AddText(
          list, im::GetFont(), body, im::ImVec2{ chip.x + padX, chip.y + padY }, U32(Look::kDim), label, nullptr, 0.0f, nullptr);

      const im::ImVec2 send{ inputTop.x + inputWidth - side, top };
      if (!watching) { // the keys only work while typing
        const float gap = std::floor(kHintGap * body);
        DrawFontHint(chip.x + chipSize.x + gap, send.x - gap, top + side * 0.5f);
      }
      const bool enabled = !watching && !IsBlankDraft(g_input);
      bool hovered = false;
      im::SetCursorScreenPos(send);
      if (enabled) {
        if (im::InvisibleButton("##send", im::ImVec2{ side, side }, 0)) {
          actions.send = true;
        }
        hovered = im::IsItemHovered(0);
      } else {
        im::Dummy(im::ImVec2{ side, side });
      }
      const auto fill = enabled ? (hovered ? kSendHover : Look::kAccent) : Look::kBoxHover;
      im::ImDrawListManager::AddRectFilled(list, send, im::ImVec2{ send.x + side, send.y + side }, U32(fill), kRoundingPx, 0);
      const Look::FaceScope icons{ Look::Face::Icons };
      const auto icon = im::CalcTextSize(kSendIcon, nullptr, false, -1.0f);
      im::ImDrawListManager::AddText(list,
          im::ImVec2{ std::floor(send.x + (side - icon.x) * 0.5f), std::floor(send.y + (side - icon.y) * 0.5f) },
          U32(enabled ? Look::kBright : Look::kFaint), kSendIcon, nullptr);
    }

    // The prompt box: a rounded box-coloured child, with an accent border while typing and none
    // while watching (the same pushes in both), holding the draft, its placeholder and the toolbar.
    // Watching greys it out (BeginDisabled) and the child takes no input.
    void DrawPromptBox(const Footer& footer, bool watching, Actions& actions) noexcept
    {
      const DisabledScope disabled{ watching };
      const StyleColour background{ im::ImGuiCol_ChildBg, Look::kBox };
      const StyleColour border{ im::ImGuiCol_Border, Look::kAccent };
      const StyleVar borderSize{ im::ImGuiStyleVar_ChildBorderSize, watching ? 0.0f : kPromptBorderPx };
      const StyleVar padding{ im::ImGuiStyleVar_WindowPadding, im::ImVec2{ footer.pad, footer.pad } };
      im::ImGuiWindowFlags flags = im::ImGuiWindowFlags_NoScrollbar | im::ImGuiWindowFlags_NoScrollWithMouse;
      if (watching) {
        flags |= im::ImGuiWindowFlags_NoInputs; // a child window does not inherit NoInputs
      }
      // AlwaysUseWindowPadding: without a border (watching) a child drops its padding.
      const ChildScope box{ "##prompt", im::ImVec2{ 0.0f, footer.boxHeight },
        im::ImGuiChildFlags_Border | im::ImGuiChildFlags_AlwaysUseWindowPadding, flags };
      if (!box.open()) {
        return;
      }
      const auto& style = *im::GetStyle();
      const float body = im::GetFontSize();
      const float inputWidth = std::floor(std::max(im::GetContentRegionAvail().x, 1.0f));
      const auto inputTop = im::GetCursorScreenPos();

      // The soft wrap's width: the input's text area, less a scrollbar (whether shown or not, so
      // the wrap does not change when it appears), the frame padding on both sides, and a space,
      // so a trailing space and the cursor still fit without scrolling sideways.
      const float space = im::CalcTextSize(" ", nullptr, false, -1.0f).x;
      g_inputState.wrapWidth = std::floor(std::max(inputWidth - style.ScrollbarSize - 2.0f * style.FramePadding.x - space, 1.0f));
      const void* font = im::GetFont();
      if (body != g_wrapFontSize || font != g_wrapFont) {
        g_wrapFontSize = body;
        g_wrapFont = font;
        g_inputState.forceReflow = true;
      }
      // While the box is not active ImGui draws g_input and runs no callback, so the draft is
      // re-flowed here (a kept draft at a new width, or Ctrl+Enter's line).
      if (watching || !g_boxActive) {
        ReflowDraft(g_input, std::strlen(g_input), g_inputState);
      }
      DrawInput(footer, watching, actions);

      // The placeholder: ImGui 1.90.8's multi-line box has no hint, so it is drawn under the
      // (transparent) box at its text origin.
      if (g_input[0] == '\0') {
        const im::ImVec2 origin{ inputTop.x + style.FramePadding.x, inputTop.y + style.FramePadding.y };
        const im::ImVec4 clip{ inputTop.x, inputTop.y, inputTop.x + inputWidth, inputTop.y + footer.inputHeight };
        im::ImDrawListManager::AddText(im::GetWindowDrawList(), im::GetFont(), body, origin, U32(Look::kFaint),
            (watching ? g_watchingHint.c_str() : kTypingHint), nullptr, std::max(inputWidth - 2.0f * style.FramePadding.x, 1.0f),
            &clip);
      }
      DrawToolbar(footer, inputTop, inputWidth, watching, actions);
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
      g_watchingFrame = watching;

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
        windowFlags |=
            im::ImGuiWindowFlags_NoInputs | im::ImGuiWindowFlags_NoFocusOnAppearing | im::ImGuiWindowFlags_NoBringToFrontOnFocus;
        historyFlags = im::ImGuiWindowFlags_NoInputs; // a child window does not inherit NoInputs
      }
      bool open = true;
      // The theme wraps Begin and End and is popped after End; the body font is pushed inside
      // Begin and popped before End (the scopes' destruction order). Same pushes in both modes.
      const Look::ThemeScope theme{ watching };
      // No p_open while watching: no X, since nothing in the window can be clicked then.
      const bool shown = im::Begin(g_title.c_str(), watching ? nullptr : &open, windowFlags);
      Look::ProbeFaces(); // the first frame only: which fonts loaded (inside the window, before any face)
      {
        const Look::SizeScope textSize{ g_fontPercent }; // after Begin: the title bar keeps its size
        const Look::FaceScope body{ Look::Face::Body };
        // Measured in the body font and the theme's frame padding, which the footer is drawn in.
        const Footer footer = MeasureFooter();
        {
          const auto pos = im::GetWindowPos();
          const auto size = im::GetWindowSize();
          const Placement current{ pos.x, pos.y, size.x, size.y, g_fontPercent };
          if (g_placementSaver.Observe(current, SteadyMs())) {
            SavePlacement(current);
          }
        }
        if (shown) {
          // No status line (spec section 3): the working line shows "Claude is working", and
          // a banner over the prompt box the statuses that need attention.
          if (im::BeginChild("##history", im::ImVec2{ 0.0f, -footer.height }, im::ImGuiChildFlags_Border, historyFlags)) {
            const float width = std::floor(std::max(im::GetContentRegionAvail().x, 1.0f));
            DrawPanel(width, "Welcome to SkyChat Relay", WelcomeLines(g_view.connected), Look::kAccent);
            DrawHistory(watching, actions);
            if (g_working) {
              DrawWorkingLine();
            }
            const bool empty = g_view.entries.empty();
            if (!empty && g_helpAfter == LastEntryKey()) {
              DrawPanel(width, "Keys and commands", {}, Look::kBoxHover);
            }
            // Follow new entries while the view is at the bottom (ImGui's console-demo pattern).
            // Always while watching, which cannot scroll. When the pane changes height (the
            // banner comes or goes, the window is resized) the scroll limit moves but the
            // scroll does not, so the last frame's answer decides: at the bottom then, kept
            // at the bottom now.
            const float paneHeight = im::GetWindowSize().y;
            const bool resized = paneHeight != g_historyHeight;
            g_historyHeight = paneHeight;
            // The first entry too: the welcome above it can be taller than the pane.
            const bool first = g_historyEmpty && !empty;
            g_historyEmpty = empty;
            g_historyAtBottom = empty || first || watching || g_scrollToBottom || (resized && g_historyAtBottom) ||
                                im::GetScrollY() >= im::GetScrollMaxY();
            // With no history the welcome is read from its top, or for /help from its list of
            // keys and commands, which is at its end.
            if (g_helpScroll || (g_historyAtBottom && !empty)) {
              im::SetScrollHereY(1.0f);
            }
          }
          im::EndChild();

          // The footer: the request banner when a session asks to connect, the status
          // banner when the status needs attention, then the prompt box.
          // No Send or Close button: the send button is in the box's toolbar, and the title
          // bar's X closes.
          if (footer.requestHeight > 0.0f) {
            DrawRequestBanner(footer, watching, actions);
          }
          if (footer.bannerHeight > 0.0f) {
            DrawBanner(footer);
          }
          DrawPromptBox(footer, watching, actions);
        }
      }
      im::End();

      if (!open) {
        actions.close = true; // the title bar's close button
      }
      g_focusWindow = false;
      g_scrollToBottom = false;
      g_helpScroll = false;
    }

    void RunCommand(Command command)
    {
      spdlog::info("Command: {}", kCommands[static_cast<std::size_t>(command)].name);
      switch (command) {
      case Command::Close:
        g_commandLeave = ModeEvent::Close;
        break;
      case Command::Return:
        g_commandLeave = ModeEvent::Escape;
        break;
      case Command::Disconnect:
        g_link->Disconnect();
        g_snapshotDue = true;
        break;
      case Command::Help: // with no history the welcome above shows the same list
        g_helpAsked = true;
        g_snapshotDue = true;
        break;
      }
    }

    // What was typed: a command for the window, or a message. An empty or blank text sends nothing.
    void SendText(std::string_view text)
    {
      if (const auto command = ParseCommand(text)) {
        RunCommand(*command);
        return;
      }
      const auto out = g_model->Send(text);
      if (out) {
        g_link->Emit(*out);
        g_snapshotDue = true;
        g_scrollToBottom = true;
      }
    }

    void Apply(const Actions& actions)
    {
      // Both send paths send the text as typed: the soft breaks go back to spaces. Each text is
      // the one the last re-flow left, which Unwrap needs; then the soft-break record goes.
      if (g_inputState.captured) { // Enter: the box kept focus and is already empty
        g_inputState.captured = false;
        const auto typed = g_softWrap.Unwrap(std::string_view{ g_inputState.capturedText, g_inputState.capturedLen });
        g_softWrap.Clear();
        SendText(typed);
      }
      if (actions.send) { // send button, gamepad validate: the box has lost focus, so ours is the text
        const auto typed = g_softWrap.Unwrap(std::string_view{ g_input, std::strlen(g_input) });
        g_input[0] = '\0';
        g_softWrap.Clear();
        SendText(typed);
        g_focusFrames = 3;
      }
      // A hard break: the next re-flow (on g_input, the box being inactive) sees it as typed.
      if (actions.newline) { // Ctrl+Enter validated the box, so it lost focus: add the line to ours
        if (const auto len = std::strlen(g_input); len + 1 < sizeof g_input) {
          g_input[len] = '\n';
          g_input[len + 1] = '\0';
        }
        g_focusFrames = 3;
        g_inputState.cursorToEnd = true; // applied by CallbackAlways once the box is active again
      }
      if (actions.resendId != 0) {
        if (const auto out = g_model->Resend(actions.resendId)) {
          g_link->Emit(*out);
          g_snapshotDue = true;
          g_scrollToBottom = true;
        }
        g_focusFrames = 3; // the button took focus; give it back to the input box
      }
      if (actions.choose.replyId != 0) { // an answer chip: its text goes out as a user message
        if (const auto out = g_model->Choose(actions.choose.replyId, actions.choose.option)) {
          g_link->Emit(*out);
          g_snapshotDue = true;
          g_scrollToBottom = true;
        }
        g_focusFrames = 3; // the chip took focus; give it back to the input box
      }
      if (actions.decision != 0) {
        // Only on the request the banner showed (the gate checks it): one that took its place
        // since the last snapshot is shown on the next frame instead, and waits for its own click.
        if (g_request) {
          g_link->ApplyDecision(actions.decision > 0, g_request->conn);
        }
        g_snapshotDue = true;
        g_focusFrames = 3; // the chip took focus; give it back to the input box
      }
      // Sending stays in typing: the box keeps focus (Enter) or gets it back (the focus frames
      // above).
      if (actions.close) {
        RequestLeave(ModeEvent::Close);
      }
    }

    // The framework pauses and blurs the game while a window that blocks user input is open; this
    // window blocks it only while typing, and cancels the blur then but keeps the pause. SKSE Menu
    // Framework 3 does this each frame, in order (src/Hooks.cpp, src/GameLock.cpp):
    //   1. ImGui::NewFrame
    //   2. HudManager::Render: every HUD-element callback, so HudFrame below
    //   3. GameLock::SetState: Locked if an open window blocks input, Resume if a window is open
    //      but none blocks, Unlocked if none is open. It acts only on a change: into Locked it sets
    //      Main::freezeTime if its Freeze Time setting is on, and calls IncrementBlurCount once if
    //      its Blur Background setting is on; out of Locked it undoes only what it did.
    //   4. the windows' render functions, so RenderFrame
    // HudFrame records the blur count before SetState runs. The take (TakeBlur, in RenderFrame,
    // after SetState) decrements only if the count rose this frame. So with Blur Background off nothing is decremented (the count floors at 0, and the
    // give-back would then leave a blur nothing removes), and if another framework window (such as
    // the F1 menu) locked first, nothing rose and nothing is taken: that window keeps its pause and
    // blur while ours types. The give-back (GiveBack, in HudFrame) runs before SetState unlocks,
    // on the first frame that is not typing, and restores only what was taken: the framework's
    // decrement then cancels the increment. LockUndo decides when; g_blurTaken says whether.

    // The game's own singleton (Address Library), not the framework's. A null one is logged once
    // and the adjustment skipped.
    RE::UIBlurManager* BlurManager()
    {
      auto* singleton = RE::UIBlurManager::GetSingleton();
      if (!singleton && !g_noBlurManagerLogged) {
        g_noBlurManagerLogged = true;
        spdlog::error("UIBlurManager is not available; the framework's blur is left alone (logged once)");
      }
      return singleton;
    }

    // Called at the top of RenderFrame, after the framework's lock. Takes only the rise since
    // HudFrame's sample this frame; a missing sample (a null singleton) takes nothing.
    void TakeBlur()
    {
      if (!g_lockUndo.InWindow()) {
        return;
      }
      auto* blur = BlurManager();
      if (blur && g_hudSample.valid && blur->blurCount > g_hudSample.blurCount) {
        blur->DecrementBlurCount();
        g_blurTaken = true;
        spdlog::info("Blur cancelled");
      } else {
        spdlog::info("Blur not cancelled: the framework added none this frame");
      }
    }

    // Called from HudFrame, before SetState, when LockUndo says typing has ended. The blur goes
    // back if it was taken. Always logs one line, so each "Blur (not) cancelled" line at the start
    // of a stretch of typing pairs with exactly one "Typing ended" line at its end.
    void GiveBack()
    {
      bool blurBack = false;
      if (std::exchange(g_blurTaken, false)) {
        if (auto* blur = BlurManager()) {
          blur->IncrementBlurCount();
          blurBack = true;
        }
      }
      spdlog::info("Typing ended; gave back blur: {}", blurBack ? "yes" : "no");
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
        const auto* blur = BlurManager();
        g_hudSample.valid = blur != nullptr;
        g_hudSample.blurCount = blur ? blur->blurCount : 0;
      } catch (const std::exception& e) {
        LogHudError(e.what());
      } catch (...) {
        LogHudError("unknown exception");
      }
    }

    void RenderFrame()
    {
      if (!g_window || !g_model || !g_link) {
        return;
      }
      // HudFrame runs every frame, the window open or not, so the count has moved by the first
      // render after an open too.
      if (g_hudFrames == g_hudFramesAtRender && !g_hudSkippedLogged) {
        g_hudSkippedLogged = true;
        spdlog::warn("HUD callback skipped: a frame rendered the chat window without it, so the "
                     "blur taken and given back may drift out of balance (logged once)");
      }
      g_hudFramesAtRender = g_hudFrames;
      // First, before the mode logic: the framework has locked by now (see above), and a frame
      // that leaves typing below still counts as typing to SetState until the next frame.
      TakeBlur();
      // The framework's flag, not our own bookkeeping, says whether the window is open; it stays
      // true while watching, where the reply is on screen and needs no notice.
      g_model->SetWindowOpen(g_window->IsOpen.load());
      if (g_openRequested.exchange(false)) {
        if (g_mode != Mode::Closed) {
          StepMode(ModeEvent::Close, "closed by the framework"); // a close this code never saw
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
      if (g_mode == Mode::Typing && g_leaveStage == 0) {
        if (const auto event = LeaveKeyPressed()) {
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

      if (g_mode == Mode::Typing) {
        StepFontSize();
      }
      RefreshView();
      UpdateWorking();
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

  bool Install(ChatModel& model, Link& link, const HotkeyConfig& hotkey)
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
    using SKSEMenuFramework::Model::RegisterHudElementFuction; // sic: the header's spelling
    const auto registerHudElement = GetMenuFrameworkFunction<RegisterHudElementFuction>("RegisterHudElement");
    if (!registerHudElement) {
      spdlog::error("SKSE Menu Framework lacks export(s) RegisterHudElement; the chat window is not available");
      return false;
    }
    g_model = &model;
    g_link = &link;
    // A key the window cannot read while typing (ToImGuiKey) is not said to hide it.
    g_helpRows = HelpRows(HotkeyText(hotkey), ToImGuiKey(hotkey.key) != im::ImGuiKey_None);
    g_watchingHint = HotkeyText(hotkey) + " to type";
    g_hotkey = hotkey;
    g_hotkeyKey = ToImGuiKey(hotkey.key);
    LoadPlacement();
    const auto window = addWindow(&Render);
    if (!window) {
      spdlog::error("SKSE Menu Framework returned no window; the chat window is not available");
      return false;
    }
    window->BlockUserInput = false; // closed; Toggle sets it as it opens the window for typing
    g_window = window;
    // After g_window is set, which HudFrame reads; the window is closed, so the first frames
    // see nothing to undo.
    g_hudElementId = registerHudElement(&HudFrame);
    spdlog::info("Registered the window and HUD element {} with SKSE Menu Framework", g_hudElementId);
    if (g_hotkeyKey == im::ImGuiKey_None) {
      spdlog::info("Hotkey 0x{:02X} is not an F-key, Pause or Scroll Lock, so it opens the window and switches "
                   "it to typing but cannot hide it while typing; /close and the title bar's X do",
          hotkey.key);
    }
    return true;
  }

  bool IsOpen()
  {
    return g_window && g_window->IsOpen.load();
  }

  bool IsTyping()
  {
    return g_window && g_window->IsOpen.load() && g_window->BlockUserInput.load();
  }

  void Toggle()
  {
    // The framework's own flags, not g_mode (render thread): open and not blocking input is
    // watching. While typing the framework keeps the keyboard from this sink, and the window reads
    // the hotkey's key-up itself (LeaveKeyPressed); a call here then is ignored and does not take
    // the toggle slot that key-up needs.
    if (!IsTyping() && TakeToggleSlot()) {
      Show();
    }
  }

  void Show()
  {
    if (!g_window || !g_model || IsTyping()) {
      return;
    }
    if (IsOpen()) {
      g_focusRequested.store(true);
      return;
    }
    g_openRequested.store(true);
    g_window->BlockUserInput = true; // before IsOpen, so the framework never sees it open and watching
    g_window->IsOpen = true;
    g_model->SetWindowOpen(g_window->IsOpen.load());
  }
}
