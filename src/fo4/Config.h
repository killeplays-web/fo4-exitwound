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
		bool  followProjectile{ false };  // killing shot: the camera chases the real projectile until it hits
		float chaseDistance{ 60.0f };     // how far behind the projectile (game units)
		bool  guns{ true };
		bool  melee{ true };
		bool  explosives{ true };
		bool  thirdPerson{ true };        // also when you play in third person
		bool  inSlowMotion{ true };       // while Jet, VATS Unchained or a bullet-time mod already slows time
		bool  inRealtimeVATS{ true };     // during VATS Unchained's realtime VATS
		bool  inPowerArmor{ true };

		// ---- the camera
		int   style{ 0 };                 // 0 = mix, 1 = always circle, 2 = overview, 3 = death close-up, 4 = random, 5 = over your shoulder
		bool  randBullet{ true };         // Random picks from these
		bool  randCircle{ true };
		bool  randOverview{ true };
		bool  randCloseUp{ true };
		bool  randShoulder{ true };
		float cameraDistance{ 100.0f };   // percent: how far the moving shots stand back
		float maxCameraDistance{ 1400.0f };  // the overview never stands further back than this (game units)
		float shoulderDistance{ 60.0f };  // over your shoulder: how far behind your head
		int   shake{ 0 };                 // 0 off, 1 handheld, 2 idle sway, 3 impact, 4 handheld + impact
		float shakeStrength{ 1.0f };
		int   vatsThirdPerson{ 0 };       // third person during VATS: 0 off, 1 realtime VATS, 2 Fallout's VATS, 3 both
		int   realtimeKillcam{ 0 };       // during realtime VATS: 0 full killcam, 1 quick, 2 last enemy only
		float quickDuration{ 1.2f };
		float overviewDrift{ 3.0f };      // overview: degrees per second the camera drifts
		bool  showPlayer{ true };         // first person: show your character during the killcam (switch to third person and back)
		bool  fireAnim{ false };          // EXPERIMENTAL: make your third person body play a shot when a gun killcam starts (else it stands idle)
		std::string fireEvent{ "weaponFire" };  // the animation graph event sent for that
		float duration{ 2.6f };           // real seconds
		float slowMotion{ 8.0f };         // game speed during the killcam, percent
		float flightSpeed{ 1.0f };        // game speed while a real bullet is in the air (killing shot), percent
		float circleSpeed{ 20.0f };       // degrees per second
		float tilt{ 6.0f };               // degrees
		float bulletSpin{ 35.0f };        // degrees of roll as the camera leaves the muzzle
		bool  focusWound{ true };         // frame the body part that was hit (headshots frame the head)
		bool  avoidWalls{ true };         // moving shots slide in front of walls and ceilings instead of going through
		bool  mounted{ false };           // fix the camera to a wall or ceiling near the victim when there is one
		int   mountSurfaces{ 0 };         // 0 = wall or ceiling, 1 = walls only, 2 = ceilings only
		float mountRange{ 900.0f };       // how far from the victim a wall or ceiling may be (game units)
		float specialChance{ 50.0f };     // how often the wall/ceiling or witness camera is used when possible
		bool  witness{ false };           // film the kill from a nearby NPC who can see it
		int   witnessView{ 0 };           // 0 = over their shoulder (tilted), 1 = through their eyes
		float witnessRange{ 2500.0f };    // how far from the victim the NPC may be (game units)
		bool  widescreen{ false };        // black bars during killcams, and every HUD element and overlay hidden
		int   barShape{ 0 };              // 0 = 2.39:1, 1 = 2.00:1, 2 = 1.85:1, 3 = custom height
		float barSize{ 10.0f };           // custom: each bar's height, percent of the screen height
		int   barAnimation{ 0 };          // 0 = slide in and out, 1 = instant
		float barSlideTime{ 0.4f };       // seconds
		bool  holdSlow{ true };           // hold a button during a killcam: slower still, and the shot lasts longer
		int   holdButton{ 0 };            // 0 = Jump, 1 = Aim, 2 = Sprint, 3 = Sneak, 4 = Ready/holster weapon
		float holdSlowPercent{ 30.0f };   // held: this percent of the killcam's speed
		float holdMaxStretch{ 3.0f };     // a killcam never lasts more than this many times its length
		bool  fullDeath{ true };          // after the shot: keep watching until the death animation has played out
		float deathSpeed{ 40.0f };        // game speed (percent) while it plays out
		float deathMin{ 1.5f };           // game seconds after death it's watched at least
		float deathMax{ 4.0f };           // and at most (also never more than 6 real seconds)
		int   returnStyle{ 1 };           // the end: 0 cut straight back, 1 glide back to your view
		float returnTime{ 0.5f };         // seconds the glide takes
		bool  showCamera{ false };        // after each killcam: a HUD message naming the camera and its timing
		int   vatsSmooth{ 0 };            // smooth the third person camera in realtime VATS: 0 off, 1 light, 2 medium, 3 heavy
		int   fovStyle{ 1 };              // field of view moves: 0 off, 1 subtle, 2 normal, 3 strong
		bool  hideHUD{ true };
		bool  hideOverlays{ true };       // also other mods' on-screen overlays (minimap, widgets, vignettes)
	};

	Config g_cfg;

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
				B("bFollowProjectile", g_cfg.followProjectile);
				F("fChaseDistance", g_cfg.chaseDistance);
				B("bGuns", g_cfg.guns);
				B("bMelee", g_cfg.melee);
				B("bExplosives", g_cfg.explosives);
				B("bThirdPerson", g_cfg.thirdPerson);
				B("bInSlowMotion", g_cfg.inSlowMotion);
				B("bInRealtimeVATS", g_cfg.inRealtimeVATS);
				B("bInPowerArmor", g_cfg.inPowerArmor);
				if (key == "iStyle") {
					g_cfg.style = std::clamp(std::stoi(val), 0, 5);
				}
				F("fDuration", g_cfg.duration);
				F("fSlowMotion", g_cfg.slowMotion);
				F("fFlightSpeed", g_cfg.flightSpeed);
				F("fCircleSpeed", g_cfg.circleSpeed);
				B("bRandomBullet", g_cfg.randBullet);
				B("bRandomCircle", g_cfg.randCircle);
				B("bRandomOverview", g_cfg.randOverview);
				B("bRandomCloseUp", g_cfg.randCloseUp);
				B("bRandomShoulder", g_cfg.randShoulder);
				F("fCameraDistance", g_cfg.cameraDistance);
				F("fMaxCameraDistance", g_cfg.maxCameraDistance);
				F("fShoulderDistance", g_cfg.shoulderDistance);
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
				F("fQuickDuration", g_cfg.quickDuration);
				F("fOverviewDrift", g_cfg.overviewDrift);
				B("bShowPlayer", g_cfg.showPlayer);
				B("bFireAnim", g_cfg.fireAnim);
				if (key == "sFireEvent" && !val.empty()) {
					g_cfg.fireEvent = val;
				}
				F("fTilt", g_cfg.tilt);
				F("fBulletSpin", g_cfg.bulletSpin);
				B("bHideHUD", g_cfg.hideHUD);
				B("bHoldSlow", g_cfg.holdSlow);
				if (key == "iHoldButton") {
					g_cfg.holdButton = std::clamp(std::stoi(val), 0, 4);
				}
				F("fHoldSlowPercent", g_cfg.holdSlowPercent);
				F("fHoldMaxStretch", g_cfg.holdMaxStretch);
				B("bFullDeath", g_cfg.fullDeath);
				F("fDeathSpeed", g_cfg.deathSpeed);
				F("fDeathMin", g_cfg.deathMin);
				F("fDeathMax", g_cfg.deathMax);
				if (key == "iReturnStyle") {
					g_cfg.returnStyle = std::clamp(std::stoi(val), 0, 1);
				}
				F("fReturnTime", g_cfg.returnTime);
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
				B("bMountedCamera", g_cfg.mounted);
				if (key == "iMountSurfaces") {
					g_cfg.mountSurfaces = std::clamp(std::stoi(val), 0, 2);
				}
				F("fMountRange", g_cfg.mountRange);
				B("bWitnessCamera", g_cfg.witness);
				F("fSpecialChance", g_cfg.specialChance);
				if (key == "iWitnessView") {
					g_cfg.witnessView = std::clamp(std::stoi(val), 0, 1);
				}
				F("fWitnessRange", g_cfg.witnessRange);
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
		g_cfg.duration = std::clamp(g_cfg.duration, 0.8f, 8.0f);
		g_cfg.slowMotion = std::clamp(g_cfg.slowMotion, 2.0f, 100.0f);
		g_cfg.flightSpeed = std::clamp(g_cfg.flightSpeed, 0.2f, 100.0f);
		g_cfg.circleSpeed = std::clamp(g_cfg.circleSpeed, 0.0f, 120.0f);
		g_cfg.overviewDrift = std::clamp(g_cfg.overviewDrift, 0.0f, 30.0f);
		g_cfg.mountRange = std::clamp(g_cfg.mountRange, 200.0f, 3000.0f);
		g_cfg.witnessRange = std::clamp(g_cfg.witnessRange, 300.0f, 8000.0f);
		g_cfg.barSize = std::clamp(g_cfg.barSize, 0.0f, 30.0f);
		g_cfg.cameraDistance = std::clamp(g_cfg.cameraDistance, 30.0f, 200.0f);
		g_cfg.maxCameraDistance = std::clamp(g_cfg.maxCameraDistance, 200.0f, 3000.0f);
		g_cfg.shoulderDistance = std::clamp(g_cfg.shoulderDistance, 25.0f, 200.0f);
		g_cfg.shakeStrength = std::clamp(g_cfg.shakeStrength, 0.0f, 3.0f);
		g_cfg.quickDuration = std::clamp(g_cfg.quickDuration, 0.5f, 3.0f);
		g_cfg.holdSlowPercent = std::clamp(g_cfg.holdSlowPercent, 5.0f, 100.0f);
		g_cfg.holdMaxStretch = std::clamp(g_cfg.holdMaxStretch, 1.0f, 5.0f);
		g_cfg.specialChance = std::clamp(g_cfg.specialChance, 0.0f, 100.0f);
		g_cfg.deathSpeed = std::clamp(g_cfg.deathSpeed, 5.0f, 100.0f);
		g_cfg.deathMin = std::clamp(g_cfg.deathMin, 0.0f, 6.0f);
		g_cfg.deathMax = std::clamp(g_cfg.deathMax, g_cfg.deathMin, 8.0f);
		g_cfg.returnTime = std::clamp(g_cfg.returnTime, 0.1f, 2.0f);
		g_cfg.barSlideTime = std::clamp(g_cfg.barSlideTime, 0.05f, 2.0f);
		g_cfg.tilt = std::clamp(g_cfg.tilt, 0.0f, 30.0f);
		g_cfg.bulletSpin = std::clamp(g_cfg.bulletSpin, 0.0f, 180.0f);
	}

	void LoadConfig()
	{
		g_cfg = Config{};
		const bool defaults = ReadIni("Data/MCM/Config/ExitWound/settings.ini");
		const bool user = ReadIni("Data/MCM/Settings/ExitWound.ini");
		ValidateConfig();
		(void)0;
		static constexpr const char* kSmooth[4]{ "off", "light", "medium", "heavy" };
		(void)0;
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
