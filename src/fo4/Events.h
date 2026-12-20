#pragma once
// EXIT WOUND - Noticing your kills and deciding which ones get a killcam.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// Fallout sends a hit event for every hit and a death event when someone dies. Your last hit on each
// target is remembered (what hit them, from where, sneak attack, critical...). When one of them dies
// with you as the killer, the next frame decides: settings, chance, cooldown, then the killcam.

namespace
{
	namespace Kills
	{
		enum Kind : int
		{
			kGun = 0,
			kMelee = 1,
			kExplosive = 2,
		};

		struct LastHit
		{
			std::uint32_t target{ 0 };
			std::uint32_t gun{ 0 };
			long long     ms{ 0 };
			int           kind{ kGun };
			bool          sneak{ false };
			bool          critical{ false };
			int           limb{ -1 };  // the body part hit (-1 = not known)
			bool          hasDir{ false };
			kc::V3        dir;  // the bullet's direction
		};

		std::mutex    g_lock;
		LastHit       g_last;
		std::unordered_map<std::uint32_t, LastHit> g_hits;  // your latest hit on each target (recent ones only)
		std::unordered_map<std::uint32_t, float> g_damage;  // weapon form -> damage your recent hits with it did
		long long     g_shotSeen{ 0 };
		std::unordered_map<std::uint32_t, long long> g_deaths;  // victim -> when their death was first seen

		int KindOf(const RE::TESObjectWEAP* a_weap, bool a_projectile)
		{
			if (!a_weap) {
				return a_projectile ? kGun : kMelee;
			}
			if (a_weap->IsThrownWeapon()) {
				return kExplosive;
			}
			if (a_weap->IsMeleeWeapon() || a_weap->weaponData.type == RE::WEAPON_TYPE::kHandToHand) {
				return kMelee;
			}
			return kGun;
		}

		const char* KindName(int a_kind) { return a_kind == kMelee ? "a melee weapon" : a_kind == kExplosive ? "an explosive" : "a gun"; }

