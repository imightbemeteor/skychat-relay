#include "Link.h"

#include "LinkProtocol.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <exception>
#include <format>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

#include <windows.h>

#include <sddl.h>

namespace SkyChat
{
  namespace
  {
    constexpr auto kPipeName = LR"(\\.\pipe\SkyChat.v1)";
    constexpr DWORD kInstances = 4; // the allowed session, a request to take over, and room for two more
    constexpr DWORD kPipeBufferBytes = 65536;
    constexpr DWORD kReadBytes = 4096;
    // Output a client leaves unread past this closes it: it is not reading.
    constexpr std::size_t kMaxQueuedBytes = std::size_t{ 1024 } * 1024;
    // A connection that says no hello in this time is closed, so a program that connects and sends
    // nothing, or half a line, does not hold an instance for good.
    constexpr ULONGLONG kHelloTimeoutMs = 10000;
    // A connection being closed (refused, replaced, disconnected) gets this long for its last line to go out.
    constexpr ULONGLONG kCloseGraceMs = 2000;
    // An instance that could not be made is tried again after this.
    constexpr ULONGLONG kRetryMs = 1000;
    constexpr std::size_t kMaxLoggedName = 60;

    using Conn = LinkGate::Conn;
    using State = LinkProtocol::State;

    const char* StateName(State state)
    {
      switch (state) {
      case State::Waiting:
        return "waiting for Allow";
      case State::Allowed:
        return "allowed";
      case State::Refused:
        return "refused";
      case State::Replaced:
        return "replaced";
      case State::Disconnected:
        return "disconnected by the player";
      }
      return "?";
    }

