#pragma once

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace kc::vats
{
	inline constexpr const char* settings[] = {
		"Data/F4SE/Plugins/VATSUnchained.ini",
		"Data/MCM/Config/VATSUnchained/settings.ini",
		"Data/MCM/Settings/VATSUnchained.ini"
	};

	// Only the ASCII section, key and numeric value matter, even with localized comments.
	inline float readSpeed(std::string data, float previous)
	{
		if (data.starts_with("\xff\xfe")) {
			std::size_t n = 0;
			for (std::size_t i = 2; i + 1 < data.size(); i += 2) {
				data[n++] = data[i + 1] == 0 ? data[i] : '?';
			}
			data.resize(n);
		}
		for (char& ch : data) {
			if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch + ('a' - 'A'));
		}
		const auto trim = [](std::string_view s) {
			const auto first = s.find_first_not_of(" \t\r");
			return first == s.npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t\r") - first + 1);
		};
		bool realtime = false;
		std::string_view rest(data);
		if (rest.starts_with("\xef\xbb\xbf")) rest.remove_prefix(3);
		while (!rest.empty()) {
			auto line = rest.substr(0, rest.find('\n'));
			rest.remove_prefix(std::min(rest.size(), line.size() + 1));
			line = trim(line.substr(0, line.find_first_of(";#")));
			if (line.starts_with('[')) realtime = line == "[realtime]";
			const auto eq = line.find('=');
			if (!realtime || eq == line.npos || trim(line.substr(0, eq)) != "ftimepercent") continue;
			auto value = trim(line.substr(eq + 1));
			if (value.starts_with('+')) value.remove_prefix(1);
			if (value.empty()) continue;
			float percent{};
			const auto end = value.data() + value.size();
			const auto result = std::from_chars(value.data(), end, percent);
			if (result.ec == std::errc{} && result.ptr == end && std::isfinite(percent)) {
				previous = std::clamp(percent, 5.0f, 100.0f) / 100.0f;
			}
		}
		return previous;
	}

	inline bool matches(float x, float y) { return std::fabs(x - y) < 0.0001f; }

	struct Timer
	{
		float current;
		float target;

		bool valid() const { return current > 0 && current <= 4 && target > 0 && target <= 4; }
		bool unchanged(Timer now) const { return matches(current, now.current) && matches(target, now.target); }
	};

	inline bool ownsSlowdown(bool active, bool known, bool owner, float last, float configured, float speed)
	{
		return active && speed < 1.0f && (known ? owner && matches(last, speed) : matches(configured, speed));
	}

	inline bool retargeted(std::uint32_t victim, std::uint32_t selected)
	{
		return victim != 0 && selected != 0 && victim != selected;
	}

	inline bool interactive(int mode, bool realtime) { return mode == 1 || (mode == 2 && realtime); }
}