		class HitSink : public RE::BSTEventSink<RE::TESHitEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESHitEvent& a_event, RE::BSTEventSource<RE::TESHitEvent>*) override
			{
				auto player = RE::PlayerCharacter::GetSingleton();
				const auto target = a_event.target.get();
				if (!player || a_event.cause.get() != player || !target || target == player || !target->IsActor()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				LastHit h;
				h.target = target->GetFormID();
				h.ms = NowMs();
				if (h.target == Killcam::g_sceneVictim.load()) {
					Killcam::g_sceneHitMs = h.ms;
				}
				const RE::TESObjectWEAP* weap = nullptr;
				if (a_event.usesHitData) {
					const auto& hd = a_event.hitData;
					if (hd.weapon.object) {
						weap = hd.weapon.object->As<RE::TESObjectWEAP>();
					}
					h.kind = KindOf(weap, a_event.projectileFormID != 0);
					if (hd.flags.any(RE::HitData::Flag::kExplosion)) {
						h.kind = kExplosive;
					} else if (hd.flags.any(RE::HitData::Flag::kMeleeAttack, RE::HitData::Flag::kBash)) {
						h.kind = kMelee;
					}
					h.sneak = hd.flags.any(RE::HitData::Flag::kSneakAttack);
					h.critical = hd.flags.any(RE::HitData::Flag::kCritical);
					// learn what this weapon really does (armour, perks, legendary effects all included)
					if (weap && std::isfinite(hd.healthDamage) && hd.healthDamage > 0.0f && hd.healthDamage < 100000.0f) {
						std::scoped_lock lock(g_lock);
						float& d = g_damage[weap->GetFormID()];
						d = d <= 0.0f ? hd.healthDamage : d * 0.7f + hd.healthDamage * 0.3f;
					}
					const auto limb = std::to_underlying(hd.damageLimb.get());
					h.limb = limb < 26 ? static_cast<int>(limb) : -1;
					// the impact's velocity is the bullet's direction (DamageImpactData: location 0x00,
					// normal 0x10, velocity 0x20; its members aren't public in CommonLibF4)
					float vel[3]{};
					std::memcpy(vel, reinterpret_cast<const std::byte*>(&hd.impactData) + 0x20, sizeof(vel));
					const kc::V3 v{ vel[0], vel[1], vel[2] };
					if (kc::Finite(v) && kc::Len(v) > 100.0f) {
						h.dir = kc::Norm(v);
						h.hasDir = true;
					}
				} else {
					if (auto src = RE::TESForm::GetFormByID(a_event.sourceFormID)) {
						weap = src->As<RE::TESObjectWEAP>();
					}
					h.kind = KindOf(weap, a_event.projectileFormID != 0);
				}
				if (weap && h.kind == kGun && weap->IsGunWeapon()) h.gun = weap->GetFormID();
				if (h.target == Killcam::g_awaitVictim.load()) {
					Killcam::g_awaitHitMs = h.ms;  // a killcam started on the shot: the shot arrived
				}
				std::scoped_lock lock(g_lock);
				g_last = h;
				g_hits[h.target] = h;
				if (g_hits.size() > 64) {  // keep it small: forget hits older than 10 s
					for (auto it = g_hits.begin(); it != g_hits.end();) {
						it = h.ms - it->second.ms > 10000 ? g_hits.erase(it) : std::next(it);
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_hitSink;

		// Can a killcam start now at all? The same rules for kills and for killing shots. nullptr: yes,
		// else why not (for the log).
		const char* NotNow()
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!player || !g_cfg.enabled) {
				return "turned off";
			}
			if (Killcam::g_active.load()) {
				return "a killcam is playing";
			}
			if (NowMs() < Killcam::g_cooldownUntil.load()) {
				return "cooldown";
			}
			if (MenuOpen()) {
				return "a menu is open";
			}
			// Fallout's own VATS playback has its own killcam. (VATS Unchained's realtime VATS isn't that: it's
			// told apart by asking VATS Unchained.)
			const bool realtime = VU::RealtimeActive();
			if (auto vats = RE::VATS::GetSingleton(); vats && vats->mode.any(RE::VATS::VATS_MODE_ENUM::kPlayback) && !realtime) {
				return "VATS (it has its own killcam)";
			}
			if (realtime && !g_cfg.inRealtimeVATS) {
				return "realtime VATS (turned off in the settings)";
			}
			if (player->IsDead(false)) {
				return "you're dead";
			}
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->currentState) {
				return "no camera";
			}
			const auto camId = cam->currentState->id.get();
			const bool firstPerson = camId == RE::CameraStates::kFirstPerson || camId == RE::CameraStates::kIronSights;
			const bool thirdPerson = camId == RE::CameraStates::k3rdPerson;
			if (!firstPerson && !(thirdPerson && g_cfg.thirdPerson)) {
				return "camera mode (VATS, furniture, dialogue, photo mode, tfc...)";
			}
			if (!g_cfg.inPowerArmor && RE::PowerArmor::PlayerInPowerArmor()) {
				return "Power Armor";
			}
			// another mod's slow motion (Jet, bullet time); realtime VATS's own has its own switch above
			if (!realtime && Killcam::GameSpeed() < 0.98f && !g_cfg.inSlowMotion) {
				return "another slow motion is on";
			}
			return nullptr;
		}

		// the next frame after a death: is this a killcam?
		void Decide(RE::NiPointer<RE::TESObjectREFR> a_victim)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!a_victim || !player || Killcam::g_active.load()) {
				return;
			}
			auto skip = [&](const char* a_why) {
				
			};
			if (const char* why = NotNow()) {
				return skip(why);
			}

