#pragma once
// EXIT WOUND - The killcam itself: taking over the camera, slowing time, and always giving everything back.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// Drive either third person or free camera. Both use the same fixed view
// and cut back to the normal camera once the speed has recovered.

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
		// Set to 0 if the game headers don't have RE::ThirdPersonState (the rest still works).
#ifndef EXITWOUND_KEEP_THIRD_STATE
#	define EXITWOUND_KEEP_THIRD_STATE 1
#endif
		struct CamKeep
		{
			bool            valid{ false };
			kc::KeptFields  third;      // third person orbit / zoom members
			RE::NiPoint3    angle{};    // the player's angle (first person view direction)
			bool            hasAngle{ false };
		};
		CamKeep g_keep;

#if EXITWOUND_KEEP_THIRD_STATE
		// Members that may exist on the third person state. Names that the headers don't have are skipped
		// at compile time.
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

		// before the killcam changes anything (camera state, third person switch, free camera)
		void KeepCapture()
		{
			g_keep = CamKeep{};
			auto cam = RE::PlayerCamera::GetSingleton();
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!cam || !cam->currentState) {
				return;
			}
#if EXITWOUND_KEEP_THIRD_STATE
			if (auto third = static_cast<RE::ThirdPersonState*>(cam->cameraStates[RE::CameraStates::k3rdPerson].get())) {
				KeepThirdPerson(*third, g_keep.third);
			}
