#pragma once
// EXIT WOUND - Settings: defaults, reading the MCM ini files, checking values.
// Part of the plugin's single build unit: included in order by main.cpp.

namespace
{
	struct Config
	{
		bool enabled{ true };


		// ---- when a killcam plays (chances in percent; the highest one that applies is used)
		float chance{ 30.0f };            // any kill
		float chanceSneak{ 100.0f };      // sneak attack kills
		float chanceCritical{ 60.0f };    // critical hit kills
		float chanceLastEnemy{ 100.0f };  // the last enemy of a fight
		float chanceHeadshot{ 60.0f };    // headshot kills
		float chanceRealtimeVATS{ 50.0f };// kills during VATS Unchained's realtime VATS (its armed critical strikes
		                                  // aren't marked critical in the hit, so this is how they're picked out)
		float cooldown{ 6.0f };           // real seconds after a killcam before the next one
		float minDistance{ 0.0f };        // game units between you and the victim
		float maxDistance{ 12000.0f };
		bool  lastEnemyOnly{ false };     // only the kill that ends a fight
		bool  requireYourHit{ true };     // only kills where you hit the victim yourself, recently
		float hitWindow{ 2.0f };          // how recently (seconds)
		int   killcamControls{ 1 };       // your controls: 0 = paused, 1 = keep moving, 2 = keep moving during realtime VATS
		int   startOn{ 0 };               // 0 = when someone dies, 1 = on the killing shot (predicted when you fire)
		float predictMargin{ 90.0f };     // killing shot: only if this percent of your recent damage already kills
		float chaseDistance{ 60.0f };     // how far behind the projectile (game units)
		bool  guns{ true };
		bool  melee{ true };
		bool  explosives{ true };
		bool  thirdPerson{ true };        // also when you play in third person
		bool  inSlowMotion{ true };       // while Jet, VATS Unchained or a bullet-time mod already slows time
		bool  inRealtimeVATS{ true };     // during VATS Unchained's realtime VATS
		bool  inPowerArmor{ true };

		// ---- the camera
		bool  bulletFlight{ true };       // fly with the bullet, then circle; off: circle only
		float cameraDistance{ 100.0f };   // percent: how far the moving shots stand back
		int   shake{ 0 };                 // 0 off, 1 handheld, 2 idle sway, 3 impact, 4 handheld + impact
		float shakeStrength{ 1.0f };
		int   vatsThirdPerson{ 0 };       // third person during VATS: 0 off, 1 realtime VATS, 2 Fallout's VATS, 3 both
		int   realtimeKillcam{ 0 };       // during realtime VATS: 0 full killcam, 1 quick, 2 last enemy only
		bool  showPlayer{ true };         // first person: show your character during the killcam (switch to third person and back)
		float slowMotion{ 8.0f };         // game speed during the killcam, percent
		float circleSpeed{ 20.0f };       // degrees per second
		float tilt{ 6.0f };               // degrees
		float bulletSpin{ 35.0f };        // degrees of roll as the camera leaves the muzzle
		bool  focusWound{ true };         // frame the body part that was hit (headshots frame the head)
		bool  avoidWalls{ true };         // moving shots slide in front of walls and ceilings instead of going through
		bool  widescreen{ false };        // black bars during killcams, and every HUD element and overlay hidden
		int   barShape{ 0 };              // 0 = 2.39:1, 1 = 2.00:1, 2 = 1.85:1, 3 = custom height
		float barSize{ 10.0f };           // custom: each bar's height, percent of the screen height
		int   barAnimation{ 0 };          // 0 = slide in and out, 1 = instant
		float barSlideTime{ 0.4f };       // seconds
		bool  holdSlow{ true };           // hold a button during a killcam: slower still, and the shot lasts longer
		int   holdButton{ 0 };            // 0 = Jump, 1 = Aim, 2 = Sprint, 3 = Sneak, 4 = Ready/holster weapon
		bool  fullDeath{ true };          // after the shot: keep watching until the death animation has played out
		float deathSpeed{ 40.0f };        // game speed (percent) while it plays out
		float deathWatchMax{ 8.0f };      // and never longer than this (real seconds)
		bool  showCamera{ false };        // after each killcam: a HUD message naming the camera and its timing
		int   vatsSmooth{ 0 };            // smooth the third person camera in realtime VATS: 0 off, 1 light, 2 medium, 3 heavy
		int   fovStyle{ 1 };              // field of view moves: 0 off, 1 subtle, 2 normal, 3 strong
		bool  hideHUD{ true };
		bool  hideOverlays{ true };       // also other mods' on-screen overlays (minimap, widgets, vignettes)
	};

