#include "ChatModel.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace ClaudeChat;

namespace
{
  struct Fixture
  {
    int64_t now{ 1000 };
    ChatModel model{ [this] { return now; } };

    std::string Heartbeat(const std::string& server = "A", const std::string& text = "ready")
    {
      return model.Post({ "status", text, std::nullopt, server });
    }
  };
}

TEST_CASE("Send returns ids from 1 and adds a 'sending' entry")
{
  Fixture f;
  const auto out = f.model.Send("hi");
  REQUIRE(out);
  CHECK(out->id == 1);
  CHECK(out->text == "hi");
  CHECK(out->sentAt == 1000);
  CHECK(f.model.Send("again")->id == 2);

  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 2);
  CHECK(view.entries[0].kind == EntryKind::User);
  CHECK(view.entries[0].id == 1);
  CHECK(view.entries[0].delivery == Delivery::Sending);
  CHECK(view.entries[0].at == 1000);
}

TEST_CASE("Send of empty or whitespace-only text returns nullopt and adds nothing")
{
  Fixture f;
  CHECK_FALSE(f.model.Send(""));
  CHECK_FALSE(f.model.Send("  \t\r\n"));
  CHECK(f.model.Snapshot().entries.empty());
  CHECK(f.model.Send("x")->id == 1); // no id consumed
}

TEST_CASE("Post with ackId marks that entry SentToSession")
{
  Fixture f;
  f.model.Send("one");
  f.model.Send("two");
  f.model.Post({ "assistant", "ok", 2, "A" });
  const auto view = f.model.Snapshot();
  CHECK(view.entries[0].delivery == Delivery::Sending);
  CHECK(view.entries[1].delivery == Delivery::SentToSession);
}

TEST_CASE("ackId is honoured on a status post and on an unknown role")
{
  Fixture f;
  f.model.Send("one");
  f.model.Send("two");
  f.model.Post({ "status", "ready", 1, "A" });
  f.model.Post({ "bogus", "", 2, "A" });
  const auto view = f.model.Snapshot();
  CHECK(view.entries[0].delivery == Delivery::SentToSession);
  CHECK(view.entries[1].delivery == Delivery::SentToSession);
  CHECK(view.entries.size() == 2); // unknown role adds no entry
  CHECK(view.status == "ready");   // and does not change the status text
}

TEST_CASE("an unacknowledged entry becomes NotDelivered after 15000 ms")
{
  Fixture f;
  f.model.Send("hi");
  f.now += 14999;
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::Sending);
  f.now += 1;
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::NotDelivered);
}

TEST_CASE("an ack for an already NotDelivered entry still marks it SentToSession")
{
  Fixture f;
  f.model.Send("hi");
  f.now += 15000;
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::NotDelivered);
  f.model.Post({ "status", "ready", 1, "A" });
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::SentToSession);
}

TEST_CASE("an ack arriving at the 15 s boundary wins over the timeout")
{
  Fixture f;
  f.model.Send("hi");
  f.now += 15000;
  f.model.Post({ "status", "ready", 1, "A" }); // no Snapshot in between
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::SentToSession);
}

TEST_CASE("Resend of a NotDelivered entry issues a new id and a new 'sending' entry")
{
  Fixture f;
  f.model.Send("hello");
  CHECK_FALSE(f.model.Resend(1)); // still Sending
  f.now += 15000;
  const auto out = f.model.Resend(1);
  REQUIRE(out);
  CHECK(out->id == 2);
  CHECK(out->text == "hello");
  CHECK(out->sentAt == f.now);

  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 2);
  CHECK(view.entries[0].delivery == Delivery::NotDelivered);
  CHECK(view.entries[1].id == 2);
  CHECK(view.entries[1].delivery == Delivery::Sending);
  CHECK_FALSE(f.model.Resend(99));
  CHECK_FALSE(f.model.Resend(2));
}

