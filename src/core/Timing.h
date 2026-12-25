#pragma once
// EXIT WOUND - Dynamic timing: how fast the game runs while a real bullet flies, and when a death is over.
// Pure C++ (no Fallout code), unit-tested in tests/test_shot.cpp.

#include "KMath.h"

namespace kc
{
	// Game speed that makes a bullet with a_eta GAME seconds left arrive in about a_realLeft REAL seconds.
	// Whatever a ballistics mod does to the bullet's speed, the flight on screen stays about the same length.
	inline float FlightSpeed(float a_eta, float a_realLeft, float a_max)
	{
		constexpr float kMin = 0.002f;
		if (!std::isfinite(a_eta) || a_eta <= 0.0f) {
			return std::max(kMin, a_max);
		}
		return std::clamp(a_eta / std::max(0.25f, a_realLeft), kMin, std::max(kMin, a_max));
	}

	// With your controls kept, the flight never slows the game so far that you stop moving (1%, as before),
	// and while you hold the trigger it stays at the killcam's slow motion so your weapon keeps cycling.
	inline float ControlFloor(float a_speed, bool a_keepControl, bool a_firing, float a_slow)
	{
		if (!a_keepControl) {
			return a_speed;
		}
		return std::max(a_speed, a_firing ? a_slow : 0.01f);
	}

	// The flight path retraced after the hit: longer for distant shots and slower bullets.
	// a_speed: game units per second, 0 = hitscan / unknown.
	inline float RetraceTime(float a_dist, float a_speed)
	{
		const float base = a_dist / 3500.0f;
		const float slow = a_speed > 0.0f ? std::clamp(std::sqrt(12000.0f / a_speed), 0.75f, 2.0f) : 1.0f;
		return std::clamp(base * slow, 0.45f, 1.6f);
	}

	// Is the death over? Watches many points of the skeleton, so it works with any death animation mod:
	// someone on their knees clutching a wound has a still torso but moving arms and head.
	class SettleTracker
	{
	public:
		static constexpr int   kPoints = 26;
		static constexpr float kStillSpeed = 14.0f;    // game units per game second
		static constexpr float kWindow = 0.05f;        // game seconds per measurement
		static constexpr float kMinWatch = 1.0f;       // never over sooner than this after dying starts
		static constexpr float kQuietDead = 0.4f;      // still this long, and the game says they're dead
		static constexpr float kQuietUnsure = 1.5f;    // still this long without that (an animation may pause)

		// a_points: kPoints positions, non-finite = not there (missing, or blown off)
		void Update(const V3* a_points, float a_gameDt)
		{
			if (!(a_gameDt > 0.0f)) {
				return;
			}
			_age += a_gameDt;
			_window += a_gameDt;
			if (_have && _window < kWindow) {
				return;
			}
			float fastest = 0.0f;
			int   seen = 0;
			for (int i = 0; i < kPoints; ++i) {
				if (_have && Finite(a_points[i]) && Finite(_last[i])) {
					fastest = std::max(fastest, Len(a_points[i] - _last[i]) / _window);
					++seen;
				}
				_last[i] = a_points[i];
			}
			if (seen > 0) {
				_quiet = fastest < kStillSpeed ? _quiet + _window : 0.0f;
			}
			_have = true;
			_window = 0.0f;
		}

		bool Settled(bool a_confirmedDead) const
		{
			return _age >= kMinWatch && _quiet >= (a_confirmedDead ? kQuietDead : kQuietUnsure);
		}

	private:
		V3    _last[kPoints]{};
		bool  _have{ false };
		float _age{ 0.0f };
		float _window{ 0.0f };
		float _quiet{ 0.0f };
	};
}
