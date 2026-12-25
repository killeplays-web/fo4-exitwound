#pragma once
// EXIT WOUND - Killcam choreography: where the camera is and where it looks, at any moment of a shot.
// Pure C++ (no Fallout code), unit-tested in tests/test_shot.cpp.
//
// One camera: it flies the bullet's path (or rides behind the real projectile), then circles the victim.
// Melee, close kills and Bullet flight off only circle.

#include "KMath.h"

namespace kc
{
	enum class Style : int
	{
		kBullet = 0,  // fly the bullet's path, then circle the victim
		kOrbit = 1,   // circle the victim only
		kFollow = 7,    // chasing the real projectile (start on the killing shot), then circling the victim
	};

	struct ShotPlan
	{
		Style style{ Style::kBullet };
		V3    eye;              // where the shot came from (your camera)
		V3    dir;              // direction of the shot (unit)
		V3    aim;              // the victim's centre when the killcam starts
		float radius{ 40.0f };  // the victim's size (bounding sphere radius, game units)
		float duration{ 2.6f }; // real seconds
		float travel{ 0.0f };   // real seconds of bullet flight (bullet style), worked out by Plan()
		V3    rel;              // camera offset from the victim when the circling starts
		float orbitSign{ 1.0f };   // +1 clockwise, -1 counter-clockwise (seen from above)
		float orbitSpeed{ 0.35f }; // radians per real second
		float dutch{ 0.10f };      // camera tilt while circling (radians)
		float spin{ 0.6f };        // bullet roll at the muzzle (radians), fades out during the flight
		float distScale{ 1.0f };   // camera distance setting (1 = normal), applied to every moving shot
		float shoulderBack{ 48.0f };  // follow: how far behind the projectile
		V3    anchor;              // follow: the projectile, updated every frame
		float minDist{ 0.0f };     // the camera never comes closer than this to what it films (0: no limit), so it can't end up inside the body
	};

	struct Pose
	{
		V3     pos;
		Angles ang;
	};

	// how far from the victim the camera stops: bigger victims, further away
	inline float Standoff(float a_radius) { return std::clamp(a_radius * 2.6f, 90.0f, 420.0f); }

	// Keep an offset from the victim at least a_min long (same direction). Used for every shot that stands
	// near the victim, so the camera can't be inside the body, whatever the shot, the push-in or a wall
	// squeezing it does.
	inline V3 KeepOutside(const V3& a_rel, float a_min)
	{
		const float l = Len(a_rel);
		if (a_min <= 0.0f || l >= a_min) {
			return a_rel;
		}
		return l > 1e-3f ? a_rel * (a_min / l) : V3{ 0.0f, -a_min, 0.0f };
	}

	// Bullet style: fill in the flight time and where the camera pulls up beside the victim.
	// a_side: +1 = stop on the shot's right, -1 = left (the plugin picks the side that has a clear view).
	inline void PlanBullet(ShotPlan& p, float a_side)
	{
		p.style = Style::kBullet;
		p.dir = Norm(p.dir, Norm(p.aim - p.eye));
		const float dist = Len(p.aim - p.eye);
		// long shots fly a bit longer, but never more than 45% of the killcam
		p.travel = std::clamp(dist / 3500.0f, 0.45f, 1.1f);
		p.travel = std::min(p.travel, 0.45f * p.duration);
		const V3    flat = Norm({ p.dir.x, p.dir.y, 0.0f });
		const V3    right{ flat.y, -flat.x, 0.0f };
		const float s = Standoff(p.radius) * p.distScale;
		p.rel = -p.dir * s + right * (a_side * 0.45f * s) + V3{ 0, 0, 0.15f * s };
		p.orbitSign = a_side;
	}

	// Orbit style: start at this heading around the victim (radians, like yaw: 0 = north of the victim).
	inline void PlanOrbit(ShotPlan& p, float a_heading, float a_sign)
	{
		p.style = Style::kOrbit;
		p.travel = 0.0f;
		const float s = Standoff(p.radius) * p.distScale;
		p.rel = V3{ std::sin(a_heading), std::cos(a_heading), 0.0f } * s + V3{ 0, 0, 0.25f * s };
		p.orbitSign = a_sign;
	}