#endif
			if (player) {
				KeepAngle(*player, g_keep);
			}
			g_keep.valid = true;
			
		}

		

		// after the camera state is back (End, or Start giving up). a_loading: the game resets it itself.
		void KeepRestore()
		{
			if (!g_keep.valid) {
				return;
			}
			static_cast<void>(kc::Put(g_keep.third));
			if (auto player = RE::PlayerCharacter::GetSingleton()) {
				static_cast<void>(PutAngle(*player, g_keep));
			}
		}

		// ---- what's playing (main thread; the camera hooks read the pose under g_poseLock)
		struct Run
		{
			kc::ShotPlan                plan;
			RE::NiPointer<RE::TESObjectREFR> victim;
			Clock::time_point           start;
			Clock::time_point           lastUpdate;
			float                       shotTime{ 0.0f };  // the shot's own clock: slower while the slow button is held
			float                       rate{ 1.0f };      // how fast it runs now (eases toward the held / not held rate)
			kc::V3                      aimSmooth;
			kc::FocusTracker            focus;
			float                       savedTime{ 1.0f };  // game speed before the killcam
			kc::vats::Timer             timer{};
			bool                        ownTime{};
			bool                        changedTime{};
			bool                        vuOwned{};
			std::uint32_t               victimHandle{};
			bool                        playerWeaponDrawn{ false };  // your weapon was out when the killcam started
			float                       watched{ 0.0f };             // death watch time on the shot clock (holding stretches it)
			kc::SettleTracker           settle;                      // is the death animation over?
			int                         limb{ -1 };         // body part for Wound camera
			float                       bodySize{ 0.0f };   // the victim's size at the start (gore doesn't grow it)
			bool                        enteredFree{ false };
			int                         phase{ 0 };            // 0 the shot, 1 the death playing out, 2 recovering game speed
			Clock::time_point           phaseAt;               // when the phase started (real time)
			bool                        quick{ false };        // a quick realtime VATS killcam: no playing out
			int                         enterFreeIn{ 0 };      // frames left before the free camera starts (see Start)
			bool                        keepControl{ false };  // your controls keep working (third person camera driven)
			bool                        switchedToThird{ false };  // we went from first to third person to show you
			float                       baseFloor{ 0.0f };   // the floor the victim stood on (their feet)
			float                       floorNow{ 0.0f };    // the floor height the camera keeps above, smoothed
			bool                        haveFloor{ false };
		};

		Run               g_run;
		std::atomic_bool  g_active{ false };
		std::atomic<long long> g_cooldownUntil{ 0 };

		std::mutex  g_poseLock;
		kc::ShotPlan g_posePlan;
		kc::V3      g_poseAim;
		float       g_poseScale{ 1.0f };
		float       g_poseFloor{ 0.0f };       // the camera never goes below this + kFloorClearance
		bool        g_poseFloorOn{ false };
		std::atomic_bool           g_sceneDead{ false };  // the game has finished the victim's death
		std::atomic<unsigned int> g_sceneVictim{ 0 };
		std::atomic<long long> g_sceneHitMs{ 0 };
		// ---- how the game lays out camera rotations (checked against the game, see Calibrate)
		kc::Convention g_conv{};
		bool           g_convKnown{ false };
		long long      g_lastCalibrateMs{ 0 };

		// ---- camera hooks
		using GetRot_t = void (*)(const void*, RE::NiQuaternion&);
		using GetTrans_t = void (*)(const void*, RE::NiPoint3&);
		const void* g_freeState{ nullptr };

		float Elapsed(Clock::time_point a_start) { return std::chrono::duration<float>(Clock::now() - a_start).count(); }

		kc::Pose CurrentPose()
		{
			std::scoped_lock lock(g_poseLock);
			kc::Pose p = kc::Evaluate(g_posePlan, g_poseAim);
			const auto& look = g_poseAim;
			if (g_poseScale < 0.999f) {
				p = kc::PullIn(p, look, g_poseScale);
			}
			// never below the floor (the height only, so it moves as smoothly as the floor height does)
			return g_poseFloorOn ? kc::KeepAboveFloor(p, g_poseFloor + kc::kFloorClearance) : p;
		}

		// The camera being driven during a killcam: the free camera (controls paused), or with "keep moving"
		// your own third person camera (your controls keep working; only where it looks from is ours).
		// Each camera state has its own original functions (hooked once each, chained with other mods).
		const void* g_driven{ nullptr };
		GetRot_t    g_origRotN[3]{};
		GetTrans_t  g_origTransN[3]{};
		const void* g_hookedState[3]{};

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
				const auto p = CurrentPose();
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
				const auto q = kc::FromAngles(CurrentPose().ang, g_conv);
				if (std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z)) {
					a_out.w = q.w;
					a_out.x = q.x;
					a_out.y = q.y;
					a_out.z = q.z;
				}
			}
		}

		template <int N>
		void HookState(RE::TESCameraState* a_state)
		{
			if (!a_state) {
				return;
			}
			// A new game or reload can replace the state object while keeping
			// its hooked vtable. Refresh the identity without chaining to ourselves.
			const auto previous = g_hookedState[N];
			g_hookedState[N] = a_state;
			if (previous) {
				return;
			}
			auto vtbl = *reinterpret_cast<std::uintptr_t* const*>(a_state);
			g_origRotN[N] = reinterpret_cast<GetRot_t>(vtbl[0x0C]);
			REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(vtbl + 0x0C), reinterpret_cast<std::uintptr_t>(&HookedGetRotationN<N>));
			g_origTransN[N] = reinterpret_cast<GetTrans_t>(vtbl[0x0D]);
			REL::WriteSafeData(reinterpret_cast<std::uintptr_t>(vtbl + 0x0D), reinterpret_cast<std::uintptr_t>(&HookedGetTranslationN<N>));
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
			HookState<0>(free);
			HookState<1>(cam->cameraStates[RE::CameraStates::k3rdPerson].get());
		}

		// Is a hooked camera the one being shown?
		bool IsHooked(const void* a_state) { return a_state && (a_state == g_hookedState[0] || a_state == g_hookedState[1]); }

		// Compare our rotation maths with the game's own first person camera at a known view direction, and
		// keep whichever of the 8 possible layouts matches. Needs you looking a bit up or down.
		void Calibrate()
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
				g_conv = kc::ConventionFromIndex(best);
				g_convKnown = true;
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

		// Track current speed and the destination of any transition independently.
		kc::vats::Timer TimerSnapshot()
		{
			return { RE::BSTimer::QGlobalTimeMultiplier(), RE::BSTimer::QGlobalTimeMultiplierTarget() };
		}

		float GameSpeed()
		{
			const float speed = RE::BSTimer::QGlobalTimeMultiplier();
			return std::isfinite(speed) && speed > 0.0f && speed <= 4.0f ? speed : 1.0f;
		}

		// Both the live speed and a pending transition belong to the last writer.
		bool SpeedIsOurs()
		{
			return g_run.timer.unchanged(TimerSnapshot());
		}

		void SetGameSpeed(float a_speed)
		{
			if (auto timer = RE::BSTimer::GetSingleton()) {
				if (a_speed == g_run.timer.current) return;
				timer->SetGlobalTimeMultiplier(a_speed, true);
				g_run.timer = TimerSnapshot();
				g_run.changedTime = true;
			}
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
				g_rd.over = speed > kFling ? g_rd.over + 1 : 0;
				if (g_rd.over < 2 || g_rd.calms >= kMaxCalms) {
					return;  // one fast reading can be a limb coming off; two in a row is a body flying
				}
				g_rd.over = 0;
				++g_rd.calms;
				SetVelocity(ref, v * (kCalm / speed));
			}
		}

		// End the killcam and give everything back. a_loading: a save is being loaded (the game resets the
		// camera itself, so it's left alone).
		void End(bool a_loading = false)
		{
			if (!g_active.exchange(false)) {
				return;
			}
			// VU relinquishes a changed multiplier and can reacquire it at 1x.
			// Never reset an unrelated slowdown or overwrite an external transition.
			if (g_run.changedTime && g_run.ownTime && SpeedIsOurs()) {
				SetGameSpeed(g_run.vuOwned ? 1.0f : g_run.savedTime);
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
			g_cooldownUntil = NowMs() + static_cast<long long>(g_cfg.cooldown * 1000.0f);
		}

		// Prefer a clear view from the shooter's side. Choose once, before
		// taking the camera, so no obstruction can spin it around the victim.
		void Plan(kc::ShotPlan& p, const kc::V3& eye)
		{
			p.duration = VU::RealtimeActive() && g_cfg.realtimeKillcam == 1 ? kQuickSeconds : kShotSeconds;
			const auto towardPlayer = eye - p.aim;
			// Stay to the side at melee range so the player cannot fill the foreground.
			const float heading = std::atan2(towardPlayer.x, towardPlayer.y) +
				(kc::Len2D(towardPlayer) < 250.0f ? Deg(70.0f) : 0.0f);
			const float scale = g_cfg.cameraDistance / 100.0f;
			for (const float factor : { 1.0f, 0.65f }) {
				for (const float offset : { 0.0f, 35.0f, -35.0f, 70.0f, -70.0f, 110.0f, -110.0f, 180.0f }) {
					kc::PlanFixed(p, heading + Deg(offset), scale * factor);
					if (Scene::CameraSpot(p.aim + p.rel, p.aim, p.radius)) {
						return;
					}
				}
			}
			kc::PlanFixed(p, heading, 0.0f);
		}

		bool Start(RE::TESObjectREFR* a_victim, int a_limb)
		{
			auto cam = RE::PlayerCamera::GetSingleton();
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!cam || !player || !a_victim || g_active.load() || !g_freeState || !cam->currentState) {
				return false;
			}
			const auto victimHandle = VU::RD130::base ? a_victim->GetHandle().get_handle() : 0u;
			if (kc::vats::retargeted(victimHandle, VU::Target())) return false;
			Calibrate();
			KeepCapture();  // the camera you have now, before anything below changes it
			const bool playerWeaponDrawn = player->GetWeaponMagicDrawn();

			kc::ShotPlan p;
			const auto eye = cam->cameraRoot ? ToV3(cam->cameraRoot->world.translate) : ToV3(player->data.location) + kc::V3{ 0, 0, 120 };
			if (!Scene::Focus(a_victim, a_limb, p.aim, p.radius) || !kc::Finite(eye)) {
				return false;
			}
			kc::V3 bodyCentre;
			float  bodySize = p.radius;
			Scene::Body(a_victim, bodyCentre, bodySize);
			// Minimum clearance depends on the entire body, even for a headshot.
			p.minDist = std::clamp(0.6f * bodySize + 25.0f, 45.0f, 170.0f);
			Plan(p, eye);

			// in first person the game may not draw your body for a free camera: show your character by going
			// to third person first (and back to first person afterwards)
			// your controls: paused (free camera) or kept (your own third person camera, driven by the killcam)
			// Chain the third-person camera getters even with TTP. Never switch an
			// interactive scene to free camera just because another camera mod loaded.
			const bool keep = kc::vats::interactive(g_cfg.killcamControls, VU::RealtimeActive());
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
			g_run.baseFloor = a_victim->data.location.z;  // their feet: the floor they stood on
			g_run.enteredFree = !keep && !switchedToThird;
			g_run.enterFreeIn = !keep && switchedToThird ? 3 : 0;
			g_run.quick = VU::RealtimeActive() && g_cfg.realtimeKillcam == 1;
			g_run.phaseAt = Clock::now();
			g_run.keepControl = keep;
			g_run.switchedToThird = switchedToThird;
			g_sceneDead = false;

			g_run.timer = TimerSnapshot();
			g_run.savedTime = GameSpeed();
			g_run.vuOwned = VU::OwnsSlowdown(g_run.savedTime);
			g_run.victimHandle = victimHandle;
			g_run.playerWeaponDrawn = playerWeaponDrawn;
			g_run.limb = a_limb;
			g_run.bodySize = bodySize;
			{
				std::scoped_lock lock(g_poseLock);
				g_posePlan = p;
				g_poseAim = p.aim;
				g_poseScale = 1.0f;
				g_poseFloorOn = false;
			}
			g_sceneVictim = a_victim->GetFormID();
			g_sceneHitMs = NowMs();
			g_active = true;

			g_run.ownTime = g_run.timer.valid() && (g_run.vuOwned || kc::vats::matches(g_run.timer.current, g_run.timer.target));
			Hud::Hide();
			if (g_cfg.widescreen) {
				Bars::Show(true);
			}
			Controls::Set(true, keep);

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
					}
				}
			} else if (!on && g_vatsPov.wasOn && g_vatsPov.switched) {
				if (id == RE::CameraStates::k3rdPerson) {
					if (auto firstState = cam->cameraStates[RE::CameraStates::kFirstPerson].get()) {
						cam->SetState(firstState);
					}
				}
				g_vatsPov.switched = false;
			}
			g_vatsPov.wasOn = on;
		}

		// every skeleton point of the victim, for the settle check (missing or blown off: NaN)
		void TickSettle(float a_gameDt)
		{
			auto* ref = g_run.victim.get();
			kc::V3 torso;
			if (!ref || !Scene::LimbPoint(ref, Scene::kTorso, torso)) {
				float radius = 0.0f;
				if (!Scene::Body(ref, torso, radius)) {
					return;
				}
			}
			const float nan = std::numeric_limits<float>::quiet_NaN();
			kc::V3      points[kc::SettleTracker::kPoints];
			for (int i = 0; i < kc::SettleTracker::kPoints; ++i) {
				kc::V3 p;
				const bool ok = Scene::LimbPoint(ref, i, p) && kc::Len(p - torso) < 1.3f * g_run.bodySize + 40.0f;
				points[i] = ok ? p : kc::V3{ nan, nan, nan };
			}
			points[Scene::kTorso] = torso;
			g_run.settle.Update(points, a_gameDt);
		}

		// The floor the camera must stay above, found from the camera's own spot: a ray down from above it.
		// Over the body itself the ray would hit the victim (and move as they settle), so there the floor they
		// stood on is used instead. Smoothed: rises fast, falls slowly (kc::FloorFollow).
		void TickFloor(float dt)
		{
			if (!g_cfg.avoidWalls) {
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
				// A body can fall off a ledge below its original floor.
				found = std::min(g_run.baseFloor, aim.z);
			}
			if (!std::isfinite(found)) {
				return;  // nothing found this frame: keep the last floor
			}
			g_run.floorNow = g_run.haveFloor ? kc::FloorFollow(g_run.floorNow, found, dt) : found;
			g_run.floorNow = std::min(g_run.floorNow, aim.z + 30.0f);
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
				g_vs.wanted = TTP::GameCamera() && g_cfg.vatsSmooth > 0 && !g_active.load() && me && cam && cam->currentState &&
				              cam->currentState.get() == g_hookedState[1] && VU::RealtimeActive();
				if (me && (g_vs.wanted || g_vs.engaged)) {
					g_vs.pivot = Scene::Head(me);
				}
			}
			if (!g_active.load()) {
				// while nothing plays: keep the rotation layout checked, every few seconds, for free
				if (const long long now = NowMs(); now - g_lastCalibrateMs > (g_convKnown ? 20000 : 1500)) {
					g_lastCalibrateMs = now;
					Calibrate();
				}
				return;
			}
			// A cleared lock is normal on death. Yield only for a different live lock.
			if (kc::vats::retargeted(g_run.victimHandle, VU::Target())) {
				return End();
			}
			const float real = Elapsed(g_run.start);
			const auto  nowT = Clock::now();
			const float dt = std::clamp(std::chrono::duration<float>(nowT - g_run.lastUpdate).count(), 0.0f, 0.1f);
			g_run.lastUpdate = nowT;
			if (g_run.enterFreeIn > 0) {
				// waiting for your third person body to be drawn before the free camera starts (see Start)
				if (MenuOpen()) {
					return End();
				}
				if (--g_run.enterFreeIn > 0) {
					return;
				}
				auto cam = RE::PlayerCamera::GetSingleton();
				if (!cam || !cam->currentState || cam->currentState->id.get() != RE::CameraStates::k3rdPerson) {
					return End();
				}
				cam->ToggleFreeCameraMode(false);
				if (!InFreeCamera()) {
					REX::WARN("killcam: the free camera didn't start (state {}), skipped",
						cam->currentState ? static_cast<int>(cam->currentState->id.get()) : -1);
					return End();
				}
				g_run.enteredFree = true;
				g_run.start = nowT;  // the shot starts now
				g_run.shotTime = 0.0f;
			}
			// hold to slow: the shot's clock (duration and slow-motion curve) runs slower while held, so the
			// killcam lasts longer; eased so it never jerks
			const float wantRate = SlowHold::Held() ? kHoldRate : 1.0f;
			g_run.rate += (wantRate - g_run.rate) * (1.0f - std::exp(-8.0f * dt));
			g_run.shotTime += dt * g_run.rate;
			const float gameDt = dt * std::clamp(GameSpeed(), 0.0f, 4.0f);
			const float t = g_run.shotTime;
			auto        ui = RE::UI::GetSingleton();
			auto        player = RE::PlayerCharacter::GetSingleton();
			if (ui && MenuOpen()) {
				return End();
			}
			if (!player || player->IsDead(false)) {
				return End();
			}
			if (!InDrivenCamera()) {
				g_run.enteredFree = false;  // something else took the camera: leave it with them
				return End();
			}
			// Finish the death watch and ease time back without moving the
			// camera toward the player. End() releases both camera hooks at once.
			if (g_run.phase == 0 && t >= g_run.plan.duration) {
				g_run.phase = g_cfg.fullDeath && !g_run.quick && g_run.victim ? 1 : 2;
				g_run.phaseAt = nowT;
			}
			if (g_run.phase == 1) {
				g_run.watched += dt * g_run.rate;
				const bool recentHit = NowMs() - g_sceneHitMs.load() < 1500;
				const bool settled = g_run.settle.Settled(g_sceneDead.load()) && !recentHit;
				if (!g_run.victim || settled || g_run.watched >= g_cfg.deathWatchMax) {
					g_run.phase = 2;
					g_run.phaseAt = nowT;
				}
			}
			if (g_run.phase == 2 && Elapsed(g_run.phaseAt) >= kRecoverySeconds) {
				return End();
			}
			const float extra = (g_cfg.fullDeath ? g_cfg.deathWatchMax * kHoldStretch : 0.0f) + kRecoverySeconds;  // the two after-shot phases
			if (real > 12.0f + extra) {
				return End();
			}
			if (g_run.phase == 0 && real > std::min(g_run.plan.duration * kHoldStretch, 15.0f)) {
				return End();
			}
			// overlays that open during the killcam (realtime VATS's target labels when it's switched on by its
			// hotkey, floating subtitles...) are hidden too
			Hud::Hide();

			// follow the victim's body as it falls, smoothed so ragdoll jitter doesn't shake the camera
			kc::V3 centre = g_run.aimSmooth;
			float  radius = g_run.plan.radius;
			if (Scene::Focus(g_run.victim.get(), g_run.limb, centre, radius, g_run.bodySize)) {
				g_run.aimSmooth = g_run.focus.Update(g_run.aimSmooth, centre, g_run.bodySize, dt);
			}
			// dying counts from no health: the game may not call them dead until the animation is over
			if (auto* actor = g_run.victim ? g_run.victim->As<RE::Actor>() : nullptr) {
				auto avs = RE::ActorValue::GetSingleton();
				if (actor->IsDead(false) || (avs && avs->health && actor->GetActorValue(*avs->health) <= 0.0f)) {
					TickSettle(gameDt);
				}
			}
			{
				std::scoped_lock lock(g_poseLock);
				g_poseAim = g_run.aimSmooth;
			}

			// the floor under the camera: it never goes below it. Worked out before the wall check, which then
			// looks along the camera's real (lifted) path, and so can't be fooled by the floor.
			TickFloor(dt);

			// Adjust distance only. The viewing direction is fixed in Plan.
			const kc::ShotPlan& plan = g_run.plan;
			if (g_cfg.avoidWalls) {
				const auto target = g_run.aimSmooth;
				auto raw = kc::Evaluate(plan, target);
				if (g_run.haveFloor) {
					raw = kc::KeepAboveFloor(raw, g_run.floorNow + kc::kFloorClearance);
				}
				const float len = kc::Len(raw.pos - target);
				if (len > 1.0f) {
					const kc::V3 out = (raw.pos - target) * (1.0f / len);
					const float  startOff = std::min(plan.radius * 1.1f, 0.6f * len);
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
				if (!SpeedIsOurs()) {
					g_run.ownTime = false;
				} else {
					// the slow-motion curve on the shot's clock, slowed further by the same amount while held
					// (worked out fresh every frame: nothing to undo, and End puts the speed back as always)
					const float slow = std::min(g_cfg.slowMotion / 100.0f, g_run.savedTime) * g_run.rate;
					const bool  watch = g_cfg.fullDeath && !g_run.quick;
					const float deathSpeed = std::min(g_cfg.deathSpeed / 100.0f, g_run.savedTime) * g_run.rate;
					float       speed = slow;
					if (g_run.phase == 0) {
						// the shot; easing at its end toward the playing-out speed (or straight back to normal)
						speed = kc::TimeScale(t, g_run.plan.duration, slow, watch ? std::max(slow, deathSpeed) : g_run.savedTime);
					} else if (g_run.phase == 1) {
						speed = std::max(slow, deathSpeed);
					} else {
						// ease back to the original game speed before cutting back
						const float from = watch ? std::max(slow, deathSpeed) : g_run.savedTime;
						const float k = kc::Smooth(std::clamp(Elapsed(g_run.phaseAt) / kRecoverySeconds, 0.0f, 1.0f));
						speed = from + (g_run.savedTime - from) * k;
					}
					const float current = GameSpeed();
					const float blended = current + (speed - current) * (1.0f - std::exp(-12.0f * dt));
					SetGameSpeed(std::min(g_run.savedTime, std::max(0.002f, blended)));
				}
			}
		}
	}
}
