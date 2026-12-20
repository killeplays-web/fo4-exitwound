// EXIT WOUND - cinematic killcams for Fallout 4, as a native F4SE plugin.
//
// Layout: src/core/ holds the camera maths (no Fallout code, unit-tested in tests/).
// src/fo4/ holds the Fallout side, one part per file, included here in order:
//   Config   settings from the MCM ini files
//   Compat   other mods it knows about (VATS Unchained, True Third Person)
//   Scene    the victim's body, line of sight, "is the fight over", hiding the HUD, pausing your controls
//   Bars     widescreen: the black bars overlay
//   SlowHold hold a button during a killcam to slow it further
//   Killcam  the free camera hooks, slow motion, starting and always cleanly ending a killcam
//   Events   noticing your kills and deciding which ones get a killcam

#include "fo4/Config.h"
#include "fo4/Compat.h"
#include "fo4/Scene.h"
#include "fo4/Bars.h"
#include "fo4/SlowHold.h"
#include "fo4/FireReplay.h"
#include "fo4/Killcam.h"
#include "fo4/Events.h"

namespace
{
	// MCM lives in the pause menu: when it closes, read the settings again so changes apply right away.
	class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
	{
	public:
		RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
		{
			if (!a_event.opening && (a_event.menuName == "PauseMenu"sv || a_event.menuName == "MainMenu"sv)) {
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddTask([]() { FireReplay::clear(); SlowHold::Reset(); LoadConfig(); VU::Reload(); TTP::Find(); });
				}
			}
			return RE::BSEventNotifyControl::kContinue;
		}
	} g_menuSink;

	void StartFrameTick()
	{
		static bool done = false;
		if (done) {
			return;
		}
		auto task = F4SE::GetTaskInterface();
		if (!task || task->Version() < 2) {
			REX::ERROR("F4SE is too old for per-frame tasks (needs F4SE 0.7 or newer): killcams are off");
			g_cfg.enabled = false;
			return;
		}
		done = true;
		task->AddTaskPermanent([]() {
			Killcam::Update();
			Kills::PollShot();
		});
	}

	void OnMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case F4SE::MessagingInterface::kGameDataReady:
			if (auto ui = RE::UI::GetSingleton()) {
				ui->RegisterSink<RE::MenuOpenCloseEvent>(&g_menuSink);
			}
			VU::Find();
			TTP::Find();
			Kills::Register();
			Bars::Register();
			StartFrameTick();
			break;
		case F4SE::MessagingInterface::kPreLoadGame:
			Killcam::End(true);
			Killcam::g_vatsPov = {};
			Killcam::g_cooldownUntil = 0;
			Killcam::Ragdoll::g_rd = {};
			Kills::Reset();
			FireReplay::clear();
			Bars::Reset();
			SlowHold::Reset();
			break;
		case F4SE::MessagingInterface::kPreSaveGame:
			Killcam::End();
			break;
		case F4SE::MessagingInterface::kPostLoadGame:
		case F4SE::MessagingInterface::kNewGame:
			FireReplay::clear();
			SlowHold::Reset();
			if (auto task = F4SE::GetTaskInterface()) {
				task->AddTask([]() {
					VU::Reload();
					Killcam::InstallCameraHooks();
					SlowHold::Install();
				});
			}
			break;
		default:
			break;
		}
	}
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se);
	LoadConfig();
	if (auto messaging = F4SE::GetMessagingInterface()) {
		messaging->RegisterListener(OnMessage);
	}
	return true;
}
