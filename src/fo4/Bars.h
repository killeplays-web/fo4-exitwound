#pragma once
// EXIT WOUND - Widescreen: cinematic black bars during killcams.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// Fallout has no letterbox of its own (the ones people use come from ENB shaders), so Exit Wound brings a
// tiny overlay menu: an empty Flash movie (Interface/ExitWoundBars.swf, made by tools/make_bars_swf.py)
// that the bars are drawn on at runtime with Flash's own drawing calls. It sits above the HUD and other
// mods' overlays and below the pause menu, never takes input or pauses anything, and is only open while
// the bars are on screen. The bars slide in when a killcam starts and out when it ends.

namespace
{
	namespace Bars
	{
		constexpr const char* kMenu = "ExitWoundBars";
		constexpr float       kStageW = 1920.0f;  // the movie's stage (stretched to the screen)
		constexpr float       kStageH = 1080.0f;

		class Menu : public RE::IMenu
		{
		public:
			Menu()
			{
				menuName = kMenu;
				menuFlags.set(RE::UI_MENU_FLAGS::kAllowSaving);
				depthPriority = RE::UI_DEPTH_PRIORITY::kGameMessage;  // over the HUD and overlays, under the pause menu
				inputEventHandlingEnabled = false;
				auto mgr = RE::BSScaleformManager::GetSingleton();
				if (!mgr || !mgr->LoadMovieEx(*this, "Interface/ExitWoundBars.swf", "", RE::BSScaleformManager::ScaleModeType::kExactFit, 0.0f)) {
					REX::WARN("widescreen: Interface/ExitWoundBars.swf didn't load (is it installed?): no black bars");
				}
			}

			static RE::IMenu* Create(const RE::UIMessage&) { return new Menu(); }
		};

		bool  g_registered{ false };
		bool  g_open{ false };
		float g_current{ 0.0f };  // bar height now (fraction of the screen height, each bar)
		float g_target{ 0.0f };
		float g_drawn{ -1.0f };
		bool  g_warned{ false };

		void Register()
		{
			if (g_registered) {
				return;
			}
			if (auto ui = RE::UI::GetSingleton()) {
				ui->RegisterMenu(kMenu, &Menu::Create);
				g_registered = true;
			}
		}

		// How tall each bar is (fraction of the screen height), from the screen's real shape: the same
		// picture shape needs taller bars on a 16:10 screen (Steam Deck, 1920x1200) than on 16:9, and none
		// on a 21:9 ultrawide, which already is that shape. "Custom" is a fixed height on any screen.
		float Fraction(float a_screenAspect)
		{
			if (g_cfg.barShape == 3) {
				return std::clamp(g_cfg.barSize / 100.0f, 0.0f, 0.3f);
			}
			if (!std::isfinite(a_screenAspect) || a_screenAspect <= 0.5f) {
				a_screenAspect = 16.0f / 9.0f;
			}
			return kc::BarFraction(a_screenAspect, kc::BarShape(g_cfg.barShape));
		}

		// on the UI thread (Flash calls belong there)
		void Draw(float a_frac)
		{
			auto ui = RE::UI::GetSingleton();
			const auto menu = ui ? ui->GetMenu(kMenu) : Scaleform::Ptr<RE::IMenu>{};
			if (!menu || !menu->uiMovie) {
				return;
			}
			Scaleform::GFx::Value root;
			if (!menu->uiMovie->GetVariable(&root, "root1") && !menu->uiMovie->GetVariable(&root, "root")) {
				if (!g_warned) {
					g_warned = true;
					REX::WARN("widescreen: couldn't reach the bars movie's stage: no black bars");
				}
				return;
			}
			Scaleform::GFx::Value gfx;
			if (!root.GetMember("graphics", &gfx)) {
				if (!g_warned) {
					g_warned = true;
					REX::WARN("widescreen: the bars movie has no drawing surface: no black bars");
				}
				return;
			}
			gfx.Invoke("clear");
			const double h = static_cast<double>(std::clamp(a_frac, 0.0f, 0.5f) * kStageH);
			if (h < 0.5) {
				return;
			}
			const Scaleform::GFx::Value fill[2]{ static_cast<std::uint32_t>(0x000000), 1.0 };
			gfx.Invoke("beginFill", nullptr, fill, 2);
			const Scaleform::GFx::Value top[4]{ 0.0, 0.0, static_cast<double>(kStageW), h };
			gfx.Invoke("drawRect", nullptr, top, 4);
			const Scaleform::GFx::Value bottom[4]{ 0.0, static_cast<double>(kStageH) - h, static_cast<double>(kStageW), h };
			gfx.Invoke("drawRect", nullptr, bottom, 4);
			gfx.Invoke("endFill");
		}

		// the screen's shape, from the bars movie's own viewport once it's open
		float ScreenAspect()
		{
			auto ui = RE::UI::GetSingleton();
			const auto menu = ui ? ui->GetMenu(kMenu) : Scaleform::Ptr<RE::IMenu>{};
			if (!menu || !menu->uiMovie) {
				return 0.0f;
			}
			Scaleform::GFx::Viewport vp;
			menu->uiMovie->GetViewport(&vp);
			return vp.bufferHeight > 0 ? static_cast<float>(vp.bufferWidth) / static_cast<float>(vp.bufferHeight) : 0.0f;
		}

		void Show(bool a_on)
		{
			if (a_on && !g_registered) {
				return;
			}
			g_target = a_on ? 1.0f : 0.0f;  // in "how far slid in"; the real height is worked out per frame
			if (a_on && !g_open) {
				if (auto q = RE::UIMessageQueue::GetSingleton()) {
					q->AddMessage(kMenu, RE::UI_MESSAGE_TYPE::kShow);
					g_open = true;
					g_drawn = -1.0f;
				}
			}
		}

		// every frame (main thread)
		void Tick(float a_dt)
		{
			if (!g_open) {
				return;
			}
			// slide over the chosen time, or appear / go at once
			if (g_cfg.barAnimation == 1) {
				g_current = g_target;
			} else {
				const float step = a_dt / std::max(0.05f, g_cfg.barSlideTime);
				g_current = g_target > g_current ? std::min(g_target, g_current + step) : std::max(g_target, g_current - step);
			}
			const float aspect = ScreenAspect();
			if (static float logged = -1.0f; aspect > 0.0f && std::fabs(aspect - logged) > 0.001f) {
				logged = aspect;
				(void)0;
			}
			const float frac = Fraction(aspect) * kc::Smooth(g_current);
			if (std::fabs(frac - g_drawn) > 0.0005f) {
				g_drawn = frac;
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddUITask([frac]() { Draw(frac); });
				}
			}
			if (g_target == 0.0f && g_current == 0.0f) {
				if (auto q = RE::UIMessageQueue::GetSingleton()) {
					q->AddMessage(kMenu, RE::UI_MESSAGE_TYPE::kHide);
				}
				g_open = false;
			}
		}

		// loading a save: gone at once
		void Reset()
		{
			if (g_open) {
				if (auto q = RE::UIMessageQueue::GetSingleton()) {
					q->AddMessage(kMenu, RE::UI_MESSAGE_TYPE::kHide);
				}
			}
			g_open = false;
			g_current = g_target = 0.0f;
			g_drawn = -1.0f;
		}
	}
}
