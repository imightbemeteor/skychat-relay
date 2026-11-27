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
		// Reports whether the chat window is open right now (the framework's own flag). Must be safe
		// to call from devbench's server thread.
		using WindowOpenFn = bool (*)();

		// Registers `claudechat.post` with handlers that touch only `model`, which must outlive the
		// game, and `windowOpen`, which the handler asks before each post so the model's idea of the
		// window (and so the "Claude replied" notice) follows the framework's. Call at kPostLoad or
		// later. Returns false (registering nothing) if devbench's interface is missing.
		bool Install(ChatModel& model, WindowOpenFn windowOpen);

		// Emits `claudechat.message` with MessageJson(msg). Does nothing before Install succeeded.
		// Never throws.
		void Emit(const Outgoing& msg);

		// What the tool handler is given as its context.
		struct PostContext
		{
			ChatModel* model{ nullptr };
			WindowOpenFn windowOpen{ nullptr };
		};

	private:
		DevBenchAPI::IDevBenchInterface001* _api{ nullptr };
		PostContext _post{};
	};
}
