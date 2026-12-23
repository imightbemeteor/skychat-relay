#include "LinkGate.h"

#include "Latin1.h"

#include <utility>

namespace SkyChat
{
  namespace
  {
    constexpr std::size_t kMaxName = 60;

    std::string CleanName(std::string name)
    {
      name = ToLatin1(name);
      if (name.size() > kMaxName) {
        name.resize(kMaxName);
      }
      return name;
    }
  }

  std::vector<LinkGate::Effect> LinkGate::Hello(Conn conn, std::string name)
  {
    const std::lock_guard lock{ _mutex };
    using State = LinkProtocol::State;
    if ((_allowed && _allowed->conn == conn) || (_pending && _pending->conn == conn)) {
      return {};
    }
    name = CleanName(std::move(name));
    std::vector<Effect> effects;
    if (_pending) {
      effects.push_back({ _pending->conn, State::Refused, true });
    }
    _pending = Request{ conn, std::move(name), _allowed ? _allowed->name : std::string{} };
    effects.push_back({ conn, State::Waiting, false });
    return effects;
  }

  std::vector<LinkGate::Effect> LinkGate::Decide(bool allow, Conn expected)
  {
    const std::lock_guard lock{ _mutex };
    using State = LinkProtocol::State;
    if (!_pending || _pending->conn != expected) {
      return {};
    }
    Request request = std::move(*_pending);
    _pending.reset();
    if (!allow) {
      return { { request.conn, State::Refused, true } };
    }
    std::vector<Effect> effects;
    if (_allowed) {
      effects.push_back({ _allowed->conn, State::Replaced, true });
    }
    _allowed = Session{ request.conn, std::move(request.name) };
    effects.push_back({ request.conn, State::Allowed, false });
    return effects;
  }

  std::vector<LinkGate::Effect> LinkGate::Disconnect()
  {
    const std::lock_guard lock{ _mutex };
    if (!_allowed) {
      return {};
    }
    const Conn conn = _allowed->conn;
    _allowed.reset();
    if (_pending) {
      _pending->replaces.clear(); // nothing left to take over
    }
    return { { conn, LinkProtocol::State::Disconnected, true } };
  }

  std::vector<LinkGate::Effect> LinkGate::Closed(Conn conn)
  {
    const std::lock_guard lock{ _mutex };
    if (_allowed && _allowed->conn == conn) {
      _allowed.reset();
      if (_pending) {
        _pending->replaces.clear(); // nothing left to take over
      }
    } else if (_pending && _pending->conn == conn) {
      _pending.reset();
    }
    return {};
  }

  std::optional<LinkGate::Conn> LinkGate::Allowed() const
  {
    const std::lock_guard lock{ _mutex };
    if (_allowed) {
      return _allowed->conn;
    }
    return std::nullopt;
  }

  std::optional<std::string> LinkGate::AllowedName() const
  {
    const std::lock_guard lock{ _mutex };
    if (_allowed) {
      return _allowed->name;
    }
    return std::nullopt;
  }

  std::optional<LinkGate::Request> LinkGate::Pending() const
  {
    const std::lock_guard lock{ _mutex };
    return _pending;
  }
}
