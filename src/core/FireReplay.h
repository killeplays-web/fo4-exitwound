#pragma once

#include "Shot.h"
#include <array>
#include <cstdint>

// The replay uses a short, bounded history of local rotations. No game objects or events.
namespace kc::replay
{
	constexpr std::size_t joints = 9;
	using PoseKeys = std::array<Quat, joints>;

	// Rows of a rotation matrix. Engine padding and translations are never recorded.
	struct Basis
	{
		V3 x, y, z;
		bool valid() const
		{
			return std::abs(Dot(x,x)-1) < .01f && std::abs(Dot(y,y)-1) < .01f &&
			       std::abs(Dot(x,y)) < .01f && Len(Cross(x,y)-z) < .01f;
		}
		V3 local(V3 w) const { return x*w.x + y*w.y + z*w.z; }
	};

	// R0 transpose * Rt. Reject large swings (stance changes, reloading, etc.).
	inline bool delta(const Basis& a, const Basis& b, Quat& q)
	{
		if (!a.valid() || !b.valid()) return false;
		const V3 x = a.local({b.x.x,b.y.x,b.z.x});
		const V3 y = a.local({b.x.y,b.y.y,b.z.y});
		const V3 z = a.local({b.x.z,b.y.z,b.z.z});
		const float trace = x.x+y.y+z.z;
		if (trace < 2.88f) return false;
		const float s = 2.0f * std::sqrt(1.0f+trace);
		q = NLerp({}, {s*.25f,(y.z-z.y)/s,(z.x-x.z)/s,(x.y-y.x)/s}, 1.0f);
		return true;
	}

	inline Basis apply(const Basis& live, const Quat& d)
	{
		const Quat inv = Conj(d);
		return {Rotate(inv,live.x),Rotate(inv,live.y),Rotate(inv,live.z)};
	}

	using Bones = std::array<Basis,joints>;
	struct Clip
	{
		struct Key { float time{}; PoseKeys pose{}; };
		std::array<Key,24> keys{};
		Bones base{};
		std::size_t count{};
		bool motion{};
		bool rejected{};

		void clear() { count=0; motion=false; rejected=false; }
		void append(float t, const Bones& frame)
		{
			if (rejected || count == keys.size() || t < 0 || t > .225f) return;
			if (count && t-keys[count-1].time < .009f) return;
			if (!count) base=frame;
			Key& key=keys[count];
			key.time=t;
			for (std::size_t i=0; i<joints; ++i) {
				if (!delta(base[i], frame[i], key.pose[i])) {
					rejected=true;
					return;
				}
				if (key.pose[i].w < .99998f) motion=true;
			}
			++count;
		}
		bool ready() const
		{
			return !rejected && motion && count>=3 && keys[0].time<=.06f &&
			       keys[count-1].time-keys[0].time >= .04f;
		}
		PoseKeys sample(float u) const
		{
			PoseKeys out{};
			if (!ready() || !(u>0 && u<1)) return out;
			const float t=keys[0].time+(keys[count-1].time-keys[0].time)*Clamp01(u/.82f);
			std::size_t n=1;
			while (n+1<count && keys[n].time<t) ++n;
			const Key& a=keys[n-1];
			const Key& b=keys[n];
			const float blend=Clamp01((t-a.time)/(b.time-a.time));
			const float weight=Smooth(u/.10f)*Smooth((1-u)/.34f);
			for (std::size_t i=0; i<joints; ++i)
				out[i]=NLerp({}, NLerp(a.pose[i],b.pose[i],blend),weight);
			return out;
		}
	};

	// A brief compression into the shoulder, followed by a much slower recovery.
	inline float kick(float u)
	{
		if (!(u>0 && u<1)) return 0;
		return .072f*Smooth(u/.20f)*Smooth((1-u)/.80f);
	}

	inline bool recent(long long now, long long hit, long long press)
	{
		return hit>0 && now>=hit && now-hit<=850 && (!press || press<=hit);
	}
	inline Pose camera(V3 head, V3 forward, float side, float u)
	{
		const V3 right{forward.y,-forward.x,0};
		const V3 aim=head+forward*23.f-V3{0,0,13};
		const auto pos=head+right*(side*(90.f-6.f*Smooth(u)))-forward*34.f-V3{0,0,9};
		return {pos,LookAt(pos,aim)};
	}
}
