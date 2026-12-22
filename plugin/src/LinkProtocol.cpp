#include "LinkProtocol.h"

#include "JsonInternal.h"

namespace ClaudeChat::LinkProtocol
{
  using detail::Json;

  std::optional<ClientLine> ParseClientLine(std::string_view line)
  {
    try {
      const auto j = Json::parse(line.begin(), line.end(), nullptr, false);
      if (j.is_discarded() || !j.is_object()) {
        return std::nullopt;
      }
      const auto type = j.find("type");
      if (type == j.end() || !type->is_string()) {
        return std::nullopt;
      }
      const auto& t = type->get_ref<const std::string&>();
      if (t == "hello") {
        const auto protocol = j.find("protocol");
        const auto name = j.find("name");
        if (protocol == j.end() || !protocol->is_number_integer() || protocol->get<int64_t>() != kProtocol || name == j.end() ||
            !name->is_string()) {
          return std::nullopt;
        }
        return ClientLine{ Hello{ name->get<std::string>() } };
      }
      if (t == "post") {
        auto post = detail::PostFromJson(j);
        if (!post) {
          return std::nullopt;
        }
        return ClientLine{ std::move(*post) };
      }
      if (t == "bye") {
        return ClientLine{ Bye{} };
      }
      return std::nullopt;
    } catch (...) {
      return std::nullopt;
    }
  }

  std::string HelloLine(State state, uint32_t gamePid)
  {
    const char* name = "waiting";
    switch (state) {
    case State::Waiting:
      break;
    case State::Allowed:
      name = "allowed";
      break;
    case State::Refused:
      name = "refused";
      break;
    case State::Replaced:
      name = "replaced";
      break;
    }
    Json j = Json::object();
    j["type"] = "hello";
    j["protocol"] = kProtocol;
    j["state"] = name;
    j["gamePid"] = gamePid;
    return detail::Dump(j) + '\n';
  }

  std::string MessageLine(const Outgoing& msg)
  {
    Json j = Json::object();
    j["type"] = "message";
    j["id"] = msg.id;
    j["text"] = msg.text;
    j["sentAt"] = msg.sentAt;
    if (msg.choice) {
      j["choice"] = true;
    }
    return detail::Dump(j) + '\n';
  }

  std::string ClosingLine()
  {
    Json j = Json::object();
    j["type"] = "closing";
    return detail::Dump(j) + '\n';
  }

  std::vector<std::string> LineBuffer::Feed(std::string_view bytes)
  {
    std::vector<std::string> lines;
    if (_overflowed) {
      return lines;
    }
    while (!bytes.empty()) {
      const auto nl = bytes.find('\n');
      const auto chunk = bytes.substr(0, nl);
      if (_partial.size() + chunk.size() > kMaxLine) {
        _overflowed = true;
        _partial.clear();
        break;
      }
      _partial.append(chunk);
      if (nl == std::string_view::npos) {
        break;
      }
      lines.push_back(std::move(_partial));
      _partial.clear();
      bytes.remove_prefix(nl + 1);
    }
    return lines;
  }
}
