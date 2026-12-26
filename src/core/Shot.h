#pragma once
// EXIT WOUND - Fixed-angle victim and wound framing.
#include "KMath.h"

namespace kc
{
	// Reject a single bad skeleton sample. Two nearby samples after a large
	// displacement mean that the body really moved. Bound lag during fast falls.
	struct FocusTracker
	{
		V3 pending{};
		bool waiting{};

		V3 Update(V3 current, V3 sample, float size, float dt)
		{
			if (!Finite(sample)) {
				waiting = false;
				return current;
			}
			const float jump = std::max(250.0f, 3.0f * size);
			if (Len(sample - current) > jump && (!waiting || Len(sample - pending) > jump)) {
				pending = sample;
				waiting = true;
				return current;
			}
			waiting = false;
			const V3 lag = (current - sample) * std::exp(-12.0f * std::max(0.0f, dt));
			const float limit = std::clamp(size * 0.3f, 10.0f, 35.0f);
			return sample + lag * (limit / std::max(limit, Len(lag)));
		}
	};

	struct ShotPlan
	{
		V3 aim;
		float radius{ 40.0f };
		float duration{ 2.2f };
		float minDist{ 0.0f };
		V3 rel;       // chosen once, in world space
		Angles view;  // never follows the rotation of a bone
	};

	struct Pose
	{
		V3 pos;
		Angles ang;
	};

	// how far from the victim the camera stops: bigger victims, further away
	inline float Standoff(float a_radius) { return std::clamp(a_radius * 2.6f, 90.0f, 420.0f); }

	// A single heading for the entire shot. Leave room above a fallen
	// victim so the lens can stay clear of the floor without pitching.
	inline void PlanFixed(ShotPlan& p, float heading, float scale)
	{
		const float back = std::max(p.minDist, Standoff(p.radius) * scale);
		p.rel = { std::sin(heading) * back, std::cos(heading) * back, std::max(26.0f, 0.35f * back) };
		p.view = DirToAngles(-p.rel);
	}

	inline Pose Evaluate(const ShotPlan& plan, const V3& target)
	{
		return { target + plan.rel, plan.view };
	}

	// A missing or detached limb should never take the camera away from the victim.
	inline V3 SelectFocus(const V3& torso, const V3* wound, float radius)
	{
		return wound && Finite(*wound) && Len(*wound - torso) <= 1.3f * radius + 40.0f ? *wound : torso;
	}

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

	// Collision can translate the lens, but must never rotate it.
	inline Pose KeepAboveFloor(Pose pose, float minZ)
	{
		if (std::isfinite(minZ)) {
			pose.pos.z = std::max(pose.pos.z, minZ);
		}
		return pose;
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
