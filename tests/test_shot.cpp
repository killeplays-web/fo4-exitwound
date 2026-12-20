// Unit tests for src/core/KMath.h and src/core/Shot.h. Built and run by the GitHub workflow on every push,
// and runnable anywhere with a C++20 compiler:  g++ -std=c++20 tests/test_shot.cpp -o test_shot && ./test_shot

#include "../src/core/KMath.h"
#include "../src/core/Shot.h"
#include "../src/core/KeepFields.h"

#include "../src/core/FireReplay.h"
#include "../src/core/VatsCompat.h"
#include <limits>
#include <string>

#include <cstdio>

using namespace kc;

static float Deg2Rad(float a_d) { return a_d * kPi / 180.0f; }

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
	PlanOrbit(p, 0.0f, 1.0f);
	p.rel = p.rel * 0.2f;  // squeezed in far too close (a wall pushed it, or an old plan)
	for (float t = 0.0f; t <= 3.0f; t += 0.25f) {
		const Pose c = Evaluate(p, p.aim, t);
		if (Len(c.pos - p.aim) < p.minDist - 0.01f) {
			Check(false, "orbit: never closer to the body than minDist");
			return;
		}
	}
	Check(true, "orbit: never closer to the body than minDist");

	ShotPlan q = p;
	PlanCloseUp(q, 0.0f, 1.0f, 0.1f);
	q.minDist = 120.0f;
	bool ok = true;
	for (float t = 0.0f; t <= 3.0f; t += 0.25f) {
		ok = ok && Len(Evaluate(q, q.aim, t).pos - q.aim) >= q.minDist - 0.01f;
	}
	Check(ok, "close-up: its push-in stops at minDist");

	ShotPlan n = p;
	n.minDist = 0.0f;
	PlanOrbit(n, 0.0f, 1.0f);
	const V3 before = Evaluate(n, n.aim, 1.0f).pos;
	Check(NearV(before, Evaluate(n, n.aim, 1.0f).pos, 1e-4f) && Len(before - n.aim) > 80.0f, "minDist 0 changes nothing");

	// a wall right at the victim: the camera slides in to the body's clearance, no further
	const float len = 200.0f;
	const float frac = std::clamp(80.0f / len, 0.15f, 1.0f);
	Near(WallScale(5.0f, len, 15.0f, frac), 0.4, 1e-6, "wall at the victim: stops outside the body, not at 15%");

	// floor
	ShotPlan f = p;
	f.minDist = 0.0f;
	PlanCloseUp(f, 0.0f, 1.0f, 0.1f);
	Pose low = Evaluate(f, f.aim, 1.0f);
	low.pos.z = 5.0f;  // under the floor
	const Pose lifted = KeepAboveFloor(f, low, f.aim, 0.0f + kFloorClearance, false);
	Near(lifted.pos.z, kFloorClearance, 1e-4, "floor: camera lifted onto floor + clearance");
	Near(lifted.pos.x, low.pos.x, 1e-4, "floor: only the height changes");
	const Angles want = LookAt(lifted.pos, f.aim);
	Near(lifted.ang.pitch, want.pitch, 1e-4, "floor: still looking at the victim");
	const Pose same = KeepAboveFloor(f, Evaluate(f, f.aim, 1.0f), f.aim, -100.0f, false);
	Check(NearV(same.pos, Evaluate(f, f.aim, 1.0f).pos, 1e-4f), "floor: a camera above the floor is left alone");
	ShotPlan m = f;
	PlanMounted(m, { 100, 0, 5 });
	Check(KeepAboveFloor(m, Evaluate(m, m.aim, 0.0f), m.aim, 50.0f, false).pos.z == Evaluate(m, m.aim, 0.0f).pos.z, "floor: the wall camera is not moved");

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
		using namespace kc::replay;
		const Basis b{{1,0,0},{0,1,0},{0,0,1}};
		const auto tilted = apply(b,AxisAngle({0,0,1},1.4f));
		const auto recoil = apply(tilted,AxisAngle({1,0,0},.09f));
		Quat q;
		Check(delta(tilted,recoil,q) && std::fabs(q.x-std::sin(.045f))<1e-5f,
			"replay extracts local rotation independently of stance");
		Check(!delta(b,apply(b,AxisAngle({0,1,0},.45f)),q), "replay rejects large pose changes");
		Bones frame;
		frame.fill(tilted);
		Clip clip;
		clip.append(.01f,frame);
		clip.append(.03f,frame);
		clip.append(.06f,frame);
		Check(!clip.ready(),"replay rejects a motionless clip");
		frame[1]=recoil;
		clip.append(.10f,frame);
		clip.append(.15f,frame);
		Check(clip.ready(),"replay accepts a recent captured arm motion");
		Check(clip.sample(0)[1].w==1 && clip.sample(1)[1].w==1,"replay has exact neutral endpoints");
		const auto mid=clip.sample(.50f);
		Check(mid[1].x>0 && mid[1].x<.0451f && mid[0].w>.99999f,"replay interpolates only moving joints");
		Check(apply(tilted,mid[1]).valid(),"replayed pose stays orthonormal");
		frame[2].x.x=std::numeric_limits<float>::quiet_NaN();
		clip.append(.19f,frame);
		Check(!clip.ready(),"replay rejects corrupt bone data");
		clip.clear();
		Check(!clip.ready() && !clip.rejected && clip.count==0,"replay clears between scenes");
		Check(recent(1500,1400,1200) && !recent(1500,1400,1450) &&
		      !recent(1500,200,100) && !recent(1500,0,0),"replay rejects stale hits and later trigger presses");
		Check(kick(0)==0 && kick(1)==0 && kick(.2f)>.07f && kick(.5f)<kick(.2f),"recoil is bounded and recovers");
		for (float side : {-1.f,1.f}) {
			auto view=camera({0,0,100},{0,1,0},side,.5f);
			Check(Finite(view.pos) && view.pos.x*side>75 && Dot(AnglesToDir(view.ang),Norm(V3{0,23,87}-view.pos))>.999f,
				"replay camera frames the upper body from either side");
		}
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
		// field of view moves: bounded, off means off, the flight is continuous at the arrival
		kc::ShotPlan b;
		b.style = kc::Style::kBullet;
		b.duration = 2.6f;
		b.travel = 0.8f;
		bool bounded = true, continuous = true;
		float prev = kc::FovOffset(b, 0.0f, 1.5f);
		for (float t = 0.0f; t < 4.0f; t += 0.005f) {
			const float f = kc::FovOffset(b, t, 1.5f);
			bounded = bounded && f >= -25.0f && f <= 25.0f;
			continuous = continuous && std::fabs(f - prev) < 2.0f;  // (5 ms steps: the punch is quick on purpose)
			prev = f;
		}
		Check(bounded, "FOV offset stays within 25 degrees");
		Check(continuous, "FOV offset never jumps (bullet flight through the arrival)");
		Check(kc::FovOffset(b, 0.3f, 0.0f) == 0.0f, "FOV moves off: no change");
		Check(kc::FovOffset(b, 0.4f, 1.0f) > 5.0f, "FOV wide in flight");
		Check(kc::FovOffset(b, 0.9f, 1.0f) < kc::FovOffset(b, 0.79f, 1.0f) - 5.0f, "FOV punches in at the arrival");
		kc::ShotPlan m = b;
		m.style = kc::Style::kMounted;
		Check(kc::FovOffset(m, 0.0f, 1.0f) == 0.0f && kc::FovOffset(m, 2.6f, 1.0f) < -12.0f, "wall camera starts at your FOV and zooms in");
	}
	{
		// the glide back: NLerp ends exactly at the target, goes the short way, stays normalized
		const kc::Quat a = kc::FromAngles({ 0.3f, 0.1f, 0.0f });
		const kc::Quat b = kc::FromAngles({ 2.0f, -0.2f, 0.1f });
		const kc::Quat e = kc::NLerp(a, b, 1.0f);
		Check(std::fabs(std::fabs(kc::QDot(e, b)) - 1.0f) < 1e-5f, "NLerp at 1 is the target");
		const kc::Quat s0 = kc::NLerp(a, b, 0.0f);
		Check(std::fabs(kc::QDot(s0, a) - 1.0f) < 1e-5f, "NLerp at 0 is the start");
		const kc::Quat nb{ -b.w, -b.x, -b.y, -b.z };
		const kc::Quat m1 = kc::NLerp(a, b, 0.5f), m2 = kc::NLerp(a, nb, 0.5f);
		Check(std::fabs(std::fabs(kc::QDot(m1, m2)) - 1.0f) < 1e-5f, "NLerp takes the short way (sign of the target doesn't matter)");
		Check(std::fabs(kc::QDot(m1, m1) - 1.0f) < 1e-5f, "NLerp stays normalized");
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

	// --- start on the killing shot: who's on the aim line, and will the shot kill
	{
		const V3 eye{ 0, 0, 120 };
		const V3 aim = Norm(V3{ 0, 1, 0 });
		Check(OnAimLine(eye, aim, { 0, 1000, 120 }, 40.0f), "target straight ahead is on the aim line");
		Check(OnAimLine(eye, aim, { 30, 1000, 120 }, 40.0f), "target just off the line, within its size, counts");
		Check(!OnAimLine(eye, aim, { 200, 1000, 120 }, 40.0f), "target well off the line doesn't");
		Check(!OnAimLine(eye, aim, { 0, -500, 120 }, 40.0f), "target behind you doesn't");
		Check(LikelyLethal(30.0f, 40.0f, 0.9f), "health below the damage you've been doing: lethal");
		Check(!LikelyLethal(80.0f, 40.0f, 0.9f), "health well above it: not lethal");
		Check(!LikelyLethal(30.0f, 0.0f, 0.9f), "no damage learned yet: no prediction");
		Check(!LikelyLethal(0.0f, 40.0f, 0.9f), "already dead: nothing to predict");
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

	// --- bullet shot: starts at the muzzle along the shot, ends beside the victim looking at them
	{
		ShotPlan p;
		p.eye = { 0, 0, 120 };
		p.aim = { 0, 2000, 100 };
		p.dir = Norm(p.aim - p.eye);
		p.radius = 40.0f;
		p.duration = 2.6f;
		PlanBullet(p, 1.0f);
		Check(p.travel >= 0.45f && p.travel <= 0.45f * p.duration + 1e-4f, "flight time in range");

		const Pose s = Evaluate(p, p.aim, 0.0f);
		Check(NearV(s.pos, p.eye + p.dir * 40.0f, 1e-3f), "flight starts at the muzzle");
		Near(s.ang.yaw, DirToAngles(p.dir).yaw, 1e-4, "flight starts looking along the shot");

		const Pose e = Evaluate(p, p.aim, p.travel);
		Check(NearV(e.pos, p.aim + p.rel, 1e-2f), "flight ends at the stop point");
		const Angles look = LookAt(e.pos, p.aim);
		Near(e.ang.yaw, look.yaw, 1e-3, "flight ends looking at the victim (yaw)");
		Near(e.ang.pitch, look.pitch, 1e-3, "flight ends looking at the victim (pitch)");
		Check(Len(e.pos - p.aim) > 80.0f, "camera stops short of the victim");
		Check(e.pos.x > 0.0f, "side +1 stops on the shot's right");

		// no jump where the flight hands over to circling
		const Pose a = Evaluate(p, p.aim, p.travel - 1e-4f);
		const Pose b = Evaluate(p, p.aim, p.travel + 1e-4f);
		Check(NearV(a.pos, b.pos, 1.0f), "flight hands over to circling smoothly (position)");
		Near(a.ang.roll, b.ang.roll, 1e-2, "flight hands over to circling smoothly (roll)");

		// the camera moves forward the whole flight (never backs up)
		float last = -1.0f;
		bool  forward = true;
		for (int i = 0; i <= 20; ++i) {
			const float along = Dot(Evaluate(p, p.aim, p.travel * i / 20.0f).pos - p.eye, p.dir);
			forward = forward && along >= last - 1e-3f;
			last = along;
		}
		Check(forward, "flight always moves toward the victim");

		// circling keeps roughly the same distance and keeps looking at the victim
		const float d0 = Len(Evaluate(p, p.aim, p.travel).pos - p.aim);
		const Pose  late = Evaluate(p, p.aim, p.duration);
		const float d1 = Len(late.pos - p.aim);
		Check(d1 < d0 && d1 > 0.8f * d0, "circling creeps in a little");
		Near(late.ang.yaw, LookAt(late.pos, p.aim).yaw, 1e-3, "circling looks at the victim");

		// the victim moves: the camera follows
		const V3 moved = p.aim + V3{ 50, 0, -40 };
		Check(NearV(Evaluate(p, moved, p.duration).pos - moved, late.pos - p.aim, 1e-2f), "camera follows the falling victim");
	}

	// --- orbit shot
	{
		ShotPlan p;
		p.aim = { 100, 100, 50 };
		p.radius = 40.0f;
		p.duration = 2.0f;
		PlanOrbit(p, 0.0f, -1.0f);
		const Pose s = Evaluate(p, p.aim, 0.0f);
		Check(s.pos.y > p.aim.y + 50.0f, "orbit heading 0 starts north of the victim");
		const Pose e = Evaluate(p, p.aim, p.duration);
		Check(!NearV(s.pos, e.pos, 1.0f), "orbit moves");
		Check(Finite(e.pos), "orbit pose is finite");
		Near(Standoff(5.0f), 90.0, 1e-4, "standoff never closer than 90");
		Near(Standoff(1000.0f), 420.0, 1e-4, "standoff never further than 420");
	}

	// --- overview: you and the victim both in the picture, camera off to the side and above
	{
		// how far off the view's centre a point is (radians)
		auto offCentre = [](const Pose& a_cam, const V3& a_point) {
			const V3 view = AnglesToDir(a_cam.ang);
			const V3 to = Norm(a_point - a_cam.pos);
			return std::acos(std::clamp(Dot(view, to), -1.0f, 1.0f));
		};
		for (const float span : { 150.0f, 600.0f, 1400.0f }) {
			ShotPlan p;
			p.eye = { 0, 0, 120 };
			p.aim = { 0, span, 90 };
			p.duration = 2.6f;
			PlanOverview(p, 1.0f, 1.0f, 0.45f, Deg2Rad(4.0f));
			for (const float t : { 0.0f, 1.3f, 2.6f }) {
				const Pose c = Evaluate(p, p.aim, t);
				Check(offCentre(c, p.eye) < Deg2Rad(33.0f), "overview keeps you in the picture");
				Check(offCentre(c, p.aim) < Deg2Rad(33.0f), "overview keeps the victim in the picture");
				Check(c.pos.z > p.eye.z, "overview looks down from above");
				Near(c.ang.roll, 0.0, 1e-6, "overview stays level");
			}
			Check(Evaluate(p, p.aim, 0.0f).pos.x > 0.0f, "side +1 stands on the shot's right");
			// still: it only drifts a little over the whole killcam
			const float moved = Len(Evaluate(p, p.aim, p.duration).pos - Evaluate(p, p.aim, 0.0f).pos);
			Check(moved < 0.2f * OverviewDistance(span), "overview stays nearly still");
		}
		// a long shot is centred toward the victim
		ShotPlan far;
		far.eye = { 0, 0, 120 };
		far.aim = { 0, 4000, 90 };
		PlanOverview(far, -1.0f, 1.0f, 0.45f, 0.0f);
		Check(OverviewCentre(far, far.aim).y > 2500.0f, "long shot: centred near the victim");
		Check(Evaluate(far, far.aim, 0.0f).pos.x < 0.0f, "side -1 stands on the shot's left");
		// smaller shot for tight spaces is closer
		ShotPlan tight = far;
		PlanOverview(tight, -1.0f, 0.4f, 0.2f, 0.0f);
		Check(Len(tight.rel) < Len(far.rel), "tight overview is closer");
	}

	// --- mounted camera: stays where it was put, turns to watch the victim fall
	{
		ShotPlan p;
		p.eye = { 0, 0, 120 };
		p.aim = { 0, 600, 90 };
		p.duration = 2.6f;
		const V3 mount{ 250, 700, 330 };
		PlanMounted(p, mount);
		const V3   fallen = p.aim + V3{ 30, 20, -70 };
		const Pose a = Evaluate(p, p.aim, 0.0f);
		const Pose b = Evaluate(p, fallen, 2.0f);
		Check(NearV(a.pos, mount, 1e-3f) && NearV(b.pos, mount, 1e-3f), "mounted camera doesn't move");
		Near(b.ang.yaw, LookAt(mount, fallen).yaw, 1e-4, "mounted camera turns to the victim");
		Check(b.ang.pitch > a.ang.pitch, "mounted camera tilts down as the victim falls");
		ShotPlan top = p;
		PlanMounted(top, p.aim + V3{ 0, 0, 300 });
		Check(Evaluate(top, p.aim, 0.0f).ang.pitch <= 1.45f + 1e-5f, "ceiling camera never looks straight down");
		Check(Finite(Evaluate(top, p.aim, 0.0f).pos), "ceiling camera pose is finite");
	}

	// --- witness: over the NPC's shoulder, tilted, looking at the victim; follows the NPC as they move
	{
		ShotPlan p;
		p.aim = { 0, 800, 90 };
		p.duration = 2.6f;
		p.dutch = 0.1f;
		const V3 head{ 300, 0, 120 };
		PlanWitness(p, head, 1.0f, false);
		const Pose s = Evaluate(p, p.aim, 0.0f);
		const V3   toVictim = Norm(p.aim - head);
		Check(Dot(s.pos - head, toVictim) < 0.0f, "over the shoulder: camera is behind the NPC");
		Check(Len(s.pos - head) < 80.0f && Len(s.pos - head) > 30.0f, "over the shoulder: close to their head");
		Near(s.ang.yaw, LookAt(s.pos, p.aim).yaw, 1e-4, "witness looks at the victim");
		Near(s.ang.roll, 0.1, 1e-6, "witness view is tilted (angled view)");
		const V3 right{ toVictim.y, -toVictim.x, 0.0f };
		Check(Dot(s.pos - head, right) > 0.0f, "side +1 is over the right shoulder");
		ShotPlan moved = p;
		moved.anchor = head + V3{ 100, 0, 0 };
		Check(NearV(Evaluate(moved, p.aim, 0.0f).pos - moved.anchor, s.pos - head, 15.0f), "camera follows the NPC");
		ShotPlan eyes = p;
		PlanWitness(eyes, head, 1.0f, true);
		const Pose e = Evaluate(eyes, p.aim, 0.0f);
		Check(Len(e.pos - head) < 15.0f && Dot(e.pos - head, toVictim) > 0.0f, "through their eyes: just in front of the face");
	}

	// --- death close-up: closer than the circling shot, pushes in, keeps looking at the body
	{
		ShotPlan p;
		p.aim = { 0, 0, 100 };
		p.radius = 45.0f;
		p.duration = 2.6f;
		p.dutch = 0.1f;
		PlanCloseUp(p, 0.0f, 1.0f, 0.1f);
		const Pose s = Evaluate(p, p.aim, 0.0f);
		const Pose e = Evaluate(p, p.aim, p.duration);
		Check(Len(s.pos - p.aim) < Standoff(p.radius), "close-up starts closer than the circling shot");
		Check(Len(e.pos - p.aim) < Len(s.pos - p.aim) * 0.8f, "close-up pushes in");
		Check(s.pos.z < p.aim.z, "close-up looks up from a little below");
		Near(e.ang.yaw, LookAt(e.pos, p.aim).yaw, 1e-3, "close-up keeps looking at the body");
		const V3 fallen = p.aim + V3{ 20, 10, -60 };
		Check(NearV(Evaluate(p, fallen, 1.0f).pos - fallen, Evaluate(p, p.aim, 1.0f).pos - p.aim, 1e-3f), "close-up follows the death animation");
	}

	// --- follow the projectile, then circle the victim without a jump
	{
		ShotPlan p;
		p.aim = { 0, 2000, 100 };
		p.spin = 0.6f;
		p.dutch = 0.1f;
		p.duration = 2.6f;
		PlanFollow(p, { 0, 500, 110 }, { 0, 1, 0 }, 60.0f, 1.0f);
		const Pose f = Evaluate(p, p.aim, 0.2f);
		Check(f.pos.y < 500.0f && f.pos.y > 400.0f, "follow: camera rides just behind the projectile");
		Near(f.ang.yaw, 0.0, 1e-4, "follow: camera looks along the flight");
		p.anchor = { 0, 1500, 105 };  // the plugin moves it every frame
		Check(Evaluate(p, p.aim, 0.5f).pos.y > 1400.0f, "follow: camera keeps up with the projectile");
		const Pose before = Evaluate(p, p.aim, 0.9f);
		FollowToOrbit(p, before.pos, p.aim, 0.9f);
		const Pose after = Evaluate(p, p.aim, 0.9f);
		Check(NearV(before.pos, after.pos, 1.0f), "follow -> circling: no jump in position");
		Near(Evaluate(p, p.aim, 1.5f).ang.yaw, LookAt(Evaluate(p, p.aim, 1.5f).pos, p.aim).yaw, 1e-3, "after the hit: looking at the victim");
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
		ShotPlan o;
		o.eye = { 0, 0, 120 };
		o.aim = { 0, 800, 90 };
		PlanOverview(o, 1.0f, 1.0f, 0.45f, 0.0f);
		Check(NearV(LookTarget(o, o.aim), OverviewCentre(o, o.aim), 1e-4f), "overview pulls in toward the shot's centre");
		ShotPlan b;
		b.eye = { 0, 0, 120 };
		b.aim = { 0, 2000, 90 };
		b.dir = Norm(b.aim - b.eye);
		PlanBullet(b, 1.0f);
		Check(InFlight(b, 0.1f) && !InFlight(b, b.travel + 0.01f), "nothing is fixed during the bullet flight");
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

	// --- camera shake presets: off is nothing, each preset moves, impact dies away, strength scales
	{
		const Angles off = Shake(0, 0.7f, 1.0f);
		Check(off.yaw == 0.0f && off.pitch == 0.0f && off.roll == 0.0f, "shake off does nothing");
		for (int preset = 1; preset <= 4; ++preset) {
			float maxAbs = 0.0f;
			for (int i = 0; i < 200; ++i) {
				const Angles a = Shake(preset, i * 0.01f, 1.0f);
				maxAbs = std::max({ maxAbs, std::fabs(a.yaw), std::fabs(a.pitch), std::fabs(a.roll) });
			}
			Check(maxAbs > 0.001f && maxAbs < 0.06f, "shake preset moves, but only a little");
		}
		Check(std::fabs(Shake(3, 2.0f, 1.0f).pitch) < 1e-4f, "impact shake has died away after 2 s");
		Near(Shake(1, 0.33f, 2.0f).yaw, 2.0 * Shake(1, 0.33f, 1.0f).yaw, 1e-6, "strength scales the shake");
		// distance setting
		ShotPlan o;
		o.radius = 40.0f;
		o.aim = { 0, 0, 0 };
		PlanOrbit(o, 0.0f, 1.0f);
		ShotPlan c = o;
		c.distScale = 0.5f;
		PlanOrbit(c, 0.0f, 1.0f);
		Check(Len(c.rel) < Len(o.rel) * 0.6f, "camera distance setting brings shots closer");
		ShotPlan v;
		v.eye = { 0, 0, 120 };
		v.aim = { 0, 3000, 90 };
		v.maxDist = 600.0f;
		PlanOverview(v, 1.0f, 1.0f, 0.45f, 0.0f);
		Check(Len(v.rel) < 700.0f, "overview never further back than the limit");
		ShotPlan sh;
		sh.aim = { 0, 800, 90 };
		PlanShoulder(sh, { 0, 0, 120 }, 1.0f, 70.0f);
		const Pose ps = Evaluate(sh, sh.aim, 0.0f);
		Check(ps.pos.y < 0.0f && Len(ps.pos - V3{ 0, 0, 120 }) < 90.0f, "over the shoulder: just behind your head");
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

	std::printf("\n%s (%d failure%s)\n", g_failures == 0 ? "ALL PASSED" : "FAILED", g_failures, g_failures == 1 ? "" : "s");
	return g_failures == 0 ? 0 : 1;
}
