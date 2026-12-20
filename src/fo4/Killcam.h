#pragma once
// EXIT WOUND - The killcam itself: taking over the camera, slowing time, and always giving everything back.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// How the camera works: Fallout has a free camera (the console's "tfc"). We switch to it with the game's
// own toggle, and while a killcam plays, the free camera's position and rotation (the two values the
// game asks every camera for, every frame) come from the shot instead of from your stick. When the
// killcam ends, the same toggle puts back the camera you had. Outside a killcam the free camera is left
// alone, so "tfc" and photo mode work as usual.

namespace
{
	namespace Killcam
	{
		using Clock = std::chrono::steady_clock;

		// ---- the camera you had: saved before the killcam touches anything, put back after it
		// The game's own toggle returns you to your old camera state, but nothing here checked that the state
		// comes back the way it was. So, explicitly:
		//  - third person: the orbit / zoom members of the third person state (only the ones the game headers
		//    really have; see KeepThirdPerson). Switching to it for the player's body and away again, or the
		//    free camera, may reset them.
		//  - first person: the view direction is the player's own angle, kept and put back if it moved.
		//  - both: the camera's rotation and position before and after are logged, so a restore that
		//    didn't work shows up in the log (debug log on, or always if it's clearly off).
		// Set to 0 if the game headers don't have RE::ThirdPersonState (the rest still works).
#ifndef EXITWOUND_KEEP_THIRD_STATE
#	define EXITWOUND_KEEP_THIRD_STATE 1
#endif
		struct CamKeep
		{
			bool            valid{ false };
			int             stateId{ -1 };
			RE::NiQuaternion rot{};
			RE::NiPoint3    pos{};
			bool            hasPos{ false };
			kc::KeptFields  third;      // third person orbit / zoom members
			RE::NiPoint3    angle{};    // the player's angle (first person view direction)
			bool            hasAngle{ false };
			kc::V3          playerPos{};  // where you stood (the glide back follows you if you've moved)
		};
		CamKeep g_keep;

#if EXITWOUND_KEEP_THIRD_STATE
		// Members that may exist on the third person state. Names that the headers don't have are skipped
		// at compile time; the log says which ones were kept.
		template <class S>
		void KeepThirdPerson(S& s, kc::KeptFields& a_out)
		{
			EW_KEEP_MEMBER(a_out, s, freeRotation);
			EW_KEEP_MEMBER(a_out, s, currentZoomOffset);
			EW_KEEP_MEMBER(a_out, s, targetZoomOffset);
			EW_KEEP_MEMBER(a_out, s, savedZoomOffset);
			EW_KEEP_MEMBER(a_out, s, pitchZoomOffset);
			EW_KEEP_MEMBER(a_out, s, posOffsetActual);
			EW_KEEP_MEMBER(a_out, s, posOffsetExpected);
			EW_KEEP_MEMBER(a_out, s, cameraRotation);
		}
#endif

		template <class P>
		void KeepAngle(P& p, CamKeep& a_out)
		{
			if constexpr (requires { p.data.angle; }) {
				a_out.angle = RE::NiPoint3(p.data.angle.x, p.data.angle.y, p.data.angle.z);
				a_out.hasAngle = true;
			}
		}

		// returns true (and puts it back) if the player's angle moved
		template <class P>
		bool PutAngle(P& p, const CamKeep& a_in)
		{
			if constexpr (requires { p.data.angle; }) {
				if (a_in.hasAngle) {
					const float d = std::max({ std::fabs(p.data.angle.x - a_in.angle.x), std::fabs(p.data.angle.y - a_in.angle.y),
						std::fabs(p.data.angle.z - a_in.angle.z) });
					if (std::isfinite(d) && d > 0.001f) {  // radians
						p.data.angle.x = a_in.angle.x;  // (the game stores it as an aligned point: set each part)
						p.data.angle.y = a_in.angle.y;
						p.data.angle.z = a_in.angle.z;
						return true;
					}
				}
			}
			return false;
		}

		// angle between two rotations, in degrees
		float RotDriftDeg(const RE::NiQuaternion& a, const RE::NiQuaternion& b)
		{
			const float dot = std::clamp(std::fabs(a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z), 0.0f, 1.0f);
			return 2.0f * std::acos(dot) * 57.29578f;
		}

		// before the killcam changes anything (camera state, third person switch, free camera)
		void KeepCapture()
		{
			g_keep = CamKeep{};
			auto cam = RE::PlayerCamera::GetSingleton();
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!cam || !cam->currentState) {
				return;
			}
			g_keep.stateId = static_cast<int>(cam->currentState->id.get());
			cam->currentState->GetRotation(g_keep.rot);
			if (cam->cameraRoot) {
				g_keep.pos = cam->cameraRoot->world.translate;
				g_keep.hasPos = true;
			}
#if EXITWOUND_KEEP_THIRD_STATE
			if (auto third = static_cast<RE::ThirdPersonState*>(cam->cameraStates[RE::CameraStates::k3rdPerson].get())) {
				KeepThirdPerson(*third, g_keep.third);
			}
#endif
			if (player) {
				KeepAngle(*player, g_keep);
				g_keep.playerPos = ToV3(player->data.location);
			}
			g_keep.valid = true;
			
		}

		

		// after the camera state is back (End, or Start giving up). a_loading: the game resets it itself.
		void KeepRestore()
		{
			if (!g_keep.valid) {
				return;
			}
			const int fields = kc::Put(g_keep.third);
			bool angleMoved = false;
			if (auto player = RE::PlayerCharacter::GetSingleton()) {
				angleMoved = PutAngle(*player, g_keep);
			}
			if (fields > 0 || angleMoved) {
				(void)0;
			}
		}

		// ---- what's playing (main thread; the camera hooks read the pose under g_poseLock)
		struct Run
		{
			kc::ShotPlan                plan;
			FireReplay::Playback        replay;
			RE::NiPointer<RE::TESObjectREFR> victim;
			Clock::time_point           start;
			Clock::time_point           lastUpdate;
			float                       shotTime{ 0.0f };  // the shot's own clock: slower while the slow button is held
			float                       rate{ 1.0f };      // how fast it runs now (eases toward the held / not held rate)
			kc::V3                      aimSmooth;
			float                       savedTime{ 1.0f };  // game speed before the killcam
			float                       lastSetTime{ 1.0f };
			bool                        ownTime{ false };   // false once another mod changes the speed: we stop touching it
			bool                        vuAtStart{ false }; // VATS Unchained's realtime VATS was on when the killcam started
			float                       vuSpeed{ 0.30f };   // its own speed setting, read once at the start
			bool                        playerWeaponDrawn{ false };  // your weapon was out when the killcam started
			bool                        awaitDeath{ false };         // started on the shot: the victim hasn't died yet
			float                       arrivalGame{ 0.0f };         // a flying bullet's travel time (game seconds; 0: instant)
			float                       gameT{ 0.0f };               // game seconds since the killcam started
			float                       flight{ 0.0f };              // 0..1: eased toward 1 while a real bullet flies
			bool                        seekProjectile{ false };     // follow the projectile: still looking for it
			long long                   seekUntilMs{ 0 };
			RE::NiPointer<RE::TESObjectREFR> projectile;             // the one being followed
			int                         kind{ 0 };          // 0 gun, 1 melee, 2 explosive
			int                         limb{ -1 };         // the body part hit (framed with Focus on the wound)
			float                       bodySize{ 0.0f };   // the victim's size at the start (gore doesn't grow it)
			float                       savedFov{ 0.0f };   // the game's world field of view before the killcam
			float                       lastFov{ 0.0f };    // what we last set it to
			float                       fovNow{ 0.0f };     // the offset shown now (smoothed toward the style's)
			bool                        ownFov{ false };    // false once something else changes the field of view
			bool                        enteredFree{ false };
			int                         phase{ 0 };            // 0 the shot, 1 the death playing out, 2 gliding back
			Clock::time_point           phaseAt;               // when the phase started (real time)
			float                       deathGame{ 0.0f };     // game seconds since the victim died
			float                       stillGame{ 0.0f };     // game seconds the body has been still
			kc::V3                      lastCentre;
			bool                        quick{ false };        // a quick realtime VATS killcam: no playing out
			int                         enterFreeIn{ 0 };      // frames left before the free camera starts (see Start)
			bool                        keepControl{ false };  // your controls keep working (third person camera driven)
			bool                        switchedToThird{ false };  // we went from first to third person to show you
			float                       baseFloor{ 0.0f };   // the floor the victim stood on (their feet)
			float                       floorNow{ 0.0f };    // the floor height the camera keeps above, smoothed
			bool                        haveFloor{ false };
			RE::NiPointer<RE::Actor>    witness;          // witness camera: the NPC it films from
			kc::V3                      anchorSmooth;     // their head, smoothed
			const char*                 reason{ "" };
			const char*                 camera{ "" };      // the camera's name (CameraName)
			Clock::time_point           deathAt;           // when the death started playing out (phase 1)
			Clock::time_point           glideAt;           // when the glide back started (phase 2)
		};

		Run               g_run;
		std::atomic_bool  g_active{ false };
		std::atomic<long long> g_cooldownUntil{ 0 };

