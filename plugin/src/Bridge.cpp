#include "Bridge.h"

#include "Json.h"

#include <DevBenchAPI.h>

#include <string>

namespace ClaudeChat
{
	namespace
	{
		constexpr auto kToolName = "claudechat.post";
		constexpr auto kEventTopic = "claudechat.message";

		// Global Constraints' tool args: { role: "assistant" | "status", text, ackId?, server }.
		constexpr auto kDescriptor = R"json({
"description": "Post to the in-game Claude Chat window. role 'assistant' appends a reply; role 'status' sets the status line. Every call is also a heartbeat, and ackId marks that sent message as delivered. Returns { accepted: <the server instance id the window currently accepts> }.",
"inputSchema": {
  "type": "object",
  "properties": {
    "role": { "type": "string", "enum": ["assistant", "status"], "description": "assistant: a reply; status: the status line text" },
    "text": { "type": "string", "description": "the reply, or the status text" },
    "options": { "type": "array", "items": { "type": "string" }, "minItems": 2, "maxItems": 6, "description": "optional, assistant only: 2 to 6 short answers shown as buttons; a click is sent back as a user message flagged as a choice" },
    "ackId": { "type": "integer", "description": "optional: id of the claudechat.message this post acknowledges" },
    "server": { "type": "string", "description": "the calling server's instance id" }
  },
  "required": ["role", "text", "server"]
},
"readOnly": false
})json";

		constexpr auto kBadArgs = R"({"error":"claudechat.post: arguments must be an object with a string 'role' and a non-empty string 'server'"})";
		constexpr auto kInternal = R"({"error":"claudechat.post: internal error"})";

		// Runs on the main thread; one notice per call.
		void QueueReplyNotice()
		{
			if (const auto tasks = SKSE::GetTaskInterface()) {
				tasks->AddTask([] {
					// false: show every notice, even when one with the same text is still queued.
					RE::DebugNotification("Claude replied", nullptr, false);
				});
			}
		}

		// devbench's ToolFn. Runs on devbench's server thread. Touches only the ChatModel; the HUD
		// notice is handed to the main thread through SKSE's task queue. Writes exactly once and lets
		// no exception cross back into devbench.
		void HandlePost(void* a_ctx, const char* a_argsJson, void* a_sink, DevBenchAPI::WriteFn a_write)
		{
			if (!a_write) {
				return;
			}
			std::string result;
			const char* reply = kInternal;
			try {
				const auto ctx = static_cast<const Bridge::PostContext*>(a_ctx);
				const auto model = ctx ? ctx->model : nullptr;
				const auto args = ParsePost(a_argsJson ? a_argsJson : "");
				if (!model) {
					reply = kInternal;
				} else if (!args) {
					reply = kBadArgs;
				} else {
					// The framework's flag is the truth: a close we did not make must still give a notice.
					if (ctx->windowOpen) {
						model->SetWindowOpen(ctx->windowOpen());
					}
					result = PostResultJson(model->Post(*args));
					reply = result.c_str();
					while (model->TakeUnreadNotice()) {
						QueueReplyNotice();
					}
				}
			} catch (...) {
				reply = result.empty() ? kInternal : result.c_str();
			}
			a_write(a_sink, reply);
		}
	}

	bool Bridge::Install(ChatModel& model, WindowOpenFn windowOpen)
	{
		const auto api = DevBenchAPI::GetDevBenchInterface001();
		if (!api) {
			return false;
		}
		_api = api;
		_post = PostContext{ &model, windowOpen };
		const bool isNew = api->RegisterTool(kToolName, kDescriptor, &HandlePost, &_post);
		spdlog::info("Registered devbench tool {}{} (devbench build {}); events go to topic {}", kToolName,
			isNew ? "" : " (devbench reports a tool of that name already existed; it is replaced)",
			api->GetBuildNumber(), kEventTopic);
		return true;
	}

	void Bridge::Emit(const Outgoing& msg)
	{
		if (!_api) {
			return;
		}
		try {
			const auto payload = MessageJson(msg.id, msg.text, msg.sentAt, msg.choice);
			_api->EmitEvent(kEventTopic, payload.c_str());
		} catch (const std::exception& e) {
			spdlog::error("Could not emit {} for message {}: {}", kEventTopic, msg.id, e.what());
		} catch (...) {
			spdlog::error("Could not emit {} for message {}", kEventTopic, msg.id);
		}
	}
}
