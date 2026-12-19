// WeaponFOV (Pip-Boy safe) - sets the first-person field of view (arms and weapon, fDefault1stPersonFOV),
// but never for the Pip-Boy: while the Pip-Boy is up the game's own first-person field of view is used. The
// change follows the arms: it eases in over the raise animation (reached when the Pip-Boy is fully up) and back
// over the lower animation (fully restored when it is down). The game's Pip-Boy manager says when each animation
// starts and ends; how long they take is learned from the last ones.
//
// A drop-in replacement for WeaponFOV 0.1.0: the same settings, read from the same places
//   Data\F4SE\Plugins\WeaponFOV.ini, Data\MCM\Config\WeaponFOV\settings.ini, Data\MCM\Settings\WeaponFOV.ini
// (later ones win), keys Enabled and WeaponFOV (with or without a b / f prefix, in any section).
// Optional: PipboyFOV, the field of view for the Pip-Boy (default: the game's own value).
// Log: Documents\My Games\Fallout4\F4SE\WeaponFOV.log

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>

using namespace std::literals;

namespace
{
	using Clock = std::chrono::steady_clock;

	constexpr float kVanillaFirstPersonFOV = 80.0f;  // Fallout 4's default fDefault1stPersonFOV

	struct Settings
	{
		bool  enabled{ true };
		float weaponFOV{ 100.0f };
		float pipboyFOV{ 0.0f };  // 0: the game's own value
	} g_set;

	RE::Setting*      g_setting{ nullptr };
	float             g_gameValue{ -1.0f };
	float             g_last{ -1.0f };

	// ---- the Pip-Boy blend: 0 = weapon FOV, 1 = Pip-Boy FOV, following the raise and lower animations ----
	enum class Phase
	{
		kDown,
		kRaising,
		kUp,
		kLowering
	};

	struct Blend
	{
		Phase             phase{ Phase::kDown };
		Clock::time_point since{};
		float             from{ 0.0f };     // the blend when the phase started
		float             value{ 0.0f };    // the blend now
		float             raiseSecs{ 0.6f };  // how long the animations take: learned from the last ones
		float             lowerSecs{ 0.6f };
		bool              flagged{ false };   // the game's own raise/lower flags were seen in this phase
	} g_blend;

	constexpr float kFinishSecs = 0.08f;  // an animation that ends before the blend: finish over this, no snap

	float Smooth(float a_x)
	{
		const float x = std::clamp(a_x, 0.0f, 1.0f);
		return x * x * (3.0f - 2.0f * x);
	}

	float Secs(Clock::time_point a_from, Clock::time_point a_to) { return std::chrono::duration<float>(a_to - a_from).count(); }

	void Enter(Phase a_phase, Clock::time_point a_now)
	{
		const char* names[] = { "down", "raising", "up", "lowering" };
		const float took = Secs(g_blend.since, a_now);
		// learn how long the animation that just ended took (only plausible lengths)
		if (!g_blend.flagged) {
			// timed by the last known lengths, not by the game: nothing to learn
		} else if (g_blend.phase == Phase::kRaising && a_phase == Phase::kUp && took > 0.15f && took < 3.0f) {
			g_blend.raiseSecs = g_blend.raiseSecs * 0.5f + took * 0.5f;
		} else if (g_blend.phase == Phase::kLowering && a_phase == Phase::kDown && took > 0.15f && took < 3.0f) {
			g_blend.lowerSecs = g_blend.lowerSecs * 0.5f + took * 0.5f;
		}
		REX::INFO("Pip-Boy {} (after {:.2f} s {}; raise {:.2f} s, lower {:.2f} s)", names[static_cast<int>(a_phase)], took,
			names[static_cast<int>(g_blend.phase)], g_blend.raiseSecs, g_blend.lowerSecs);
		g_blend.phase = a_phase;
		g_blend.since = a_now;
		g_blend.from = g_blend.value;
		g_blend.flagged = false;
	}

	// which phase the game's Pip-Boy is in (a_flagged: said by its own raise/lower flags, not only by the menu)
	Phase PipboyPhase(bool& a_flagged)
	{
		auto       mgr = RE::PipboyManager::GetSingleton();
		auto       ui = RE::UI::GetSingleton();
		const bool menu = ui && ui->GetMenuOpen("PipboyMenu");
		a_flagged = false;
		if (mgr) {
			if (mgr->pipboyClosing) {
				a_flagged = true;
				return Phase::kLowering;
			}
			if (mgr->pipboyOpening || mgr->pipboyRaising) {
				a_flagged = true;
				return Phase::kRaising;
			}
		}
		return menu ? Phase::kUp : Phase::kDown;
	}

