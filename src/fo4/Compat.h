#pragma once
// EXIT WOUND - Other mods it knows about.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// VATS Unchained (realtime VATS) exports VATSUnchained_IsRealtimeActive(). Exit Wound asks it so the two
// can share the game speed. Both mods follow the same rule: whoever slowed time puts it back, and if
// someone else changes it in between, it isn't theirs any more. A killcam during realtime VATS changes
// the speed, so VATS Unchained lets go of it. VATS Unchained sets its speed every frame and only takes
// it up when nobody else is slowing time, so Exit Wound hands back 100% after a killcam during realtime
// VATS: realtime VATS takes its slow motion back the next frame, owns it again, and puts full speed back
// itself when it ends (see Killcam::End).

namespace
{
	namespace VU
	{
		using IsActive_t = bool (*)();
		using SetOverlayHidden_t = int (*)(bool);  // patched VATS Unchained RD only (see VATSUnchainedRD.patched.dll)
		IsActive_t         g_isActive{ nullptr };
		SetOverlayHidden_t g_setOverlayHidden{ nullptr };
		bool               g_looked{ false };

		void Find()
		{
			if (g_looked) {
				return;
			}
			g_looked = true;
			if (auto mod = REX::W32::GetModuleHandleW(L"VATSUnchainedRD.dll")) {
				g_isActive = reinterpret_cast<IsActive_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_IsRealtimeActive"));
				g_setOverlayHidden = reinterpret_cast<SetOverlayHidden_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_SetOverlayHidden"));
			}
			if (!g_isActive) {
				if (auto mod = REX::W32::GetModuleHandleW(L"VATSUnchained.dll")) {
					g_isActive = reinterpret_cast<IsActive_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_IsRealtimeActive"));
					g_setOverlayHidden = reinterpret_cast<SetOverlayHidden_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_SetOverlayHidden"));
				}
			}
			(void)0;
			if (g_isActive) {
				(void)0;
			}
		}

		bool Installed() { return g_isActive != nullptr; }

		// The patched VATS Unchained RD can close its target / limb selection menu and keep it closed (a request to
		// open it is held back) until it is told otherwise. Calling this with true again is a heartbeat: the
		// suppression is dropped by itself if nothing renews it for a few seconds.
		bool OverlayControl() { return g_setOverlayHidden != nullptr; }
		void SetOverlayHidden(bool a_hidden)
		{
			if (g_setOverlayHidden) {
				static_cast<void>(g_setOverlayHidden(a_hidden));
			}
		}
		bool RealtimeActive() { return g_isActive && g_isActive(); }

		// VATS Unchained's realtime game speed (its "Game speed (%)", [Realtime] fTimePercent), read from its
		// MCM files: defaults first, then user overrides. Some installs name the MCM folder/file after the
		// RD plugin, so check both names. Accept both percent values (66) and normalized multipliers (0.66).
		// This lets the killcam distinguish VATS's own slowdown from Jet or another time-scale owner.
		float RealtimeSpeed()
		{
			float speed = 0.30f;  // documented/default fallback
			
			for (const char* path : {
					 "Data/MCM/Config/VATSUnchained/settings.ini",
					 "Data/MCM/Config/VATSUnchainedRD/settings.ini",
					 "Data/MCM/Settings/VATSUnchained.ini",
					 "Data/MCM/Settings/VATSUnchainedRD.ini" }) {
				std::ifstream f(path);
				std::string   line;
				bool          realtime = false;
				while (f && std::getline(f, line)) {
					line = Trim(line);
					if (!line.empty() && line[0] == '[') {
						std::string section = line;
						std::transform(section.begin(), section.end(), section.begin(),
							[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
						realtime = section == "[realtime]" || section == "[realtime vats]";
						continue;
					}
					if (!realtime) {
						continue;
					}
					const auto eq = line.find('=');
					if (eq == std::string::npos) {
						continue;
					}
					std::string key = Trim(line.substr(0, eq));
					std::transform(key.begin(), key.end(), key.begin(),
						[](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					if (key != "ftimepercent") {
						continue;
					}
					try {
						const float raw = std::stof(Trim(line.substr(eq + 1)));
						// MCM versions normally store a percentage (66); tolerate a normalized scale (0.66).
						speed = std::clamp(raw > 0.0f && raw < 1.0f ? raw : raw / 100.0f, 0.01f, 1.0f);
						
					} catch (...) {
						REX::WARN("VATS Unchained: couldn't parse fTimePercent in {}", path);
					}
				}
			}
			return speed;
		}
	}

	// True Third Person: an independent third person camera. It replaces how the game's third person camera
	// is worked out (its own orbit, pivot and update hooks on ThirdPersonState), so a killcam can't drive
	// that camera: with it installed, killcams always use the free camera (your controls pause for the
	// killcam). Its camera also doesn't turn with your character, so VATS Unchained's view lock (which turns
	// your character) only moves the view while TTP hands the camera to the game (its OnlyWhenRelaxed=1).
	namespace TTP
	{
		bool g_present{ false };
		int  g_onlyWhenRelaxed{ -1 };  // -1 not found

		int ReadOnlyWhenRelaxed()
		{
			for (const char* path : { "Data/F4SE/Plugins/TrueThirdPerson.ini", "Data/F4SE/Plugins/TrueThirdPerson/TrueThirdPerson.ini" }) {
				std::ifstream f(path);
				std::string   line;
				bool          main = false;
				while (f && std::getline(f, line)) {
					line = Trim(line);
					if (!line.empty() && line[0] == '[') {
						main = line == "[Main]";
						continue;
					}
					if (main && line.rfind("OnlyWhenRelaxed", 0) == 0) {
						const auto eq = line.find('=');
						if (eq != std::string::npos) {
							return Trim(line.substr(eq + 1)) == "1" ? 1 : 0;
						}
					}
				}
			}
			return -1;
		}

		void Find()
		{
			g_present = REX::W32::GetModuleHandleW(L"TrueThirdPerson.dll") != nullptr;
			if (!g_present) {
				return;
			}
			g_onlyWhenRelaxed = ReadOnlyWhenRelaxed();
			(void)0;
			if (g_cfg.vatsThirdPerson != 0 && g_onlyWhenRelaxed == 0) {
				REX::WARN("True Third Person: OnlyWhenRelaxed=0, so in third person during realtime VATS its camera doesn't turn "
						  "with VATS Unchained's view lock. Set OnlyWhenRelaxed=1 in TrueThirdPerson.ini (the game's camera while "
						  "your gun is ready) or turn off Exit Wound's \"Third person during VATS\"");
			}
		}

		bool Present() { return g_present; }
	}

	// on-screen overlays of other mods (and our own) that are menus but not real menus: they never mean
	// "the player opened a menu"
	bool IsOverlayMenu(std::string_view a_name)
	{
		return a_name == "ExitWoundBars"sv || a_name == "VATSUnchainedTargetMenu"sv;
	}
}
