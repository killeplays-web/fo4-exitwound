#pragma once
// EXIT WOUND - Small vector / quaternion / angle math for the killcam camera.
// Pure C++: no Fallout code, so it is unit-tested on its own (tests/test_shot.cpp).
//
// Fallout's world: +X east, +Y north, +Z up, distances in game units.
// A camera looks down its own local +Y axis, local +X is its right and local +Z its up.
// Yaw (heading) turns clockwise from north (+Y) toward east (+X), like Fallout's angle.z.
// Pitch > 0 looks down, like Fallout's angle.x. Roll turns the picture around the view axis.

#include <algorithm>
#include <cmath>

namespace kc
{
	constexpr float kPi = 3.14159265358979f;

	struct V3
	{
		float x{ 0.0f };
		float y{ 0.0f };
		float z{ 0.0f };

		constexpr V3() = default;
		constexpr V3(float a_x, float a_y, float a_z) :
			x(a_x), y(a_y), z(a_z) {}

		constexpr V3 operator+(const V3& o) const { return { x + o.x, y + o.y, z + o.z }; }
		constexpr V3 operator-(const V3& o) const { return { x - o.x, y - o.y, z - o.z }; }
		constexpr V3 operator*(float s) const { return { x * s, y * s, z * s }; }
		constexpr V3 operator-() const { return { -x, -y, -z }; }
		V3&          operator+=(const V3& o) { x += o.x; y += o.y; z += o.z; return *this; }
	};