TEST_CASE("Resend of a truncated entry sends the full text")
{
  Fixture f;
  const std::string big(9000, 'x');
  const auto first = f.model.Send(big);
  REQUIRE(first);
  CHECK(first->text.size() == 9000);
  f.now += 15000;
  const auto again = f.model.Resend(1);
  REQUIRE(again);
  CHECK(again->text == big);
}

TEST_CASE("Post role assistant appends a reply and counts unread replies while the window is closed")
{
  Fixture f;
  f.model.Post({ "assistant", "reply", std::nullopt, "A" });
  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 1);
  CHECK(view.entries[0].kind == EntryKind::Assistant);
  CHECK(view.entries[0].text == "reply");
  CHECK(f.model.TakeUnreadNotice());
  CHECK_FALSE(f.model.TakeUnreadNotice()); // once per reply

  f.model.Post({ "assistant", "two", std::nullopt, "A" });
  f.model.Post({ "assistant", "three", std::nullopt, "A" });
  f.model.Post({ "status", "ready", std::nullopt, "A" }); // a status post is not a reply
  CHECK(f.model.TakeUnreadNotice());
  CHECK(f.model.TakeUnreadNotice()); // two replies, two notices
  CHECK_FALSE(f.model.TakeUnreadNotice());

  f.model.SetWindowOpen(true);
  f.model.Post({ "assistant", "again", std::nullopt, "A" });
  CHECK_FALSE(f.model.TakeUnreadNotice());

  f.model.SetWindowOpen(false);
  f.model.Post({ "assistant", "third", std::nullopt, "A" });
  f.model.SetWindowOpen(true); // opening clears unread
  CHECK_FALSE(f.model.TakeUnreadNotice());
}

TEST_CASE("Post role status sets the status line")
{
  Fixture f;
  f.Heartbeat("A", "Claude is working");
  CHECK(f.model.Snapshot().status == "Claude is working");
  f.Heartbeat("A", "ready");
  CHECK(f.model.Snapshot().status == "ready");
  CHECK(f.model.Snapshot().entries.empty());
}

TEST_CASE("status is 'no session connected' until a post arrives, and again after 10000 ms of silence")
{
  Fixture f;
  CHECK(f.model.Snapshot().status == "no session connected");
  f.Heartbeat();
  CHECK(f.model.Snapshot().status == "ready");
  f.now += 9999;
  CHECK(f.model.Snapshot().status == "ready");
  f.now += 1;
  CHECK(f.model.Snapshot().status == "no session connected");
  f.Heartbeat();
  CHECK(f.model.Snapshot().status == "ready");
}

TEST_CASE("Disconnected shows 'no session connected' at once, until the next post")
{
  Fixture f;
  f.Heartbeat("link", "Claude is working");
  f.now += 100;
  f.model.Disconnected();
  CHECK(f.model.Snapshot().status == "no session connected");
  f.Heartbeat("link", "ready");
  CHECK(f.model.Snapshot().status == "ready");
}

TEST_CASE("after Disconnected a typed message is treated as when silent: not delivered after 15000 ms")
{
  Fixture f;
  f.Heartbeat("link");
  f.model.Disconnected();
  f.model.Send("anyone there?");
  f.now += 14999;
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::Sending);
  f.now += 1;
  CHECK(f.model.Snapshot().entries[0].delivery == Delivery::NotDelivered);
}

TEST_CASE("after Disconnected another server is accepted at once, as after silence")
{
  Fixture f;
  f.Heartbeat("A");
  f.model.Disconnected();
  CHECK(f.Heartbeat("B", "Claude is working") == "B");
  CHECK(f.model.Snapshot().status == "Claude is working");
}

TEST_CASE("an unknown role counts as a heartbeat")
{
  Fixture f;
  f.model.Post({ "bogus", "", std::nullopt, "A" });
  CHECK_FALSE(f.model.Snapshot().status == "no session connected");
}