    // The client's name as it may go into the log: no control characters (no forged log lines).
    std::string LogSafe(std::string_view text)
    {
      std::string out{ text.substr(0, kMaxLoggedName) };
      for (auto& c : out) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 0x20 || byte == 0x7F) {
          c = '?';
        }
      }
      return out;
    }

    std::string ErrorText(DWORD error)
    {
      switch (error) {
      case ERROR_BROKEN_PIPE:
      case ERROR_PIPE_NOT_CONNECTED:
      case ERROR_NO_DATA:
        return "the client closed it";
      default:
        return std::format("Windows error {}", error);
      }
    }

    // Runs on the main thread; one notice per call.
    void QueueNotice(std::string text)
    {
      if (const auto tasks = SKSE::GetTaskInterface()) {
        tasks->AddTask([text = std::move(text)] {
          // false: show every notice, even when one with the same text is still queued.
          RE::SendHUDMessage::ShowHUDMessage(text.c_str(), nullptr, false);
        });
      }
    }
  }

  // A line for one connection, then maybe a close: a gate effect or a message.
  struct LinkSend
  {
    Conn conn;
    std::string line;
    bool close = false;
    std::optional<State> state; // a hello line: logged when it is handed to the connection
  };

  namespace
  {
    LinkSend ToSend(const LinkGate::Effect& effect)
    {
      return { effect.conn, LinkProtocol::HelloLine(effect.state, GetCurrentProcessId()), effect.close, effect.state };
    }
  }

  // The pipe thread's state. Every pipe handle, OVERLAPPED, buffer and slot field belongs to the pipe
  // thread once Start has run (before that, to the main thread in Install). Other threads reach it
  // only through Push, which locks _outboxMutex and sets _wake, and RequestDisconnect, which sets
  // an atomic flag and _wake.
  class PipeServer
  {
  public:
    PipeServer(LinkGate& gate, ChatModel& model, Link::WindowOpenFn windowOpen, Link::ShowWindowFn showWindow,
        std::string requestNotice) :
      _gate(gate), _model(model), _windowOpen(windowOpen), _showWindow(showWindow), _requestNotice(std::move(requestNotice))
    {}

    // Only for a server whose thread never started (Create failed).
    ~PipeServer()
    {
      for (auto& slot : _slots) {
        if (slot.pipe != INVALID_HANDLE_VALUE) {
          CloseHandle(slot.pipe); // listening only: nothing is connected before Start
        }
        if (slot.ioEvent) {
          CloseHandle(slot.ioEvent);
        }
        if (slot.writeEvent) {
          CloseHandle(slot.writeEvent);
        }
      }
      if (_wake) {
        CloseHandle(_wake);
      }
      if (_security.lpSecurityDescriptor) {
        LocalFree(_security.lpSecurityDescriptor);
      }
    }

    PipeServer(const PipeServer&) = delete;
    PipeServer& operator=(const PipeServer&) = delete;

    // Main thread: the security descriptor, the events, and every instance, the first claiming the
    // name. False (logged) if the pipe could not be created.
    bool Create()
    {
      if (!MakeSecurity()) {
        return false;
      }
      _wake = CreateEventW(nullptr, FALSE, FALSE, nullptr); // auto-reset
      if (!_wake) {
        spdlog::error("Not active: could not create the pipe's events (Windows error {})", GetLastError());
        return false;
      }
      for (auto& slot : _slots) {
        // Manual-reset, as overlapped I/O wants; reset when a completion is taken.
        slot.ioEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        slot.writeEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!slot.ioEvent || !slot.writeEvent) {
          spdlog::error("Not active: could not create the pipe's events (Windows error {})", GetLastError());
          return false;
        }
        slot.io.hEvent = slot.ioEvent;
        slot.write.hEvent = slot.writeEvent;
      }
      const DWORD error = Open(_slots[0]); // the first instance: claims the name, or finds it taken
      if (error == ERROR_ACCESS_DENIED || error == ERROR_PIPE_BUSY) {
        spdlog::error("Not active: the pipe name is in use");
        return false;
      }
      if (error != ERROR_SUCCESS) {
        spdlog::error("Not active: could not create the pipe (Windows error {})", error);
        return false;
      }
      for (std::size_t i = 1; i < _slots.size(); ++i) {
        if (const DWORD e = Open(_slots[i]); e != ERROR_SUCCESS) {
          spdlog::warn("Pipe instance {} could not be made (Windows error {}); trying again", i, e);
          _slots[i].failLogged = true;
          _slots[i].retryAt = GetTickCount64() + kRetryMs;
        }
      }
      return true;
    }

    // Starts the pipe thread. It is never joined: like the model, it lives until the process exits.
    void Start()
    {
      std::thread{ [this] { Run(); } }.detach();
    }

    // Any thread. Hands lines to the pipe thread; never blocks on the pipe.
    void Push(std::vector<LinkSend> sends)
    {
      {
        const std::lock_guard lock{ _outboxMutex };
        for (auto& send : sends) {
          _outbox.push_back(std::move(send));
        }
      }
      SetEvent(_wake);
    }

    // Any thread. The pipe thread ends the allowed connection, after what is already queued.
    void RequestDisconnect()
    {
      _disconnectRequested.store(true);
      SetEvent(_wake);
    }

  private:
    struct Slot
    {
      enum class Phase
      {
        Idle,      // no instance; made again at retryAt
        Listening, // ConnectNamedPipe pending
        Connected
      };
      HANDLE pipe = INVALID_HANDLE_VALUE;
      HANDLE ioEvent = nullptr;    // ConnectNamedPipe, then each ReadFile
      HANDLE writeEvent = nullptr; // each WriteFile
      OVERLAPPED io{};
      OVERLAPPED write{};
      Phase phase = Phase::Idle;
      bool ioPending = false;    // io holds an operation the kernel has not given back
      bool writePending = false; // write likewise; out.front() is its data
      Conn conn = 0;
      LinkProtocol::LineBuffer lines;
      bool hello = false;
      ULONGLONG helloDeadline = 0;
      bool closing = false; // its last lines are going out, then it closes
      std::string closeReason;
      ULONGLONG closeDeadline = 0;
      ULONGLONG retryAt = 0;
      bool failLogged = false;
      std::deque<std::string> out; // not empty only while writePending
      std::size_t outBytes = 0;
      std::array<char, kReadBytes> buffer{};
    };

    bool MakeSecurity()
    {
      HANDLE token = nullptr;
      if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        spdlog::error("Not active: could not read the process token (Windows error {})", GetLastError());
        return false;
      }
      DWORD size = 0;
      GetTokenInformation(token, TokenUser, nullptr, 0, &size);
      std::vector<std::byte> user(size);
      const bool haveUser = size != 0 && GetTokenInformation(token, TokenUser, user.data(), size, &size);
      const DWORD userError = GetLastError();
      CloseHandle(token);
      if (!haveUser) {
        spdlog::error("Not active: could not read the current user (Windows error {})", userError);
        return false;
      }
      LPWSTR sid = nullptr;
      if (!ConvertSidToStringSidW(reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid, &sid)) {
        spdlog::error("Not active: could not read the current user's SID (Windows error {})", GetLastError());
        return false;
      }
      // A protected DACL with one entry: all access for the current user, and so none for anyone
      // else (nothing inherited either). Every instance is made with it.
      const std::wstring sddl = std::wstring{ L"D:P(A;;GA;;;" } + sid + L")";
      LocalFree(sid);
      PSECURITY_DESCRIPTOR descriptor = nullptr;
      if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(sddl.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) {
        spdlog::error("Not active: could not make the pipe's security descriptor (Windows error {})", GetLastError());
        return false;
      }
      _security = SECURITY_ATTRIBUTES{ sizeof(SECURITY_ATTRIBUTES), descriptor, FALSE };
      return true;
    }

    // Makes the slot's instance and starts listening. Returns the CreateNamedPipe error, or
    // ERROR_SUCCESS (a failed listen then leaves the slot Idle, to be tried again).
    // FILE_FLAG_FIRST_PIPE_INSTANCE whenever no other instance of ours exists, so a name another
    // process holds (or took while we had none) is never joined: that fails with ERROR_ACCESS_DENIED.
    DWORD Open(Slot& slot)
    {
      const bool first = std::ranges::none_of(_slots, [](const Slot& s) { return s.pipe != INVALID_HANDLE_VALUE; });
      const DWORD openMode = PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | (first ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0);
      const DWORD pipeMode = PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS;
      slot.pipe = CreateNamedPipeW(kPipeName, openMode, pipeMode, kInstances, kPipeBufferBytes, kPipeBufferBytes, 0, &_security);
      if (slot.pipe == INVALID_HANDLE_VALUE) {
        return GetLastError();
      }
      Listen(slot);
      return ERROR_SUCCESS;
    }

    void Listen(Slot& slot)
    {
      slot.phase = Slot::Phase::Listening;
      if (!ConnectNamedPipe(slot.pipe, &slot.io)) {
        const DWORD error = GetLastError();
        if (error == ERROR_IO_PENDING) {
          slot.ioPending = true;
          return;
        }
        if (error != ERROR_PIPE_CONNECTED) { // a client came between CreateNamedPipe and now
          spdlog::warn("Pipe instance could not listen ({}); making it again", ErrorText(error));
          Close(slot, "");
          slot.retryAt = GetTickCount64() + kRetryMs;
          return;
        }
      }
      OnConnected(slot);
    }

    void OnConnected(Slot& slot)
    {
      slot.phase = Slot::Phase::Connected;
      slot.conn = ++_nextConn; // never reused: a queued send for a closed connection finds no slot
      slot.hello = false;
      slot.helloDeadline = GetTickCount64() + kHelloTimeoutMs;
      ULONG process = 0;
      GetNamedPipeClientProcessId(slot.pipe, &process);
      spdlog::info("Pipe connection {} connected (process {})", slot.conn, process);
      StartRead(slot);
    }

    void StartRead(Slot& slot)
    {
      if (ReadFile(slot.pipe, slot.buffer.data(), kReadBytes, nullptr, &slot.io) || GetLastError() == ERROR_IO_PENDING) {
        slot.ioPending = true; // a read done at once still sets the event: taken in Step
        return;
      }
      Close(slot, ErrorText(GetLastError()));
    }

    void StartWrite(Slot& slot)
    {
      const auto& line = slot.out.front();
      if (WriteFile(slot.pipe, line.data(), static_cast<DWORD>(line.size()), nullptr, &slot.write) ||
          GetLastError() == ERROR_IO_PENDING) {
        slot.writePending = true;
        return;
      }
      Close(slot, ErrorText(GetLastError()));
    }

    // The slot's ioEvent is set.
    void OnIo(Slot& slot)
    {
      if (!slot.ioPending) {
        ResetEvent(slot.ioEvent);
        return;
      }
      DWORD bytes = 0;
      const BOOL ok = GetOverlappedResult(slot.pipe, &slot.io, &bytes, FALSE);
      const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
      if (!ok && error == ERROR_IO_INCOMPLETE) {
        return;
      }
      ResetEvent(slot.ioEvent);
      slot.ioPending = false;
      if (slot.phase == Slot::Phase::Listening) {
        if (ok || error == ERROR_PIPE_CONNECTED) {
          OnConnected(slot);
        } else {
          spdlog::warn("Pipe instance stopped listening ({}); making it again", ErrorText(error));
          Close(slot, "");
          slot.retryAt = GetTickCount64() + kRetryMs;
        }
        return;
      }
      if (!ok) {
        Close(slot, ErrorText(error));
        return;
      }
      OnBytes(slot, std::string_view{ slot.buffer.data(), bytes });
      if (slot.phase == Slot::Phase::Connected) {
        StartRead(slot);
      }
    }

    void OnBytes(Slot& slot, std::string_view bytes)
    {
      const Conn conn = slot.conn;
      for (const auto& line : slot.lines.Feed(bytes)) {
        if (slot.phase != Slot::Phase::Connected || slot.conn != conn || slot.closing) {
          return; // closed by an earlier line, or closing: the rest is dropped
        }
        Dispatch(slot, line);
      }
      if (slot.phase == Slot::Phase::Connected && slot.conn == conn && slot.lines.Overflowed()) {
        spdlog::warn("Pipe connection {}: bad line (longer than {} bytes)", conn, LinkProtocol::kMaxLine);
        Close(slot, "after a bad line");
      }
    }

    void Dispatch(Slot& slot, std::string_view line)
    {
      auto parsed = LinkProtocol::ParseClientLine(line);
      if (!parsed) {
        spdlog::warn("Pipe connection {}: bad line ({} bytes, not a message this protocol knows)", slot.conn, line.size());
        Close(slot, "after a bad line");
        return;
      }
      if (auto* hello = std::get_if<LinkProtocol::Hello>(&*parsed)) {
        OnHello(slot, std::move(hello->name));
      } else if (auto* post = std::get_if<PostArgs>(&*parsed)) {
        OnPost(slot, std::move(*post));
      } else {
        Close(slot, "the client said bye");
      }
    }

    void OnHello(Slot& slot, std::string name)
    {
      const Conn conn = slot.conn;
      spdlog::info("Pipe connection {}: hello from \"{}\"", conn, LogSafe(name));
      slot.hello = true;
      bool request = false;
      for (const auto& effect : _gate.Hello(conn, std::move(name))) {
        request = request || (effect.conn == conn && effect.state == State::Waiting);
        Deliver(ToSend(effect));
      }
      if (request) { // once per new request
        QueueRequest(conn);
      }
    }

    // Shows the window for the request, on the main thread, or else a notice if the window is closed;
    // an open one shows the banner. The task may outlive this call: a server whose thread runs is never freed.
    void QueueRequest(Conn conn)
    {
      const auto tasks = SKSE::GetTaskInterface();
      if (!tasks) {
        return;
      }
      tasks->AddTask([this, conn] {
        const auto pending = _gate.Pending();
        if (!pending || pending->conn != conn) {
          return; // gone, or decided, before the main thread got here
        }
        if (_showWindow && _showWindow()) {
          spdlog::info("Pipe connection {}: window shown for the request", conn);
          return;
        }
        if (!(_windowOpen && _windowOpen())) {
          RE::SendHUDMessage::ShowHUDMessage(_requestNotice.c_str(), nullptr, false);
        }
      });
    }

    void OnPost(const Slot& slot, const PostArgs& args)
    {
      if (_gate.Allowed() != slot.conn) {
        return; // not allowed (yet): dropped
      }
      // The framework's flag is the truth: a close we did not make must still give a notice.
      if (_windowOpen) {
        _model.SetWindowOpen(_windowOpen());
      }
      _model.Post(args);
      while (_model.TakeUnreadNotice()) {
        QueueNotice("Claude replied");
      }
    }

    Slot* Find(Conn conn)
    {
      for (auto& slot : _slots) {
        if (slot.phase == Slot::Phase::Connected && slot.conn == conn) {
          return &slot;
        }
      }
      return nullptr;
    }

    // Pipe thread: queues the line for its connection, if that is still open, then closes it if asked.
    void Deliver(LinkSend send)
    {
      Slot* slot = Find(send.conn);
      const bool open = slot && !slot->closing;
      if (send.state) {
        spdlog::info(
            "Pipe connection {}: {}{}", send.conn, StateName(*send.state), open ? "" : " (the connection is already gone)");
      }
      if (!open) {
        return;
      }
      if (slot->outBytes + send.line.size() > kMaxQueuedBytes) {
        spdlog::warn("Pipe connection {} is not reading what it is sent", send.conn);
        Close(*slot, "not reading");
        return;
      }
      slot->outBytes += send.line.size();
      slot->out.push_back(std::move(send.line));
      if (!slot->writePending) {
        StartWrite(*slot);
      }
      if (send.close && slot->phase == Slot::Phase::Connected && slot->conn == send.conn) {
        slot->closing = true;
        slot->closeReason = send.state ? StateName(*send.state) : "closed by the game";
        slot->closeDeadline = GetTickCount64() + kCloseGraceMs;
        if (!slot->writePending) {
          Close(*slot, slot->closeReason);
        }
      }
    }

    // The slot's writeEvent is set.
    void OnWrite(Slot& slot)
    {
      if (!slot.writePending) {
        ResetEvent(slot.writeEvent);
        return;
      }
      DWORD bytes = 0;
      const BOOL ok = GetOverlappedResult(slot.pipe, &slot.write, &bytes, FALSE);
      const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
      if (!ok && error == ERROR_IO_INCOMPLETE) {
        return;
      }
      ResetEvent(slot.writeEvent);
      slot.writePending = false;
      if (!ok) {
        Close(slot, ErrorText(error));
        return;
      }
      auto& front = slot.out.front();
      const std::size_t written = std::min<std::size_t>(bytes, front.size());
      slot.outBytes -= written;
      if (written < front.size()) {
        front.erase(0, written);
      } else {
        slot.out.pop_front();
      }
      if (!slot.out.empty()) {
        StartWrite(slot);
      } else if (slot.closing) {
        // Closing the handle, unlike DisconnectNamedPipe, leaves what was written readable.
        Close(slot, slot.closeReason);
      }
    }

    // Ends the slot's instance now: cancels and waits out its I/O (the kernel must be done with
    // the OVERLAPPEDs and buffers before they are reused), closes the handle, and tells the gate.
    // The slot is made again by Step. `reason` is logged for a connection.
    void Close(Slot& slot, std::string_view reason)
    {
      const std::string why{ reason }; // reason may be slot.closeReason, cleared below
      if (slot.pipe != INVALID_HANDLE_VALUE) {
        if (slot.ioPending || slot.writePending) {
          CancelIoEx(slot.pipe, nullptr);
          DWORD bytes = 0;
          if (slot.ioPending) {
            GetOverlappedResult(slot.pipe, &slot.io, &bytes, TRUE);
          }
          if (slot.writePending) {
            GetOverlappedResult(slot.pipe, &slot.write, &bytes, TRUE);
          }
        }
        CloseHandle(slot.pipe);
      }
      ResetEvent(slot.ioEvent);
      ResetEvent(slot.writeEvent);
      const bool wasConnected = slot.phase == Slot::Phase::Connected;
      const Conn conn = slot.conn;
      slot.pipe = INVALID_HANDLE_VALUE;
      slot.phase = Slot::Phase::Idle;
      slot.ioPending = false;
      slot.writePending = false;
      slot.conn = 0;
      slot.lines = {};
      slot.hello = false;
      slot.closing = false;
      slot.closeReason.clear();
      slot.out.clear();
      slot.outBytes = 0;
      slot.retryAt = GetTickCount64();
      if (wasConnected) {
        // A takeover has already made another connection the allowed one: that one stays connected.
        const bool wasAllowed = _gate.Allowed() == conn;
        _gate.Closed(conn);
        spdlog::info("Pipe connection {} closed ({})", conn, why);
        if (wasAllowed) {
          _model.Disconnected();
        }
      }
    }

    // Makes an Idle slot's instance again.
    void Reopen(Slot& slot)
    {
      const DWORD error = Open(slot);
      if (error == ERROR_SUCCESS) {
        if (slot.failLogged) {
          spdlog::info("Pipe instance made again");
        }
        slot.failLogged = false;
        return;
      }
      slot.retryAt = GetTickCount64() + kRetryMs;
      if (!slot.failLogged) {
        slot.failLogged = true;
        spdlog::error("Pipe instance could not be made ({}); trying again every second (logged once)",
            error == ERROR_ACCESS_DENIED ? "the pipe name is in use" : ErrorText(error));
      }
    }

    void CheckTimers(ULONGLONG now)
    {
      for (auto& slot : _slots) {
        if (slot.phase == Slot::Phase::Idle) {
          if (now >= slot.retryAt) {
            Reopen(slot);
          }
        } else if (slot.phase == Slot::Phase::Connected) {
          if (slot.closing && now >= slot.closeDeadline) {
            Close(slot, slot.closeReason + "; its last line did not go out in time");
          } else if (!slot.hello && now >= slot.helloDeadline) {
            Close(slot, "no hello within 10 s");
          }
        }
      }
    }

    DWORD Timeout(ULONGLONG now) const
    {
      ULONGLONG next = std::numeric_limits<ULONGLONG>::max();
      for (const auto& slot : _slots) {
        if (slot.phase == Slot::Phase::Idle) {
          next = std::min(next, slot.retryAt);
        } else if (slot.phase == Slot::Phase::Connected) {
          if (slot.closing) {
            next = std::min(next, slot.closeDeadline);
          }
          if (!slot.hello) {
            next = std::min(next, slot.helloDeadline);
          }
        }
      }
      if (next == std::numeric_limits<ULONGLONG>::max()) {
        return INFINITE;
      }
      return next <= now ? 0 : static_cast<DWORD>(std::min<ULONGLONG>(next - now, 60000));
    }

    void Step()
    {
      CheckTimers(GetTickCount64());
      constexpr std::size_t kHandles = 1 + 2 * kInstances;
      std::array<HANDLE, kHandles> handles{};
      handles[0] = _wake;
      for (std::size_t i = 0; i < _slots.size(); ++i) {
        handles[1 + 2 * i] = _slots[i].ioEvent;
        handles[2 + 2 * i] = _slots[i].writeEvent;
      }
      const DWORD result = WaitForMultipleObjects(static_cast<DWORD>(kHandles), handles.data(), FALSE, Timeout(GetTickCount64()));
      if (result == WAIT_FAILED) {
        if (!_waitErrorLogged) {
          _waitErrorLogged = true;
          spdlog::error("Pipe thread: wait failed (Windows error {}) (logged once)", GetLastError());
        }
        Sleep(static_cast<DWORD>(kRetryMs));
        return;
      }
      // Every set event, not only the first, so a busy connection cannot starve the others. The
      // slots' events are manual-reset, so testing them takes nothing.
      for (auto& slot : _slots) {
        if (WaitForSingleObject(slot.ioEvent, 0) == WAIT_OBJECT_0) {
          OnIo(slot);
        }
        if (WaitForSingleObject(slot.writeEvent, 0) == WAIT_OBJECT_0) {
          OnWrite(slot);
        }
      }
      // The outbox, after every wake or not: _wake only says to look.
      // The flag before the outbox: a message sent before the player disconnected still goes first.
      const bool disconnect = _disconnectRequested.exchange(false);
      std::vector<LinkSend> sends;
      {
        const std::lock_guard lock{ _outboxMutex };
        sends.swap(_outbox);
      }
      for (auto& send : sends) {
        Deliver(std::move(send));
      }
      if (disconnect) {
        // On this thread, which also takes the session's posts: none can follow and undo it. The gate
        // lets go here, so Close will not see the connection as the allowed one.
        for (const auto& effect : _gate.Disconnect()) {
          _model.Disconnected();
          Deliver(ToSend(effect));
        }
      }
    }

    void Run()
    {
      spdlog::info("Serving the pipe \\\\.\\pipe\\SkyChat.v1 (current user, local clients only)");
      bool errorLogged = false;
      for (;;) {
        try {
          Step();
        } catch (const std::exception& e) {
          if (!errorLogged) {
            errorLogged = true;
            spdlog::error("Pipe thread: {} (logged once)", e.what());
          }
          Sleep(100);
        } catch (...) {
          if (!errorLogged) {
            errorLogged = true;
            spdlog::error("Pipe thread: unknown exception (logged once)");
          }
          Sleep(100);
        }
      }
    }

    LinkGate& _gate;
    ChatModel& _model;
    Link::WindowOpenFn _windowOpen;
    Link::ShowWindowFn _showWindow;
    std::string _requestNotice;
    SECURITY_ATTRIBUTES _security{}; // its descriptor is never freed once the thread runs: every new instance uses it
    HANDLE _wake = nullptr;
    std::array<Slot, kInstances> _slots{};
    Conn _nextConn = 0;
    bool _waitErrorLogged = false;
    std::mutex _outboxMutex;
    std::vector<LinkSend> _outbox; // under _outboxMutex
    std::atomic<bool> _disconnectRequested{ false };
  };

  bool Link::Install(ChatModel& model, WindowOpenFn windowOpen, ShowWindowFn showWindow, const HotkeyConfig& hotkey)
  {
    if (_gate) {
      return _server != nullptr; // once
    }
    _gate.emplace();
    auto server = std::make_unique<PipeServer>(*_gate, model, windowOpen, showWindow,
        std::format("A Claude session wants to connect ({} opens the chat window)", HotkeyText(hotkey)));
    if (!server->Create()) {
      return false;
    }
    server->Start();
    _server = server.release(); // never freed: the pipe thread uses it until the process exits
    return true;
  }

  void Link::Emit(const Outgoing& msg)
  {
    if (!_server || !_gate) {
      return;
    }
    try {
      const auto conn = _gate->Allowed();
      if (!conn) {
        return;
      }
      std::vector<LinkSend> sends;
      sends.push_back({ *conn, LinkProtocol::MessageLine(msg) });
      _server->Push(std::move(sends));
    } catch (const std::exception& e) {
      spdlog::error("Could not send message {}: {}", msg.id, e.what());
    } catch (...) {
      spdlog::error("Could not send message {}", msg.id);
    }
  }

  LinkGate& Link::Gate()
  {
    return *_gate;
  }

  void Link::Disconnect()
  {
    if (_server) {
      _server->RequestDisconnect();
    }
  }

  void Link::ApplyDecision(bool allow, LinkGate::Conn expected)
  {
    if (!_gate) {
      return;
    }
    const auto effects = _gate->Decide(allow, expected);
    if (!_server || effects.empty()) {
      return;
    }
    std::vector<LinkSend> sends;
    for (const auto& effect : effects) {
      sends.push_back(ToSend(effect));
    }
    _server->Push(std::move(sends));
  }
}