		std::mutex  g_poseLock;
		kc::ShotPlan g_posePlan;
		std::optional<kc::Pose> g_insert;  // published on the main thread under g_poseLock
		kc::V3      g_poseAim;
		Clock::time_point g_poseStart;
		float       g_poseScale{ 1.0f };
		float       g_poseFloor{ 0.0f };       // the camera never goes below this + kFloorClearance
		bool        g_poseFloorOn{ false };
		float       g_poseShot{ 0.0f };        // shot time at the last update (slower than real time while held)
		float       g_poseRate{ 1.0f };        // how fast shot time runs now
		Clock::time_point g_poseShotAt;  // < 1: the camera has slid in toward its target because of a wall
		const char* g_mountKind{ "" };    // "wall" / "ceiling" for the log
		RE::NiPointer<RE::Actor> g_pickedWitness;  // set by Plan for Start
		bool              g_planKillingShot{ false };  // Start from the killing shot: the camera leaves with the bullet
		// your hits on the victim of a killcam started on the shot (written by the hit event, any thread)
		std::atomic<std::uint32_t> g_awaitVictim{ 0 };
		std::atomic<long long>     g_awaitHitMs{ 0 };
		std::atomic<unsigned int> g_sceneVictim{ 0 };
		std::atomic<long long> g_sceneHitMs{ 0 };
		// gliding back to your view at the end (under g_poseLock)
		bool              g_returning{ false };
		bool              g_returnToOrig{ false };  // your own third person camera is driven: glide to what it shows
		Clock::time_point g_returnStart;
		kc::V3            g_returnPos;
		kc::Quat          g_returnRot;

		// ---- how the game lays out camera rotations (checked against the game, see Calibrate)
		kc::Convention g_conv{};
		bool           g_convKnown{ false };
		long long      g_lastCalibrateMs{ 0 };

		// ---- camera hooks
		using GetRot_t = void (*)(const void*, RE::NiQuaternion&);
		using GetTrans_t = void (*)(const void*, RE::NiPoint3&);
		GetRot_t    g_origRot{ nullptr };
		GetTrans_t  g_origTrans{ nullptr };
		const void* g_freeState{ nullptr };

		float Elapsed(Clock::time_point a_start) { return std::chrono::duration<float>(Clock::now() - a_start).count(); }

		kc::Pose CurrentPose()
		{
			std::scoped_lock lock(g_poseLock);
			if (g_insert) return *g_insert;
			// shot time, carried on smoothly between updates
			const float shot = g_poseShot + g_poseRate * std::min(0.1f, Elapsed(g_poseShotAt));
			kc::Pose     p = kc::Evaluate(g_posePlan, g_poseAim, shot);
			const kc::V3 look = kc::LookTarget(g_posePlan, g_poseAim);
			if (g_poseScale < 0.999f) {
				p = kc::PullIn(p, look, g_poseScale);
			}
			// never below the floor (the height only, so it moves as smoothly as the floor height does)
			return g_poseFloorOn ? kc::KeepAboveFloor(g_posePlan, p, look, g_poseFloor + kc::kFloorClearance, kc::InFlight(g_posePlan, shot)) : p;
		}

		// The camera being driven during a killcam: the free camera (controls paused), or with "keep moving"
		// your own third person camera (your controls keep working; only where it looks from is ours).
		// Each camera state has its own original functions (hooked once each, chained with other mods).
		const void* g_driven{ nullptr };
		GetRot_t    g_origRotN[3]{};
		GetTrans_t  g_origTransN[3]{};
		const void* g_hookedState[3]{};

		// 0 = all killcam, 1 = back at your view (eased)
		float ReturnBlend(kc::V3* a_pos, kc::Quat* a_rot, bool& a_toOrig)
		{
			std::scoped_lock lock(g_poseLock);
			if (!g_returning) {
				return 0.0f;
			}
			if (a_pos) {
				*a_pos = g_returnPos;
			}
			if (a_rot) {
				*a_rot = g_returnRot;
			}
			a_toOrig = g_returnToOrig;
			return kc::Smooth(std::clamp(Elapsed(g_returnStart) / std::max(0.05f, g_cfg.returnTime), 0.0f, 1.0f));
		}

		// ---- Smooth VATS camera (optional): during realtime VATS in third person, the view follows where the
		// game's third person camera points with a delay instead of snapping (VATS Unchained's view lock and
		// Gun Fu turn you onto each new target at once, and a third person camera fixed to you whips round).
		// The camera turns around you (your head) by the same amount, so you stay where you were in the frame.
		// Never during a killcam; eases back onto the game's camera when realtime VATS ends.
		struct VatsSmooth
		{
			bool              wanted{ false };   // set every frame by Update
			bool              engaged{ false };  // smoothing (also while easing out)
			kc::Angles        ang{};             // the smoothed view
			float             velYaw{ 0.0f };    // the follow's speeds
			float             velPitch{ 0.0f };
			float             yawDelta{ 0.0f };  // smoothed minus the game's, last frame
			kc::V3            pivot{};           // your head
			Clock::time_point last{};
			bool              layoutOk{ false };
		} g_vs;

		// the camera's forward direction from the game's rotation, in the layout the calibration found;
		// false if that layout's forward can't be read back reliably (then nothing is smoothed)
		bool ForwardOf(const kc::Quat& a_q, kc::V3& a_fwd)
		{
			const kc::Angles t{ 0.5f, 0.2f, 0.0f };
			const kc::Quat   tq = kc::FromAngles(t, g_conv);
			const kc::V3     want = kc::AnglesToDir(t);
			const kc::V3     ey{ 0.0f, 1.0f, 0.0f };
			const bool       conj = kc::Len(kc::Rotate(kc::Conj(tq), ey) - want) < kc::Len(kc::Rotate(tq, ey) - want);
			if (kc::Len(kc::Rotate(conj ? kc::Conj(tq) : tq, ey) - want) > 0.01f) {
				return false;
			}
			a_fwd = kc::Rotate(conj ? kc::Conj(a_q) : a_q, ey);
			return kc::Finite(a_fwd);
		}

		float WrapPi(float a) { return std::remainder(a, 6.2831853f); }

