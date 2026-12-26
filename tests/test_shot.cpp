// Unit tests for src/core/KMath.h and src/core/Shot.h. Built and run by the GitHub workflow on every push,
// and runnable anywhere with a C++20 compiler:  g++ -std=c++20 tests/test_shot.cpp -o test_shot && ./test_shot

#include "../src/core/KMath.h"
#include "../src/core/Shot.h"
#include "../src/core/KeepFields.h"

#include "../src/core/Timing.h"
#include "../src/core/VatsCompat.h"
#include <limits>
#include <string>

#include <cstdio>

using namespace kc;

static int g_failures = 0;

static void Check(bool a_ok, const char* a_what)
{
	std::printf("%s %s\n", a_ok ? "ok:  " : "FAIL:", a_what);
	if (!a_ok) {
		++g_failures;
	}
}

static void Near(double a_got, double a_want, double a_tol, const char* a_what)
{
	const bool ok = std::fabs(a_got - a_want) <= a_tol;
	if (!ok) {
		std::printf("FAIL: %s (got %.4f, want %.4f)\n", a_what, a_got, a_want);
		++g_failures;
	} else {
		std::printf("ok:   %s\n", a_what);
	}
}

static bool NearV(const V3& a, const V3& b, float a_tol) { return Len(a - b) <= a_tol; }

// --- KeepFields: keeps only the members a type really has
struct KeepA
{
	float       zoom{ 1.0f };
	float       orbit[2]{ 0.1f, 0.2f };
	std::string notPlain{ "x" };
};
struct KeepB
{
	int other{ 5 };
};
template <class S>
static kc::KeptFields KeepSome(S& s)
{
	kc::KeptFields out;
	EW_KEEP_MEMBER(out, s, zoom);
	EW_KEEP_MEMBER(out, s, orbit);
	EW_KEEP_MEMBER(out, s, notPlain);  // a std::string: must be skipped, not memcpy'd
	EW_KEEP_MEMBER(out, s, missing);   // doesn't exist: must compile and be skipped
	return out;
}


// --- the camera can't end up inside the body, or under the floor
static void TestClearance()
{
	ShotPlan p;
	p.aim = { 0, 0, 100 };
	p.radius = 60.0f;
	p.minDist = 80.0f;
	p.duration = 3.0f;
	PlanFixed(p, 0.0f, 0.1f);
	Check(Len(Evaluate(p, p.aim).pos - p.aim) >= p.minDist, "close shot stays outside the body");

	// a wall right at the victim: the camera slides in to the body's clearance, no further
	const float len = 200.0f;
	const float frac = std::clamp(80.0f / len, 0.15f, 1.0f);
	Near(WallScale(5.0f, len, 15.0f, frac), 0.4, 1e-6, "wall at the victim: stops outside the body, not at 15%");

	// floor
	ShotPlan f = p;
	f.minDist = 0.0f;
	PlanFixed(f, 0.0f, 1.0f);
	const Pose low = Evaluate(f, f.aim);
	const Pose lifted = KeepAboveFloor(low, low.pos.z + kFloorClearance);
	Near(lifted.pos.z, low.pos.z + kFloorClearance, 1e-4, "floor clearance");
	Near(lifted.pos.x, low.pos.x, 1e-4, "floor only changes height");
	Near(lifted.ang.pitch, low.ang.pitch, 1e-6, "floor never pitches the camera");
	Check(NearV(KeepAboveFloor(low, -100.0f).pos, low.pos, 1e-4f), "above floor unchanged");
	// the floor height follows up fast, down slowly
	float fl = 0.0f;
	for (int i = 0; i < 6; ++i) fl = FloorFollow(fl, 10.0f, 1.0f / 60.0f);
	const float up = fl;
	fl = 10.0f;
	for (int i = 0; i < 6; ++i) fl = FloorFollow(fl, 0.0f, 1.0f / 60.0f);
	Check(up > 8.0f && (10.0f - fl) < 3.5f, "floor height: rises faster than it falls (no bobbing)");
}