TEST_CASE("first server seen is accepted; a second server's posts are ignored and told the accepted id")
{
  Fixture f;
  CHECK(f.Heartbeat("A", "ready") == "A");
  f.model.Send("hi");
  f.now += 1000;
  CHECK(f.model.Post({ "assistant", "intruder", 1, "B" }) == "A");
  CHECK(f.Heartbeat("B", "Claude is working") == "A");
  const auto view = f.model.Snapshot();
  CHECK(view.status == "ready");
  REQUIRE(view.entries.size() == 1);                    // no reply appended
  CHECK(view.entries[0].delivery == Delivery::Sending); // ack ignored
  CHECK_FALSE(f.model.TakeUnreadNotice());
}

TEST_CASE("a rejected server's post does not count as a heartbeat")
{
  Fixture f;
  f.Heartbeat("A");
  f.now += 6000;
  f.Heartbeat("B");
  f.now += 4000; // 10000 since A
  CHECK(f.model.Snapshot().status == "no session connected");
}

TEST_CASE("the accepted server is replaced after 10000 ms of silence")
{
  Fixture f;
  f.Heartbeat("A");
  f.now += 9999;
  CHECK(f.Heartbeat("B") == "A");
  f.now += 10000; // A silent since 9999 ago? no: A last posted at start, so long silent
  CHECK(f.Heartbeat("B", "Claude is working") == "B");
  CHECK(f.model.Snapshot().status == "Claude is working");
  CHECK(f.Heartbeat("A") == "B");
}

TEST_CASE("a newly accepted server starts at 'ready', not the old server's status")
{
  Fixture f;
  f.Heartbeat("A", "Claude is working");
  f.now += 10000; // A silent
  f.model.Post({ "assistant", "hello from B", std::nullopt, "B" });
  CHECK(f.model.Snapshot().status == "ready");
  f.Heartbeat("B", "Claude is working");
  CHECK(f.model.Snapshot().status == "Claude is working");
}

TEST_CASE("the initial status is 'ready': shown once a first post that sets no status arrives")
{
  Fixture f;
  CHECK(f.model.Snapshot().status == "no session connected"); // nothing posted yet
  f.model.Post({ "bogus", "", std::nullopt, "link" });
  CHECK(f.model.Snapshot().status == "ready");
}

TEST_CASE("the same server coming back after silence keeps its status text")
{
  Fixture f;
  f.Heartbeat("A", "Claude is working");
  f.now += 10000;
  f.model.Post({ "bogus", "", std::nullopt, "A" });
  CHECK(f.model.Snapshot().status == "Claude is working");
}

TEST_CASE("history is capped at 200 entries, oldest dropped")
{
  Fixture f;
  for (int i = 1; i <= 205; ++i) {
    f.model.Send("m" + std::to_string(i));
  }
  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 200);
  CHECK(view.entries.front().text == "m6");
  CHECK(view.entries.back().text == "m205");
}

TEST_CASE("an entry over 8000 characters is truncated with the truncation marker")
{
  Fixture f;
  const std::string suffix = " ...[truncated]";

  const std::string big(8001, 'x');
  const auto out = f.model.Send(big);
  CHECK(out->text.size() == 8001); // Outgoing is untruncated
  f.model.Post({ "assistant", big, std::nullopt, "A" });
  f.model.Send(std::string(8000, 'y'));

  const auto view = f.model.Snapshot();
  CHECK(view.entries[0].text == std::string(8000, 'x') + suffix);
  CHECK(view.entries[1].text == std::string(8000, 'x') + suffix);
  CHECK(view.entries[2].text == std::string(8000, 'y')); // exactly 8000: untouched
}

TEST_CASE("truncation does not split a UTF-8 sequence")
{
  Fixture f;
  // 7999 ASCII bytes then 'é' (2 bytes) straddling byte 8000.
  const std::string text = std::string(7999, 'a') + "\xC3\xA9" + "tail";
  f.model.Send(text);
  const auto t = f.model.Snapshot().entries[0].text;
  CHECK(t == std::string(7999, 'a') + " ...[truncated]");
}

