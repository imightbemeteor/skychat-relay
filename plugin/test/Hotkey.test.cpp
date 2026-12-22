#include "Hotkey.h"

#include <catch2/catch_test_macros.hpp>

#include <process.h>

#include <filesystem>
#include <fstream>
#include <string>

using namespace ClaudeChat;

namespace
{
  // ctest runs each test case in its own process, possibly in parallel: the process id keeps
  // their temp files apart.
  unsigned long ProcessId()
  {
    return static_cast<unsigned long>(_getpid());
  }

  // Writes `text` to a fresh file in the temp directory and removes it afterwards.
  struct TempIni
  {
    std::filesystem::path path;

    explicit TempIni(const std::string& text)
    {
      path = std::filesystem::temp_directory_path() /
             ("ClaudeChat.Hotkey.test." + std::to_string(ProcessId()) + "." + std::to_string(++counter) + ".ini");
      std::ofstream out{ path, std::ios::binary | std::ios::trunc };
      out << text;
    }
    ~TempIni()
    {
      std::error_code ec;
      std::filesystem::remove(path, ec);
    }
    TempIni(const TempIni&) = delete;
    TempIni& operator=(const TempIni&) = delete;

    static inline int counter = 0;
  };

  HotkeyConfig Load(const std::string& text)
  {
    const TempIni ini{ text };
    return LoadHotkey(ini.path);
  }

  constexpr uint32_t kDefaultKey = 0x44; // F10
}

TEST_CASE("a missing INI gives Shift+F10")
{
  const auto c = LoadHotkey(std::filesystem::temp_directory_path() / "ClaudeChat.Hotkey.test.does-not-exist.ini");
  CHECK(c.key == kDefaultKey);
  CHECK(c.modifier == HotkeyConfig::Shift);
}

TEST_CASE("an empty INI, or one without a [Hotkey] section, gives Shift+F10")
{
  for (const auto* text : { "", "\n\n", "[Other]\nKey = 0x3B\nModifier = ctrl\n", "Key = 0x3B\nModifier = ctrl\n" }) {
    const auto c = Load(text);
    CHECK(c.key == kDefaultKey);
    CHECK(c.modifier == HotkeyConfig::Shift);
  }
}

TEST_CASE("the shipped default reads as Shift+F10")
{
  const auto c = Load("; comment\n[Hotkey]\n; DirectInput scan code\nKey = 0x44\nModifier = shift\n");
  CHECK(c.key == kDefaultKey);
  CHECK(c.modifier == HotkeyConfig::Shift);
}

TEST_CASE("each modifier name is read, case-insensitively")
{
  CHECK(Load("[Hotkey]\nModifier = none\n").modifier == HotkeyConfig::None);
  CHECK(Load("[Hotkey]\nModifier = shift\n").modifier == HotkeyConfig::Shift);
  CHECK(Load("[Hotkey]\nModifier = ctrl\n").modifier == HotkeyConfig::Ctrl);
  CHECK(Load("[Hotkey]\nModifier = alt\n").modifier == HotkeyConfig::Alt);
  CHECK(Load("[HOTKEY]\nMODIFIER = Ctrl\n").modifier == HotkeyConfig::Ctrl);
  CHECK(Load("[hotkey]\nmodifier=ALT\n").modifier == HotkeyConfig::Alt);
}

TEST_CASE("the key is read as hex or decimal")
{
  CHECK(Load("[Hotkey]\nKey = 0x3B\n").key == 0x3B);
  CHECK(Load("[Hotkey]\nKey = 0X3b\n").key == 0x3B);
  CHECK(Load("[Hotkey]\nKey = 59\n").key == 59);
  CHECK(Load("[Hotkey]\nkey=0x57\n").key == 0x57);
}

TEST_CASE("one setting falls back without disturbing the other")
{
  auto c = Load("[Hotkey]\nKey = 0x3B\n");
  CHECK(c.key == 0x3B);
  CHECK(c.modifier == HotkeyConfig::Shift);

  c = Load("[Hotkey]\nModifier = alt\n");
  CHECK(c.key == kDefaultKey);
  CHECK(c.modifier == HotkeyConfig::Alt);
}

TEST_CASE("garbage values fall back to the defaults")
{
  for (const auto* key : { "", "F8", "0x", "0xZZ", "-5", "0", "0x100", "256", "99999999999999999999", "12abc", "0x42 0x43" }) {
    CAPTURE(key);
    CHECK(Load(std::string{ "[Hotkey]\nKey = " } + key + "\n").key == kDefaultKey);
  }
  for (const auto* mod : { "", "shft", "control", "shift+ctrl", "1" }) {
    CAPTURE(mod);
    CHECK(Load(std::string{ "[Hotkey]\nModifier = " } + mod + "\n").modifier == HotkeyConfig::Shift);
  }
  const auto c = Load("[Hotkey]\nthis is not a setting\n=\nKey\n");
  CHECK(c.key == kDefaultKey);
  CHECK(c.modifier == HotkeyConfig::Shift);
}

TEST_CASE("comments, whitespace, CRLF line ends and a UTF-8 BOM are tolerated")
{
  const auto c = Load(
      "\xEF\xBB\xBF; Claude Chat\r\n  [ Hotkey ]  \r\n# a comment\r\n\tKey\t=\t0x58   ; F12\r\n Modifier = ctrl # trailing\r\n");
  CHECK(c.key == 0x58);
  CHECK(c.modifier == HotkeyConfig::Ctrl);
}

TEST_CASE("settings in a later section do not count")
{
  const auto c = Load("[Hotkey]\nKey = 0x3B\n[Other]\nKey = 0x3C\nModifier = alt\n");
  CHECK(c.key == 0x3B);
  CHECK(c.modifier == HotkeyConfig::Shift);
}

TEST_CASE("HotkeyText names F-keys and writes any other key as its hex scan code")
{
  CHECK(HotkeyText(HotkeyConfig{}) == "Shift+F10");
  CHECK(HotkeyText({ 0x3B, HotkeyConfig::None }) == "F1");
  CHECK(HotkeyText({ 0x57, HotkeyConfig::Ctrl }) == "Ctrl+F11");
  CHECK(HotkeyText({ 0x58, HotkeyConfig::Alt }) == "Alt+F12");
  CHECK(HotkeyText({ 0x42, HotkeyConfig::Shift }) == "Shift+F8");   // DIK_F8
  CHECK(HotkeyText({ 0x30, HotkeyConfig::Shift }) == "Shift+0x30"); // B: no name, so its scan code
  CHECK(HotkeyText({ 0x0F, HotkeyConfig::None }) == "0x0F");
  CHECK(HotkeyText({ 0xC5, HotkeyConfig::Ctrl }) == "Ctrl+0xC5");
}
