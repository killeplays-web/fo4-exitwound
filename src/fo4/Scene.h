#pragma once
// EXIT WOUND - Looking at the world: where a victim is, whether the camera can see them, whether the
// fight is over, and hiding the HUD.
// Part of the plugin's single build unit: included in order by main.cpp.

namespace
{
	inline kc::V3       ToV3(const RE::NiPoint3& a_p) { return { a_p.x, a_p.y, a_p.z }; }
	inline RE::NiPoint3 ToNi(const kc::V3& a_p) { return { a_p.x, a_p.y, a_p.z }; }

	namespace Scene
	{
		// the victim's middle and size, from their 3D's bounding sphere (follows the ragdoll; works for any
		// creature, from radroach to behemoth)
		bool Body(RE::TESObjectREFR* a_ref, kc::V3& a_centre, float& a_radius)
		{
			if (!a_ref) {
				return false;
			}
			if (auto obj = a_ref->Get3D()) {
				const auto& b = obj->worldBound;
				const kc::V3 c = ToV3(b.center);
				if (kc::Finite(c) && std::isfinite(b.fRadius) && b.fRadius > 4.0f && b.fRadius < 3000.0f) {
					a_centre = c;
					a_radius = b.fRadius;
					return true;
				}
			}
			const auto& loc = a_ref->data.location;
			a_centre = { loc.x, loc.y, loc.z + 60.0f };
			a_radius = 45.0f;
			return kc::Finite(a_centre);
		}

		// Body parts as Fallout numbers them (the hit's "damage limb")
		constexpr int kTorso = 0;
		bool          IsHeadLimb(int a_limb) { return a_limb == 1 || a_limb == 2 || a_limb == 5 || a_limb == 16; }  // head 1/2, eye, brain

		// Where a body part is right now: the race's body part data names the skeleton node for each part
		// (its VATS target node, else the part's own node), so this works for humans, super mutants,
		// deathclaws, robots... Follows the ragdoll.
		bool LimbPoint(RE::TESObjectREFR* a_ref, int a_limb, kc::V3& a_out)
		{
			if (!a_ref || a_limb < 0 || a_limb >= 26 || !a_ref->IsActor()) {
				return false;
			}
			auto actor = static_cast<RE::Actor*>(a_ref);
			auto race = actor->race;
			auto bpd = race ? race->bodyPartData : nullptr;
			auto part = bpd ? bpd->partArray[a_limb] : nullptr;
			auto obj = actor->Get3D();
			if (!part || !obj) {
				return false;
			}
			for (const RE::BSFixedString* name : { &part->targetName, &part->nodeName }) {
				if (name->empty()) {
					continue;
				}
				if (auto node = obj->GetObjectByName(*name)) {
					const kc::V3 p = ToV3(node->world.translate);
					if (kc::Finite(p)) {
						a_out = p;
						return true;
					}
				}
			}
			return false;
		}

		// What the camera frames: the middle of the body, or (Focus on the wound) the body part that was hit.
		// Headshots frame the head itself, arm and leg hits lean toward the limb, torso hits stay central.
		// a_radius comes back smaller for a head (a tighter shot).
		// The middle is the torso's own skeleton node when there is one: the 3D's bounding sphere grows to take
		// in gore and severed limbs as they fly off, and its middle can end up in the air between them.
		// a_size: the victim's size as measured at the start (0: measure now). A limb further from the torso
		// than a body can reach has come off: the torso is framed instead.
		bool Focus(RE::TESObjectREFR* a_ref, int a_limb, kc::V3& a_out, float& a_radius, float a_size = 0.0f)
		{
			kc::V3 centre;
			float  radius = 45.0f;
			if (!Body(a_ref, centre, radius)) {
				return false;
			}
			if (a_size > 0.0f) {
				radius = std::min(radius, a_size);  // the sphere only grows from gore: keep the body's size
			}
			if (kc::V3 torso; LimbPoint(a_ref, kTorso, torso) && kc::Len(torso - centre) < 4.0f * radius + 100.0f) {
				centre = torso;
			}
			a_out = centre;
			a_radius = radius;
			kc::V3 limb;
			if (!g_cfg.focusWound || a_limb < 0 || a_limb == kTorso || !LimbPoint(a_ref, a_limb, limb) ||
				kc::Len(limb - centre) > 1.3f * radius + 40.0f) {
				return true;
			}
			if (IsHeadLimb(a_limb)) {
				a_out = limb;
				a_radius = std::max(20.0f, radius * 0.55f);
			} else {
				a_out = kc::Lerp(centre, limb, 0.6f);
				a_radius = std::max(25.0f, radius * 0.8f);
			}
			return true;
		}