TEST_CASE("an assistant post is mapped to Latin-1, parsed, and numbered from 1")
{
  Fixture f;
  f.model.Post({ "assistant", "**hi** \xE2\x80\x94 x", std::nullopt, "A" });
  f.model.Post({ "assistant", "second", std::nullopt, "A" });
  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 2);
  CHECK(view.entries[0].text == "**hi** - x");
  CHECK(view.entries[0].doc != nullptr);
  CHECK(view.entries[0].id == 1);
  CHECK(view.entries[1].id == 2);
}

TEST_CASE("options are kept and Choose sends the option as a choice")
{
  Fixture f;
  f.model.Post({ "assistant", "pick", std::nullopt, "A", { "yes", "no \xE2\x80\x94 later" } });
  const auto out = f.model.Choose(1, 1);
  REQUIRE(out);
  CHECK(out->text == "no - later");
  CHECK(out->choice);
  const auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 2);
  CHECK(view.entries[0].chosen == 1);
  CHECK(view.entries[1].kind == EntryKind::User);
  CHECK_FALSE(f.model.Choose(1, 0));
}

TEST_CASE("Choose fails once anything follows the reply")
{
  Fixture f;
  f.model.Post({ "assistant", "pick", std::nullopt, "A", { "yes", "no" } });
  f.model.Send("typed");
  CHECK_FALSE(f.model.Choose(1, 0));
  CHECK_FALSE(f.model.Choose(7, 0));
}

TEST_CASE("Choose rejects a bad option index")
{
  Fixture f;
  f.model.Post({ "assistant", "pick", std::nullopt, "A", { "yes", "no" } });
  CHECK_FALSE(f.model.Choose(1, 2));
}

TEST_CASE("Choose refuses a blank option and leaves the reply open")
{
  Fixture f;
  f.model.Post({ "assistant", "pick", std::nullopt, "A", { "  \t", "", "yes" } });
  CHECK_FALSE(f.model.Choose(1, 0));
  CHECK_FALSE(f.model.Choose(1, 1));
  auto view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 1);
  CHECK(view.entries[0].chosen == -1);
  const auto out = f.model.Choose(1, 2);
  REQUIRE(out);
  CHECK(out->text == "yes");
  view = f.model.Snapshot();
  REQUIRE(view.entries.size() == 2);
  CHECK(view.entries[0].chosen == 2);
}

TEST_CASE("Resend of a choice keeps choice")
{
  Fixture f;
  f.model.Post({ "assistant", "pick", std::nullopt, "A", { "yes", "no" } });
  const auto out = f.model.Choose(1, 0);
  REQUIRE(out);
  f.now += ChatModel::kAckTimeoutMs;
  const auto again = f.model.Resend(out->id);
  REQUIRE(again);
  CHECK(again->choice);
  CHECK(again->text == "yes");
}

TEST_CASE("a greater-or-equal sign that starts a line is text, not a block quote")
{
  Fixture f;
  // U+2265 in a paragraph, a list item, a code span and a code block, and in an option.
  f.model.Post({ "assistant", "\xE2\x89\xA5 5 GB\n\n- \xE2\x89\xA5 60 fps\n\n`\xE2\x89\xA5 1`\n\n```\n\xE2\x89\xA5 2\n```\n",
      std::nullopt, "A", { "\xE2\x89\xA5 5", "no" } });
  const auto entry = f.model.Snapshot().entries.at(0);
  REQUIRE(entry.doc);
  const auto& blocks = entry.doc->blocks;
  REQUIRE(blocks.size() == 4);
  CHECK(blocks[0].quoteDepth == 0);
  CHECK(blocks[0].spans.at(0).text == ">= 5 GB");
  CHECK(blocks[1].quoteDepth == 0);
  CHECK(blocks[1].spans.at(0).text == ">= 60 fps");
  CHECK(blocks[2].spans.at(0).text == ">= 1");
  CHECK(blocks[3].code.starts_with(">= 2"));
  CHECK(entry.text.starts_with(">= 5 GB"));
  CHECK(entry.options.at(0) == ">= 5");
}
