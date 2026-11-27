#include "Bridge.h"
#include "ChatModel.h"
#include "Hotkey.h"
#include "HotkeyInput.h"
#include "Version.h"
#include "Window.h"

#include <DevBenchAPI.h>

#include <chrono>
#include <exception>
#include <filesystem>
#include <memory>
#include <string>

namespace
{
	using namespace ClaudeChat;

	constexpr auto kIniPath = "Data/SKSE/Plugins/ClaudeChat.ini";  // beside the DLL

	HotkeyConfig g_hotkey;
	bool g_active = false;          // devbench and the framework were found and everything registered
	bool g_setupDone = false;       // Setup ran to a decision (installed, or gave up): it never runs again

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
		} catch (...) {
		}
	}

	// Runs at kPostLoad and, if devbench was not found then, once more at kPostPostLoad: devbench
	// answers the interface request from its SKSE message listener, which may not be listening yet
	// when our kPostLoad arrives first. Installs at most once.
	void Setup(bool lastChance)
	{
		if (g_setupDone) {
			return;
		}
		const bool hasDevbench = DevBenchAPI::GetDevBenchInterface001() != nullptr;
		const bool hasFramework = Window::FrameworkInstalled();
		if (!hasDevbench && hasFramework && !lastChance) {
			spdlog::info("devbench not found at kPostLoad; trying again at kPostPostLoad");
			return;
		}
		g_setupDone = true;
		if (!hasDevbench || !hasFramework) {
			spdlog::warn("Not active: {} not found",
				!hasDevbench && !hasFramework ? "devbench and SKSE Menu Framework" :
				!hasDevbench                  ? "devbench" :
				                                "SKSE Menu Framework");
			return;
		}

		// Never freed: devbench's server thread and the render thread may use them until the
		// process exits, after static destructors would have run.
		auto* model = new ChatModel{ &NowMs };
		auto* bridge = new Bridge{};

		// The window first: if the tool then could not be registered, a closed window nobody opens
		// is harmless; a tool feeding a model nobody can see is not.
		if (!Window::Install(*model, *bridge, g_hotkey)) {
			return;
		}
		if (!bridge->Install(*model, &Window::IsOpen)) {
			spdlog::error("Not active: devbench's interface went away before the tool was registered");
			return;
		}
		g_active = true;
	}

	void OnInputLoaded()
	{
		if (!g_active) {
			return;
		}
		if (!HotkeyInput::Install(g_hotkey, &Window::Toggle)) {
			spdlog::error("No input device manager; the hotkey is not available");
			return;
		}
		const bool plain = g_hotkey.modifier == HotkeyConfig::None;
		spdlog::info("Hotkey: {}{}0x{:02X} (DirectInput scan code)", plain ? "" : ModifierName(g_hotkey.modifier),
			plain ? "" : "+", g_hotkey.key);
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_message)
	{
		if (!a_message) {
			return;
		}
		try {
			switch (a_message->type) {
			case SKSE::MessagingInterface::kPostLoad:
				Setup(false);
				break;
			case SKSE::MessagingInterface::kPostPostLoad:
				Setup(true);
				break;
			case SKSE::MessagingInterface::kInputLoaded:
				OnInputLoaded();
				break;
			case SKSE::MessagingInterface::kDataLoaded:
				HotkeyInput::SetReady();  // the main menu is about to show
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
		// false: skip CommonLib's own logger, which would open the same ClaudeChat.log.
		SKSE::Init(a_skse, false);
		InitializeLogging();
		spdlog::info("ClaudeChat {} loaded", ClaudeChat::VersionString());

		g_hotkey = LoadHotkey(kIniPath);

		const auto messaging = SKSE::GetMessagingInterface();
		if (!messaging || !messaging->RegisterListener(OnMessage)) {
			spdlog::error("Not active: could not register for SKSE messages");
		}
		return true;
	} catch (const std::exception& e) {
		spdlog::error("Load failed: {}", e.what());  // lost if the log file was not opened yet
		return false;
	} catch (...) {
		spdlog::error("Load failed");
		return false;
	}
}
