#pragma once
#include "../core/FireReplay.h"
#include <RE/G/GUN_STATE.h>
#include <RE/N/NiUpdateData.h>
#include <RE/N/NiNode.h>

namespace
{
	namespace FireReplay
	{
		using namespace kc::replay;
		using Nodes = std::array<RE::NiAVObject*,joints>;
		struct Gun
		{
			std::uint32_t form{};
			std::uintptr_t instance{};
			bool operator==(const Gun&) const = default;
		};

		Gun current(RE::PlayerCharacter* player)
		{
			RE::BGSObjectInstance item{nullptr,nullptr};
			player->GetEquippedItem(&item,RE::BGSEquipIndex{0});
			const auto gun=item.object ? item.object->As<RE::TESObjectWEAP>() : nullptr;
			if (!gun || !gun->IsGunWeapon()) return {};
			return {gun->GetFormID(),reinterpret_cast<std::uintptr_t>(item.instanceData.get())};
		}

		bool busy(RE::PlayerCharacter* p)
		{
			return p->weaponState!=RE::WEAPON_STATE::kDrawn || p->staggered || p->inSyncAnim ||
			       p->meleeAttackState || p->gunState==RE::GUN_STATE::kReloading ||
			       p->gunState==RE::GUN_STATE::kThrowing || p->gunState==RE::GUN_STATE::kBlocked;
		}

		bool firing(RE::PlayerCharacter* p)
		{
			// The engine stores this in a four-bit field. Mask out possible sign extension.
			const auto state=static_cast<unsigned>(p->gunState) & 15u;
			return state==static_cast<unsigned>(RE::GUN_STATE::kFire) ||
			       state==static_cast<unsigned>(RE::GUN_STATE::kFireSighted);
		}

		// Resolve only for the current frame. No ownership of a biped, weapon node or skeleton.
		bool resolve(RE::NiAVObject* root, Nodes& nodes)
		{
			static const RE::BSFixedString names[joints]{
				"Chest", "RArm_Collarbone", "RArm_UpperArm", "RArm_ForeArm1", "RArm_Hand",
				"LArm_Collarbone", "LArm_UpperArm", "LArm_ForeArm1", "LArm_Hand"
			};
			if (!root) return false;
			for (std::size_t i=0; i<joints; ++i) {
				nodes[i]=(i ? nodes[0] : root)->GetObjectByName(names[i]);
				if (!nodes[i] || !nodes[i]->parent) return false;
				for (std::size_t j=0; j<i; ++j)
					if (nodes[j]==nodes[i]) return false;
			}
			return true;
		}

		Basis basis(const RE::NiMatrix3& m)
		{
			auto row=[&](int i) { return kc::V3{m.entry[i].x,m.entry[i].y,m.entry[i].z}; };
			return {row(0),row(1),row(2)};
		}

		struct Capture
		{
			long long press{};
			Gun gun;
			std::uintptr_t root{};
			Clip clip;
		} history;

		void clear()
		{
			history.press=0;
			history.clip.clear();
		}

		void record()
		{
			if (!g_cfg.enabled || !g_cfg.guns || !g_cfg.showPlayer || !g_cfg.fireReplay) return;
			const auto press=SlowHold::g_shotMs.load();
			if (!press) return;
			const auto age=NowMs()-press;
			if (age<0 || age>225 || (press==history.press && history.clip.rejected)) return;
			auto cam=RE::PlayerCamera::GetSingleton();
			auto p=RE::PlayerCharacter::GetSingleton();
			if (!cam || !cam->currentState || cam->currentState->id.get()!=RE::CameraStates::k3rdPerson ||
			    !p || busy(p) || MenuOpen() || p->IsDead(false)) {
				clear();
				return;
			}
			auto root=p->Get3D(false);
			const auto id=reinterpret_cast<std::uintptr_t>(root);
			if (history.press!=press) {
				history.clip.clear();
				history.press=press;
				history.root=id;
				history.gun=current(p);
			}
			if (!history.gun.form) return;
			Nodes nodes{};
			if (history.root!=id || current(p)!=history.gun || !resolve(root,nodes)) {
				history.clip.rejected=true;
				return;
			}
			Bones frame;
			for (std::size_t i=0; i<joints; ++i) frame[i]=basis(nodes[i]->local.rotate);
			history.clip.append(static_cast<float>(age)*.001f,frame);
		}

