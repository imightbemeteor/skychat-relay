#pragma once

#include "LinkProtocol.h"

#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace ClaudeChat
{
	// Decides which pipe connection is the allowed one. Game-free; the pipe server sends the effects.
	// Every public method locks one mutex.
	class LinkGate
	{
	public:
		using Conn = int;
		// Send `conn` a hello line with `state`, then close it if `close`. Effects come in the order to send.
		struct Effect
		{
			Conn conn;
			LinkProtocol::State state;
			bool close;
		};
		struct Request
		{
			Conn conn;
			std::string name;
			std::string replaces;  // the allowed session's name; empty for a first connection
		};

		explicit LinkGate(bool confirm);

		// A hello from `conn`. Ignored (no effects) when `conn` is already allowed or pending.
		std::vector<Effect> Hello(Conn conn, std::string name);
		// The banner's buttons, for the request the banner drew (`expected`). No pending request, or a
		// pending request from another connection, gives no effects and changes nothing.
		std::vector<Effect> Decide(bool allow, Conn expected);
		// The connection is gone. Gives no effects; updates state.
		std::vector<Effect> Closed(Conn conn);

		std::optional<Conn> Allowed() const;
		// The allowed session's name, as Hello cleaned it.
		std::optional<std::string> AllowedName() const;
		std::optional<Request> Pending() const;

	private:
		struct Session
		{
			Conn conn;
			std::string name;
		};

		mutable std::mutex _mutex;
		bool _confirm;
		std::optional<Session> _allowed;
		std::optional<Request> _pending;
	};
}
