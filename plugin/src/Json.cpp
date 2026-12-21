#include "Json.h"
#include "JsonInternal.h"

#include <algorithm>
#include <limits>

namespace ClaudeChat
{
	using detail::Json;

	std::string detail::Dump(const Json& j)
	{
		return j.dump(-1, ' ', false, Json::error_handler_t::replace);
	}

	std::optional<PostArgs> detail::PostFromJson(const Json& j)
	{
		if (!j.is_object()) {
			return std::nullopt;
		}
		const auto role = j.find("role");
		if (role == j.end() || !role->is_string()) {
			return std::nullopt;
		}
		PostArgs args;
		args.role = role->get<std::string>();
		if (const auto it = j.find("text"); it != j.end() && it->is_string()) {
			args.text = it->get<std::string>();
		}
		if (const auto it = j.find("ackId"); it != j.end() && it->is_number_integer()) {
			const auto v = it->get<int64_t>();
			if (v >= std::numeric_limits<int>::min() && v <= std::numeric_limits<int>::max()) {
				args.ackId = static_cast<int>(v);
			}
		}
		if (const auto it = j.find("options"); it != j.end() && it->is_array() && it->size() >= 2 && it->size() <= 6 &&
			std::all_of(it->begin(), it->end(), [](const Json& o) { return o.is_string(); })) {
			for (const auto& o : *it) {
				args.options.push_back(o.get<std::string>());
			}
		}
		return args;
	}

	std::string MessageJson(int id, std::string_view text, int64_t sentAt, bool choice)
	{
		Json j = Json::object();
		j["id"] = id;
		j["text"] = std::string{ text };
		j["sentAt"] = sentAt;
		if (choice) {
			j["choice"] = true;
		}
		return detail::Dump(j);
	}
}