	// Follow the projectile: the plugin keeps anchor (the projectile) and dir (its flight direction) up to
	// date every frame; the camera rides a_chase units behind it, a little above, rolling like the bullet.
	inline void PlanFollow(ShotPlan& p, const V3& a_projectile, const V3& a_dir, float a_chase, float a_side)
	{
		p.style = Style::kFollow;
		p.travel = 0.0f;
		p.anchor = a_projectile;
		p.dir = Norm(a_dir, p.dir);
		p.shoulderBack = a_chase;
		p.orbitSign = a_side;
	}

	// The projectile has hit (or is gone): carry on circling the victim from where the camera is now, at shot
	// time a_t, so there's no jump.
	inline void FollowToOrbit(ShotPlan& p, const V3& a_camNow, const V3& a_aimNow, float a_t)
	{
		p.style = Style::kBullet;
		p.travel = a_t;
		p.rel = a_camNow - a_aimNow;
		if (Len(p.rel) < 60.0f) {
			p.rel = Norm(p.rel, V3{ 0, -1, 0 }) * 60.0f;  // right on the victim: step back a little
		}
	}

	// The camera at real time a_t (seconds since the killcam started). a_aimNow: the victim's centre now
	// (they move: falling, ragdolling), smoothed by the plugin.
	inline Pose Evaluate(const ShotPlan& p, const V3& a_aimNow, float a_t)
	{
		Pose out;
		if (p.style == Style::kBullet && a_t < p.travel) {
			const float u = Clamp01(a_t / p.travel);
			const float e = EaseOutCubic(u);
			const V3    start = p.eye + p.dir * 40.0f;
			const V3    stop = a_aimNow + KeepOutside(p.rel, p.minDist);
			out.pos = Lerp(start, stop, e);
			// look along the bullet at first, then turn onto the victim as the camera pulls up
			const Angles along = DirToAngles(p.dir);
			const Angles onto = LookAt(out.pos, a_aimNow);
			out.ang = LerpAngles(along, onto, Smooth(u * 1.3f));
			out.ang.roll = p.spin * p.orbitSign * (1.0f - e) + p.dutch * p.orbitSign * Smooth(u);
			return out;
		}
		if (p.style == Style::kFollow) {
			out.pos = p.anchor - p.dir * p.shoulderBack + V3{ 0, 0, 0.12f * p.shoulderBack };
			out.ang = DirToAngles(p.dir);
			out.ang.roll = p.spin * p.orbitSign * std::exp(-1.5f * a_t) + p.dutch * p.orbitSign * (1.0f - std::exp(-1.5f * a_t));
			return out;
		}
		// circling: turn the starting offset around the victim, easing in so it carries on from the flight,
		// and creep in a little closer
		const float t = a_t - (p.style == Style::kBullet ? p.travel : 0.0f);
		const float rest = std::max(0.001f, p.duration - (p.style == Style::kBullet ? p.travel : 0.0f));
		const float k = Clamp01(t / rest);
		const float turn = p.orbitSign * p.orbitSpeed * (t - 0.25f * rest * k * k);  // slows towards the end
		const float push = 1.0f - 0.12f * Smooth(k);
		V3          rel = RotateZ(p.rel, turn);
		rel = KeepOutside({ rel.x * push, rel.y * push, rel.z }, p.minDist);
		out.pos = a_aimNow + rel;
		out.ang = LookAt(out.pos, a_aimNow);
		out.ang.roll = p.dutch * p.orbitSign;
		return out;
	}

	// What the camera looks at (and moves toward when a wall is in the way).
	inline V3 LookTarget(const ShotPlan&, const V3& a_aimNow) { return a_aimNow; }

	// Is the camera still flying the bullet's path? (Nothing to fix there: the bullet got through.)
	inline bool InFlight(const ShotPlan& p, float a_t) { return p.style == Style::kBullet && a_t < p.travel; }

	// Wall in the way: how much of the way out to the camera it can stay (1 = all of it), given that the
	// first wall is a_free units out from the target. The camera stops a_pad units in front of the wall,
	// and never closer than a_minFrac of the way.
	inline float WallScale(float a_free, float a_len, float a_pad = 15.0f, float a_minFrac = 0.15f)
	{
		if (a_len < 1.0f || a_free >= a_len) {
			return 1.0f;
		}
		return std::clamp((a_free - a_pad) / a_len, a_minFrac, 1.0f);
	}

