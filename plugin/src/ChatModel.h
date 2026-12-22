#pragma once

#include <cstdint>
#include <memory>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Markdown.h"

namespace ClaudeChat
{
  enum class EntryKind
  {
    User,
    Assistant
  };
  enum class Delivery
  {
    Sending,
    SentToSession,
    NotDelivered,
    None
  };

  struct Entry
  {
    EntryKind kind;
    int id; // user entries: the message id; assistant entries: the reply id (from 1)
    std::string text;
    Delivery delivery;
    int64_t at;                              // epoch ms
    std::shared_ptr<const Md::Document> doc; // assistant only; null if parsing failed (draw plain text)
    std::vector<std::string> options;        // assistant only; after ToLatin1
    int chosen = -1;                         // index of the clicked option
  };

  struct Outgoing
  {
    int id;
    std::string text; // full, untruncated
    int64_t sentAt;
    bool choice = false;
  };

  struct PostArgs
  {
    std::string role;
    std::string text;
    std::optional<int> ackId;
    std::string server;
    std::vector<std::string> options;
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
    // Succeeds only if reply replyId is the last entry, nothing is chosen yet and option is valid
    // and not blank (as Send judges it).
    std::optional<Outgoing> Choose(int replyId, std::size_t option);
    std::string Post(const PostArgs& args); // returns the accepted server id
    void SetWindowOpen(bool open);          // opening clears unread
    bool TakeUnreadNotice();                // true once per reply that arrived while closed (counted)
    // The allowed connection is gone: 'no session connected' at once, and typed messages are
    // treated as when the session is silent, until the next post.
    void Disconnected();

    struct View
    {
      std::vector<Entry> entries;
      std::string status;
    };
    View Snapshot(); // also applies the 15 s and 10 s timeouts

  private:
    struct Stored
    {
      Entry entry;
      std::string fullText; // untruncated, kept for Resend
      bool choice = false;  // the user message was a clicked option
    };

    Outgoing AddUserLocked(std::string_view text, int64_t now, bool choice = false);
    void ExpireLocked(int64_t now);
    void AppendLocked(Stored stored);
    bool ConnectedLocked(int64_t now) const;

    std::function<int64_t()> _clock;
    std::mutex _mutex;
    std::vector<Stored> _history;
    int _nextId{ 1 };
    int _nextReplyId{ 1 };
    bool _windowOpen{ false };
    int _unread{ 0 }; // replies that arrived while the window was closed and have not been noticed
    bool _hasServer{ false };
    std::string _server;
    int64_t _lastPostAt{ 0 };
    bool _disconnected{ false }; // Disconnected() was called and nothing has posted since
    std::string _status{ "ready" };
  };
}
