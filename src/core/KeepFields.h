#pragma once
// EXIT WOUND - keeping and putting back plain data members of an object whose layout we can't check here.
//
// KeepMember(list, object, member) saves a member only when the object really has it (and it's plain data),
// so a name that doesn't exist in the game headers simply isn't kept and the code still compiles. The saved
// bytes are written back to the same place by Put(). No engine types in here: it's unit tested on its own
// (tests/test_shot.cpp).

#include <array>
#include <cstddef>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace kc
{
	struct KeptField
	{
		void*                  addr{ nullptr };
		std::size_t            size{ 0 };
		std::array<std::byte, 32> bytes{};
		const char*            name{ "" };
	};

	using KeptFields = std::vector<KeptField>;

	template <class T>
	inline void KeepBytes(KeptFields& a_list, T& a_member, const char* a_name)
	{
		static_assert(sizeof(T) <= 32, "KeepMember is for small plain data");
		KeptField f;
		f.addr = static_cast<void*>(&a_member);
		f.size = sizeof(T);
		f.name = a_name;
		std::memcpy(f.bytes.data(), static_cast<const void*>(&a_member), sizeof(T));
		a_list.push_back(f);
	}

	// Write everything kept back where it came from. Returns how many fields actually differed.
	inline int Put(const KeptFields& a_list)
	{
		int changed = 0;
		for (const auto& f : a_list) {
			if (f.addr && std::memcmp(f.addr, f.bytes.data(), f.size) != 0) {
				std::memcpy(f.addr, f.bytes.data(), f.size);
				++changed;
			}
		}
		return changed;
	}

	inline std::string Names(const KeptFields& a_list)
	{
		std::string s;
		for (const auto& f : a_list) {
			s += s.empty() ? "" : ", ";
			s += f.name;
		}
		return s.empty() ? "none" : s;
	}
}

// Keep a_obj.a_name if (and only if) it exists, is accessible, small and trivially copyable.
// a_obj must be a *dependent* expression (a parameter of a function template), which is what makes the
// check a compile-time "does it have this member" instead of an error.
#define EW_KEEP_MEMBER(a_list, a_obj, a_name)                                                                 \
	do {                                                                                                       \
		if constexpr (requires { (a_obj).a_name; }) {                                                          \
			using EW_T = std::remove_cvref_t<decltype((a_obj).a_name)>;                                        \
			if constexpr (std::is_trivially_copyable_v<EW_T> && sizeof(EW_T) <= 32) {                          \
				::kc::KeepBytes(a_list, (a_obj).a_name, #a_name);                                              \
			}                                                                                                  \
		}                                                                                                      \
	} while (0)