	// Moving toward that: in quickly when a wall comes, back out slowly when it's gone (like Fallout's own
	// third person camera), so it never pops.
	inline float FollowScale(float a_current, float a_wanted, float a_dt)
	{
		const float rate = a_wanted < a_current ? 18.0f : 2.5f;
		return a_current + (a_wanted - a_current) * (1.0f - std::exp(-rate * std::max(0.0f, a_dt)));
	}

	// Apply it: the camera slides toward what it looks at, so the view direction doesn't change.
	inline Pose PullIn(const Pose& a_pose, const V3& a_target, float a_scale)
	{
		Pose out = a_pose;
		out.pos = a_target + (a_pose.pos - a_target) * a_scale;
		return out;
	}

	// ---- the floor
	// The camera stands at least this far above the floor (the lens' near plane and the eye's own height).
	constexpr float kFloorClearance = 22.0f;

	// The floor height the camera keeps above: up quickly (never let it sink into the floor), down slowly
	// (a ragdoll or debris under the ray must not make the camera bob).
	inline float FloorFollow(float a_current, float a_wanted, float a_dt)
	{
		const float rate = a_wanted > a_current ? 25.0f : 3.0f;
		return a_current + (a_wanted - a_current) * (1.0f - std::exp(-rate * std::max(0.0f, a_dt)));
	}

	// The camera can't go lower than a_minZ: it is lifted (the height only, so it moves smoothly as the
	// floor height does) and turned to keep looking at a_target. Not for the fixed wall/ceiling camera, and
	// not turned while the camera flies the bullet's path or chases the projectile (their view direction is
	// the bullet's).
	inline Pose KeepAboveFloor(const ShotPlan& p, const Pose& a_pose, const V3& a_target, float a_minZ, bool a_inFlight)
	{
		Pose out = a_pose;
		if (!std::isfinite(a_minZ) || !(out.pos.z < a_minZ)) {
			return out;
		}
		out.pos.z = a_minZ;
		if (!a_inFlight && p.style != Style::kFollow) {
			const Angles look = LookAt(out.pos, a_target);
			out.ang.yaw = look.yaw;
			out.ang.pitch = look.pitch;
		}
		return out;
	}

	// Widescreen bars: picture shapes to choose from (0 = 2.39:1 cinema, 1 = 2.00:1, 2 = 1.85:1)
	inline float BarShape(int a_index)
	{
		static constexpr float kShapes[] = { 2.39f, 2.0f, 1.85f };
		return kShapes[std::clamp(a_index, 0, 2)];
	}

	// Each bar's height (fraction of the screen's height) so that the picture between them has the shape
	// a_want on a screen of shape a_screen. Screens already that wide or wider get no bars.
	inline float BarFraction(float a_screen, float a_want)
	{
		if (a_screen <= 0.0f || a_want <= 0.0f || a_screen >= a_want) {
			return 0.0f;
		}
		return 0.5f * (1.0f - a_screen / a_want);
	}

	// Camera shake presets: angle offsets (radians) at real time a_t. Deterministic sums of sines, so they're
	// smooth at any frame rate. 0 off, 1 handheld, 2 idle sway (a slow, wandering drift like an idle
	// camera breathing), 3 impact (a hit at the start that dies away), 4 handheld + impact.
	inline Angles Shake(int a_preset, float a_t, float a_strength)
	{
		constexpr float d = kPi / 180.0f;
		constexpr float w = 2.0f * kPi;
		Angles      o;
		if (a_preset == 1 || a_preset == 4) {
			o.yaw += 0.35f * d * (std::sin(w * 1.3f * a_t) + 0.5f * std::sin(w * 2.9f * a_t + 1.0f));
			o.pitch += 0.30f * d * (std::sin(w * 1.7f * a_t + 2.0f) + 0.5f * std::sin(w * 3.4f * a_t));
			o.roll += 0.25f * d * std::sin(w * 1.1f * a_t + 0.5f);
		}
		if (a_preset == 2) {
			o.yaw += d * (1.0f * std::sin(w * 0.21f * a_t) + 0.4f * std::sin(w * 0.37f * a_t + 2.0f));
			o.pitch += d * 0.6f * std::sin(w * 0.29f * a_t + 1.0f);
			o.roll += d * 0.5f * std::sin(w * 0.17f * a_t + 0.5f);
		}
		if (a_preset == 3 || a_preset == 4) {
			const float amp = 2.5f * d * std::exp(-5.0f * a_t);
			o.pitch += amp * std::sin(w * 9.0f * a_t);
			o.yaw += 0.6f * amp * std::sin(w * 7.0f * a_t + 1.3f);
		}
		o.yaw *= a_strength;
		o.pitch *= a_strength;
		o.roll *= a_strength;
		return o;
	}