		// rotation hook, third person: a_out is the game's; replaced by the smoothed view
		void SmoothVatsRotation(RE::NiQuaternion& a_out)
		{
			if (!g_vs.wanted && !g_vs.engaged) {
				return;
			}
			kc::V3 fwd;
			if (!g_convKnown || !ForwardOf({ a_out.w, a_out.x, a_out.y, a_out.z }, fwd)) {
				g_vs.engaged = false;
				return;
			}
			const kc::Angles game = kc::DirToAngles(fwd);
			const auto       now = Clock::now();
			const float      dt = std::chrono::duration<float>(now - g_vs.last).count();
			g_vs.last = now;
			if (!g_vs.engaged || dt > 0.25f) {
				g_vs.ang = game;  // (re)starting: from where the game's camera is
				g_vs.engaged = g_vs.wanted;
				g_vs.yawDelta = 0.0f;
				g_vs.velYaw = g_vs.velPitch = 0.0f;
				return;
			}
			// a damped follow: arrives on the target in about this long (no slow creep at the end)
			static constexpr float kTime[4]{ 0.02f, 0.05f, 0.09f, 0.15f };
			const float time = g_vs.wanted ? kTime[std::clamp(g_cfg.vatsSmooth, 0, 3)] : 0.1f;
			const float step = std::clamp(dt, 0.0f, 0.1f);
			if (step > 1e-5f) {
				g_vs.ang.yaw = WrapPi(g_vs.ang.yaw + kc::SmoothDampStep(WrapPi(game.yaw - g_vs.ang.yaw), g_vs.velYaw, time, step));
				g_vs.ang.pitch += kc::SmoothDampStep(game.pitch - g_vs.ang.pitch, g_vs.velPitch, time, step);
			}
			// small moves (picking a body part, the lock's own last bit) aren't delayed at all
			if (std::fabs(WrapPi(game.yaw - g_vs.ang.yaw)) < 0.004f && std::fabs(game.pitch - g_vs.ang.pitch) < 0.004f) {
				g_vs.ang = game;
				g_vs.velYaw = g_vs.velPitch = 0.0f;
			}
			g_vs.yawDelta = WrapPi(g_vs.ang.yaw - game.yaw);
			if (!g_vs.wanted && std::fabs(g_vs.yawDelta) < 0.003f && std::fabs(g_vs.ang.pitch - game.pitch) < 0.003f) {
				g_vs.engaged = false;  // back on the game's camera
				return;
			}
			const kc::Quat q = kc::FromAngles({ g_vs.ang.yaw, g_vs.ang.pitch, 0.0f }, g_conv);
			if (std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z)) {
				a_out.w = q.w;
				a_out.x = q.x;
				a_out.y = q.y;
				a_out.z = q.z;
			}
		}

		// translation hook, third person: the camera turned around you by the same amount
		void SmoothVatsTranslation(RE::NiPoint3& a_out)
		{
			if (!g_vs.engaged || std::fabs(g_vs.yawDelta) < 1e-4f || !kc::Finite(g_vs.pivot)) {
				return;
			}
			const kc::V3 p = g_vs.pivot + kc::RotateZ(ToV3(a_out) - g_vs.pivot, g_vs.yawDelta);
			if (kc::Finite(p)) {
				a_out = ToNi(p);
			}
		}

		template <int N>
		void HookedGetTranslationN(const void* a_this, RE::NiPoint3& a_out)
		{
			g_origTransN[N](a_this, a_out);
			if constexpr (N == 1) {
				if (!g_active.load()) {
					SmoothVatsTranslation(a_out);
				}
			}
			if (a_this == g_driven && g_active.load()) {
				kc::Pose p = CurrentPose();
				kc::V3   home;
				bool     toOrig = false;
				if (const float k = ReturnBlend(&home, nullptr, toOrig); k > 0.0f) {
					p.pos = kc::Lerp(p.pos, toOrig ? ToV3(a_out) : home, k);
				}
				if (kc::Finite(p.pos)) {
					a_out = ToNi(p.pos);
				}
			}
		}

		template <int N>
		void HookedGetRotationN(const void* a_this, RE::NiQuaternion& a_out)
		{
			g_origRotN[N](a_this, a_out);
			if constexpr (N == 1) {
				if (!g_active.load()) {
					SmoothVatsRotation(a_out);
				}
			}
			if (a_this == g_driven && g_active.load()) {
				kc::Pose p = CurrentPose();
				if (g_cfg.shake != 0) {
					const kc::Angles sh = kc::Shake(g_cfg.shake, Elapsed(g_poseStart), g_cfg.shakeStrength);
					p.ang.yaw += sh.yaw;
					p.ang.pitch += sh.pitch;
					p.ang.roll += sh.roll;
				}
				kc::Quat q = kc::FromAngles(p.ang, g_conv);
				kc::Quat home;
				bool     toOrig = false;
				if (const float k = ReturnBlend(nullptr, &home, toOrig); k > 0.0f) {
					q = kc::NLerp(q, toOrig ? kc::Quat{ a_out.w, a_out.x, a_out.y, a_out.z } : home, k);
				}
				if (std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z)) {
					a_out.w = q.w;
					a_out.x = q.x;
					a_out.y = q.y;
					a_out.z = q.z;
				}
			}
		}

		template <int N>
		void HookState(RE::TESCameraState* a_state, const char* a_name)
		{
			if (!a_state || g_hookedState[N]) {
				return;
			}
			g_hookedState[N] = a_state;
			auto vtbl = *reinterpret_cast<std::uintptr_t* const*>(a_state);
			g_origRotN[N] = reinterpret_cast<GetRot_t>(vtbl[0x0C]);
			REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(vtbl + 0x0C), reinterpret_cast<std::uintptr_t>(&HookedGetRotationN<N>));
			g_origTransN[N] = reinterpret_cast<GetTrans_t>(vtbl[0x0D]);
			REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(vtbl + 0x0D), reinterpret_cast<std::uintptr_t>(&HookedGetTranslationN<N>));
			(void)0;
		}

		void InstallCameraHooks()
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam) {
				return;
			}
			auto free = cam->cameraStates[RE::CameraStates::kFree].get();
			if (!free) {
				REX::WARN("free camera not found yet; will try again after the next load");
				return;
			}
			g_freeState = free;
			HookState<0>(free, "free");
			HookState<1>(cam->cameraStates[RE::CameraStates::k3rdPerson].get(), "third person");
		}

		// Is a hooked camera the one being shown?
		bool IsHooked(const void* a_state) { return a_state && (a_state == g_hookedState[0] || a_state == g_hookedState[1]); }

		// Compare our rotation maths with the game's own first person camera at a known view direction, and
		// keep whichever of the 8 possible layouts matches. Needs you looking a bit up or down.
		void Calibrate(bool a_log)
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!cam || !player || !cam->currentState) {
				return;
			}
			const auto id = cam->currentState->id.get();
			if (id != RE::CameraStates::kFirstPerson && id != RE::CameraStates::kIronSights) {
				return;
			}
			const kc::Angles known{ player->data.angle.z, player->data.angle.x, 0.0f };
			if (std::fabs(known.pitch) < 0.12f || std::fabs(known.pitch) > 1.3f) {
				return;  // looking straight ahead (or straight up/down): the layouts can't be told apart
			}
			RE::NiQuaternion game{};
			cam->currentState->GetRotation(game);
			float      match = 0.0f, second = 0.0f;
			const int  best = kc::BestConvention(known, { game.w, game.x, game.y, game.z }, match, second);
			const bool sure = match > 0.995f && second < 0.985f;
			if (sure) {
				const auto c = kc::ConventionFromIndex(best);
				const bool changed = !g_convKnown || c.conjugate != g_conv.conjugate || c.flipPitch != g_conv.flipPitch || c.flipYaw != g_conv.flipYaw;
				g_conv = c;
				g_convKnown = true;
				if (changed || a_log) {
					(void)0;
				}
			} else if (a_log && !g_convKnown) {  // (once known, a reading that can't tell layouts apart is just skipped)
				REX::WARN("camera rotation layout not certain: best {} match {:.4f}, next {:.4f} | yaw {:.3f} pitch {:.3f} | game ({:.4f} {:.4f} {:.4f} {:.4f})",
					best, match, second, known.yaw, known.pitch, game.w, game.x, game.y, game.z);
			}
		}

		bool InDrivenCamera()
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			return cam && cam->currentState && cam->currentState.get() == g_driven;
		}

		bool InFreeCamera()
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			return cam && cam->currentState && cam->currentState.get() == g_freeState;
		}

		// The game speed. Fallout keeps two: the speed now and the speed it's easing toward (VATS Unchained
		// eases into its slow motion instead of jumping). The one that counts is where it's heading.
		float GameSpeed()
		{
			const float target = RE::BSTimer::QGlobalTimeMultiplierTarget();
			const float now = RE::BSTimer::QGlobalTimeMultiplier();
			return std::isfinite(target) && target > 0.0f && target <= 4.0f ? target : now;
		}

		// Still the speed Exit Wound set? (Either value matching counts: setting it "now" may or may not
		// touch the target as well.)
		bool SpeedIsOurs(float a_set)
		{
			return std::fabs(RE::BSTimer::QGlobalTimeMultiplier() - a_set) < 0.002f ||
			       std::fabs(RE::BSTimer::QGlobalTimeMultiplierTarget() - a_set) < 0.002f;
		}

		void SetGameSpeed(float a_speed)
		{
			if (auto timer = RE::BSTimer::GetSingleton()) {
				timer->SetGlobalTimeMultiplier(a_speed, true);
			}
			g_run.lastSetTime = a_speed;
		}

		// ---- Bodies that fly off when the speed comes back ----
		// In deep slow motion a dying body can get a far too fast ragdoll velocity: it barely moves while the
		// game is slowed and then flies away as the speed comes back up. The victim's speed is measured here,
		// in game time, from how far its middle moves (the game's physics doesn't say how fast a body goes),
		// during the killcam and for a moment after. A dead body faster than anything can fall is calmed down:
		// every physics body of it gets a slow velocity in the same direction.
		namespace Ragdoll
		{
			constexpr float kFling = 1500.0f;  // game units per game second; a 20 m fall lands at about 1400
			constexpr float kCalm = 250.0f;    // what a flung body is slowed to
			constexpr int   kMaxCalms = 12;    // per victim

			struct State
			{
				RE::NiPointer<RE::TESObjectREFR> ref;
				kc::V3                           last{};
				bool                             have{ false };
				float                            accGame{ 0.0f };
				float                            accReal{ 0.0f };
				int                              over{ 0 };
				int                              calms{ 0 };
				float                            fastest{ 0.0f };
				bool                             active{ false };
				long long                        untilMs{ 0 };
			} g_rd;

			// every physics body of a reference's 3D gets this velocity (game units per second) and no spin
			int SetVelocity(RE::TESObjectREFR* a_ref, const kc::V3& a_velocity)
			{
				auto* cell = a_ref->GetParentCell();
				auto* bw = cell ? reinterpret_cast<RE::bhkWorld*>(cell->GetbhkWorld()) : nullptr;
				auto* world = bw ? bw->m_worldNP.get() : nullptr;
				auto  root = a_ref->Get3D();
				if (!world || !root) {
					return 0;
				}
				const float         k = RE::BS_TO_HK_SCALE;
				const RE::hkVector4 lin(a_velocity.x * k, a_velocity.y * k, a_velocity.z * k, 0.0f);
				const RE::hkVector4 spin(0.0f, 0.0f, 0.0f, 0.0f);
				int                 n = 0;
				auto                visit = [&](auto&& a_self, RE::NiAVObject* a_obj, int a_depth) -> void {
					if (!a_obj || a_depth > 64) {
						return;
					}
					if (auto* col = a_obj->collisionObject.get()) {
						if (auto* np = netimmerse_cast<RE::bhkNPCollisionObject*>(col)) {
							RE::hknpBodyId id;
							id.m_value = 0x7FFFFFFF;
							np->GetBodyId(id);
							if (id.m_value != 0x7FFFFFFF) {
								world->SetBodyVelocity(id, lin, spin);
								++n;
							}
						}
					}
					if (auto* node = a_obj->IsNode()) {
						for (auto& child : node->children) {
							a_self(a_self, child.get(), a_depth + 1);
						}
					}
				};
				visit(visit, root, 0);
				return n;
			}

			void Watch(RE::TESObjectREFR* a_victim)
			{
				g_rd = {};
				g_rd.ref = RE::NiPointer<RE::TESObjectREFR>(a_victim);
				g_rd.active = true;
			}

			// the killcam ended: keep watching while the speed settles
			void Release()
			{
				g_rd.active = false;
				g_rd.untilMs = NowMs() + 2500;
			}

			void Tick(float a_realDt, float a_speed)
			{
				if (!g_rd.ref) {
					return;
				}
				if (!g_rd.active && NowMs() > g_rd.untilMs) {
					if (g_rd.calms > 0 ) {
						(void)0;
					}
					g_rd = {};
					return;
				}
				auto* ref = g_rd.ref.get();
				kc::V3 centre;
				float  radius = 0.0f;
				if (!ref->IsDead(false) || !Scene::Body(ref, centre, radius)) {
					g_rd.have = false;  // alive (no ragdoll yet) or no 3D: start measuring again later
					return;
				}
				if (!g_rd.have) {
					g_rd.last = centre;
					g_rd.have = true;
					g_rd.accGame = g_rd.accReal = 0.0f;
					return;
				}
				g_rd.accGame += a_realDt * std::clamp(a_speed, 0.0f, 4.0f);
				g_rd.accReal += a_realDt;
				// enough game time to measure (deep slow motion: wait longer, so a little jitter can't look fast)
				if (g_rd.accGame < 0.02f && !(g_rd.accReal >= 0.25f && g_rd.accGame >= 0.001f)) {
					return;
				}
				const kc::V3 v = (centre - g_rd.last) * (1.0f / g_rd.accGame);
				g_rd.last = centre;
				g_rd.accGame = g_rd.accReal = 0.0f;
				const float speed = kc::Len(v);
				if (!std::isfinite(speed)) {
					return;
				}
				g_rd.fastest = std::max(g_rd.fastest, speed);
				g_rd.over = speed > kFling ? g_rd.over + 1 : 0;
				if (g_rd.over < 2 || g_rd.calms >= kMaxCalms) {
					return;  // one fast reading can be a limb coming off; two in a row is a body flying
				}
				g_rd.over = 0;
				++g_rd.calms;
				SetVelocity(ref, v * (kCalm / speed));
				(void)0;
			}
		}

		// ---- Safety net: never stuck in slow motion after a killcam during realtime VATS. Once realtime VATS
		// is off and the game is still slowed 2 seconds later, nothing is going to put it back (VATS Unchained
		// only restores a speed it still owns), so Exit Wound does.
		struct Watch
		{
			bool      on{ false };
			long long offSinceMs{ 0 };
		} g_watch;

		void ArmWatch() { g_watch = { true, 0 }; }
		void DisarmWatch() { g_watch = {}; }

		void TickWatch()
		{
			if (!g_watch.on) {
				return;
			}
			if (VU::RealtimeActive()) {
				g_watch.offSinceMs = 0;  // realtime VATS on: its slow motion is fine
				return;
			}
			const long long now = NowMs();
			if (g_watch.offSinceMs == 0) {
				g_watch.offSinceMs = now;
				return;
			}
			if (now - g_watch.offSinceMs < 2000) {
				return;
			}
			const float speed = std::min(RE::BSTimer::QGlobalTimeMultiplier(), RE::BSTimer::QGlobalTimeMultiplierTarget());
			if (speed < 0.98f) {
				if (auto timer = RE::BSTimer::GetSingleton()) {
					timer->SetGlobalTimeMultiplier(1.0f, true);
				}
				REX::WARN("realtime VATS is off but the game was still at {:.0f}% speed: back to full speed", speed * 100.0f);
			}
			DisarmWatch();
		}

		// End the killcam and give everything back. a_loading: a save is being loaded (the game resets the
		// camera itself, so it's left alone).
		void End(const char* /*a_why*/, bool a_loading = false)
		{
			if (!g_active.exchange(false)) {
				return;
			}
			{
				std::scoped_lock lock(g_poseLock);
				g_returning = false;
				g_insert.reset();
			}
			g_run.replay.stop(a_loading);
			FireReplay::clear();
			g_awaitVictim = 0;
			// game speed: back to what it was, unless another mod has changed it meanwhile (then it's theirs)
			if (g_run.ownTime) {
				if (SpeedIsOurs(g_run.lastSetTime)) {
					float back = g_run.savedTime;
					// realtime VATS's own slow motion (not Jet's or another mod's that was on before it)
					const bool vuSlow = g_run.vuAtStart && back < 0.98f && std::fabs(back - g_run.vuSpeed) < 0.01f;
					if (vuSlow) {
						// Hand realtime VATS full speed, not its own slow motion. VATS Unchained sets its speed every
						// frame and owns it only while the speed stays what it set; the killcam changed it, so it let
						// go. Given 100% back it takes its slow motion up again on the next frame (and owns it, so it
						// puts full speed back itself when realtime VATS ends). Given its 30% back it would never own
						// it again, and the game would stay slowed after realtime VATS ended.
						back = 1.0f;
						(void)0;
					} else if (g_run.vuAtStart && back < 0.98f) {
						(void)0;
					}
					SetGameSpeed(back);
				}
			}
			if (g_run.ownFov) {
				if (auto cam = RE::PlayerCamera::GetSingleton(); cam && std::fabs(cam->worldFOV - g_run.lastFov) < 0.05f) {
					cam->worldFOV = g_run.savedFov;  // exactly the field of view you had
				}
				g_run.ownFov = false;
			}
			Hud::Restore();
			Bars::Show(false);  // they slide out (or go at once) on their own
			Controls::Set(false);
			if (g_run.enteredFree && !a_loading && InFreeCamera()) {
				if (auto cam = RE::PlayerCamera::GetSingleton()) {
					cam->ToggleFreeCameraMode(false);  // back to the camera you had
				}
			}
			if (g_run.switchedToThird && !a_loading) {
				auto cam = RE::PlayerCamera::GetSingleton();
				auto first = cam ? cam->cameraStates[RE::CameraStates::kFirstPerson].get() : nullptr;
				if (cam && first && cam->currentState && cam->currentState->id.get() == RE::CameraStates::k3rdPerson) {
					cam->SetState(first);  // and back to first person
				}
			}
			if (!a_loading && !g_run.keepControl) {  // (you kept moving: where you look now is yours)
				KeepRestore();  // third person orbit / zoom and your view angle, as they were
			}
			// Your weapon: fighting isn't paused during killcams, so it normally stays out. If something put it
			// away anyway (a camera switch can), draw it again, but only if it was out before and is away now.
			if (g_run.playerWeaponDrawn && !a_loading) {
				auto redraw = []() {
					auto player = RE::PlayerCharacter::GetSingleton();
					if (player && !player->IsDead(false) && !player->GetWeaponMagicDrawn()) {
						player->DrawWeaponMagicHands(true);
						(void)0;
					}
				};
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddTask(redraw);  // next frame, once the camera is back
				}
			}
			SlowHold::Reset();
			g_sceneVictim = 0;
			g_sceneHitMs = 0;
			Ragdoll::Release();
			g_run.victim.reset();
			g_run.witness.reset();
			g_run.projectile.reset();
			g_run.seekProjectile = false;
			g_cooldownUntil = NowMs() + static_cast<long long>(g_cfg.cooldown * 1000.0f);
			// how long each part took (real seconds), for setting the timing up
			const auto  endT = Clock::now();
			const auto  secs = [](Clock::time_point a, Clock::time_point b) { return std::max(0.0f, std::chrono::duration<float>(b - a).count()); };
			const bool  hadDeath = g_run.deathAt > g_run.start;
			const bool  hadGlide = g_run.glideAt > g_run.start;
			const auto  shotEnd = hadDeath ? g_run.deathAt : hadGlide ? g_run.glideAt : endT;
			const float shotS = secs(g_run.start, shotEnd);
			const float deathS = hadDeath ? secs(g_run.deathAt, hadGlide ? g_run.glideAt : endT) : 0.0f;
			const float glideS = hadGlide ? secs(g_run.glideAt, endT) : 0.0f;
			const float total = secs(g_run.start, endT);
			(void)0;
			if (g_cfg.showCamera && !a_loading) {
				static std::string msg;
				msg = std::format("Exit Wound: {} - {:.1f} s (shot {:.1f} + death {:.1f} + glide {:.1f})", g_run.camera, total, shotS, deathS, glideS);
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddTask([]() { RE::SendHUDMessage::ShowHUDMessage(msg.c_str(), nullptr, false, false); });  // once the HUD is back
				}
			}
		}

		// Plan the shot: bullet flight when it makes sense and the camera has a clear view, else circling,
		// starting from a side the camera can actually see the victim from.
		// A spot on a wall or ceiling near the victim for a fixed camera. Rays go out from the victim in a
		// ring of directions at three heights; each surface hit far enough away (and facing the right way)
		// is a candidate. Higher spots, a comfortable distance and seeing you too score best.
		std::optional<kc::V3> FindMount(const kc::ShotPlan& p, const char*& a_kind)
		{
			const bool  walls = g_cfg.mountSurfaces != 2;
			const bool  ceilings = g_cfg.mountSurfaces != 1;
			const float minDist = std::max(p.radius * 2.5f, 120.0f);
			const float maxDist = g_cfg.mountRange;
			const float turn = Deg(RandomPercent() * 0.45f);  // a different ring every time
			std::optional<kc::V3> best;
			float                 bestScore = -1e9f;
			int                   tried = 0, found = 0;
			for (const float elevDeg : { 20.0f, 45.0f, 70.0f }) {
				const float e = Deg(elevDeg);
				for (int i = 0; i < 8; ++i) {
					const float  az = turn + Deg(45.0f * static_cast<float>(i));
					const kc::V3 dir{ std::sin(az) * std::cos(e), std::cos(az) * std::cos(e), std::sin(e) };
					const float  startOff = p.radius * 1.1f;
					const auto   hit = Scene::Cast(p.aim + dir * startOff, p.aim + dir * maxDist);
					++tried;
					if (!hit.hit) {
						continue;
					}
					const float dist = startOff + hit.dist;
					const bool  isWall = std::fabs(hit.normal.z) < 0.5f;
					const bool  isCeiling = hit.normal.z < -0.6f;
					if (dist < minDist || !((isWall && walls) || (isCeiling && ceilings))) {
						continue;
					}
					// the surface's front, facing the victim (not the back of something thin)
					if (kc::Dot(hit.normal, dir) > -0.2f) {
						continue;
					}
					// just off the surface, back toward the victim
					const kc::V3 cam = hit.point - dir * 20.0f + hit.normal * 6.0f;
					if (!Scene::ClearView(cam, p.aim, p.radius) || !Scene::InWorld(cam)) {
						continue;
					}
					++found;
					float score = elevDeg / 70.0f - std::fabs(dist - 420.0f) / 700.0f;
					if (Scene::ClearView(cam, p.eye, 40.0f)) {
						score += 0.6f;  // you're in the shot too
					}
					if (score > bestScore) {
						bestScore = score;
						best = cam;
						a_kind = isCeiling ? "ceiling" : "wall";
					}
				}
			}
			
			return best;
		}

		// A nearby NPC (alive, not the victim, not you) who can see the victim, for the witness camera.
		// The camera spot beside their head must be clear too. A comfortable distance, seeing you as well,
		// and being one of the victim's friends (an enemy of yours) score best.
		struct WitnessPick
		{
			RE::NiPointer<RE::Actor> actor;
			kc::V3                   head;
			float                    side{ 1.0f };
		};

		std::optional<WitnessPick> FindWitness(const kc::ShotPlan& p, RE::TESObjectREFR* a_victim)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return std::nullopt;
			}
			std::optional<WitnessPick> best;
			float                      bestScore = -1e9f;
			int                        looked = 0;
			for (const auto& handle : lists->highActorHandles) {
				const auto actor = handle.get();
				if (!actor || actor.get() == a_victim || actor.get() == player || actor->IsDead(false) || !actor->Get3D()) {
					continue;
				}
				const kc::V3 head = Scene::Head(actor.get());
				const float  d = kc::Len(p.aim - head);
				if (!kc::Finite(head) || d < 200.0f || d > g_cfg.witnessRange) {
					continue;
				}
				++looked;
				const kc::V3 fwd = kc::Norm(p.aim - head);
				if (!Scene::ClearView(head + fwd * 20.0f, p.aim, p.radius)) {
					continue;  // they can't see it
				}
				// over whichever shoulder is clear (random first)
				const float first = RandomPercent() < 50.0f ? 1.0f : -1.0f;
				for (const float s : { first, -first }) {
					kc::ShotPlan w = p;
					kc::PlanWitness(w, head, s, g_cfg.witnessView == 1);
					const kc::V3 cam = kc::Evaluate(w, p.aim, 0.0f).pos;
					if (!Scene::ClearLine(head, cam, 5.0f) || !Scene::ClearView(cam, p.aim, p.radius)) {
						continue;
					}
					float score = -std::fabs(d - 700.0f) / 1000.0f + RandomPercent() / 1000.0f;
					if (Scene::ClearView(cam, p.eye, 40.0f)) {
						score += 0.4f;  // you're in the shot too
					}
					if (actor->GetHostileToActor(player)) {
						score += 0.2f;  // watching their friend go down
					}
					if (score > bestScore) {
						bestScore = score;
						best = WitnessPick{ actor, head, s };
					}
					break;
				}
			}
			
			return best;
		}

		void Plan(kc::ShotPlan& p, int a_kind, const kc::V3* a_shotDir, RE::TESObjectREFR* a_victim)
		{
			const float dist = kc::Len(p.aim - p.eye);
			p.duration = g_cfg.duration;
			if (VU::RealtimeActive() && g_cfg.realtimeKillcam == 1) {
				p.duration = g_cfg.quickDuration;  // quick killcams during realtime VATS: back to the fight sooner
			}
			p.distScale = g_cfg.cameraDistance / 100.0f;
			p.maxDist = g_cfg.maxCameraDistance;
			p.shoulderBack = g_cfg.shoulderDistance;
			p.orbitSpeed = Deg(g_cfg.circleSpeed);
			p.dutch = Deg(g_cfg.tilt);
			p.spin = Deg(g_cfg.bulletSpin);
			p.dir = a_shotDir ? kc::Norm(*a_shotDir, kc::Norm(p.aim - p.eye)) : kc::Norm(p.aim - p.eye);
			const float first = RandomPercent() < 50.0f ? 1.0f : -1.0f;
			// Random: a different style for each kill
			int shotStyle = g_cfg.style;
			if (shotStyle == 4) {
				// Random: from the styles turned on for it
				int pool[5];
				int n = 0;
				if (g_cfg.randBullet) pool[n++] = 0;
				if (g_cfg.randCircle) pool[n++] = 1;
				if (g_cfg.randOverview) pool[n++] = 2;
				if (g_cfg.randCloseUp) pool[n++] = 3;
				if (g_cfg.randShoulder) pool[n++] = 5;
				shotStyle = n > 0 ? pool[std::min(n - 1, static_cast<int>(RandomPercent() / 100.0f * n))] : 0;
			}

			// wall/ceiling camera and witness camera, when turned on and possible here (both possible: either
			// one, at random); else the normal style
			g_pickedWitness.reset();
			const char*                kind = "";
			// (not for a killcam started on the killing shot: that one leaves with the bullet; and only this
			// often, so the Style gets its turn too)
			if (g_planKillingShot && a_kind == 0) {
				shotStyle = 0;
			}
			const bool special = !g_planKillingShot && RandomPercent() < g_cfg.specialChance;
			std::optional<kc::V3>      mount = special && g_cfg.mounted ? FindMount(p, kind) : std::nullopt;
			std::optional<WitnessPick> witness = special && g_cfg.witness ? FindWitness(p, a_victim) : std::nullopt;
			if (mount && witness) {
				if (RandomPercent() < 50.0f) {
					mount.reset();
				} else {
					witness.reset();
				}
			}
			if (witness) {
				kc::PlanWitness(p, witness->head, witness->side, g_cfg.witnessView == 1);
				g_pickedWitness = witness->actor;
				return;
			}
			if (mount) {
				kc::PlanMounted(p, *mount);
				g_mountKind = kind;
				return;
			}

			if (shotStyle == 5) {
				// over your shoulder: you in the foreground, the victim beyond
				if (auto player = RE::PlayerCharacter::GetSingleton()) {
					const kc::V3 head = Scene::Head(player);
					for (const float side : { first, -first }) {
						kc::ShotPlan c = p;
						kc::PlanShoulder(c, head, side, g_cfg.shoulderDistance);
						const kc::V3 cam = kc::Evaluate(c, c.aim, 0.0f).pos;
						if (Scene::ClearLine(head, cam, 5.0f) && Scene::ClearView(cam, c.aim, c.radius)) {
							p = c;
							return;
						}
					}
				}
				// no room behind you: circle instead
			}

			if (shotStyle == 3) {
				// death close-up: in front of the victim (where they face) first, then around them
				const float facing = a_victim ? a_victim->data.angle.z : std::atan2(p.eye.x - p.aim.x, p.eye.y - p.aim.y);
				for (const float off : { 30.0f, 60.0f, 100.0f, 140.0f, 180.0f }) {
					for (const float side : { first, -first }) {
						kc::ShotPlan c = p;
						kc::PlanCloseUp(c, facing + side * Deg(off), -side, Deg(g_cfg.circleSpeed) * 0.35f);
						if (Scene::CameraSpot(c.aim + c.rel, c.aim, c.radius)) {
							p = c;
							return;
						}
					}
				}
				// no room: circle instead
			}

			if (shotStyle == 2) {
				// the full wide shot first, then smaller ones (indoors there may be no room); best is a spot
				// that sees both of you, else one that at least sees the victim
				std::optional<kc::ShotPlan> victimOnly;
				for (const float distMul : { 1.0f, 0.65f, 0.4f }) {
					for (const float heightMul : { 0.45f, 0.2f }) {
						for (const float side : { first, -first }) {
							kc::ShotPlan o = p;
							kc::PlanOverview(o, side, distMul, heightMul, Deg(g_cfg.overviewDrift));
							const kc::V3 camPos = kc::OverviewCentre(o, o.aim) + o.rel;
							if (!Scene::CameraSpot(camPos, o.aim, o.radius)) {
								continue;
							}
							if (Scene::ClearView(camPos, o.eye, 40.0f)) {
								p = o;
								return;
							}
							if (!victimOnly) {
								victimOnly = o;
							}
						}
					}
				}
				if (victimOnly) {
					p = *victimOnly;
					return;
				}
				// no room for an overview at all: circle the victim instead
			}

			const bool wantBullet = shotStyle == 0 && a_kind == 0 && dist > 350.0f;
			if (wantBullet) {
				for (const float side : { first, -first }) {
					kc::ShotPlan b = p;
					kc::PlanBullet(b, side);
					if (Scene::CameraSpot(b.aim + b.rel, b.aim, b.radius)) {
						p = b;
						return;
					}
				}
				// no clear spot beside the victim to pull up at: fly the bullet anyway (the flight is the shot's
				// own path, it got through), pulling up closer
				kc::ShotPlan b = p;
				kc::PlanBullet(b, first);
				b.rel = b.rel * 0.6f;
				if (Scene::CameraSpot(b.aim + b.rel, b.aim, b.radius)) {
					p = b;
					return;
				}
				
			}
			// circling: start beside the line from you to the victim, trying wider angles until one is clear
			const kc::V3 toShooter = p.eye - p.aim;
			const float  base = std::atan2(toShooter.x, toShooter.y);
			for (const float off : { 60.0f, 100.0f, 140.0f, 180.0f, 30.0f }) {
				for (const float side : { first, -first }) {
					kc::ShotPlan o = p;
					kc::PlanOrbit(o, base + side * Deg(off), -side);
					if (Scene::CameraSpot(o.aim + o.rel, o.aim, o.radius)) {
						p = o;
						return;
					}
				}
			}
			// nothing clear at the normal distance (a small room, a corridor): closer in
			for (const float closer : { 0.6f, 0.4f }) {
				for (const float off : { 60.0f, 120.0f, 180.0f, 0.0f }) {
					for (const float side : { first, -first }) {
						kc::ShotPlan o = p;
						kc::PlanOrbit(o, base + side * Deg(off), -side);
						o.rel = o.rel * closer;
						if (Scene::CameraSpot(o.aim + o.rel, o.aim, o.radius)) {
							p = o;
							return;
						}
					}
				}
			}
			// still nothing: from your side, close to the victim, on the line your shot came along (that line is clear)
			kc::PlanOrbit(p, base, first);
			p.rel = kc::Norm(p.eye - p.aim) * std::max(60.0f, p.radius * 1.6f) + kc::V3{ 0, 0, 20.0f };
			p.orbitSpeed = 0.0f;
			
		}

		// The camera's name, the same in the log, on screen (Show which camera) and in the settings menu
		const char* CameraName(const kc::ShotPlan& p)
		{
			switch (p.style) {
			case kc::Style::kBullet:
				return "Bullet flight";
			case kc::Style::kOverview:
				return "Overview";
			case kc::Style::kMounted:
				return std::string_view(g_mountKind) == "ceiling" ? "Ceiling camera" : "Wall camera";
			case kc::Style::kCloseUp:
				return "Death close-up";
			case kc::Style::kShoulder:
				return "Over your shoulder";
			case kc::Style::kFollow:
				return "Follow the projectile";
			case kc::Style::kWitness:
				return p.witnessEyes ? "Witness camera (their eyes)" : "Witness camera (their shoulder)";
			default:
				return "Circling";
			}
		}

		// a_kind: 0 gun, 1 melee, 2 explosive
		bool Start(RE::TESObjectREFR* a_victim, int a_kind, int a_limb, const kc::V3* a_shotDir, const char* a_reason, std::uint32_t gun = 0, long long hit = 0)
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!cam || !player || !a_victim || g_active.load() || !g_freeState || !cam->currentState) {
				return false;
			}
			Calibrate(false);
			KeepCapture();  // the camera you have now, before anything below changes it
			const bool playerWeaponDrawn = player->GetWeaponMagicDrawn();

			kc::ShotPlan p;
			p.eye = cam->cameraRoot ? ToV3(cam->cameraRoot->world.translate) : ToV3(player->data.location) + kc::V3{ 0, 0, 120 };
			if (!Scene::Focus(a_victim, a_limb, p.aim, p.radius) || !kc::Finite(p.eye)) {
				return false;
			}
			kc::V3 bodyCentre;
			float  bodySize = p.radius;
			Scene::Body(a_victim, bodyCentre, bodySize);
			// never closer to the body than this: whatever pushes the camera in (the circling's push-in, a wall,
			// the close-up) it can't end up inside the body. Bigger bodies, further out.
			p.minDist = std::clamp(0.6f * bodySize + 25.0f, 45.0f, 170.0f);
			Plan(p, a_kind, a_shotDir, a_victim);

			// in first person the game may not draw your body for a free camera: show your character by going
			// to third person first (and back to first person afterwards)
			// your controls: paused (free camera) or kept (your own third person camera, driven by the killcam)
			// (True Third Person replaces the third person camera, so it can't be driven: free camera then)
			const bool keep = !TTP::Present() && (g_cfg.killcamControls == 1 || (g_cfg.killcamControls == 2 && VU::RealtimeActive()));
			bool       switchedToThird = false;
			const auto startId = cam->currentState->id.get();
			if ((g_cfg.showPlayer || keep) && (startId == RE::CameraStates::kFirstPerson || startId == RE::CameraStates::kIronSights)) {
				if (auto third = cam->cameraStates[RE::CameraStates::k3rdPerson].get()) {
					cam->SetState(third);
					switchedToThird = cam->currentState && cam->currentState->id.get() == RE::CameraStates::k3rdPerson;
					if (!switchedToThird) {
						REX::WARN("killcam: couldn't switch to third person to show your character (state {})",
							cam->currentState ? static_cast<int>(cam->currentState->id.get()) : -1);
					}
				}
			}

			if (keep) {
				// keep moving: drive your third person camera (first person would leave your arms on the camera)
				const auto now = cam->currentState ? cam->currentState.get() : nullptr;
				if (now && now->id.get() == RE::CameraStates::k3rdPerson && IsHooked(now)) {
					g_driven = now;
				} else {
					REX::WARN("killcam: keep moving needs the third person camera (state {}), skipped",
						now ? static_cast<int>(now->id.get()) : -1);
					if (switchedToThird) {
						if (auto first = cam->cameraStates[RE::CameraStates::kFirstPerson].get()) {
							cam->SetState(first);
						}
					}
					KeepRestore();
					return false;
				}
			} else if (switchedToThird) {
				// just switched from first person: your third person body is drawn only from a frame or two later,
				// and a free camera started now would still show your first person arms. Started from Update.
				g_driven = g_freeState;
			} else {
				// the free camera, with the game's own toggle
				cam->ToggleFreeCameraMode(false);
				g_driven = g_freeState;
			}
			if (!keep && !switchedToThird && !InFreeCamera()) {
				REX::WARN("killcam: the free camera didn't start (state {}), skipped",
					cam->currentState ? static_cast<int>(cam->currentState->id.get()) : -1);
				if (switchedToThird) {
					if (auto first = cam->cameraStates[RE::CameraStates::kFirstPerson].get()) {
						cam->SetState(first);
					}
				}
				KeepRestore();
				return false;
			}

			g_run = Run{};
			g_run.plan = p;
			g_run.victim = RE::NiPointer<RE::TESObjectREFR>(a_victim);
			Ragdoll::Watch(a_victim);
			g_run.start = Clock::now();
			g_run.lastUpdate = g_run.start;
			g_run.aimSmooth = p.aim;
			g_run.kind = a_kind;
			g_run.baseFloor = a_victim->data.location.z;  // their feet: the floor they stood on
			g_run.enteredFree = !keep && !switchedToThird;
			g_run.enterFreeIn = !keep && switchedToThird ? 3 : 0;
			g_run.quick = VU::RealtimeActive() && g_cfg.realtimeKillcam == 1;
			g_run.phaseAt = Clock::now();
			{
				std::scoped_lock lock(g_poseLock);
				g_returning = false;
			}
			g_run.keepControl = keep;
			g_run.switchedToThird = switchedToThird;
			g_run.witness = p.style == kc::Style::kWitness ? g_pickedWitness : RE::NiPointer<RE::Actor>{};
			g_run.anchorSmooth = p.anchor;
			g_pickedWitness.reset();
			g_run.reason = a_reason;
			g_run.savedTime = GameSpeed();
			g_run.vuAtStart = VU::RealtimeActive();
			g_run.vuSpeed = g_run.vuAtStart ? VU::RealtimeSpeed() : 0.30f;
			g_run.playerWeaponDrawn = playerWeaponDrawn;
			g_run.limb = a_limb;
			g_run.bodySize = bodySize;
			g_run.savedFov = cam->worldFOV;
			g_run.lastFov = cam->worldFOV;
			g_run.ownFov = g_cfg.fovStyle != 0 && std::isfinite(cam->worldFOV) && cam->worldFOV > 20.0f && cam->worldFOV < 150.0f;
			if (g_run.vuAtStart) {
				ArmWatch();  // watched until realtime VATS is off and the speed is back to normal
			} else {
				DisarmWatch();
			}
			if (!std::isfinite(g_run.savedTime) || g_run.savedTime <= 0.0f || g_run.savedTime > 4.0f) {
				g_run.savedTime = 1.0f;
			}
			std::optional<kc::Pose> intro;
			if (!g_planKillingShot && !g_run.quick && a_kind == 0 && playerWeaponDrawn &&
			    (switchedToThird || startId == RE::CameraStates::k3rdPerson)) {
				intro = g_run.replay.start(player, gun, hit);
			}
			{
				std::scoped_lock lock(g_poseLock);
				g_insert = intro;
				g_posePlan = p;
				g_poseAim = p.aim;
				g_poseStart = g_run.start;
				g_poseScale = 1.0f;
				g_poseFloorOn = false;
				g_poseShot = 0.0f;
				g_poseRate = 1.0f;
				g_poseShotAt = g_run.start;
			}
			g_sceneVictim = a_victim->GetFormID();
			g_sceneHitMs = NowMs();
			g_active = true;

			g_run.ownTime = true;
			SetGameSpeed(g_run.savedTime);
			Hud::Hide();
			if (g_cfg.widescreen) {
				Bars::Show(true);
			}
			Controls::Set(true, keep);

			g_run.camera = CameraName(p);
			(void)0;
			return true;
		}

		// ---- Third person during VATS (optional): switch when realtime VATS (VATS Unchained) or Fallout's VATS
		// starts, back to first person when it's over, but only if Exit Wound did the switch and you're still
		// in that third person view. Never during a killcam (the killcam keeps its own camera).
		struct VatsPov
		{
			bool wasOn{ false };
			bool switched{ false };
		} g_vatsPov;

		void TickVatsPov()
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->currentState || g_active.load()) {
				return;
			}
			const int  mode = g_cfg.vatsThirdPerson;
			auto       ui = RE::UI::GetSingleton();
			auto       vats = RE::VATS::GetSingleton();
			const bool realtime = VU::RealtimeActive();
			const bool vanilla = (ui && ui->GetMenuOpen("VATSMenu")) || (vats && vats->mode.any(RE::VATS::VATS_MODE_ENUM::kPlayback) && !realtime);
			const bool on = ((mode & 1) && realtime) || ((mode & 2) && vanilla);
			const auto id = cam->currentState->id.get();
			if (on && !g_vatsPov.wasOn) {
				if (id == RE::CameraStates::kFirstPerson || id == RE::CameraStates::kIronSights) {
					if (auto third = cam->cameraStates[RE::CameraStates::k3rdPerson].get()) {
						cam->SetState(third);
						g_vatsPov.switched = cam->currentState && cam->currentState->id.get() == RE::CameraStates::k3rdPerson;
						(void)0;
					}
				}
			} else if (!on && g_vatsPov.wasOn && g_vatsPov.switched) {
				if (id == RE::CameraStates::k3rdPerson) {
					if (auto firstState = cam->cameraStates[RE::CameraStates::kFirstPerson].get()) {
						cam->SetState(firstState);
						(void)0;
					}
				}
				g_vatsPov.switched = false;
			}
			g_vatsPov.wasOn = on;
		}

		// ---- follow the projectile (start on the killing shot + Follow the projectile): find the projectile you
		// fired, ride behind it, and when it hits (or is gone) carry on circling the victim from there.
		void SyncPose()
		{
			std::scoped_lock lock(g_poseLock);
			g_posePlan = g_run.plan;
		}

		void TickFollow(float a_t)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (g_run.seekProjectile) {
				if (auto proj = Scene::FreshProjectile(player)) {
					g_run.seekProjectile = false;
					g_run.projectile = proj;
					const auto pr = static_cast<RE::Projectile*>(proj.get());
					kc::PlanFollow(g_run.plan, ToV3(proj->data.location), ToV3(pr->velocity), g_cfg.chaseDistance, g_run.plan.orbitSign);
					SyncPose();
					(void)0;
				} else if (NowMs() > g_run.seekUntilMs) {
					g_run.seekProjectile = false;  // none (the weapon hits instantly): the bullet flight it already is
					
				}
				return;
			}
			const auto pr = static_cast<RE::Projectile*>(g_run.projectile.get());
			const kc::V3 pos = ToV3(pr->data.location);
			const bool   gone = pr->IsDeleted() || !pr->GetParentCell() || !pr->impacts.empty() || !kc::Finite(pos) ||
			                  a_t > 10.0f;
			if (!gone) {
				const kc::V3 vel = ToV3(pr->velocity);
				g_run.plan.anchor = pos;
				if (kc::Finite(vel) && kc::Len(vel) > 1.0f) {
					g_run.plan.dir = kc::Norm(vel);
				}
				std::scoped_lock lock(g_poseLock);
				g_posePlan.anchor = g_run.plan.anchor;
				g_posePlan.dir = g_run.plan.dir;
				return;
			}
			// it hit: circle the victim from where the camera is, for the rest of a normal killcam
			const kc::Pose now = kc::Evaluate(g_run.plan, g_run.aimSmooth, a_t);
			kc::FollowToOrbit(g_run.plan, now.pos, g_run.aimSmooth, a_t);
			g_run.plan.duration = a_t + 0.6f * g_cfg.duration;
			g_run.projectile.reset();
			SyncPose();
			
		}

		// every frame (F4SE permanent task, main thread)
		// where the glide back ends: the view you had (moved with you if you've moved), or with your own
		// third person camera driven, whatever it shows now
		bool ReturnTarget(kc::V3& a_pos, kc::Quat& a_rot)
		{
			if (!g_keep.valid || !g_keep.hasPos) {
				return false;
			}
			kc::V3 moved{};
			if (auto player = RE::PlayerCharacter::GetSingleton()) {
				moved = ToV3(player->data.location) - g_keep.playerPos;
			}
			if (kc::Len(moved) > 600.0f) {
				return false;  // moved far (a fall, a teleport): just cut
			}
			a_pos = ToV3(g_keep.pos) + moved;
			a_rot = kc::Quat{ g_keep.rot.w, g_keep.rot.x, g_keep.rot.y, g_keep.rot.z };
			return kc::Finite(a_pos) && std::isfinite(a_rot.w);
		}

		bool BeginReturn()
		{
			if (g_cfg.returnStyle == 0) {
				return false;
			}
			kc::V3   pos;
			kc::Quat rot;
			const bool toOrig = g_run.keepControl;
			if (!toOrig && !ReturnTarget(pos, rot)) {
				return false;
			}
			std::scoped_lock lock(g_poseLock);
			g_returning = true;
			g_returnToOrig = toOrig;
			g_returnStart = Clock::now();
			g_returnPos = pos;
			g_returnRot = rot;
			return true;
		}

		void RefreshReturn()
		{
			kc::V3   pos;
			kc::Quat rot;
			if (!g_run.keepControl && ReturnTarget(pos, rot)) {
				std::scoped_lock lock(g_poseLock);
				g_returnPos = pos;
			}
		}

		// A real bullet of yours on its way (killcam started on the killing shot): being followed, being looked
		// for, or a flying bullet (Weapons of Fate...) that hasn't hit yet
		bool BulletInFlight()
		{
			if (g_run.projectile || g_run.seekProjectile) {
				return true;
			}
			return g_run.awaitDeath && g_run.arrivalGame > 0.0f && g_awaitHitMs.load() == 0 && g_run.gameT < g_run.arrivalGame + 0.05f;
		}

		// The floor the camera must stay above, found from the camera's own spot: a ray down from above it.
		// Over the body itself the ray would hit the victim (and move as they settle), so there the floor they
		// stood on is used instead. Smoothed: rises fast, falls slowly (kc::FloorFollow).
		void TickFloor(float dt)
		{
			const kc::ShotPlan& plan = g_run.plan;
			if (!g_cfg.avoidWalls || plan.style == kc::Style::kMounted) {
				std::scoped_lock lock(g_poseLock);
				g_poseFloorOn = false;
				g_run.haveFloor = false;
				return;
			}
			const kc::Pose pose = CurrentPose();
			const kc::V3   cam = pose.pos;
			const kc::V3   aim = g_run.aimSmooth;
			if (!kc::Finite(cam)) {
				return;
			}
			const float bodyR = std::max(g_run.bodySize, 50.0f);
			const bool  overBody = kc::Len2D(cam - aim) <= bodyR * 1.2f;
			float       found = std::numeric_limits<float>::quiet_NaN();
			if (!overBody) {
				const kc::V3 start{ cam.x, cam.y, std::max(cam.z, aim.z) + 40.0f };
				const auto   hit = Scene::Cast(start, start - kc::V3{ 0.0f, 0.0f, 1500.0f });
				if (hit.hit && hit.normal.z > 0.6f && std::isfinite(hit.point.z)) {
					found = std::min(hit.point.z, aim.z + 30.0f);
				}
			} else {
				found = g_run.baseFloor;
			}
			if (!std::isfinite(found)) {
				return;  // nothing found this frame: keep the last floor
			}
			g_run.floorNow = g_run.haveFloor ? kc::FloorFollow(g_run.floorNow, found, dt) : found;
			g_run.haveFloor = true;
			std::scoped_lock lock(g_poseLock);
			g_poseFloor = g_run.floorNow;
			g_poseFloorOn = true;
		}

		void Update()
		{
			// the bars animate in and out on their own clock, also after a killcam has ended
			{
				static Clock::time_point last = Clock::now();
				const auto               now = Clock::now();
				const float              frame = std::clamp(std::chrono::duration<float>(now - last).count(), 0.0f, 0.1f);
				last = now;
				Bars::Tick(frame);
				Ragdoll::Tick(frame, GameSpeed());
			}
			if (g_cfg.vatsThirdPerson != 0 || g_vatsPov.switched) {
				TickVatsPov();
			}
			{
				auto cam = RE::PlayerCamera::GetSingleton();
				auto me = RE::PlayerCharacter::GetSingleton();
				g_vs.wanted = g_cfg.vatsSmooth > 0 && !g_active.load() && me && cam && cam->currentState &&
				              cam->currentState.get() == g_hookedState[1] && VU::RealtimeActive();
				if (me && (g_vs.wanted || g_vs.engaged)) {
					g_vs.pivot = Scene::Head(me);
				}
			}
			if (!g_active.load()) {
				TickWatch();
				FireReplay::record();
				// while nothing plays: keep the rotation layout checked, every few seconds, for free
				if (const long long now = NowMs(); now - g_lastCalibrateMs > (g_convKnown ? 20000 : 1500)) {
					g_lastCalibrateMs = now;
					Calibrate(false);
				}
				return;
			}
			const float real = Elapsed(g_run.start);
			const auto  nowT = Clock::now();
			const float dt = std::clamp(std::chrono::duration<float>(nowT - g_run.lastUpdate).count(), 0.0f, 0.1f);
			g_run.lastUpdate = nowT;
			if (g_run.enterFreeIn > 0) {
				// waiting for your third person body to be drawn before the free camera starts (see Start)
				if (MenuOpen()) {
					return End("a menu opened");
				}
				if (--g_run.enterFreeIn > 0) {
					return;
				}
				auto cam = RE::PlayerCamera::GetSingleton();
				if (!cam || !cam->currentState || cam->currentState->id.get() != RE::CameraStates::k3rdPerson) {
					return End("the camera was changed by something else");
				}
				cam->ToggleFreeCameraMode(false);
				if (!InFreeCamera()) {
					REX::WARN("killcam: the free camera didn't start (state {}), skipped",
						cam->currentState ? static_cast<int>(cam->currentState->id.get()) : -1);
					return End("the free camera didn't start");
				}
				g_run.enteredFree = true;
				g_run.start = nowT;  // the shot starts now
				g_run.shotTime = 0.0f;
				std::scoped_lock lock(g_poseLock);
				g_poseStart = nowT;
				g_poseShot = 0.0f;
				g_poseShotAt = nowT;
			}
			// hold to slow: the shot's clock (camera move and slow-motion curve) runs slower while held, so the
			// killcam lasts longer; eased so it never jerks
			const float wantRate = SlowHold::Held() ? g_cfg.holdSlowPercent / 100.0f : 1.0f;
			g_run.rate += (wantRate - g_run.rate) * (1.0f - std::exp(-8.0f * dt));
			// Playback gets its own short shot-clock interval, so the cut cannot skip bullet travel.
			const bool inserting = g_run.replay.active;
			if (!inserting) g_run.shotTime += dt * g_run.rate;
			g_run.gameT += dt * std::clamp(GameSpeed(), 0.0f, 4.0f);
			const float t = g_run.shotTime;
			auto        ui = RE::UI::GetSingleton();
			auto        player = RE::PlayerCharacter::GetSingleton();
			if (ui && MenuOpen()) {
				return End("a menu opened");
			}
			if (!player || player->IsDead(false)) {
				return End("you died");
			}
			if (!InDrivenCamera()) {
				g_run.enteredFree = false;  // something else took the camera: leave it with them
				return End("the camera was changed by something else");
			}
			if (inserting) {
				const auto frame = g_run.replay.tick(player, dt * g_run.rate);
				if (!frame) {
					g_run.replay.stop();
					g_run.haveFloor = false;
				}
				std::scoped_lock lock(g_poseLock);
				g_insert = frame;
				if (!frame) {
					g_poseFloorOn = false;
					g_poseStart = nowT;
				}
			}
			// after the shot: the death playing out (optional), then the glide back to your view (optional)
			if (g_run.phase == 0 && t >= g_run.plan.duration && !BulletInFlight()) {
				const bool watch = g_cfg.fullDeath && !g_run.quick && g_run.victim && (g_run.victim->IsDead(false) || g_run.awaitDeath || g_run.keepControl);
				g_run.phase = watch ? 1 : 2;
				g_run.phaseAt = nowT;
				(watch ? g_run.deathAt : g_run.glideAt) = nowT;
				
				if (g_run.phase == 2 && !BeginReturn()) {
					return End("done");
				}
			}
			if (g_run.phase == 1) {
				const bool recentHit = NowMs() - g_sceneHitMs.load() < 1500;
				const bool still = g_run.deathGame >= g_cfg.deathMin && g_run.stillGame >= 0.4f && !recentHit;
				if (!g_run.victim || (g_run.deathGame >= g_cfg.deathMax && !recentHit) || still || Elapsed(g_run.phaseAt) > 12.0f) {
					
					g_run.phase = 2;
					g_run.phaseAt = nowT;
					g_run.glideAt = nowT;
					if (!BeginReturn()) {
						return End("done");
					}
				}
			}
			if (g_run.phase == 2) {
				if (Elapsed(g_run.phaseAt) >= g_cfg.returnTime) {
					return End("done");
				}
				RefreshReturn();
			}
			const float extra = (g_cfg.fullDeath ? 12.0f : 0.0f) + g_cfg.returnTime;  // the two after-shot phases
			if (real > 12.0f + extra) {
				return End("longest possible killcam");
			}
			if (g_run.phase == 0 && real > std::min((g_run.plan.duration + g_run.replay.elapsed) * g_cfg.holdMaxStretch, 15.0f)) {
				return End("longest killcam reached (hold to slow)");
			}
			// started on the shot: wait for the victim to die; if they don't soon after the bullet should have
			// arrived, the prediction was wrong and the killcam ends at once
			const bool following = g_run.seekProjectile || g_run.projectile;
			if (g_run.awaitDeath) {
				// dead: the death event comes only once the dying is done, which in slow motion is many real
				// seconds later; out of health is enough
				auto*       actor = g_run.victim ? g_run.victim->As<RE::Actor>() : nullptr;
				auto        avs = RE::ActorValue::GetSingleton();
				const float health = actor && avs && avs->health ? actor->GetActorValue(*avs->health) : 1.0f;
				const long long hitMs = g_awaitHitMs.load();
				if (!g_run.victim || g_run.victim->IsDead(false) || health <= 0.0f) {
					g_run.awaitDeath = false;
					g_awaitVictim = 0;
				} else if (hitMs > 0 && NowMs() - hitMs > 250) {
					return End("the shot didn't kill (hit, still alive)");
				} else if (!following && hitMs == 0 && ((t > g_run.plan.travel + 1.5f && g_run.gameT > g_run.arrivalGame + 0.05f) || real > 12.0f)) {
					return End("the shot didn't kill (missed)");
				}
			}
			if (following) {
				TickFollow(t);
			}
			// overlays that open during the killcam (realtime VATS's target labels when it's switched on by its
			// hotkey, floating subtitles...) are hidden too
			Hud::Hide();

			// follow the victim's body as it falls, smoothed so ragdoll jitter doesn't shake the camera
			kc::V3 centre = g_run.aimSmooth;
			float  radius = g_run.plan.radius;
			if (Scene::Focus(g_run.victim.get(), g_run.limb, centre, radius, g_run.bodySize) &&
				kc::Len(centre - g_run.aimSmooth) < std::max(250.0f, 3.0f * g_run.bodySize)) {  // (a jump: not the body)
				g_run.aimSmooth = kc::Lerp(g_run.aimSmooth, centre, 1.0f - std::exp(-12.0f * dt));
				if (g_run.victim && g_run.victim->IsDead(false)) {
					const float gameDt = dt * std::clamp(GameSpeed(), 0.0f, 4.0f);
					if (g_run.deathGame > 0.0f && gameDt > 1e-5f) {
						const float speed = kc::Len(centre - g_run.lastCentre) / gameDt;  // units per game second
						g_run.stillGame = speed < 12.0f ? g_run.stillGame + gameDt : 0.0f;
					}
					g_run.deathGame += std::max(gameDt, 1e-5f);
					g_run.lastCentre = centre;
				}
			}
			if (g_run.plan.style == kc::Style::kShoulder) {
				if (auto me = RE::PlayerCharacter::GetSingleton()) {
					g_run.anchorSmooth = kc::Lerp(g_run.anchorSmooth, Scene::Head(me), 1.0f - std::exp(-10.0f * dt));
				}
				g_run.plan.anchor = g_run.anchorSmooth;
			}
			if (g_run.witness && g_run.plan.style == kc::Style::kWitness) {
				// follow the witness's head as they move (they may flinch, turn, run): smoothed
				if (g_run.witness->Get3D()) {
					g_run.anchorSmooth = kc::Lerp(g_run.anchorSmooth, Scene::Head(g_run.witness.get()), 1.0f - std::exp(-10.0f * dt));
				}
				g_run.plan.anchor = g_run.anchorSmooth;
			}
			{
				std::scoped_lock lock(g_poseLock);
				g_poseAim = g_run.aimSmooth;
				g_posePlan.anchor = g_run.anchorSmooth;
				g_poseShot = g_run.shotTime;
				g_poseRate = g_run.rate;
				g_poseShotAt = nowT;
			}

			// the floor under the camera: it never goes below it. Worked out before the wall check, which then
			// looks along the camera's real (lifted) path, and so can't be fooled by the floor.
			if (!g_run.replay.active) TickFloor(dt);

			// walls and ceilings during moving shots: slide in front of them instead of going through
			// (not during the bullet flight: the bullet got through; not for a mounted camera: it's on the wall)
			const kc::ShotPlan& plan = g_run.plan;
			
			if (!g_run.replay.active && g_cfg.avoidWalls && plan.style != kc::Style::kMounted && plan.style != kc::Style::kWitness && plan.style != kc::Style::kShoulder && plan.style != kc::Style::kFollow && !kc::InFlight(plan, t)) {
				kc::Pose       raw = kc::Evaluate(plan, g_run.aimSmooth, t);
				const kc::V3   target = kc::LookTarget(plan, g_run.aimSmooth);
				if (g_run.haveFloor) {
					raw = kc::KeepAboveFloor(plan, raw, target, g_run.floorNow + kc::kFloorClearance, false);
				}
				const float len = kc::Len(raw.pos - target);
				if (len > 1.0f) {
					const kc::V3 out = (raw.pos - target) * (1.0f / len);
					const float  startOff = plan.style == kc::Style::kOverview ? 0.0f : std::min(plan.radius * 1.1f, 0.6f * len);
					const auto   hit = Scene::Cast(target + out * startOff, raw.pos);
					// A floor in the way isn't a wall: that is the floor clamp's job. (Counting it made the camera
					// jump in and out as the body settled on the floor, which flickered, and pulled it into the body.)
					const bool   floorHit = hit.hit && hit.normal.z > 0.6f;
					const float  free = hit.hit && !floorHit ? startOff + hit.dist : len;
					// however close a wall is, the camera stays outside the body (a wall that close is a lesser evil
					// than the lens inside the victim)
					const float  minFrac = std::clamp(plan.minDist / len, 0.15f, 1.0f);
					std::scoped_lock lock(g_poseLock);
					g_poseScale = kc::FollowScale(g_poseScale, kc::WallScale(free, len, 15.0f, minFrac), dt);
					
				}
			}
			

			// game speed: ours unless someone else changed it
			if (g_run.ownTime) {
				if (!SpeedIsOurs(g_run.lastSetTime)) {
					g_run.ownTime = false;
					(void)0;
				} else {
					// the slow-motion curve on the shot's clock, slowed further by the same amount while held
					// (worked out fresh every frame: nothing to undo, and End puts the speed back as always)
					const float slow = g_cfg.slowMotion / 100.0f * g_run.rate;
					const bool  watch = g_cfg.fullDeath && !g_run.quick;
					const float deathSpeed = std::min(g_cfg.deathSpeed / 100.0f, g_run.savedTime) * g_run.rate;
					float       speed = slow;
					if (g_run.phase == 0) {
						// the shot; easing at its end toward the playing-out speed (or straight back to normal)
						speed = kc::TimeScale(t, g_run.plan.duration, slow, watch ? std::max(slow, deathSpeed) : g_run.savedTime);
					} else if (g_run.phase == 1) {
						speed = std::max(slow, deathSpeed);
					} else {
						// gliding back: speed eases up to what it was, with the camera
						const float from = watch ? std::max(slow, deathSpeed) : g_run.savedTime;
						const float k = kc::Smooth(std::clamp(Elapsed(g_run.phaseAt) / g_cfg.returnTime, 0.0f, 1.0f));
						speed = from + (g_run.savedTime - from) * k;
					}
					// a real bullet in the air: slower still, so you can watch it fly (eased in and out)
					const float wantFlight = BulletInFlight() ? 1.0f : 0.0f;
					g_run.flight += (wantFlight - g_run.flight) * (1.0f - std::exp(-(wantFlight > g_run.flight ? 20.0f : 6.0f) * dt));
					if (g_run.flight > 0.001f) {
						const float flying = std::min(speed, g_cfg.flightSpeed / 100.0f * g_run.rate);
						speed = speed + (flying - speed) * g_run.flight;
					}
					const float current = GameSpeed();
					const float blended = current + (speed - current) * (1.0f - std::exp(-12.0f * dt));
					SetGameSpeed(std::max(0.002f, blended));
				}
			}

			// field of view: the style's move, smoothed (styles can change mid-shot), gone by the end of the glide
			if (g_run.ownFov && !g_run.enterFreeIn) {
				if (auto cam = RE::PlayerCamera::GetSingleton()) {
					if (std::fabs(cam->worldFOV - g_run.lastFov) > 0.05f) {
						g_run.ownFov = false;  // someone else changed it (a zoom, another mod): theirs now
						(void)0;
					} else {
						static constexpr float kStrength[4]{ 0.0f, 0.6f, 1.0f, 1.5f };
						float want = kc::FovOffset(g_run.plan, t, kStrength[g_cfg.fovStyle]);
						if (g_run.phase == 2) {
							want *= 1.0f - kc::Smooth(std::clamp(Elapsed(g_run.phaseAt) / g_cfg.returnTime, 0.0f, 1.0f));
						}
						g_run.fovNow += (want - g_run.fovNow) * (1.0f - std::exp(-18.0f * dt));
						const float fov = std::clamp(g_run.savedFov + g_run.fovNow, 30.0f, 140.0f);
						cam->worldFOV = fov;
						g_run.lastFov = fov;
					}
				}
			}
		}
	}
}
