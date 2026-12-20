#pragma once

#include "../core/VatsCompat.h"
#include <iterator>

namespace
{
	namespace VU
	{
		using IsActive_t = bool (*)();
		using SetOverlayHidden_t = int (*)(bool);
		IsActive_t g_isActive{};
		SetOverlayHidden_t g_setOverlayHidden{};
		float g_configured = 0.30f;

		// Optional adapter for the stock RD 1.3.0 binary. Never infer a layout from
		// the filename or the version alone. All access is on the game thread.
		namespace RD130
		{
			std::uintptr_t base{};
			bool masked{};

			template <class T>
			T Read(std::uintptr_t address)
			{
				T value{};
				std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
				return value;
			}

			void Identify(std::uintptr_t module)
			{
				if (reinterpret_cast<std::uintptr_t>(g_isActive) != module + 0x1C440 ||
				    Read<std::uint32_t>(module + 0x3C) != 0x118 ||
				    Read<std::uint32_t>(module + 0x120) != 0x6B242FF2 ||
				    Read<std::uint32_t>(module + 0x168) != 0x154000 ||
				    Read<std::uint32_t>(module + 0x13D324) != 0x01030000) return;

				// This build has no base relocations in .text.
				std::uint64_t hash = 14695981039346656037ULL;
				const auto code = reinterpret_cast<const std::uint8_t*>(module + 0x1000);
				for (std::size_t i = 0; i < 0xBAB47; ++i) hash = (hash ^ code[i]) * 1099511628211ULL;
				if (hash == 0xE65AD6D0A04E367DULL) base = module;
			}

			// Select the built-in ClearHighlight path for the duration of the scene.
			// Only the displacement changes. Leave targeting and limb selection running.
			void Mask(bool hide)
			{
				if (!base || hide == masked) return;
				const auto site = base + 0x2E9FB;
				const std::uint8_t expected[]{ 0x48, 0x85, 0xFF, 0x75, static_cast<std::uint8_t>(masked ? 0 : 10),
					0xE8, 0x0B, 0x64, 0xFF, 0xFF, 0xE9, 0xB5, 0, 0, 0 };
				if (std::memcmp(reinterpret_cast<const void*>(site), expected, sizeof(expected)) != 0) return;
				const auto delta = static_cast<std::uint8_t>(hide ? 0 : 10);
				REL::WriteSafeData(site + 4, delta);
				static_cast<void>(REX::W32::FlushInstructionCache(REX::W32::GetCurrentProcess(), reinterpret_cast<const void*>(site), sizeof(expected)));
				if (Read<std::uint8_t>(site + 4) == delta) masked = hide;
			}
		}

		void Reload()
		{
			g_configured = 0.30f;
			if (!g_isActive || RD130::base) return;
			for (auto path : kc::vats::settings) {
				std::ifstream file(path, std::ios::binary);
				if (file) g_configured = kc::vats::readSpeed(std::string(std::istreambuf_iterator<char>(file), {}), g_configured);
			}
		}

		void Find()
		{
			if (g_isActive) return;
			for (auto name : { L"VATSUnchainedRD.dll", L"VATSUnchained.dll" }) {
				const auto mod = REX::W32::GetModuleHandleW(name);
				if (!mod) continue;
				g_isActive = reinterpret_cast<IsActive_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_IsRealtimeActive"));
				if (!g_isActive) continue;
				g_setOverlayHidden = reinterpret_cast<SetOverlayHidden_t>(REX::W32::GetProcAddress(mod, "VATSUnchained_SetOverlayHidden"));
				RD130::Identify(reinterpret_cast<std::uintptr_t>(mod));
				Reload();
				break;
			}
		}

		bool RealtimeActive() { return g_isActive && g_isActive(); }

		bool OwnsSlowdown(float speed)
		{
			using namespace RD130;
			return kc::vats::ownsSlowdown(RealtimeActive(), base != 0, base && Read<std::uint8_t>(base + 0x1463E8) == 1,
				base ? Read<float>(base + 0x13D9FC) : 0.0f, g_configured, speed);
		}

		std::uint32_t Target()
		{
			return RD130::base && RealtimeActive() ? RD130::Read<std::uint32_t>(RD130::base + 0x1471D4) : 0;
		}

		void SetOverlayHidden(bool hidden)
		{
			if (g_setOverlayHidden) {
				static_cast<void>(g_setOverlayHidden(hidden));
			} else {
				RD130::Mask(hidden);
			}
		}
	}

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
		}

		bool GameCamera() { return !g_present || g_onlyWhenRelaxed == 1; }
	}

	// on-screen overlays of other mods (and our own) that are menus but not real menus: they never mean
	// "the player opened a menu"
	bool IsOverlayMenu(std::string_view a_name)
	{
		return a_name == "ExitWoundBars"sv || a_name == "VATSUnchainedTargetMenu"sv;
	}
}
