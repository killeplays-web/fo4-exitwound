#pragma once
// EXIT WOUND - Hold to slow: during a killcam, holding a button slows time further and stretches the shot.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// The button is a game action ("Jump", "Aim"...), matched by its name, so it follows your own bindings on
// keyboard, mouse and controller alike. Exit Wound listens with its own small handler in the player
// controls (the same place Fallout's movement and jump handlers live); it gets the raw action even while
// the killcam has paused your controls.
//
// Track press and release independently of repeated held events.

namespace
{
	namespace SlowHold
	{
		std::atomic_bool g_held{ false };
		std::atomic<long long> g_shotMs{ 0 };  // a fresh press of Attack (start on the killing shot), 0 = none

		const char* ActionName()
		{
			static constexpr const char* kNames[] = { "Jump", "SecondaryAttack", "Sprint", "Sneak", "ReadyWeapon" };
			return kNames[std::clamp(g_cfg.holdButton, 0, 4)];
		}

		class Handler : public RE::PlayerInputHandler
		{
		public:
			explicit Handler(RE::PlayerControlsData& a_data) :
				RE::PlayerInputHandler(a_data) {}

			bool ShouldHandleEvent(const RE::InputEvent* a_event) override
			{
				return a_event && a_event->eventType.get() == RE::INPUT_EVENT_TYPE::kButton;
			}

			void OnButtonEvent(const RE::ButtonEvent* a_event) override
			{
				if (!a_event) {
					return;
				}
				const char* name = a_event->QRawUserEvent().c_str();
				if (!name) {
					return;
				}
				// start on the killing shot: a fresh press of Attack (keyboard, mouse or controller)
				if (g_cfg.startOn == 1 && a_event->QAnalogValue() > 0.5f && a_event->QHeldDownSecs() <= 0.0f &&
					std::string_view(name) == "PrimaryAttack"sv) {
					g_shotMs = NowMs();
				}
				if (!g_cfg.holdSlow || std::string_view(name) != ActionName()) {
					return;
				}
				// triggers are analog: past halfway counts as held
				if (a_event->QAnalogValue() > 0.5f) {
					g_held = true;
				} else {
					g_held = false;
				}
			}
		};

		void Install()
		{
			static bool done = false;
			if (done) {
				return;
			}
			auto controls = RE::PlayerControls::GetSingleton();
			if (!controls) {
				return;
			}
			done = true;
			controls->RegisterHandler(new Handler(controls->data));  // lives as long as the game
			(void)0;
		}

		bool Held() { return g_cfg.holdSlow && g_held.load(); }
		void Reset() { g_held = false; }
	}
}
