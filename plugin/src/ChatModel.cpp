#include "ChatModel.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace ClaudeChat
{
	namespace
	{
		constexpr std::string_view kTruncated = " \xE2\x80\xA6[truncated]";  // " …[truncated]"

		std::string Truncate(std::string_view text)
		{
			if (text.size() <= ChatModel::kMaxEntryBytes) {
				return std::string{ text };
			}
			auto cut = ChatModel::kMaxEntryBytes;
			// Do not split a UTF-8 sequence: back up to a character boundary.
			while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
				--cut;
			}
			std::string out{ text.substr(0, cut) };
			out += kTruncated;
			return out;
		}

		bool IsBlank(std::string_view text)
		{
			return std::all_of(text.begin(), text.end(),
				[](char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; });
		}
	}

	ChatModel::ChatModel(std::function<int64_t()> clock) :
		_clock(std::move(clock))
	{}

	void ChatModel::AppendLocked(Stored stored)
	{
		_history.push_back(std::move(stored));
		if (_history.size() > kHistoryCap) {
			_history.erase(_history.begin(), _history.begin() + static_cast<std::ptrdiff_t>(_history.size() - kHistoryCap));
		}
	}

	Outgoing ChatModel::AddUserLocked(std::string_view text, int64_t now)
	{
		const int id = _nextId++;
		AppendLocked({ { EntryKind::User, id, Truncate(text), Delivery::Sending, now }, std::string{ text } });
		return { id, std::string{ text }, now };
	}

	std::optional<Outgoing> ChatModel::Send(std::string_view text)
	{
		if (IsBlank(text)) {
			return std::nullopt;
		}
		std::scoped_lock lock{ _mutex };
		return AddUserLocked(text, _clock());
	}

	std::optional<Outgoing> ChatModel::Resend(int id)
	{
		std::scoped_lock lock{ _mutex };
		const auto now = _clock();
		ExpireLocked(now);
		const auto it = std::find_if(_history.begin(), _history.end(), [id](const Stored& s) {
			return s.entry.kind == EntryKind::User && s.entry.id == id;
		});
		if (it == _history.end() || it->entry.delivery != Delivery::NotDelivered) {
			return std::nullopt;
		}
		const std::string full = it->fullText;  // copy: AddUserLocked may invalidate the iterator
		return AddUserLocked(full, now);
	}

	void ChatModel::ExpireLocked(int64_t now)
	{
		for (auto& s : _history) {
			if (s.entry.kind == EntryKind::User && s.entry.delivery == Delivery::Sending &&
				now - s.entry.at >= kAckTimeoutMs) {
				s.entry.delivery = Delivery::NotDelivered;
			}
		}
	}

	bool ChatModel::ConnectedLocked(int64_t now) const
	{
		return _hasServer && now - _lastPostAt < kSilenceMs;
	}

	std::string ChatModel::Post(const PostArgs& args)
	{
		std::scoped_lock lock{ _mutex };
		const auto now = _clock();

		if (!_hasServer || (args.server != _server && !ConnectedLocked(now))) {
			if (_hasServer && args.server != _server) {
				_status = "channel not confirmed";  // the old server's status says nothing about the new one
			}
			_hasServer = true;
			_server = args.server;
		} else if (args.server != _server) {
			return _server;  // another server's post: ignored entirely
		}
		_lastPostAt = now;

		ExpireLocked(now);
		if (args.ackId) {
			for (auto& s : _history) {
				if (s.entry.kind == EntryKind::User && s.entry.id == *args.ackId &&
					(s.entry.delivery == Delivery::Sending || s.entry.delivery == Delivery::NotDelivered)) {
					s.entry.delivery = Delivery::SentToSession;
				}
			}
		}

		if (args.role == "status") {
			_status = args.text;
		} else if (args.role == "assistant") {
			AppendLocked({ { EntryKind::Assistant, 0, Truncate(args.text), Delivery::None, now }, {} });
			if (!_windowOpen) {
				++_unread;
			}
		}
		// Any other role: heartbeat and ackId only.
		return _server;
	}

	void ChatModel::SetWindowOpen(bool open)
	{
		std::scoped_lock lock{ _mutex };
		_windowOpen = open;
		if (open) {
			_unread = 0;
		}
	}

	bool ChatModel::TakeUnreadNotice()
	{
		std::scoped_lock lock{ _mutex };
		if (_unread == 0) {
			return false;
		}
		--_unread;
		return true;
	}

	ChatModel::View ChatModel::Snapshot()
	{
		std::scoped_lock lock{ _mutex };
		const auto now = _clock();
		ExpireLocked(now);
		View view;
		view.entries.reserve(_history.size());
		for (const auto& s : _history) {
			view.entries.push_back(s.entry);
		}
		view.status = ConnectedLocked(now) ? _status : "no session connected";
		return view;
	}
}