		// The equipped gun's bullet speed as loaded now (weapon mods, ammo and ballistics mods included):
		// game units per second, 0 = hits at once. The live projectile overrides this once it exists.
		float EquippedBulletSpeed(RE::PlayerCharacter* a_player)
		{
			if (!a_player) {
				return 0.0f;
			}
			RE::BGSObjectInstance inst{ nullptr, nullptr };
			a_player->GetEquippedItem(&inst, RE::BGSEquipIndex{ 0 });
			auto weap = inst.object ? inst.object->As<RE::TESObjectWEAP>() : nullptr;
			if (!weap || !weap->IsGunWeapon()) {
				return 0.0f;
			}
			auto idata = static_cast<const RE::TESObjectWEAP::InstanceData*>(inst.instanceData.get());
			const RE::BGSProjectile* proj = nullptr;
			if (idata && idata->rangedData && idata->rangedData->overrideProjectile) {
				proj = idata->rangedData->overrideProjectile;
			} else if (weap->weaponData.rangedData && weap->weaponData.rangedData->overrideProjectile) {
				proj = weap->weaponData.rangedData->overrideProjectile;
			} else if (const RE::TESAmmo* ammo = idata && idata->ammo ? idata->ammo : weap->weaponData.ammo) {
				proj = ammo->data.projectile;
			}
			if (!proj) {
				return 0.0f;
			}
			const std::uint32_t type = proj->data.flags >> 16;  // 1 missile, 2 lobber, 4 beam, 8 flame, 0x10 cone, 0x40 arrow
			const bool          hitscan = (proj->data.flags & 1) != 0;
			const bool          flies = (type == 1 || type == 2 || type == 0x40) && !hitscan;
			return flies && std::isfinite(proj->data.speed) && proj->data.speed > 100.0f ? proj->data.speed : 0.0f;
		}

