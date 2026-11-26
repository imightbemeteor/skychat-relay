#include "Version.h"

// SKSEMenuFramework.h has no include guard and relies on <atomic> and
// <filesystem> being included before it; it is included here (and only here
// for now) so its compile problems surface in the scaffold.
#include <atomic>
#include <filesystem>
#include <SKSEMenuFramework.h>

#include <DevBenchAPI.h>

namespace
{
	void InitializeLogging()
	{
		auto directory = SKSE::log::log_directory();
		if (!directory) {
			return;
		}
		const auto path = *directory / "ClaudeChat.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto logger = std::make_shared<spdlog::logger>("ClaudeChat", std::move(sink));
		logger->set_level(spdlog::level::info);
		logger->flush_on(spdlog::level::info);
		logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
		spdlog::set_default_logger(std::move(logger));
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	// false: skip CommonLib's own logger, which would open the same ClaudeChat.log.
	SKSE::Init(a_skse, false);
	InitializeLogging();
	spdlog::info("ClaudeChat {} loaded", ClaudeChat::VersionString());
	return true;
}