	// the blend toward the Pip-Boy FOV, eased over the animation now playing
	float StepBlend(Clock::time_point a_now)
	{
		bool  flagged = false;
		Phase want = PipboyPhase(flagged);
		const float since = Secs(g_blend.since, a_now);
		// the menu can open before the flags say so: a raise that skipped "raising" still eases in
		if (want == Phase::kUp && g_blend.phase == Phase::kDown) {
			want = Phase::kRaising;
		}
		if (want == Phase::kDown && g_blend.phase == Phase::kUp) {
			want = Phase::kLowering;
		}
		// without the game's flags in this phase, an animation is timed by its last known length
		if (g_blend.phase == Phase::kRaising && want == Phase::kUp && !g_blend.flagged && since < g_blend.raiseSecs) {
			want = Phase::kRaising;
		}
		if (g_blend.phase == Phase::kLowering && want == Phase::kDown && !g_blend.flagged && since < g_blend.lowerSecs) {
			want = Phase::kLowering;
		}
		if (want != g_blend.phase) {
			// "raising" turning into "up" before the blend is done, and the same for lowering: keep easing
			Enter(want, a_now);
		}
		if (flagged && want == g_blend.phase) {
			g_blend.flagged = true;
		}
		const float t = Secs(g_blend.since, a_now);
		float&      v = g_blend.value;
		switch (g_blend.phase) {
		case Phase::kRaising:
			v = g_blend.from + (1.0f - g_blend.from) * Smooth(t / std::max(0.05f, g_blend.raiseSecs));
			break;
		case Phase::kLowering:
			v = g_blend.from * (1.0f - Smooth(t / std::max(0.05f, g_blend.lowerSecs)));
			break;
		case Phase::kUp:
			v = g_blend.from + (1.0f - g_blend.from) * Smooth(t / kFinishSecs);
			break;
		case Phase::kDown:
			v = g_blend.from * (1.0f - Smooth(t / kFinishSecs));
			break;
		}
		return v;
	}

	std::string Trim(std::string a_s)
	{
		const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
		a_s.erase(a_s.begin(), std::find_if(a_s.begin(), a_s.end(), notSpace));
		a_s.erase(std::find_if(a_s.rbegin(), a_s.rend(), notSpace).base(), a_s.end());
		return a_s;
	}

