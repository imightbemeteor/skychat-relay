#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ClaudeChat
{
	enum class EntryKind { User, Assistant };
	enum class Delivery { Sending, SentToSession, NotDelivered, None };

	struct Entry
	{
		EntryKind kind;
		int id;  // user entries: the message id; assistant entries: 0
		std::string text;
		Delivery delivery;
		int64_t at;  // epoch ms
	};

	struct Outgoing
	{
		int id;
		std::string text;  // full, untruncated
		int64_t sentAt;
	};

	struct PostArgs
	{
		std::string role;
		std::string text;
		std::optional<int> ackId;
		std::string server;
	};

	// State of the chat window. Thread-safe: every public method locks one mutex.
	class ChatModel
	{
	public:
		static constexpr int64_t kAckTimeoutMs = 15000;
		static constexpr int64_t kSilenceMs = 10000;
		static constexpr std::size_t kHistoryCap = 200;
		static constexpr std::size_t kMaxEntryBytes = 8000;

		explicit ChatModel(std::function<int64_t()> clock);

		std::optional<Outgoing> Send(std::string_view text);
		std::optional<Outgoing> Resend(int id);
		std::string Post(const PostArgs& args);  // returns the accepted server id
		void SetWindowOpen(bool open);           // opening clears unread
		bool TakeUnreadNotice();                 // true once per reply that arrived while closed (counted)

		struct View
		{
			std::vector<Entry> entries;
			std::string status;
		};
		View Snapshot();  // also applies the 15 s and 10 s timeouts

	private:
		struct Stored
		{
			Entry entry;
			std::string fullText;  // untruncated, kept for Resend
		};

		Outgoing AddUserLocked(std::string_view text, int64_t now);
		void ExpireLocked(int64_t now);
		void AppendLocked(Stored stored);
		bool ConnectedLocked(int64_t now) const;

		std::function<int64_t()> _clock;
		std::mutex _mutex;
		std::vector<Stored> _history;
		int _nextId{ 1 };
		bool _windowOpen{ false };
		int _unread{ 0 };  // replies that arrived while the window was closed and have not been noticed
		bool _hasServer{ false };
		std::string _server;
		int64_t _lastPostAt{ 0 };
		std::string _status{ "channel not confirmed" };
	};
}