		// The projectile you just fired: a projectile reference near you, fired by you, that has only just
		// started moving (the freshest one). Nothing found: nullptr (some weapons hit instantly).
		RE::NiPointer<RE::TESObjectREFR> FreshProjectile(RE::PlayerCharacter* a_player)
		{
			RE::NiPointer<RE::TESObjectREFR> best;
			auto cell = a_player ? a_player->GetParentCell() : nullptr;
			if (!cell) {
				return best;
			}
			float bestMoved = 1e9f;
			cell->ForEachReferenceInRange(a_player->data.location, 6000.0f, [&](RE::TESObjectREFR* a_ref) {
				using E = RE::ENUM_FORM_ID;
				if (a_ref && !a_ref->IsDeleted() && a_ref->Is(E::kPMIS, E::kPARW, E::kPGRE, E::kPFLA, E::kPCON)) {
					auto proj = static_cast<RE::Projectile*>(a_ref);
					const auto shooter = proj->shooter.get();
					if (shooter && shooter.get() == a_player && proj->impacts.empty() && proj->distanceMoved < bestMoved && proj->distanceMoved < 3000.0f) {
						bestMoved = proj->distanceMoved;
						best = RE::NiPointer<RE::TESObjectREFR>(a_ref);
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return best;
		}

		// Someone's head: the skeleton's head node when there is one, else the top of their body.
		kc::V3 Head(RE::Actor* a_actor)
		{
			kc::V3 centre;
			float  radius = 45.0f;
			Body(a_actor, centre, radius);
			const kc::V3 guess = centre + kc::V3{ 0, 0, 0.75f * radius };
			auto obj = a_actor ? a_actor->Get3D() : nullptr;
			if (!obj) {
				return guess;
			}
			static const RE::BSFixedString kNames[] = { "HEAD", "Head", "head" };
			for (const auto& n : kNames) {
				if (auto node = obj->GetObjectByName(n)) {
					const kc::V3 h = ToV3(node->world.translate);
					if (kc::Finite(h) && kc::Len(h - centre) < 1.5f * radius + 20.0f) {
						return h;
					}
				}
			}
			return guess;
		}

		// Can a camera at a_from see a_to (the victim's middle)? A hit within the victim's own size counts as
		// clear: that's the victim's body. Nothing to test with (no cell) also counts as clear.
		bool ClearView(const kc::V3& a_from, const kc::V3& a_to, float a_victimRadius)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cell = player ? player->GetParentCell() : nullptr;
			if (!cell) {
				return true;
			}
			const float len = kc::Len(a_to - a_from);
			if (len < 1.0f) {
				return true;
			}
			RE::bhkPickData pick;
			pick.SetStartEnd(ToNi(a_from), ToNi(a_to));
			static_cast<void>(cell->Pick(pick));
			if (!pick.HasHit()) {
				return true;
			}
			const float hitAt = pick.GetHitFraction() * len;
			return hitAt >= len - a_victimRadius * 1.3f;
		}

		// The first thing a line from a_from to a_to hits: where, how far along, and which way its surface
		// faces (up = floor, sideways = wall, down = ceiling).
		struct Hit
		{
			bool   hit{ false };
			float  dist{ 0.0f };
			kc::V3 point;
			kc::V3 normal;
		};

		Hit Cast(const kc::V3& a_from, const kc::V3& a_to)
		{
			Hit out;
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cell = player ? player->GetParentCell() : nullptr;
			const float len = kc::Len(a_to - a_from);
			out.dist = len;
			if (!cell || len < 1.0f) {
				return out;
			}
			RE::bhkPickData pick;
			pick.SetStartEnd(ToNi(a_from), ToNi(a_to));
			static_cast<void>(cell->Pick(pick));
			if (!pick.HasHit()) {
				return out;
			}
			const float frac = std::clamp(pick.GetHitFraction(), 0.0f, 1.0f);
			const auto& n = pick.result.normal;
			out.hit = true;
			out.dist = frac * len;
			out.point = kc::Lerp(a_from, a_to, frac);
			out.normal = kc::Norm({ n.x, n.y, n.z }, { 0, 0, 1 });
			return out;
		}

		// Is the line from a_from to a_to free of walls all the way (a_margin short of the end)?
		bool ClearLine(const kc::V3& a_from, const kc::V3& a_to, float a_margin)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cell = player ? player->GetParentCell() : nullptr;
			const float len = kc::Len(a_to - a_from);
			if (!cell || len < 1.0f) {
				return true;
			}
			RE::bhkPickData pick;
			pick.SetStartEnd(ToNi(a_from), ToNi(a_to));
			static_cast<void>(cell->Pick(pick));
			return !pick.HasHit() || pick.GetHitFraction() * len >= len - a_margin;
		}

		// Is a spot inside the level, not out in the void beyond its walls or under the ground? There's a
		// floor (or the ground) somewhere below it, and indoors a ceiling or roof somewhere above it.
		bool InWorld(const kc::V3& a_p)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cell = player ? player->GetParentCell() : nullptr;
			if (!cell) {
				return true;
			}
			const Hit down = Cast(a_p, a_p - kc::V3{ 0, 0, 4000.0f });
			if (!down.hit) {
				return false;
			}
			if (cell->IsInterior()) {
				const Hit up = Cast(a_p, a_p + kc::V3{ 0, 0, 3000.0f });
				if (!up.hit) {
					return false;
				}
			}
			return true;
		}

		// A good place for the camera: it sees the target, it isn't behind or inside a wall (checked both
		// ways, from just outside the target's body back to the camera too), and it's inside the level.
		bool CameraSpot(const kc::V3& a_cam, const kc::V3& a_target, float a_targetRadius)
		{
			if (!ClearView(a_cam, a_target, a_targetRadius)) {
				return false;
			}
			const kc::V3 out = kc::Norm(a_cam - a_target);
			return ClearLine(a_target + out * (a_targetRadius * 1.1f), a_cam, 10.0f) && InWorld(a_cam);
		}

		// Is anyone still fighting you nearby (apart from the one who just died)?
		bool EnemiesLeft(RE::TESObjectREFR* a_victim)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			auto lists = RE::ProcessLists::GetSingleton();
			if (!player || !lists) {
				return true;
			}
			const auto& me = player->data.location;
			for (const auto& handle : lists->highActorHandles) {
				const auto actor = handle.get();
				if (!actor || actor.get() == a_victim || actor->IsDead(false)) {
					continue;
				}
				const auto& p = actor->data.location;
				const float d2 = (p.x - me.x) * (p.x - me.x) + (p.y - me.y) * (p.y - me.y) + (p.z - me.z) * (p.z - me.z);
				if (d2 > 8000.0f * 8000.0f) {
					continue;
				}
				if (actor->IsInCombat() && actor->GetHostileToActor(player)) {
					return true;
				}
			}
			return false;
		}
	}