int main()
{
	{
		using namespace kc::vats;
		float speed = readSpeed("[Realtime]\nfTimePercent=55", .30f);
		Near(speed, .55f, 1e-6, "VU plugin defaults are percentages");
		speed = readSpeed("\xef\xbb\xbf[REALTIME]\r\n fTimePercent = 80 ; MCM\r\n", speed);
		Near(speed, .80f, 1e-6, "VU MCM defaults override plugin defaults");
		std::string wide("\xff\xfe", 2);
		for (char c : std::string("[Realtime]\nfTimePercent=24.5\n")) {
			wide += c;
			wide += '\0';
		}
		speed = readSpeed(wide, speed);
		Near(speed, .245f, 1e-6, "VU UTF-16 user setting takes precedence");
		Near(readSpeed("[Realtime]\nfTimePercent=0.9", speed), .05f, 1e-6, "VU minimum is five percent");
		Near(readSpeed("[Realtime]\nfTimePercent=120", speed), 1, 1e-6, "VU maximum is normal time");
		Check(readSpeed("[Realtime]\nfTimePercent=nan\nfTimePercent=6x\n[Other]\nfTimePercent=50", speed)==speed,
			"Bad or unrelated VU settings preserve the last valid value");
		Check(ownsSlowdown(true,true,true,.4f,.3f,.4f), "Live VU ownership takes priority over cached settings");
		Check(!ownsSlowdown(true,true,false,.3f,.3f,.3f), "Jet at VU's configured speed stays external");
		Check(!ownsSlowdown(true,true,true,.3f,.3f,.5f), "A different live speed supersedes stale VU ownership");
		Check(!ownsSlowdown(false,true,true,.3f,.3f,.3f), "No VU handoff outside realtime mode");
		Check(ownsSlowdown(true,false,false,0,.25f,.25f), "Export-only VU fallback recognizes configured speed");
		const Timer t{.08f,.08f};
		Check(t.valid() && t.unchanged(t), "Unchanged timer can be restored");
		Check(!t.unchanged({.08f,.3f}), "New target multiplier releases the timer");
		Check(!t.unchanged({.3f,.08f}), "New live multiplier releases the timer");
		Check(!Timer{0,1}.valid(), "Paused timer is left alone");
		Check(!retargeted(7,7) && !retargeted(7,0), "Burst or a cleared lock keeps the current scene");
		Check(retargeted(7,8) && !retargeted(0,8), "Only a known different target interrupts the camera");
		Check(interactive(1,false) && interactive(1,true), "Keep moving always retains gameplay controls");
		Check(!interactive(0,true) && !interactive(2,false) && interactive(2,true), "Paused and VATS-only controls stay distinct");
	}
	{
		// damped follow: a 40 degree target switch is mostly done in the follow time and fully done soon after,
		// never overshooting
		float cur = 0.0f, vel = 0.0f;
		const float target = 0.7f, time = 0.12f, dt = 1.0f / 60.0f;
		float at = -1.0f, maxCur = 0.0f;
		for (int i = 0; i < 120; ++i) {
			cur += kc::SmoothDampStep(target - cur, vel, time, dt);
			maxCur = std::max(maxCur, cur);
			if (at < 0.0f && std::fabs(target - cur) < 0.01f) {
				at = (i + 1) * dt;
			}
		}
		Check(at > 0.0f && at < 0.45f, "damped follow is on target (within 0.6 degrees) in under 0.45 s");
		Check(maxCur <= target + 1e-3f, "damped follow never overshoots");
	}
	{
		// smooth VATS camera maths: the textbook layout's forward is the rotation of +Y, and turning a camera
		// offset with RotateZ by a yaw difference matches the same yaw difference in AnglesToDir
		const kc::Angles A{ 0.5f, 0.2f, 0.0f };
		Check(kc::Len(kc::Rotate(kc::FromAngles(A), { 0, 1, 0 }) - kc::AnglesToDir(A)) < 1e-4f, "forward of FromAngles is AnglesToDir");
		const kc::V3 r = kc::RotateZ(kc::AnglesToDir({ 0.7f, 0.0f, 0.0f }), 0.3f);
		Check(kc::Len(r - kc::AnglesToDir({ 1.0f, 0.0f, 0.0f })) < 1e-4f, "RotateZ turns the same way as yaw");
	}
	{
		KeepA a;
		auto  kept = KeepSome(a);
		Check(kept.size() == 2, "KeepFields keeps existing plain members only (zoom, orbit)");
		a.zoom = 9.0f;
		a.orbit[0] = 7.0f;
		a.orbit[1] = 8.0f;
		a.notPlain = "changed";
		Check(kc::Put(kept) == 2, "KeepFields: both changed members are put back");
		Check(a.zoom == 1.0f && a.orbit[0] == 0.1f && a.orbit[1] == 0.2f, "KeepFields: values restored");
		Check(a.notPlain == "changed", "KeepFields: non-trivial member untouched");
		Check(kc::Put(kept) == 0, "KeepFields: nothing to do when nothing changed");
		KeepB b;
		Check(KeepSome(b).empty(), "KeepFields: a type with none of the members keeps nothing");
	}

	// --- angles: yaw clockwise from north, pitch > 0 looks down
	{
		Near(DirToAngles({ 0, 1, 0 }).yaw, 0.0, 1e-5, "north is yaw 0");
		Near(DirToAngles({ 1, 0, 0 }).yaw, kPi / 2, 1e-5, "east is yaw +90");
		Near(DirToAngles({ 0, 1, -1 }).pitch, kPi / 4, 1e-5, "looking down is pitch > 0");
		const Angles a{ 0.7f, -0.3f, 0.0f };
		const Angles back = DirToAngles(AnglesToDir(a));
		Near(back.yaw, a.yaw, 1e-4, "angles -> direction -> angles round trip (yaw)");
		Near(back.pitch, a.pitch, 1e-4, "angles -> direction -> angles round trip (pitch)");
		Near(WrapPi(3.5f * kPi), -0.5f * kPi, 1e-4, "angle wrap");
		Near(LerpAngle(3.0f, -3.0f, 0.5f), kPi, 0.01, "angle blend takes the short way round");
	}

	// --- quaternions: the camera's forward axis (local +Y) ends up pointing where the angles say
	{
		for (const Angles a : { Angles{ 0.0f, 0.0f, 0.0f }, Angles{ 1.2f, 0.4f, 0.0f }, Angles{ -2.5f, -0.6f, 0.0f } }) {
			const Quat q = FromAngles(a);
			Check(NearV(Rotate(q, { 0, 1, 0 }), AnglesToDir(a), 1e-4f), "quaternion forward matches angles");
			const V3 up = Rotate(q, { 0, 0, 1 });
			Check(up.z > 0.7f, "quaternion keeps the camera upright");
			const V3 right = Rotate(q, { 1, 0, 0 });
			Check(std::fabs(right.z) < 1e-4f, "no roll: right axis stays level");
		}
		// roll tilts the right axis but not the forward axis
		const Angles r{ 0.3f, 0.2f, 0.25f };
		Check(NearV(Rotate(FromAngles(r), { 0, 1, 0 }), AnglesToDir(r), 1e-4f), "roll keeps the view direction");
		Check(std::fabs(Rotate(FromAngles(r), { 1, 0, 0 }).z) > 0.1f, "roll tilts the picture");
	}

	// --- calibration finds the right layout among the 8, given a pitched and turned view
	{
		const Angles known{ 0.9f, 0.35f, 0.0f };
		for (int truth = 0; truth < 8; ++truth) {
			const Quat game = FromAngles(known, ConventionFromIndex(truth));
			float      match = 0.0f, second = 0.0f;
			const int  found = BestConvention(known, game, match, second);
			Check(found == truth && match > 0.999f && second < 0.99f, "calibration picks the game's layout");
		}
	}

	// Fixed enemy and wound views share the same orientation and translation rules.
	{
		FocusTracker focus;
		V3 aim{ 1200, 700, 300 };
		const V3 fallen = aim + V3{ 30, 60, -520 };
		Check(NearV(focus.Update(aim, fallen, 50, 0.02f), aim, 0.01f), "reject a single skeleton jump");
		aim = focus.Update(aim, fallen, 50, 0.02f);
		Check(Len(aim - fallen) <= 15.01f, "reacquire a ragdoll below a ledge");
		Check(NearV(focus.Update(aim, { NAN, 0, 0 }, 50, 0.02f), aim, 0.01f), "invalid skeleton sample leaves the aim intact");

		const V3 head = aim + V3{ 2, 5, 35 };
		const V3 detached = aim + V3{ 30, 60, 240 };
		Check(NearV(SelectFocus(aim, nullptr, 50), aim, 0.01f), "no wound uses the torso");
		Check(NearV(SelectFocus(aim, &head, 50), head, 0.01f), "wound view centers the struck part");
		Check(NearV(SelectFocus(aim, &detached, 50), aim, 0.01f), "detached wound returns to torso");

		for (bool wound : { false, true }) {
			ShotPlan p;
			p.radius = wound ? 30.0f : 55.0f;
			p.minDist = 58;
			PlanFixed(p, 0.7f, 1.0f);
			const Pose first = Evaluate(p, aim);
			Check(Len(first.pos - aim) <= 160.0f, "starts beside victim");
			bool stable = true;
			for (int i = 0; i <= 450; ++i) {
				const float t = i / 45.0f;
				const V3 torso = aim + V3{ 30 * t, 0, -60 * t };
				const V3 limb = torso + V3{ 22 * std::sin(t), 15 * std::cos(t), 30 };
				const V3 target = SelectFocus(torso, wound ? &limb : nullptr, 55);
				const Pose pose = Evaluate(p, target);
				const Pose closer = PullIn(pose, target, 0.8f);
				const V3 forward = Rotate(FromAngles(closer.ang), { 0, 1, 0 });
				stable &= Dot(forward, Norm(target - closer.pos)) > 0.9999f &&
					NearV(pose.pos - target, p.rel, 0.001f) && closer.ang.yaw == first.ang.yaw &&
					closer.ang.pitch == first.ang.pitch && closer.ang.roll == 0.0f;
			}
			Check(stable, wound ? "wound stays centered without rotating at 45 FPS" : "enemy stays centered without rotating at 45 FPS");
			PlanFixed(p, 0.7f, 1.5f);
			Check(Len(p.rel) > Len(first.pos - aim), "camera distance adjusts framing");
		}
	}

	// --- walls: the camera stops in front of them and slides in smoothly, without turning
	{
		Near(WallScale(500.0f, 300.0f), 1.0, 1e-6, "no wall: full distance");
		Near(WallScale(215.0f, 400.0f), 0.5, 1e-6, "wall: stops 15 units in front of it");
		Near(WallScale(5.0f, 400.0f), 0.15, 1e-6, "wall right at the victim: never closer than 15% of the way");
		float sc = 1.0f;
		for (int i = 0; i < 6; ++i) {
			sc = FollowScale(sc, 0.4f, 1.0f / 60.0f);
		}
		Check(sc < 0.75f, "moves in quickly when a wall comes");
		float back = 0.4f;
		for (int i = 0; i < 6; ++i) {
			back = FollowScale(back, 1.0f, 1.0f / 60.0f);
		}
		Check(back < 0.6f, "moves back out slowly when it's gone");
		const Pose  cam{ { 300, 0, 100 }, LookAt({ 300, 0, 100 }, { 0, 0, 50 }) };
		const Pose  in = PullIn(cam, { 0, 0, 50 }, 0.5f);
		Check(NearV(in.pos, { 150, 0, 75 }, 1e-3f), "pull-in moves toward the target");
		Near(LookAt(in.pos, { 0, 0, 50 }).pitch, cam.ang.pitch, 1e-4, "pull-in keeps the view direction");
	}

	// --- widescreen bars on common screens: the picture left between the bars has the chosen shape
	{
		struct Screen
		{
			const char* name;
			float       w, h;
		};
		const Screen screens[] = {
			{ "1920x1080 (16:9)", 1920, 1080 }, { "2560x1440 (16:9)", 2560, 1440 }, { "3840x2160 (16:9)", 3840, 2160 },
			{ "1920x1200 (16:10)", 1920, 1200 }, { "Steam Deck OLED 1280x800 (16:10)", 1280, 800 },
			{ "1024x768 (4:3)", 1024, 768 }, { "2560x1080 (21:9)", 2560, 1080 }, { "3440x1440 (21:9)", 3440, 1440 },
			{ "5120x1440 (32:9)", 5120, 1440 },
		};
		for (const auto& s : screens) {
			const float aspect = s.w / s.h;
			for (int shape = 0; shape < 3; ++shape) {
				const float want = BarShape(shape);
				const float f = BarFraction(aspect, want);
				const float pictureH = s.h * (1.0f - 2.0f * f);
				const float shown = aspect >= want ? aspect : s.w / pictureH;
				char what[128];
				std::snprintf(what, sizeof(what), "%s at %.2f:1: picture is %.2f:1", s.name, want, shown);
				Near(shown, std::max(aspect, want), 0.01, what);
			}
		}
		Near(BarFraction(1280.0f / 800.0f, 2.39f), 0.1653, 1e-3, "Steam Deck OLED: 2.39:1 needs bars of 16.5% each");
		Near(BarFraction(16.0f / 9.0f, 2.39f), 0.1280, 1e-3, "16:9: 2.39:1 needs bars of 12.8% each");
		Near(BarFraction(3440.0f / 1440.0f, 2.39f), 0.0, 2e-3, "21:9 ultrawide is already 2.39:1: no bars");
	}

	// --- game speed curve
	{
		Near(TimeScale(0.0f, 2.6f, 0.08f, 1.0f), 0.08, 1e-6, "slow from the start");
		Near(TimeScale(2.0f, 2.6f, 0.08f, 1.0f), 0.08, 1e-6, "slow in the middle");
		Near(TimeScale(2.6f, 2.6f, 0.08f, 1.0f), 1.0, 1e-6, "back to full speed at the end");
		Near(TimeScale(2.6f, 2.6f, 0.08f, 0.3f), 0.3, 1e-6, "back to the earlier speed (another slow-motion mod)");
		Near(TimeScale(0.0f, 2.6f, 0.5f, 0.3f), 0.3, 1e-6, "never faster than the earlier speed");
	}

	TestClearance();

	// --- dynamic timing
	{
		auto run = [](bool a_moveHand, bool a_dead, float a_seconds) {
			SettleTracker s;
			V3 pts[SettleTracker::kPoints]{};
			for (float t = 0; t < a_seconds; t += 0.01f) {
				if (a_moveHand) pts[7].x = 10.0f * std::sin(6.0f * t);
				s.Update(pts, 0.01f);
			}
			return s.Settled(a_dead);
		};
		Check(!run(false, true, 0.8f), "settle: minimum watch");
		Check(run(false, true, 1.3f), "settle: still and dead");
		Check(!run(false, false, 1.3f), "settle: unconfirmed waits longer");
		Check(run(false, false, 1.8f), "settle: long quiet is enough");
		Check(!run(true, true, 4.0f), "settle: a moving hand means still dying");
	}

	std::printf("\n%s (%d failure%s)\n", g_failures == 0 ? "ALL PASSED" : "FAILED", g_failures, g_failures == 1 ? "" : "s");
	return g_failures == 0 ? 0 : 1;
}
