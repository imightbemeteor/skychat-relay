#include "HotkeyInput.h"

#include <atomic>

#include <windows.h>

namespace ClaudeChat::HotkeyInput
{
  namespace
  {
    std::atomic<bool> g_ready{ false };

    bool ModifierHeld(HotkeyConfig::Modifier modifier)
    {
      const auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
      switch (modifier) {
      case HotkeyConfig::None:
        return true;
      case HotkeyConfig::Shift:
        return down(VK_SHIFT);
      case HotkeyConfig::Ctrl:
        return down(VK_CONTROL);
      case HotkeyConfig::Alt:
        return down(VK_MENU);
      }
      return false;
    }

    // True while typing somewhere else: the console, or any menu that turned on the game's text
    // entry (naming an item or a character, a search box).
    bool TextEntryActive()
    {
      if (const auto ui = RE::UI::GetSingleton(); ui && ui->IsMenuOpen(RE::Console::MENU_NAME)) {
        return true;
      }
      if (const auto controlMap = RE::ControlMap::GetSingleton()) {
        return controlMap->GetRuntimeData().textEntryCount > 0;
      }
      return false;
    }

    class Sink final : public RE::BSTEventSink<RE::InputEvent*>
    {
    public:
      Sink(const HotkeyConfig& config, ToggleFn onToggle) :
        _config(config), _onToggle(onToggle)
      {}

      RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
      {
        try {
          if (a_event && g_ready.load()) {
            for (auto event = *a_event; event; event = event->next) {
              if (IsHotkeyDown(event)) {
                if (KeyboardFree()) {
                  _onToggle();
                }
                break;
              }
            }
          }
        } catch (...) {
          // Never let an exception into the game's input dispatch.
        }
        return RE::BSEventNotifyControl::kContinue;
      }

    private:
      bool IsHotkeyDown(RE::InputEvent* event) const
      {
        if (event->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) {
          return false;
        }
        const auto button = event->AsButtonEvent();
        return button && button->GetDevice() == RE::INPUT_DEVICE::kKeyboard && button->GetIDCode() == _config.key &&
               button->IsDown() && ModifierHeld(_config.modifier);
      }

      HotkeyConfig _config;
      ToggleFn _onToggle;
    };
  }

  bool KeyboardFree()
  {
    return g_ready.load() && !TextEntryActive();
  }

  bool Install(const HotkeyConfig& config, ToggleFn onToggle)
  {
    const auto manager = RE::BSInputDeviceManager::GetSingleton();
    if (!manager || !onToggle) {
      return false;
    }
    static Sink sink{ config, onToggle }; // lives for the rest of the process, like the event source
    manager->AddEventSink(&sink);
    return true;
  }

  void SetReady()
  {
    g_ready.store(true);
  }
}
