#include "LinkSettings.h"

#include <catch2/catch_test_macros.hpp>

#include <process.h>

#include <filesystem>
#include <fstream>
#include <string>

using namespace ClaudeChat;

namespace
{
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
			       ("ClaudeChat.LinkSettings.test." + std::to_string(ProcessId()) + "." + std::to_string(++counter) + ".ini");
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

	bool Load(const std::string& text)
	{
		const TempIni ini{ text };
		return LoadConfirmConnection(ini.path);
	}

	bool Value(const std::string& value)
	{
		return Load("[Connection]\nConfirmConnection = " + value + "\n");
	}
}

TEST_CASE("ConfirmConnection reads true and false in every spelling")
{
	for (const auto* v : { "true", "TRUE", "True", "1", "yes", "YES", "on", "On" }) {
		CAPTURE(v);
		CHECK(Value(v) == true);
	}
	for (const auto* v : { "false", "FALSE", "False", "0", "no", "NO", "off", "Off" }) {
		CAPTURE(v);
		CHECK(Value(v) == false);
	}
}

TEST_CASE("a missing INI gives true")
{
	CHECK(LoadConfirmConnection(std::filesystem::temp_directory_path() / "ClaudeChat.LinkSettings.test.does-not-exist.ini"));
}

TEST_CASE("an empty INI, a missing section or a missing key gives true")
{
	CHECK(Load(""));
	CHECK(Load("[Hotkey]\nConfirmConnection = false\n"));
	CHECK(Load("ConfirmConnection = false\n"));
	CHECK(Load("[Connection]\n"));
}

TEST_CASE("values that are not understood give true")
{
	for (const auto* v : { "", "maybe", "2", "-1", "tru", "false false", "0x0" }) {
		CAPTURE(v);
		CHECK(Value(v) == true);
	}
}

TEST_CASE("the shipped default reads as true")
{
	CHECK(Load("[Connection]\n; comment\nConfirmConnection = true\n"));
}

TEST_CASE("comments, whitespace, CRLF, a BOM and any case of names are tolerated")
{
	CHECK_FALSE(Load("\xEF\xBB\xBF; x\r\n  [ connection ]  \r\n# c\r\n\tCONFIRMCONNECTION\t=\tOff   ; trailing\r\n"));
}

TEST_CASE("a setting in another section does not count")
{
	CHECK(Load("[Connection]\n[Other]\nConfirmConnection = false\n"));
}