		struct Playback
		{
			bool active{}, native{}, recorded{}, dirty{};
			long long press{};
			std::uintptr_t root{};
			Gun gun;
			float side{}, elapsed{};
			kc::V3 forward{}, origin{};
			static constexpr float duration=.48f;

			void stop(bool loading=false)
			{
				active=false;
				if (!dirty || loading) { dirty=false; return; }
				dirty=false;
				auto p=RE::PlayerCharacter::GetSingleton();
				auto body=p ? p->Get3D(false) : nullptr;
				if (!body || reinterpret_cast<std::uintptr_t>(body)!=root) return;
				static const RE::BSFixedString chest("Chest");
				if (auto node=body->GetObjectByName(chest)) {
					RE::NiUpdateData data{};
					node->UpdateTransforms(data);
				}
			}

			std::optional<kc::Pose> start(RE::PlayerCharacter* p, std::uint32_t weapon, long long hit)
			{
				press=SlowHold::g_shotMs.load();
				if (!weapon || !g_cfg.fireReplay || !g_cfg.showPlayer || !recent(NowMs(),hit,press) ||
				    busy(p) || RE::PowerArmor::PlayerInPowerArmor()) return {};
				gun=current(p);
				if (gun.form!=weapon) return {};
				auto body=p->Get3D(false);
				Nodes nodes{};
				if (!resolve(body,nodes)) return {};
				root=reinterpret_cast<std::uintptr_t>(body);
				native=firing(p) || SlowHold::g_attacking.load();
				recorded=press && history.press==press && hit-press<=750 && history.gun==gun &&
				         history.root==root && history.clip.ready();
				if (!native && !recorded && g_cfg.fireReplay==1) return {};
				origin=Scene::Head(p);
				forward=kc::AnglesToDir({p->data.angle.z,0,0});
				if (!kc::Finite(origin) || !kc::Finite(forward)) return {};
				for (float s : {1.f,-1.f}) {
					auto view=camera(origin,forward,s,0);
					if (Scene::CameraSpot(view.pos,origin,26.f)) {
						active=true;
						side=s;
						return view;
					}
				}
				return {};
			}

			bool pose(const Nodes& nodes, float u)
			{
				PoseKeys keys{};
				if (recorded) keys=history.clip.sample(u);
				else {
					const Basis w=basis(nodes[0]->world.rotate);
					if (!w.valid()) return false;
					const auto axis=kc::Norm(w.local({forward.y,-forward.x,0}));
					keys[0]=kc::AxisAngle(axis,kick(u));
				}
				const std::size_t n=recorded ? joints : 1;
				std::array<RE::NiMatrix3,joints> saved;
				for (std::size_t i=0; i<n; ++i) {
					saved[i]=nodes[i]->local.rotate;
					if (!basis(saved[i]).valid()) return false;
				}
				for (std::size_t i=0; i<n; ++i) {
					const auto r=apply(basis(saved[i]),keys[i]);
					auto& m=nodes[i]->local.rotate;
					auto setRow=[&](int k,kc::V3 v) { m[k].x=v.x; m[k].y=v.y; m[k].z=v.z; };
					setRow(0,r.x); setRow(1,r.y); setRow(2,r.z);
				}
				// Publish only transforms. Restore animation input immediately, so no offset accumulates.
				RE::NiUpdateData data{};
				nodes[0]->UpdateTransforms(data);
				for (std::size_t i=0; i<n; ++i) nodes[i]->local.rotate=saved[i];
				dirty=true;
				return true;
			}

			std::optional<kc::Pose> tick(RE::PlayerCharacter* p,float step)
			{
				elapsed+=step;
				if (elapsed>=duration || busy(p) || SlowHold::g_shotMs.load()!=press ||
				    current(p)!=gun || (!native && (firing(p) || SlowHold::g_attacking.load()))) return {};
				auto body=p->Get3D(false);
				Nodes nodes{};
				if (reinterpret_cast<std::uintptr_t>(body)!=root || !resolve(body,nodes)) return {};
				const float u=elapsed/duration;
				const auto head=Scene::Head(p);
				if (!kc::Finite(head) || kc::Len(head-origin)>34.f ||
				    kc::Dot(kc::AnglesToDir({p->data.angle.z,0,0}),forward)<.93f) return {};
				auto view=camera(head,forward,side,u);
				if (!Scene::ClearLine(head+kc::Norm(view.pos-head)*27.f,view.pos,0.f) ||
				    !Scene::ClearView(view.pos,head,26.f)) return {};
				if (!native && !pose(nodes,u)) return {};
				return view;
			}
		};
	}
}