	Config g_cfg;

	// fixed timing: the rest follows the bullet and the death animation
	constexpr float kShotSeconds = 2.2f;
	constexpr float kQuickSeconds = 1.2f;
	constexpr float kFlightSeconds = 1.5f;  // a real bullet's flight on screen
	constexpr float kReturnSeconds = 0.5f;
	constexpr float kHoldRate = 0.3f;
	constexpr float kHoldStretch = 3.0f;

	std::string Trim(std::string a_s)
	{
		const auto b = a_s.find_first_not_of(" \t\r\n");
		if (b == std::string::npos) {
			return {};
		}
		const auto e = a_s.find_last_not_of(" \t\r\n");
		return a_s.substr(b, e - b + 1);
	}

	bool ToBool(const std::string& a_v)
	{
		return a_v == "1" || a_v == "true" || a_v == "True" || a_v == "TRUE";
	}

	bool ReadIni(const char* a_path)
	{
		std::ifstream f(a_path);
		if (!f) {
			return false;
		}
		std::string line;
		while (std::getline(f, line)) {
			line = Trim(line);
			if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') {
				continue;
			}
			const auto eq = line.find('=');
			if (eq == std::string::npos) {
				continue;
			}
			const auto key = Trim(line.substr(0, eq));
			auto       val = Trim(line.substr(eq + 1));
			if (const auto c = val.find(';'); c != std::string::npos) {
				val = Trim(val.substr(0, c));
			}
			try {
				auto F = [&](const char* k, float& out) {
					if (key == k) {
						out = std::stof(val);
					}
				};
				auto B = [&](const char* k, bool& out) {
					if (key == k) {
						out = ToBool(val);
					}
				};
				B("bEnabled", g_cfg.enabled);

				B("bShowCamera", g_cfg.showCamera);
				F("fChance", g_cfg.chance);
				F("fChanceSneak", g_cfg.chanceSneak);
				F("fChanceCritical", g_cfg.chanceCritical);
				F("fChanceLastEnemy", g_cfg.chanceLastEnemy);
				F("fChanceHeadshot", g_cfg.chanceHeadshot);
				F("fChanceRealtimeVATS", g_cfg.chanceRealtimeVATS);
				F("fCooldown", g_cfg.cooldown);
				F("fMinDistance", g_cfg.minDistance);
				F("fMaxDistance", g_cfg.maxDistance);
				B("bLastEnemyOnly", g_cfg.lastEnemyOnly);
				B("bRequireYourHit", g_cfg.requireYourHit);
				F("fHitWindow", g_cfg.hitWindow);
				if (key == "iKillcamControls") {
					g_cfg.killcamControls = std::clamp(std::stoi(val), 0, 2);
				}
				if (key == "iStartOn") {
					g_cfg.startOn = std::clamp(std::stoi(val), 0, 1);
				}
				F("fPredictMargin", g_cfg.predictMargin);
				F("fChaseDistance", g_cfg.chaseDistance);
				B("bGuns", g_cfg.guns);
				B("bMelee", g_cfg.melee);
				B("bExplosives", g_cfg.explosives);
				B("bThirdPerson", g_cfg.thirdPerson);
				B("bInSlowMotion", g_cfg.inSlowMotion);
				B("bInRealtimeVATS", g_cfg.inRealtimeVATS);
				B("bInPowerArmor", g_cfg.inPowerArmor);
				F("fSlowMotion", g_cfg.slowMotion);
				F("fCircleSpeed", g_cfg.circleSpeed);
				F("fCameraDistance", g_cfg.cameraDistance);
				if (key == "iShake") {
					g_cfg.shake = std::clamp(std::stoi(val), 0, 4);
				}
				F("fShakeStrength", g_cfg.shakeStrength);
				if (key == "iVATSThirdPerson") {
					g_cfg.vatsThirdPerson = std::clamp(std::stoi(val), 0, 3);
				}
				if (key == "iRealtimeKillcam") {
					g_cfg.realtimeKillcam = std::clamp(std::stoi(val), 0, 2);
				}
				B("bShowPlayer", g_cfg.showPlayer);
				F("fTilt", g_cfg.tilt);
				F("fBulletSpin", g_cfg.bulletSpin);
				B("bHideHUD", g_cfg.hideHUD);
				B("bHoldSlow", g_cfg.holdSlow);
				if (key == "iHoldButton") {
					g_cfg.holdButton = std::clamp(std::stoi(val), 0, 4);
				}
				B("bFullDeath", g_cfg.fullDeath);
				F("fDeathSpeed", g_cfg.deathSpeed);
				F("fDeathWatchMax", g_cfg.deathWatchMax);
				B("bBulletFlight", g_cfg.bulletFlight);
				if (key == "iVatsSmooth") {
					g_cfg.vatsSmooth = std::clamp(std::stoi(val), 0, 3);
				}
				if (key == "iFovStyle") {
					g_cfg.fovStyle = std::clamp(std::stoi(val), 0, 3);
				}
				B("bWidescreen", g_cfg.widescreen);
				if (key == "iBarShape") {
					g_cfg.barShape = std::clamp(std::stoi(val), 0, 3);
				}
				F("fBarSize", g_cfg.barSize);
				if (key == "iBarAnimation") {
					g_cfg.barAnimation = std::clamp(std::stoi(val), 0, 1);
				}
				F("fBarSlideTime", g_cfg.barSlideTime);
				B("bAvoidWalls", g_cfg.avoidWalls);
				B("bFocusWound", g_cfg.focusWound);
				B("bHideOverlays", g_cfg.hideOverlays);
			} catch (...) {
				REX::WARN("settings: can't read '{}' (value '{}'), kept the default", key, val);
			}
		}
		return true;
	}

	void ValidateConfig()
	{
		auto pct = [](float& v) { v = std::isfinite(v) ? std::clamp(v, 0.0f, 100.0f) : 0.0f; };
		pct(g_cfg.chance);
		pct(g_cfg.chanceSneak);
		pct(g_cfg.chanceCritical);
		pct(g_cfg.chanceLastEnemy);
		pct(g_cfg.chanceHeadshot);
		g_cfg.hitWindow = std::clamp(g_cfg.hitWindow, 0.2f, 10.0f);
		g_cfg.predictMargin = std::clamp(g_cfg.predictMargin, 30.0f, 150.0f);
		g_cfg.chaseDistance = std::clamp(g_cfg.chaseDistance, 15.0f, 300.0f);
		pct(g_cfg.chanceRealtimeVATS);
		g_cfg.cooldown = std::clamp(g_cfg.cooldown, 0.0f, 600.0f);
		g_cfg.minDistance = std::clamp(g_cfg.minDistance, 0.0f, 50000.0f);
		g_cfg.maxDistance = std::clamp(g_cfg.maxDistance, g_cfg.minDistance, 100000.0f);
		g_cfg.slowMotion = std::clamp(g_cfg.slowMotion, 2.0f, 100.0f);
		g_cfg.circleSpeed = std::clamp(g_cfg.circleSpeed, 0.0f, 120.0f);
		g_cfg.barSize = std::clamp(g_cfg.barSize, 0.0f, 30.0f);
		g_cfg.cameraDistance = std::clamp(g_cfg.cameraDistance, 30.0f, 200.0f);
		g_cfg.shakeStrength = std::clamp(g_cfg.shakeStrength, 0.0f, 3.0f);
		g_cfg.deathSpeed = std::clamp(g_cfg.deathSpeed, 5.0f, 100.0f);
		g_cfg.deathWatchMax = std::clamp(g_cfg.deathWatchMax, 2.0f, 20.0f);
		g_cfg.barSlideTime = std::clamp(g_cfg.barSlideTime, 0.05f, 2.0f);
		g_cfg.tilt = std::clamp(g_cfg.tilt, 0.0f, 30.0f);
		g_cfg.bulletSpin = std::clamp(g_cfg.bulletSpin, 0.0f, 180.0f);
	}

	void LoadConfig()
	{
		g_cfg = Config{};
		ReadIni("Data/MCM/Config/ExitWound/settings.ini");
		ReadIni("Data/MCM/Settings/ExitWound.ini");
		ValidateConfig();
	}

	long long NowMs()
	{
		using namespace std::chrono;
		return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
	}

	float RandomPercent()
	{
		static std::mt19937                          rng{ std::random_device{}() };
		static std::uniform_real_distribution<float> dist(0.0f, 100.0f);
		return dist(rng);
	}

	float Deg(float a_degrees) { return a_degrees * kc::kPi / 180.0f; }
}
