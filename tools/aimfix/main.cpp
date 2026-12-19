// CombatAimFix - stops a combat cleanup crash (Fallout4.exe+E6DCF9, CombatProjectileAimController's destructor).
//
// A projectile aim controller (an NPC aiming a gun, e.g. a companion) holds a counted pointer to a scene node at
// +0xB8, a weapon's "ProjectileNode". Sometimes that node is freed while the controller still points at it (the
// weapon's 3D is torn down mid-fight). When combat ends the controller releases the node again: its memory now
// holds something else and the game crashes.
//
// The controller is given that node when it is created: the gun combat context asks a lookup
// (Fallout4.exe+C82B60, called at +86D0BA) for the actor's weapon muzzle node and passes it to the controller's
// constructor (+E68D60), which keeps it and copies its name. That lookup can return a node that is already freed,
// and copying its name crashes (Fallout4.exe+167C39E). The constructor handles "no node" fine.
//
// So, two guards:
//  - at creation: a dead node returned by that lookup is replaced by "no node";
//  - at cleanup: a dead node still held at +0xB8 is cleared before the destructor runs (which also runs under an
//    access-violation guard as a backstop).
// A node counts as dead when its vtable is no longer a real one (inside the game or a DLL) or its reference count
// is 0. Found with AimWatch (this repo's tools/aimwatch). Fallout 4 1.11.240.
// Log: Documents\My Games\Fallout4\F4SE\CombatAimFix.log

#include <RE/Fallout.h>
#include <F4SE/F4SE.h>
#include <REX/W32/KERNEL32.h>

#include <atomic>
#include <cstring>

#include <excpt.h>

namespace
{
	using Dtor_t = void* (*)(void*, std::uint32_t);

	constexpr std::size_t kNodeSlot = 0xB8;  // CombatProjectileAimController: NiPointer<NiNode>

	std::uintptr_t             g_original{ 0 };
	std::atomic<std::uint32_t> g_cleared{ 0 };
	std::atomic<std::uint32_t> g_guarded{ 0 };

	bool SafeRead(std::uintptr_t a_addr, std::uintptr_t& a_out)
	{
		__try {
			a_out = *reinterpret_cast<const volatile std::uintptr_t*>(a_addr);
			return true;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}

	bool InImage(std::uintptr_t a_addr)
	{
		REX::W32::MEMORY_BASIC_INFORMATION mbi{};
		return REX::W32::VirtualQuery(reinterpret_cast<const void*>(a_addr), &mbi, sizeof(mbi)) && mbi.state == REX::W32::MEM_COMMIT &&
		       mbi.type == 0x1000000u;  // MEM_IMAGE: inside the game or a DLL
	}

	// a live object's vtable lies in a loaded image and is preceded by an RTTI locator there too, and a live
	// reference counted object has a count above 0
	bool LooksAlive(std::uintptr_t a_obj)
	{
		std::uintptr_t vt = 0, col = 0, counted = 0;
		if (!SafeRead(a_obj, vt) || !InImage(vt) || !SafeRead(vt - 8, col) || !InImage(col) || !SafeRead(a_obj + 8, counted)) {
			return false;
		}
		const auto refs = static_cast<std::uint32_t>(counted);  // NiRefObject::refCount at +8
		return refs > 0 && refs < 0x100000;
	}

	// ---- at creation: the muzzle node lookup ----
	constexpr std::uintptr_t kLookupCall = 0x86D0BA;  // call Fallout4.exe+C82B60 (actor, slot) -> NiNode*
	constexpr std::uintptr_t kLookup = 0xC82B60;

	using Lookup_t = void* (*)(void*, std::uint32_t);
	std::uintptr_t             g_lookup{ 0 };
	std::atomic<std::uint32_t> g_refused{ 0 };

	void* HookedLookup(void* a_actor, std::uint32_t a_slot)
	{
		void* node = reinterpret_cast<Lookup_t>(g_lookup)(a_actor, a_slot);
		if (node && !LooksAlive(reinterpret_cast<std::uintptr_t>(node))) {
			if (g_refused.fetch_add(1) < 50) {
				REX::INFO("a new aim controller was about to get a freed weapon node: given none instead (crash avoided, {} so far)",
					g_refused.load());
			}
			return nullptr;
		}
		return node;
	}

	void InstallLookup()
	{
		const auto base = REX::FModule::GetExecutingModule().GetBaseAddress();
		const auto site = base + kLookupCall;
		const auto* code = reinterpret_cast<const std::uint8_t*>(site);
		std::int32_t rel = 0;
		std::memcpy(&rel, code + 1, sizeof(rel));
		if (code[0] != 0xE8 || site + 5 + static_cast<std::intptr_t>(rel) != base + kLookup) {
			REX::WARN("creation guard not installed: the game code at +{:X} is not the expected call (other game version?)", kLookupCall);
			return;
		}
		g_lookup = REL::GetTrampoline().write_call<5>(site, &HookedLookup);
		REX::INFO("creation guard installed (+{:X})", kLookupCall);
	}

	bool GuardedDtor(void* a_this, std::uint32_t a_flags)
	{
		__try {
			reinterpret_cast<Dtor_t>(g_original)(a_this, a_flags);
			return true;
		} __except (EXCEPTION_EXECUTE_HANDLER) {
			return false;
		}
	}

	void* HookedDtor(void* a_this, std::uint32_t a_flags)
	{
		const auto     obj = reinterpret_cast<std::uintptr_t>(a_this);
		std::uintptr_t node = 0;
		if (SafeRead(obj + kNodeSlot, node) && node && !LooksAlive(node)) {
			*reinterpret_cast<std::uintptr_t*>(obj + kNodeSlot) = 0;  // the controller's own member: it is being destroyed
			if (g_cleared.fetch_add(1) < 50) {
				REX::INFO("cleared a freed weapon node from an aim controller (crash avoided, {} so far)", g_cleared.load());
			}
		}
		if (!GuardedDtor(a_this, a_flags)) {
			if (g_guarded.fetch_add(1) < 50) {
				REX::WARN("an aim controller's cleanup faulted; the crash was blocked and the controller left in memory");
			}
		}
		return a_this;
	}

	void OnMessage(F4SE::MessagingInterface::Message* a_msg)
	{
		if (a_msg->type != F4SE::MessagingInterface::kGameDataReady) {
			return;
		}
		static bool done = false;
		if (done) {
			return;
		}
		done = true;
		InstallLookup();
		try {
			REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE::CombatProjectileAimController[0] };
			g_original = vtbl.write_vfunc(0, &HookedDtor);
			REX::INFO("CombatAimFix ready (guarding CombatProjectileAimController creation and cleanup)");
		} catch (const std::exception& e) {
			REX::ERROR("could not install: {}", e.what());
		}
	}
}

F4SE_PLUGIN_LOAD(const F4SE::LoadInterface* a_f4se)
{
	F4SE::Init(a_f4se, { .trampoline = true, .trampolineSize = 64 });
	if (auto messaging = F4SE::GetMessagingInterface()) {
		messaging->RegisterListener(OnMessage);
	}
	REX::INFO("CombatAimFix loaded");
	return true;
}