	// Is a real menu open (pause menu, Pip-Boy, console, containers, dialogue...)? The game keeps a count of
	// those; while an overlay is up (Exit Wound's bars, VATS Unchained's target labels: they might count
	// too), a menu that pauses the game, uses the cursor or is modal decides instead. (The Pip-Boy and VATS can't open during a killcam anyway:
	// those controls are paused.)
	bool MenuOpen()
	{
		auto ui = RE::UI::GetSingleton();
		if (!ui) {
			return false;
		}
		bool overlayOpen = false;  // our bars or VATS Unchained's target labels (they might count as menus)
		bool blocking = false;
		for (const auto& menu : ui->menuStack) {
			if (!menu) {
				continue;
			}
			const std::string_view name = menu->menuName.c_str() ? std::string_view(menu->menuName.c_str()) : ""sv;
			if (IsOverlayMenu(name)) {
				overlayOpen = true;
				continue;
			}
			using F = RE::UI_MENU_FLAGS;
			if (menu->menuFlags.any(F::kPausesGame, F::kUsesCursor, F::kModal)) {
				blocking = true;
			}
		}
		return overlayOpen ? blocking : ui->menuMode != 0;
	}

	// ---------------------------------------------------------------------
	// Hiding the HUD: Fallout's HUD and, if wanted, every other on-screen overlay (minimaps, actor widgets,
	// vignettes, floating subtitles...). Each one hidden is remembered and shown again afterwards: no
	// console "ToggleMenus", so nothing can be left hidden.
	// ---------------------------------------------------------------------
	namespace Hud
	{
		struct Hidden
		{
			Scaleform::Ptr<RE::IMenu> menu;
			Scaleform::Ptr<Scaleform::GFx::Movie> movie;
		};
		std::vector<Hidden> g_hidden;
		bool g_vatsHidden{};

		bool NeverHide(std::string_view a_name)
		{
			// screens that must stay as they are: fades, loading, the cursor, the console
			for (const auto n : { "FaderMenu"sv, "LoadingMenu"sv, "CursorMenu"sv, "Console"sv, "PauseMenu"sv, "MainMenu"sv, "ExitWoundBars"sv }) {
				if (a_name == n) {
					return true;
				}
			}
			return false;
		}

