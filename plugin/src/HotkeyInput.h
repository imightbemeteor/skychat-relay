#pragma once

#include "Hotkey.h"

namespace ClaudeChat::HotkeyInput
{
  using ToggleFn = void (*)();

  // Adds an input-event sink that calls `onToggle` when the configured key goes down with its
  // modifier held. Call at kInputLoaded. Returns false (and adds nothing) if the input device
  // manager is missing.
  //
  // The sink sees game input only while no blocking SKSE Menu Framework window is open: the
  // framework strips everything but Print Screen from the game's input queue then. So this path
  // opens the window; closing is done inside the window's render function (Window.cpp).
  bool Install(const HotkeyConfig& config, ToggleFn onToggle);

  // The hotkey is ignored until this is called (at kDataLoaded, when the main menu is about to
  // show).
  void SetReady();
}
