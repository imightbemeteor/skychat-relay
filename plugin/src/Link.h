#pragma once

#include "ChatModel.h"
#include "Hotkey.h"
#include "LinkGate.h"

#include <optional>

namespace SkyChat
{
  class PipeServer; // Link.cpp: the pipe thread's state

  // The plugin's side of the named pipe \\.\pipe\SkyChat.v1 (LinkProtocol.h). One pipe thread
  // owns every pipe handle; the render thread reaches a connection only through Emit,
  // ApplyDecision and Disconnect, which leave the work to that thread.
  class Link
  {
  public:
    // Reports whether the chat window is open right now (the framework's own flag). Must be safe
    // to call from the pipe thread.
    using WindowOpenFn = bool (*)();

    // Shows the chat window for a new request, ready to type. Returns false if it should not be shown
    // now. Called on the main thread.
    using ShowWindowFn = bool (*)();

    // Makes the gate, creates the pipe (current user only, local clients only, failing if
    // another process holds the name) and starts the pipe thread, which is never joined.
    // Returns false (and logs) if the pipe could not be created; the gate is there either way.
    // `model` must outlive the game. `hotkey` names the key in the request's HUD notice, which
    // is for a closed window that `showWindow` (may be null) did not show. Call once, at kPostLoad.
    bool Install(ChatModel& model, WindowOpenFn windowOpen, ShowWindowFn showWindow, const HotkeyConfig& hotkey);

    // Sends msg to the allowed connection; does nothing when there is none. Any thread; never
    // blocks on the pipe.
    void Emit(const Outgoing& msg);

    // The window reads Pending() and decides through ApplyDecision. Valid once Install was called.
    LinkGate& Gate();

    // Gate().Decide(allow, expected), then queues its effects for the pipe thread. `expected` is the
    // request the banner drew. Any thread; never blocks on the pipe.
    void ApplyDecision(bool allow, LinkGate::Conn expected);

    // The player ends the allowed connection; does nothing when there is none. Any thread; never
    // blocks on the pipe.
    void Disconnect();

  private:
    std::optional<LinkGate> _gate;
    PipeServer* _server{ nullptr }; // null until the pipe exists; never freed
  };
}