	inline float Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
	inline V3    Cross(const V3& a, const V3& b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
	inline float Len(const V3& a) { return std::sqrt(Dot(a, a)); }
	inline float Len2D(const V3& a) { return std::hypot(a.x, a.y); }
	inline V3    Lerp(const V3& a, const V3& b, float t) { return a + (b - a) * t; }
	inline bool  Finite(const V3& a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

	inline V3 Norm(const V3& a, const V3& a_fallback = { 0.0f, 1.0f, 0.0f })
	{
		const float l = Len(a);
		return l > 1e-5f && std::isfinite(l) ? a * (1.0f / l) : a_fallback;
	}

	// turn a vector around the world's up axis, clockwise seen from above (same way as yaw)
	inline V3 RotateZ(const V3& v, float a_yaw)
	{
		const float s = std::sin(a_yaw), c = std::cos(a_yaw);
		return { v.x * c + v.y * s, -v.x * s + v.y * c, v.z };
	}

	inline float Clamp01(float t) { return std::clamp(t, 0.0f, 1.0f); }
	inline float Smooth(float t)
	{
		t = Clamp01(t);
		return t * t * (3.0f - 2.0f * t);
	}
	inline float EaseOutCubic(float t)
	{
		t = 1.0f - Clamp01(t);
		return 1.0f - t * t * t;
	}

	// shortest way from angle a to angle b
	inline float WrapPi(float a)
	{
		a = std::fmod(a + kPi, 2.0f * kPi);
		if (a < 0.0f) {
			a += 2.0f * kPi;
		}
		return a - kPi;
	}
	inline float LerpAngle(float a, float b, float t) { return a + WrapPi(b - a) * t; }

	struct Angles
	{
		float yaw{ 0.0f };    // radians, clockwise from north
		float pitch{ 0.0f };  // radians, > 0 = looking down
		float roll{ 0.0f };   // radians
	};

	inline Angles DirToAngles(const V3& a_dir)
	{
		const V3 d = Norm(a_dir);
		return { std::atan2(d.x, d.y), -std::asin(std::clamp(d.z, -1.0f, 1.0f)), 0.0f };
	}

	inline V3 AnglesToDir(const Angles& a)
	{
		const float cp = std::cos(a.pitch);
		return { std::sin(a.yaw) * cp, std::cos(a.yaw) * cp, -std::sin(a.pitch) };
	}

	inline Angles LookAt(const V3& a_from, const V3& a_to) { return DirToAngles(a_to - a_from); }

	inline Angles LerpAngles(const Angles& a, const Angles& b, float t)
	{
		return { LerpAngle(a.yaw, b.yaw, t), a.pitch + (b.pitch - a.pitch) * t, a.roll + (b.roll - a.roll) * t };
	}

	struct Quat
	{
		float w{ 1.0f };
		float x{ 0.0f };
		float y{ 0.0f };
		float z{ 0.0f };
	};

	inline Quat Mul(const Quat& a, const Quat& b)
	{
		return {
			a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z,
			a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
			a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
			a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w
		};
	}
	inline Quat  Conj(const Quat& q) { return { q.w, -q.x, -q.y, -q.z }; }

	// Follow a moving value with a critically damped spring: smooth at the start of a move, and it arrives
	// in about a_time seconds without the long slow creep at the end of an exponential ease. a_diff: target
	// minus current; a_vel: the spring's speed (kept between calls). Returns the step to add to current.
	inline float SmoothDampStep(float a_diff, float& a_vel, float a_time, float a_dt)
	{
		const float omega = 2.0f / std::max(0.01f, a_time);
		const float x = omega * a_dt;
		const float e = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);
		const float change = -a_diff;  // current - target
		const float temp = (a_vel + omega * change) * a_dt;
		a_vel = (a_vel - omega * temp) * e;
		const float next = (change + temp) * e;  // new current - target
		return next - change;                    // how far current moves (toward the target)
	}
	// a to b by a_t (0..1), the short way round, normalized (close enough to a slerp for camera moves)
	inline Quat NLerp(const Quat& a, const Quat& b, float a_t)
	{
		const float d = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
		const float s = d < 0.0f ? -1.0f : 1.0f;
		Quat        q{ a.w + (s * b.w - a.w) * a_t, a.x + (s * b.x - a.x) * a_t, a.y + (s * b.y - a.y) * a_t, a.z + (s * b.z - a.z) * a_t };
		const float n = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
		if (n < 1e-6f) {
			return b;
		}
		return { q.w / n, q.x / n, q.y / n, q.z / n };
	}
	inline float QDot(const Quat& a, const Quat& b) { return a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z; }
	inline Quat  AxisAngle(const V3& a_axis, float a_rad)
	{
		const float h = 0.5f * a_rad, s = std::sin(h);
		return { std::cos(h), a_axis.x * s, a_axis.y * s, a_axis.z * s };
	}
	inline V3 Rotate(const Quat& q, const V3& v)
	{
		const Quat p{ 0.0f, v.x, v.y, v.z };
		const Quat r = Mul(Mul(q, p), Conj(q));
		return { r.x, r.y, r.z };
	}

	// How Fallout's camera quaternions are laid out is checked against the game at runtime (see Calibrate in
	// the plugin), so this stays right even if the engine's convention is the mirror of the textbook one.
	struct Convention
	{
		bool conjugate{ false };  // the game stores the inverse rotation
		bool flipPitch{ false };  // the game's pitch turns the other way
		bool flipYaw{ false };    // the game's yaw turns the other way
	};

	// textbook version: maps the camera's local axes (X right, Y forward, Z up) into the world
	inline Quat FromAngles(const Angles& a, const Convention& c = {})
	{
		const float yaw = c.flipYaw ? -a.yaw : a.yaw;
		const float pitch = c.flipPitch ? -a.pitch : a.pitch;
		Quat q = Mul(Mul(AxisAngle({ 0, 0, 1 }, -yaw), AxisAngle({ 1, 0, 0 }, -pitch)), AxisAngle({ 0, 1, 0 }, a.roll));
		return c.conjugate ? Conj(q) : q;
	}

	// all 8 ways the game could lay out its quaternion
	inline Convention ConventionFromIndex(int i) { return { (i & 1) != 0, (i & 2) != 0, (i & 4) != 0 }; }

	// Which layout matches the game's own camera at these angles? Returns the index (0-7) and how well it
	// matched (1 = exact). Needs a pitch and yaw away from zero to tell the layouts apart.
	inline int BestConvention(const Angles& a_known, const Quat& a_game, float& a_match, float& a_second)
	{
		int best = 0;
		a_match = -1.0f;
		a_second = -1.0f;
		for (int i = 0; i < 8; ++i) {
			const float m = std::fabs(QDot(FromAngles(a_known, ConventionFromIndex(i)), a_game));
			if (m > a_match) {
				a_second = a_match;
				a_match = m;
				best = i;
			} else if (m > a_second) {
				a_second = m;
			}
		}
		return best;
	}
}
