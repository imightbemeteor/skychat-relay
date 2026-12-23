#pragma once

#include "ChatModel.h"
#include "Hotkey.h"
#include "Link.h"

namespace SkyChat::Window
{
  // SKSEMenuFramework::IsInstalled(): the framework DLL is present under Data/SKSE/Plugins.
  // Never throws.
  bool FrameworkInstalled();

  // Registers the chat window with SKSE Menu Framework (closed). Call at kPostLoad or later: the
  // framework header caches each function it looks up on first use, so an earlier call would
  // cache a null. `model` and `link` must outlive the game; the window uses the link (its gate,
  // Emit, ApplyDecision, Disconnect) only while open, so Link::Install must have been called before the
  // window can first be opened. `hotkey` also hides the window while typing, read from
  // inside it on the key-up, and is named in the welcome and the placeholder. Also registers a HUD element that,
  // with the window's render, cancels the framework's pause and blur while typing. Returns false
  // if the framework lacks an export the window needs or gave no window.
  bool Install(ChatModel& model, Link& link, const HotkeyConfig& hotkey);

  // The framework window's own IsOpen flag (false before Install). Any thread; never throws.
  bool IsOpen();

  // The window is open and has the keyboard (the framework's own flags). False before Install.
  // Any thread; never throws.
  bool IsTyping();

  // Opens the window for typing, or asks a watching window to switch to typing. Ignored while
  // typing: the input sink sees no keys then, and the window reads the hotkey itself. Called by
  // the hotkey's input sink (main thread); a second toggle within 300 ms of the last one is ignored.
  void Toggle();

  // Opens the window for typing, or switches a watching one to typing; does nothing while typing.
  // Main thread.
  void Show();
}