			// Your own hit on this victim, recently? Other mods can credit you with kills you didn't make
			// (companion XP sharing), and something you froze or stunned can die much later from damage over
			// time: no recent hit of yours, no killcam.
			LastHit h;
			bool    mine = false;
			{
				std::scoped_lock lock(g_lock);
				if (auto it = g_hits.find(a_victim->GetFormID()); it != g_hits.end() && NowMs() - it->second.ms <= static_cast<long long>(g_cfg.hitWindow * 1000.0f)) {
					h = it->second;
					mine = true;
				}
			}
			if (!mine && g_cfg.requireYourHit) {
				return skip("no recent hit of yours on it (a companion's kill credited to you, damage over time...)");
			}
			if ((h.kind == kGun && !g_cfg.guns) || (h.kind == kMelee && !g_cfg.melee) || (h.kind == kExplosive && !g_cfg.explosives)) {
				return skip("weapon type turned off");
			}
			const float dist = a_victim->GetDistanceFromReference(player, false, true);
			if (dist < g_cfg.minDistance || dist > g_cfg.maxDistance) {
				return skip("distance");
			}

			if (VU::RealtimeActive() && g_cfg.realtimeKillcam == 2 && Scene::EnemiesLeft(a_victim.get())) {
				return skip("realtime VATS: only the last enemy gets a killcam");
			}
			if (g_cfg.lastEnemyOnly && Scene::EnemiesLeft(a_victim.get())) {
				return skip("not the last enemy (Last enemy only)");
			}
			float       chance = g_cfg.chance;
			const char* why = "kill";
			if (h.sneak && g_cfg.chanceSneak > chance) {
				chance = g_cfg.chanceSneak;
				why = "sneak kill";
			}
			if (h.critical && g_cfg.chanceCritical > chance) {
				chance = g_cfg.chanceCritical;
				why = "critical kill";
			}
			if (VU::RealtimeActive() && g_cfg.chanceRealtimeVATS > chance) {
				chance = g_cfg.chanceRealtimeVATS;
				why = "realtime VATS kill";
			}
			if (Scene::IsHeadLimb(h.limb) && g_cfg.chanceHeadshot > chance) {
				chance = g_cfg.chanceHeadshot;
				why = "headshot kill";
			}
			if (g_cfg.chanceLastEnemy > chance && !Scene::EnemiesLeft(a_victim.get())) {
				chance = g_cfg.chanceLastEnemy;
				why = "last enemy";
			}
			if (RandomPercent() >= chance) {
				return skip("chance");
			}
			static std::string reason;
			reason = std::format("{} with {} at {:.0f} units", why, KindName(h.kind), dist);
			Killcam::Start(a_victim.get(), h.kind, h.limb, h.hasDir ? &h.dir : nullptr, reason.c_str(), h.gun, h.ms);
		}

		// ---- start on the killing shot (iStartOn 1), every frame (main thread)
		void PollShot()
		{
			// while a killcam started on the shot plays: take the body part from the hit as soon as it lands
			if (Killcam::g_active.load() && Killcam::g_run.limb < 0 && Killcam::g_run.victim) {
				std::scoped_lock lock(g_lock);
				if (g_last.target == Killcam::g_run.victim->GetFormID() && g_last.limb >= 0) {
					Killcam::g_run.limb = g_last.limb;
				}
			}
			const long long shot = SlowHold::g_shotMs.load();
			if (g_cfg.startOn != 1 || shot == 0 || shot == g_shotSeen) {
				return;
			}
			g_shotSeen = shot;
			if (NowMs() - shot > 200 || !g_cfg.guns || NotNow()) {
				return;
			}
			auto player = RE::PlayerCharacter::GetSingleton();
			auto cam = RE::PlayerCamera::GetSingleton();
			auto lists = RE::ProcessLists::GetSingleton();
			if (!player || !cam || !cam->currentState || !lists) {
				return;
			}
			// the gun in your hands, and what it's been doing
			RE::BGSObjectInstance inst{ nullptr, nullptr };
			player->GetEquippedItem(&inst, RE::BGSEquipIndex{ 0 });
			auto weap = inst.object ? inst.object->As<RE::TESObjectWEAP>() : nullptr;
			if (!weap || !weap->IsGunWeapon()) {
				return;
			}
			// what it fires: a flying bullet (Weapons of Fate and other ballistics mods: missile type, with a speed)
			// or one that hits at once (vanilla and Spitfire beams, hitscan)
			float bulletSpeed = 0.0f;  // 0: hits at once
			{
				auto idata = static_cast<const RE::TESObjectWEAP::InstanceData*>(inst.instanceData.get());
				const RE::BGSProjectile* proj = nullptr;
				if (idata && idata->rangedData && idata->rangedData->overrideProjectile) {
					proj = idata->rangedData->overrideProjectile;
				} else if (weap->weaponData.rangedData && weap->weaponData.rangedData->overrideProjectile) {
					proj = weap->weaponData.rangedData->overrideProjectile;
				} else if (const RE::TESAmmo* ammo = idata && idata->ammo ? idata->ammo : weap->weaponData.ammo) {
					proj = ammo->data.projectile;
				}
				if (proj) {
					const std::uint32_t type = proj->data.flags >> 16;  // 1 missile, 2 lobber, 4 beam, 8 flame, 0x10 cone, 0x40 arrow
					const bool          hitscan = (proj->data.flags & 1) != 0;
					if ((type == 1 || type == 2 || type == 0x40) && !hitscan && std::isfinite(proj->data.speed) && proj->data.speed > 100.0f) {
						bulletSpeed = proj->data.speed;
					}
				}
			}
			float damage = 0.0f;
			{
				std::scoped_lock lock(g_lock);
				if (auto it = g_damage.find(weap->GetFormID()); it != g_damage.end()) {
					damage = it->second;
				}
			}
			if (damage <= 0.0f) {
				return;  // no hit with this gun yet: nothing to go on
			}
			// who's on your aim line: the camera's own forward direction (third person: where the crosshair is)
			kc::V3 eye = cam->cameraRoot ? ToV3(cam->cameraRoot->world.translate) : ToV3(player->data.location) + kc::V3{ 0, 0, 120 };
			kc::V3 dir = kc::AnglesToDir({ player->data.angle.z, player->data.angle.x, 0.0f });
			if (cam->cameraRoot) {
				const auto& m = cam->cameraRoot->world.rotate.entry;
				// the camera's forward axis (its local Y) in the world: a column or a row of the matrix depending on
				// how the engine stores it, so take whichever is closer to where you're facing
				const kc::V3 col{ m[0].y, m[1].y, m[2].y };
				const kc::V3 row{ m[1].x, m[1].y, m[1].z };
				const kc::V3 fwd = kc::Dot(col, dir) >= kc::Dot(row, dir) ? col : row;
				if (kc::Finite(fwd) && kc::Len(fwd) > 0.5f && kc::Dot(kc::Norm(fwd), dir) > 0.5f) {
					dir = kc::Norm(fwd);
				}
			}
			RE::TESObjectREFR* best = nullptr;
			float              bestAlong = 1e9f;
			for (const auto& handle : lists->highActorHandles) {
				const auto actor = handle.get();
				if (!actor || actor.get() == player || actor->IsDead(false)) {
					continue;
				}
				kc::V3 c;
				float  r = 45.0f;
				if (!Scene::Body(actor.get(), c, r) || !kc::OnAimLine(eye, dir, c, r)) {
					continue;
				}
				const float along = kc::Dot(c - eye, dir);
				if (along < bestAlong && along < g_cfg.maxDistance && Scene::ClearView(eye + dir * 30.0f, c, r)) {
					bestAlong = along;
					best = actor.get();
				}
			}
			if (!best || bestAlong < g_cfg.minDistance) {
				return;
			}
			auto        target = static_cast<RE::Actor*>(best);
			auto        avs = RE::ActorValue::GetSingleton();
			const float health = avs && avs->health ? target->GetActorValue(*avs->health) : 0.0f;
			if (!kc::LikelyLethal(health, damage, g_cfg.predictMargin / 100.0f)) {
				
				return;
			}
			// the same chances as for kills
			float       chance = g_cfg.chance;
			const char* why = "killing shot";
			if (VU::RealtimeActive() && g_cfg.chanceRealtimeVATS > chance) {
				chance = g_cfg.chanceRealtimeVATS;
			}
			const bool last = !Scene::EnemiesLeft(best);
			if (last && g_cfg.chanceLastEnemy > chance) {
				chance = g_cfg.chanceLastEnemy;
				why = "killing shot, last enemy";
			}
			if ((g_cfg.lastEnemyOnly || (VU::RealtimeActive() && g_cfg.realtimeKillcam == 2)) && !last) {
				return;
			}
			if (RandomPercent() >= chance) {
				return;
			}
			static std::string reason;
			reason = std::format("{} ({:.0f} health, about {:.0f} damage) at {:.0f} units", why, health, damage, bestAlong);
			Killcam::g_planKillingShot = true;
			const bool started = Killcam::Start(best, kGun, -1, &dir, reason.c_str());
			Killcam::g_planKillingShot = false;
			if (started) {
				Killcam::g_run.awaitDeath = true;
				Killcam::g_awaitHitMs = 0;
				Killcam::g_awaitVictim = best->GetFormID();
				// a flying bullet takes a while to get there, more so in slow motion: wait for it, and let the
				// bullet flight take as long as the real bullet does (within the killcam)
				if (bulletSpeed > 0.0f) {
					auto& run = Killcam::g_run;
					run.arrivalGame = bestAlong / bulletSpeed;
					// (in the air the game runs at the flight speed)
					const float slow = std::max(0.002f, std::min(g_cfg.slowMotion, g_cfg.flightSpeed) / 100.0f);
					if (run.plan.style == kc::Style::kBullet) {
						run.plan.travel = std::clamp(run.arrivalGame / slow, run.plan.travel, 4.0f);
						run.plan.duration = std::max(run.plan.duration, run.plan.travel + 0.6f * g_cfg.duration);  // and still a full shot after
						Killcam::SyncPose();
					}
					
				}
				if (g_cfg.followProjectile) {
					Killcam::g_run.seekProjectile = true;  // found within a few frames, or the bullet flight stays
					Killcam::g_run.seekUntilMs = NowMs() + 400;
				}
			}
		}

		class DeathSink : public RE::BSTEventSink<RE::TESDeathEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESDeathEvent& a_event, RE::BSTEventSource<RE::TESDeathEvent>*) override
			{
				auto player = RE::PlayerCharacter::GetSingleton();
				const auto victim = a_event.actorDying;
				if (!player || !victim || a_event.actorKiller.get() != player || victim.get() == player || !victim->IsActor()) {
					return RE::BSEventNotifyControl::kContinue;
				}
				// Fallout sends this when someone starts dying and again when they're dead (in slow motion that can
				// be many seconds later): one decision per death, whichever comes first
				{
					std::scoped_lock lock(g_lock);
					const long long now = NowMs();
					const auto      id = victim->GetFormID();
					if (auto it = g_deaths.find(id); it != g_deaths.end() && now - it->second < 60000) {
						return RE::BSEventNotifyControl::kContinue;
					}
					g_deaths[id] = now;
					if (g_deaths.size() > 64) {
						for (auto it = g_deaths.begin(); it != g_deaths.end();) {
							it = now - it->second > 60000 ? g_deaths.erase(it) : std::next(it);
						}
					}
				}
				if (auto task = F4SE::GetTaskInterface()) {
					task->AddTask([victim]() { Decide(victim); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_deathSink;

		void Register()
		{
			static bool done = false;
			if (done) {
				return;
			}
			auto hits = RE::TESHitEvent::GetEventSource();
			auto deaths = RE::TESDeathEvent::GetEventSource();
			if (!hits || !deaths) {
				REX::ERROR("hit/death events not found: no killcams");
				return;
			}
			done = true;
			hits->RegisterSink(&g_hitSink);
			deaths->RegisterSink(&g_deathSink);
			(void)0;
		}
	}
}