		void Hide()
		{
			auto ui = RE::UI::GetSingleton();
			const bool hud = g_cfg.hideHUD || g_cfg.widescreen;            // widescreen: everything goes
			const bool overlays = g_cfg.hideOverlays || g_cfg.widescreen;
			if (!ui || !hud) {
				return;
			}
			if (overlays) {
				VU::SetOverlayHidden(true);
				g_vatsHidden = true;
			}
			for (const auto& menu : ui->menuStack) {
				if (!menu || !menu->uiMovie) {
					continue;
				}
				const std::string_view name = menu->menuName.c_str() ? std::string_view(menu->menuName.c_str()) : ""sv;
				const bool             isHud = name == "HUDMenu"sv;
				if ((!isHud && !overlays) || NeverHide(name) || !menu->uiMovie->GetVisible()) {
					continue;
				}
				menu->uiMovie->SetVisible(false);
				const auto seen = [&](const Hidden& h) {
					return h.menu.get() == menu.get() && h.movie.get() == menu->uiMovie.get();
				};
				if (std::none_of(g_hidden.begin(), g_hidden.end(), seen)) {
					g_hidden.push_back({ menu, menu->uiMovie });
				}
				
			}
		}

		void Restore()
		{
			if (auto ui = RE::UI::GetSingleton()) {
				for (const auto& h : g_hidden) {
					for (const auto& live : ui->menuStack) {
						if (live.get() == h.menu.get() && live->uiMovie.get() == h.movie.get()) {
							h.movie->SetVisible(true);
							break;
						}
					}
				}
			}
			g_hidden.clear();
			if (g_vatsHidden) {
				VU::SetOverlayHidden(false);
				g_vatsHidden = false;
			}
		}
	}

	// ---------------------------------------------------------------------
	// Your controls during a killcam: movement, aiming, jumping, VATS, the Pip-Boy and so on are paused with
	// the game's own input layer (not "DisablePlayerControls"), and given back afterwards. Fighting and
	// sneaking stay on: turning those off makes Fallout holster your weapon and stand you up. The pause menu
	// stays available: opening it ends the killcam at once.
	// ---------------------------------------------------------------------
	namespace Controls
	{
		RE::BSTSmartPointer<RE::BSInputEnableLayer> g_layer;
		bool                                        g_off{ false };

		// paused during a killcam; with "keep moving" your movement, looking and jumping stay yours
		RE::UserEvents::USER_EVENT_FLAG Blocked(bool a_keepMoving)
		{
			using F = RE::UserEvents::USER_EVENT_FLAG;
			auto bits = std::to_underlying(F::kActivate) | std::to_underlying(F::kPOVSwitch) | std::to_underlying(F::kMainFour) |
			            std::to_underlying(F::kWheelZoom) | std::to_underlying(F::kVATS);
			if (!a_keepMoving) {
				bits |= std::to_underlying(F::kMovement) | std::to_underlying(F::kLooking);
			}
			return static_cast<F>(bits);
		}

		RE::UserEvents::USER_EVENT_FLAG g_blocked{};

		void Set(bool a_off, bool a_keepMoving = false)
		{
			auto mgr = RE::BSInputEnableManager::GetSingleton();
			if (!mgr || a_off == g_off) {
				return;
			}
			if (!g_layer && !mgr->AllocateNewLayer(g_layer, "Exit Wound killcam")) {
				REX::WARN("couldn't get an input layer: your controls stay on during killcams");
				return;
			}
			if (!g_layer) {
				return;
			}
			if (a_off) {
				g_blocked = Blocked(a_keepMoving);
			}
			// giving back exactly what was taken
			mgr->EnableUserEvent(g_layer->layerID, g_blocked, !a_off, RE::UserEvents::SENDER_ID::kGameplay);
			g_off = a_off;
		}
	}
}
