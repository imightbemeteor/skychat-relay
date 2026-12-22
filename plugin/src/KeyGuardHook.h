#pragma once

namespace ClaudeChat::KeyGuardHook
{
  using TypingFn = bool (*)();

  // Hooks the game's input dispatch. While `typing` returns true it runs KeyGuard over each
  // keyboard event, and hands mouse buttons and the wheel to the window itself, taking them out
  // of the list. Needs SKSE Menu Framework (call after Window::Install). Call at kInputLoaded: hooks
  // made at plugin load by other mods are then behind this one, so they read the events after it.
  // `typing` is called on the main thread and must not throw. Returns false, and hooks nothing, if
  // `typing` is null or this game version does not have the expected call at the hook's address.
  bool Install(TypingFn typing);
}
