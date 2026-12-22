#include "Hotkey.h"
#include "Ini.h"

#include <catch2/catch_test_macros.hpp>

#include <process.h>

#include <filesystem>
#include <fstream>
#include <string>

using namespace ClaudeChat;

namespace
{
  // ctest runs each test case in its own process: the process id keeps their files apart.
  struct TempIni
  {
    std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("ClaudeChat.Ini.test." + std::to_string(_getpid()) + ".ini");

    explicit TempIni(const std::string& text)
    {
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
  };

  bool Load(const std::string& text)
  {
    const TempIni ini{ text };
    return LoadOpenOnConnect(ini.path);
  }
}

TEST_CASE("a connecting session opens the window unless the setting says false")
{
  CHECK_FALSE(Load("[Window]\nOpenOnConnect = false\n"));
  CHECK_FALSE(Load("[window]\r\nopenonconnect=FALSE ; keep the notice\r\n"));
  CHECK(Load("[Window]\nOpenOnConnect = true\n"));
}

TEST_CASE("a missing or garbled OpenOnConnect opens the window")
{
  CHECK(LoadOpenOnConnect(std::filesystem::temp_directory_path() / "ClaudeChat.Ini.test.does-not-exist.ini"));
  for (const auto* text : { "", "[Window]\n", "[Window]\nOpenOnConnect =\n", "[Window]\nOpenOnConnect = maybe\n",
           "[Other]\nOpenOnConnect = false\n", "OpenOnConnect = false\n" }) {
    CAPTURE(text);
    CHECK(Load(text));
  }
}

TEST_CASE("the window and hotkey settings share one file")
{
  const TempIni ini{ "[Hotkey]\nKey = 0x3B\n\n[Window]\nOpenOnConnect = false\n" };
  CHECK_FALSE(LoadOpenOnConnect(ini.path));
  CHECK(LoadHotkey(ini.path).key == 0x3B);
}
