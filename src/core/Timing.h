#pragma once
// EXIT WOUND - Detect when the victim's body has settled.
#include "KMath.h"

namespace kc
{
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
