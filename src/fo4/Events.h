#pragma once
// EXIT WOUND - Noticing your kills and deciding which ones get a killcam.
// Part of the plugin's single build unit: included in order by main.cpp.
//
// Fallout sends a hit event for every hit and a death event when someone dies. Your last hit on each
// target is remembered (weapon, body part, sneak attack, critical...). When one of them dies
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
			long long     ms{ 0 };
			int           kind{ kGun };
			bool          sneak{ false };
			bool          critical{ false };
			int           limb{ -1 };  // the body part hit (-1 = not known)
		};

		std::mutex    g_lock;
		std::unordered_map<std::uint32_t, LastHit> g_hits;  // your latest hit on each target (recent ones only)
		std::unordered_map<std::uint32_t, long long> g_deaths;  // victim -> when their death was first seen

		void Reset()
		{
			std::scoped_lock lock(g_lock);
			g_hits.clear();
			g_deaths.clear();
		}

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
					const auto limb = std::to_underlying(hd.damageLimb.get());
					h.limb = limb < 26 ? static_cast<int>(limb) : -1;
				} else {
					if (auto src = RE::TESForm::GetFormByID(a_event.sourceFormID)) {
						weap = src->As<RE::TESObjectWEAP>();
					}
					h.kind = KindOf(weap, a_event.projectileFormID != 0);
				}
				std::scoped_lock lock(g_lock);
				g_hits[h.target] = h;
				if (g_hits.size() > 64) {  // keep it small: forget hits older than 10 s
					for (auto it = g_hits.begin(); it != g_hits.end();) {
						it = h.ms - it->second.ms > 10000 ? g_hits.erase(it) : std::next(it);
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		} g_hitSink;

		bool NotNow()
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!player || !g_cfg.enabled) {
				return true;
			}
			if (Killcam::g_active.load()) {
				return true;
			}
			if (NowMs() < Killcam::g_cooldownUntil.load()) {
				return true;
			}
			if (MenuOpen()) {
				return true;
			}
			// Fallout's own VATS playback has its own killcam. (VATS Unchained's realtime VATS isn't that: it's
			// told apart by asking VATS Unchained.)
			const bool realtime = VU::RealtimeActive();
			if (auto vats = RE::VATS::GetSingleton(); vats && vats->mode.any(RE::VATS::VATS_MODE_ENUM::kPlayback) && !realtime) {
				return true;
			}
			if (realtime && !g_cfg.inRealtimeVATS) {
				return true;
			}
			if (player->IsDead(false)) {
				return true;
			}
			auto cam = RE::PlayerCamera::GetSingleton();
			if (!cam || !cam->currentState) {
				return true;
			}
			const auto camId = cam->currentState->id.get();
			const bool firstPerson = camId == RE::CameraStates::kFirstPerson || camId == RE::CameraStates::kIronSights;
			const bool thirdPerson = camId == RE::CameraStates::k3rdPerson;
			if (!firstPerson && !(thirdPerson && g_cfg.thirdPerson)) {
				return true;
			}
			if (!g_cfg.inPowerArmor && RE::PowerArmor::PlayerInPowerArmor()) {
				return true;
			}
			// another mod's slow motion (Jet, bullet time); realtime VATS's own has its own switch above
			if (!g_cfg.inSlowMotion && Killcam::GameSpeed() < 0.98f && !VU::OwnsSlowdown(Killcam::GameSpeed())) {
				return true;
			}
			return false;
		}

		// the next frame after a death: is this a killcam?
		void Decide(RE::NiPointer<RE::TESObjectREFR> a_victim)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!a_victim || !player || Killcam::g_active.load()) {
				return;
			}
			if (NotNow()) return;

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
				return;
			}
			if ((h.kind == kGun && !g_cfg.guns) || (h.kind == kMelee && !g_cfg.melee) || (h.kind == kExplosive && !g_cfg.explosives)) {
				return;
			}
			const float dist = a_victim->GetDistanceFromReference(player, false, true);
			if (dist < g_cfg.minDistance || dist > g_cfg.maxDistance) {
				return;
			}

			if (VU::RealtimeActive() && g_cfg.realtimeKillcam == 2 && Scene::EnemiesLeft(a_victim.get())) {
				return;
			}
			if (g_cfg.lastEnemyOnly && Scene::EnemiesLeft(a_victim.get())) {
				return;
			}
			float       chance = g_cfg.chance;
			if (h.sneak && g_cfg.chanceSneak > chance) {
				chance = g_cfg.chanceSneak;
			}
			if (h.critical && g_cfg.chanceCritical > chance) {
				chance = g_cfg.chanceCritical;
			}
			if (VU::RealtimeActive() && g_cfg.chanceRealtimeVATS > chance) {
				chance = g_cfg.chanceRealtimeVATS;
			}
			if (Scene::IsHeadLimb(h.limb) && g_cfg.chanceHeadshot > chance) {
				chance = g_cfg.chanceHeadshot;
			}
			if (g_cfg.chanceLastEnemy > chance && !Scene::EnemiesLeft(a_victim.get())) {
				chance = g_cfg.chanceLastEnemy;
			}
			if (RandomPercent() >= chance) {
				return;
			}
			Killcam::Start(a_victim.get(), h.limb);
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
				// the second event (dead) means the dying is over: the settle check can end sooner
				if (a_event.dead && victim->GetFormID() == Killcam::g_sceneVictim.load()) {
					Killcam::g_sceneDead = true;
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
		}
	}
}
