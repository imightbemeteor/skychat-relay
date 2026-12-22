#include "KeyGuardHook.h"

#include "KeyGuard.h"

#include <SKSEMenuFramework.h>

namespace ClaudeChat::KeyGuardHook
{
  namespace
  {
    TypingFn g_typing = nullptr;
    KeyGuard g_guard; // main thread only (the thunk)

    void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent** a_events);
    REL::Relocation<decltype(Thunk)> g_original;

    // Hands a mouse button or wheel event to the window's ImGui, as SKSE Menu Framework would.
    void FeedMouse(const RE::ButtonEvent& button)
    {
      const auto io = ImGuiMCP::GetIO();
      if (!io) {
        return;
      }
      using Key = RE::BSWin32MouseDevice::Key;
      switch (static_cast<Key>(button.GetIDCode())) {
      case Key::kWheelUp:
        ImGuiMCP::ImGuiIOManager::AddMouseWheelEvent(io, 0.0F, button.Value());
        break;
      case Key::kWheelDown:
        ImGuiMCP::ImGuiIOManager::AddMouseWheelEvent(io, 0.0F, -button.Value());
        break;
      default:
        // The game reports up to eight buttons, but ImGui has room for five.
        if (button.GetIDCode() < static_cast<std::uint32_t>(ImGuiMCP::ImGuiMouseButton_COUNT)) {
          ImGuiMCP::ImGuiIOManager::AddMouseButtonEvent(io, static_cast<int>(button.GetIDCode()), button.IsPressed());
        }
        break;
      }
    }

    // While typing:
    // - keyboard events go through KeyGuard, so a mod in the chain does not take a typed key for
    //   its hotkey;
    // - mouse buttons and the wheel are handed to the window here and taken out of the list. A
    //   mod in the chain may remove them before the framework reads them (Wheeler does while its
    //   wheel is open, so the window's buttons could not be clicked), or act on them itself.
    // The pointer's position does not come through this list.
    void Thunk(RE::BSTEventSource<RE::InputEvent*>* a_dispatcher, RE::InputEvent** a_events)
    {
      if (a_events) {
        const bool typing = g_typing();
        RE::InputEvent* prev = nullptr;
        for (auto event = *a_events; event;) {
          const auto next = event->next;
          bool keep = true;
          if (event->GetEventType() == RE::INPUT_EVENT_TYPE::kButton) {
            if (const auto button = event->AsButtonEvent()) {
              if (button->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
                auto& data = button->GetRuntimeData();
                data.heldDownSecs = g_guard.Adjust(typing, button->GetIDCode(), data.value, data.heldDownSecs);
              } else if (typing && button->GetDevice() == RE::INPUT_DEVICE::kMouse) {
                FeedMouse(*button);
                keep = false;
              }
            }
          }
          if (keep) {
            prev = event;
          } else if (prev) {
            prev->next = next;
          } else {
            *a_events = next;
          }
          event = next;
        }
      }
      g_original(a_dispatcher, a_events);
    }
  }

  bool Install(TypingFn typing)
  {
    if (!typing) {
      return false;
    }
    // The call that hands the frame's input events to the game's sinks: the same call SKSE
    // Menu Framework and Wheeler hook.
    const REL::Relocation<std::uintptr_t> caller{ REL::RelocationID(67315, 68617) };
    const auto site = caller.address() + 0x7B;
    // The offset is right for the runtimes this was checked on. Where it is not (VR, or a later
    // update), patching would write over unrelated code, so only a call instruction is replaced.
    constexpr std::uint8_t kCallOpcode = 0xE8;
    if (*reinterpret_cast<const std::uint8_t*>(site) != kCallOpcode) {
      return false;
    }
    g_typing = typing;
    // main.cpp has SKSE::Init make room for this.
    g_original = SKSE::GetTrampoline().write_call<5>(site, Thunk);
    return true;
  }
}