	// ---- start on the killing shot
	// Is a target (centre a_centre, size a_radius) on your aim line from a_eye along a_dir (unit)? In front of
	// you, and no further off the line than its own size (a little more for small, far targets).
	inline bool OnAimLine(const V3& a_eye, const V3& a_dir, const V3& a_centre, float a_radius)
	{
		const V3    to = a_centre - a_eye;
		const float along = Dot(to, a_dir);
		if (along <= 0.0f) {
			return false;
		}
		const float off = Len(to - a_dir * along);
		return off <= a_radius * 1.15f + along * 0.01f;
	}

	// Will a shot that does about a_damage (the damage your recent hits with this weapon did) kill a target
	// with a_health left? a_margin < 1 makes it careful (0.9: only if 90% of that damage is already enough).
	inline bool LikelyLethal(float a_health, float a_damage, float a_margin)
	{
		return a_health > 0.0f && a_damage > 0.0f && a_health <= a_damage * a_margin;
	}

	// Field of view during the killcam, in degrees added to the game's (negative: zoomed in), at shot time
	// a_t: wide in flight with a punch in at arrival, a slow push in while circling.
	// a_strength: 0 off, 1 normal. Always within -25..+25 degrees.
	inline float FovOffset(const ShotPlan& p, float a_t, float a_strength)
	{
		if (a_strength <= 0.0f) {
			return 0.0f;
		}
		const float d = std::max(0.1f, p.duration);
		const float k = Smooth(a_t / d);  // 0..1 over the shot
		float       f = 0.0f;
		auto        arrival = [&](float a_arrive) {
            // wide in flight (eased in over the first 0.15 s), then a quick punch in at the arrival that settles
            const float in = Smooth(a_t / 0.15f);
            if (a_t < a_arrive) {
                return 14.0f * in * (1.0f - 0.3f * Smooth(a_t / std::max(0.05f, a_arrive)));
            }
            const float u = a_t - a_arrive;
            const float punch = -12.0f * std::exp(-u / 0.3f) * Smooth(u / 0.1f);
            const float from = 14.0f * 0.7f * std::exp(-u / 0.08f);
            return from + punch - 4.0f * Smooth(u / 0.6f);
		};
		switch (p.style) {
		case Style::kBullet:
			f = p.travel > 0.0f ? arrival(p.travel) : -4.0f * k;
			break;
		case Style::kFollow:
			f = 14.0f * Smooth(a_t / 0.15f);
			break;
		case Style::kOrbit:
			f = -6.0f * k;
			break;
		}
		// the first 0.12 s ease in from the game's own view (except the flight, which has its own)
		if (p.style != Style::kBullet && p.style != Style::kFollow) {
			f *= Smooth(a_t / 0.12f);
		}
		return std::clamp(f * a_strength, -25.0f, 25.0f);
	}

	// Game speed during the killcam: a_slow (e.g. 0.08) the whole time, easing back to a_base (the speed
	// before the killcam, usually 1) over the last a_rampOut seconds.
	inline float TimeScale(float a_t, float a_duration, float a_slow, float a_base, float a_rampOut = 0.35f)
	{
		const float slow = std::min(a_slow, a_base);
		const float rampStart = std::max(0.0f, a_duration - a_rampOut);
		if (a_t <= rampStart) {
			return slow;
		}
		const float k = Smooth((a_t - rampStart) / std::max(0.001f, a_rampOut));
		return slow + (a_base - slow) * k;
	}
}