	bool ReadIni(const std::filesystem::path& a_path)
	{
		std::ifstream in(a_path);
		if (!in) {
			return false;
		}
		std::string line;
		while (std::getline(in, line)) {
			line = Trim(line);
			if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') {
				continue;
			}
			const auto eq = line.find('=');
			if (eq == std::string::npos) {
				continue;
			}
			std::string key = Trim(line.substr(0, eq));
			std::string value = Trim(line.substr(eq + 1));
			if (const auto c = value.find_first_of(";#"); c != std::string::npos) {
				value = Trim(value.substr(0, c));
			}
			// "bEnabled" / "fWeaponFOV" style: drop the type letter
			if (key.size() > 1 && (key[0] == 'b' || key[0] == 'f' || key[0] == 'i') && std::isupper(static_cast<unsigned char>(key[1]))) {
				key.erase(0, 1);
			}
			std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
			try {
				if (key == "enabled") {
					g_set.enabled = value == "1" || value == "true" || value == "True" || value == "yes" || value == "on" ||
					                (std::isdigit(static_cast<unsigned char>(value.empty() ? '0' : value[0])) && std::stof(value) != 0.0f);
				} else if (key == "weaponfov") {
					g_set.weaponFOV = std::stof(value);
				} else if (key == "pipboyfov") {
					g_set.pipboyFOV = std::stof(value);
				}
			} catch (...) {
				REX::WARN("{}: could not read '{}'", a_path.string(), line);
			}
		}
		return true;
	}

	void LoadSettings()
	{
		g_set = {};
		std::string from;
		for (const char* p : { "Data/F4SE/Plugins/WeaponFOV.ini", "Data/MCM/Config/WeaponFOV/settings.ini", "Data/MCM/Settings/WeaponFOV.ini" }) {
			if (ReadIni(p)) {
				from += from.empty() ? p : std::string(" + ") + p;
			}
		}
		g_set.weaponFOV = std::clamp(g_set.weaponFOV, 0.0f, 150.0f);
		g_set.pipboyFOV = std::clamp(g_set.pipboyFOV, 0.0f, 150.0f);
		REX::INFO("settings from {}: enabled {}, weapon FOV {:.0f}, Pip-Boy FOV {}", from.empty() ? "built-in defaults" : from, g_set.enabled,
			g_set.weaponFOV, g_set.pipboyFOV >= 1.0f ? std::format("{:.0f}", g_set.pipboyFOV) : std::string("the game's own"));
		g_last = -1.0f;  // apply again
	}

	void FindSetting()
	{
		if (g_setting) {
			return;
		}
		if (auto ini = RE::INISettingCollection::GetSingleton()) {
			g_setting = ini->GetSetting("fDefault1stPersonFOV:Display");
		}
		if (!g_setting) {
			return;
		}
		g_gameValue = g_setting->GetFloat();
		// An earlier WeaponFOV may have had its value saved into the game's ini: then the game's own value is
		// the weapon FOV itself, which is exactly what the Pip-Boy must not get.
		if (!(g_gameValue >= 1.0f && g_gameValue <= 150.0f) || std::fabs(g_gameValue - g_set.weaponFOV) < 0.5f) {
			REX::INFO("game's first-person FOV is {:.0f}: using Fallout's default {:.0f} for the Pip-Boy", g_gameValue, kVanillaFirstPersonFOV);
			g_gameValue = kVanillaFirstPersonFOV;
		} else {
			REX::INFO("game's first-person FOV: {:.0f}", g_gameValue);
		}
	}

	void Apply()
	{
		auto cam = RE::PlayerCamera::GetSingleton();
		if (!cam) {
			return;
		}
		FindSetting();
		if (g_gameValue < 1.0f) {
			return;
		}
		const auto  now = Clock::now();
		const float k = StepBlend(now);
		const float weaponValue = g_set.enabled && g_set.weaponFOV >= 1.0f ? g_set.weaponFOV : g_gameValue;
		const float pipboyValue = g_set.pipboyFOV >= 1.0f ? g_set.pipboyFOV : g_gameValue;
		const float target = weaponValue + (pipboyValue - weaponValue) * k;
		if (std::fabs(target - g_last) < 0.001f && std::fabs(cam->firstPersonFOV - target) < 0.001f) {
			return;
		}
		cam->firstPersonFOV = target;
		if (g_setting && std::fabs(g_setting->GetFloat() - target) > 0.001f) {
			g_setting->SetFloat(target);
		}
		const bool settled = k <= 0.0f || k >= 1.0f;
		if (settled && std::fabs(target - g_last) > 0.01f) {
			REX::INFO("first-person FOV -> {:.0f}{}", target, k >= 1.0f ? " (Pip-Boy)" : "");
		}
		g_last = target;
	}

	// settings changed in MCM are read again when the pause menu closes
	class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (!a_event.opening && a_event.menuName == "PauseMenu"sv) {
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddTask([]() { LoadSettings(); });
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	} g_menuSink;

	void OnMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != F4SE::MessagingInterface::kGameDataReady) {
			return;
		}
		static bool done = false;
		if (done) {
			return;
		}
		done = true;
		LoadSettings();
		FindSetting();
		if (auto ui = RE::UI::GetSingleton()) {
			ui->RegisterSink<RE::MenuOpenCloseEvent>(&g_menuSink);
		}
		auto task = F4SE::GetTaskInterface();
		if (!task || task->Version() < 2) {
			REX::ERROR("F4SE is too old for per-frame tasks (needs F4SE 0.7 or newer)");
			return;
		}
		task->AddTaskPermanent([]() { Apply(); });
		REX::INFO("WeaponFOV ready: weapon FOV in first person, the game's own for the Pip-Boy");
	}
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se);
	if (auto messaging = F4SE::GetMessagingInterface()) {
		messaging->RegisterListener(OnMessage);
	}
	REX::INFO("WeaponFOV (Pip-Boy safe) loaded");
	return true;
}
