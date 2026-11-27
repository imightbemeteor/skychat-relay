#pragma once

#include "ChatModel.h"

namespace DevBenchAPI
{
	struct IDevBenchInterface001;
}

namespace ClaudeChat
{
	// The plugin's side of devbench: the `claudechat.post` tool (the channel server calls it) and the
	// `claudechat.message` event (the window emits it).
	class Bridge
	{
	public:
		// Registers `claudechat.post` with handlers that touch only `model`, which must outlive the
		// game. Call at kPostLoad or later. Returns false (registering nothing) if devbench's
		// interface is missing.
		bool Install(ChatModel& model);

		// Emits `claudechat.message` with MessageJson(msg). Does nothing before Install succeeded.
		// Never throws.
		void Emit(const Outgoing& msg);

	private:
		DevBenchAPI::IDevBenchInterface001* _api{ nullptr };
		ChatModel* _model{ nullptr };
	};
}
