#include "ChatModel.h"
#include "Hotkey.h"
#include "HotkeyInput.h"
#include "Ini.h"
#include "KeyGuardHook.h"
#include "Link.h"
#include "Version.h"
#include "Window.h"

#include <chrono>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>

namespace
{
  using namespace ClaudeChat;

  constexpr auto kIniPath = "Data/SKSE/Plugins/ClaudeChat.ini"; // beside the DLL

  HotkeyConfig g_hotkey;
  bool g_openOnConnect = true;
  bool g_active = false;    // the framework was found and the window registered
  bool g_setupDone = false; // Setup ran: it never runs again

  int64_t NowMs()
  {
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
  }

  // Never throws. spdlog takes a narrow file name; a Documents path the ANSI code page cannot
  // represent makes path::string() throw, and then there is no log file.
  void InitializeLogging() noexcept
  {
    try {
      const auto directory = SKSE::log::log_directory();
      if (!directory) {
        return;
      }
      const auto path = (*directory / "ClaudeChat.log").string();
      auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path, true);
      auto logger = std::make_shared<spdlog::logger>("ClaudeChat", std::move(sink));
      logger->set_level(spdlog::level::info);
      logger->flush_on(spdlog::level::info);
      logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
      spdlog::set_default_logger(std::move(logger));
    } catch (...) {}
  }

  // A session asks to connect: its user is waiting to click Allow. Not over the main menu, a loading
  // screen or another text entry. Main thread.
  bool ShowForRequest()
  {
    if (Window::IsTyping()) {
      return true; // before KeyboardFree, which our own text entry makes false
    }
    const auto ui = RE::UI::GetSingleton();
    if (!ui || ui->IsMenuOpen(RE::MainMenu::MENU_NAME) || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) ||
        !HotkeyInput::KeyboardFree()) {
      return false;
    }
    Window::Show();
    return true;
  }

  // Runs at kPostLoad: the framework header must not be called earlier (Window.h). Installs at most once.
  void Setup()
  {
    if (g_setupDone) {
      return;
    }
    g_setupDone = true;
    if (!Window::FrameworkInstalled()) {
      spdlog::warn("Not active: SKSE Menu Framework not found");
      return;
    }

    // Never freed: the pipe thread and the render thread may use them until the process exits,
    // after static destructors would have run.
    auto* model = new ChatModel{ &NowMs };
    auto* link = new Link{};

    // The window first: if the pipe then cannot be served, a window that says "no session
    // connected" is still right; a pipe feeding a model nobody can see is not. The window touches
    // the link only while open, and the hotkey that opens it comes at kInputLoaded, after this.
    if (!Window::Install(*model, *link, g_hotkey)) {
      return;
    }
    g_active = true;
    link->Install(*model, &Window::IsOpen, g_openOnConnect ? &ShowForRequest : nullptr, g_hotkey); // logs why if it cannot
  }

  void OnInputLoaded()
  {
    if (!g_active) {
      return;
    }
    // After every hook made at plugin load, so this one reads the input first.
    if (KeyGuardHook::Install(&Window::IsTyping)) {
      spdlog::info("Keys typed in the window are kept from other mods' hotkeys");
    } else {
      spdlog::warn("Unknown game version: keys typed in the window may also trigger other mods' hotkeys");
    }
    if (!HotkeyInput::Install(g_hotkey, &Window::Toggle)) {
      spdlog::error("No input device manager; the hotkey is not available");
      return;
    }
    const bool plain = g_hotkey.modifier == HotkeyConfig::None;
    spdlog::info("Hotkey: {}{}0x{:02X} (DirectInput scan code)", plain ? "" : ModifierName(g_hotkey.modifier), plain ? "" : "+",
        g_hotkey.key);
  }

  void OnMessage(SKSE::MessagingInterface::Message* a_message)
  {
    if (!a_message) {
      return;
    }
    try {
      switch (a_message->type) {
      case SKSE::MessagingInterface::kPostLoad:
        Setup();
        break;
      case SKSE::MessagingInterface::kInputLoaded:
        OnInputLoaded();
        break;
      case SKSE::MessagingInterface::kDataLoaded:
        HotkeyInput::SetReady(); // the main menu is about to show
        break;
      default:
        break;
      }
    } catch (const std::exception& e) {
      spdlog::error("SKSE message {} failed: {}", a_message->type, e.what());
    } catch (...) {
      spdlog::error("SKSE message {} failed", a_message->type);
    }
  }
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
  try {
    // No log: CommonLib's own logger would open the same ClaudeChat.log. The trampoline has room
    // for the one call KeyGuardHook replaces.
    SKSE::Init(a_skse, { .log = false, .trampoline = true, .trampolineSize = 14 });
    InitializeLogging();
    spdlog::info("ClaudeChat {} loaded", ClaudeChat::VersionString());

    g_hotkey = LoadHotkey(kIniPath);
    g_openOnConnect = LoadOpenOnConnect(kIniPath);
    spdlog::info("A connecting session {}", g_openOnConnect ? "opens the window" : "only gives a notice");

    const auto messaging = SKSE::GetMessagingInterface();
    if (!messaging || !messaging->RegisterListener(OnMessage)) {
      spdlog::error("Not active: could not register for SKSE messages");
    }
    return true;
  } catch (const std::exception& e) {
    spdlog::error("Load failed: {}", e.what()); // lost if the log file was not opened yet
    return false;
  } catch (...) {
    spdlog::error("Load failed");
    return false;
  }
}
