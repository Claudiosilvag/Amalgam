#include "AutoAirblast.h"

#include "../AimbotProjectile/AimbotProjectile.h"
#include "../../Simulation/ProjectileSimulation/ProjectileSimulation.h"
#include "../../Backtrack/Backtrack.h"
#include "../../Output/Output.h"

static inline bool ShouldTarget(CBaseEntity* pProjectile, CTFPlayer* pLocal)
{
	if (pProjectile->m_iTeamNum() == pLocal->m_iTeamNum())
		return false;

	switch (pProjectile->GetClassID())
	{
	case ETFClassID::CTFGrenadePipebombProjectile:
		if (pProjectile->As<CTFGrenadePipebombProjectile>()->m_bTouched())
			return false;
	}

	if (auto pWeapon = F::ProjSim.GetEntities(pProjectile).first)
	{
		if (!SDK::AttribHookValue(1, "mult_dmg", pWeapon))
			return false;
	}

	return true;
}

bool CAutoAirblast::CanAirblastEntity(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CBaseEntity* pEntity, const Vec3& vAngle)
{
	auto flRadius = SDK::AttribHookValue(1, "deflection_size_multiplier", pWeapon) * 128.f;

	Vec3 vForward; Math::AngleVectors(vAngle, &vForward);
	Vec3 vOrigin = pLocal->GetShootPos() + vForward * flRadius;

	CBaseEntity* pTarget;
	for (CEntitySphereQuery sphere(vOrigin, flRadius);
		pTarget = sphere.GetCurrentEntity();
		sphere.NextEntity())
	{
		if (pTarget == pEntity)
			break;
	}

	return pTarget == pEntity && SDK::VisPosWorld(pLocal, pEntity, pLocal->GetShootPos(), pEntity->GetAbsOrigin());
}

void CAutoAirblast::Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (!(Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::Enabled) || !G::CanSecondaryAttack)
		return;

	const int iWeaponID = pWeapon->GetWeaponID();
	if (iWeaponID != TF_WEAPON_FLAMETHROWER && iWeaponID != TF_WEAPON_FLAME_BALL || SDK::AttribHookValue(0, "airblast_disabled", pWeapon))
		return;

	static auto tf_flamethrower_burstammo = H::ConVars.FindVar("tf_flamethrower_burstammo");
	int iAmmoPerShot = tf_flamethrower_burstammo->GetInt() * SDK::AttribHookValue(1, "mult_airblast_cost", pWeapon);
	int iAmmo = pLocal->GetAmmoCount(pWeapon->m_iPrimaryAmmoType());
	int iBuffType = SDK::AttribHookValue(0, "set_buff_type", pWeapon);
	int iChargedAirblast = SDK::AttribHookValue(0, "set_charged_airblast", pWeapon);
	if (iAmmo < iAmmoPerShot || iBuffType || iChargedAirblast)
		return;

	bool bShouldBlast = false;
	const Vec3 vEyePos = pLocal->GetShootPos();

	float flLatency = std::max(F::Backtrack.GetReal() - 0.03f, 0.f);
	for (auto pProjectile : H::Entities.GetGroup(EntityEnum::WorldProjectile))
	{
		if (!ShouldTarget(pProjectile, pLocal))
			continue;

		Vec3 vOrigin;
		if (!SDK::PredictOrigin(vOrigin, pProjectile->m_vecOrigin(), F::ProjSim.GetVelocity(pProjectile), flLatency))
			continue;

		if (!(Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::IgnoreFOV)
			&& Math::CalcFov(I::EngineClient->GetViewAngles(), Math::CalcAngle(vEyePos, vOrigin)) > Vars::Aimbot::General::AimFOV.Value)
			continue;

		Vec3 vRestoreOrigin = pProjectile->GetAbsOrigin();
		pProjectile->SetAbsOrigin(vOrigin);
		if (Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::Redirect)
		{
			Vec3 vAngles = Math::CalcAngle(vEyePos, vOrigin);
			if (CanAirblastEntity(pLocal, pWeapon, pProjectile, vAngles))
			{
				bShouldBlast = true;
				if (!F::AimbotProjectile.AutoAirblast(pLocal, pWeapon, pCmd, pProjectile))
				{
					SDK::FixMovement(pCmd, vAngles);
					pCmd->viewangles = vAngles;
					G::PSilentAngles = true;
				}
			}
		}
		else if (CanAirblastEntity(pLocal, pWeapon, pProjectile, pCmd->viewangles))
			bShouldBlast = true;
		pProjectile->SetAbsOrigin(vRestoreOrigin);

		if (bShouldBlast)
			break;
	}

	if (!bShouldBlast && Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::ExtinguishTeam)
	{	// projectiles take priority, then put out burning teammates
		for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerTeam))
		{
			auto pPlayer = pEntity->As<CTFPlayer>();
			if (pPlayer == pLocal || pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost() || !pPlayer->InCond(TF_COND_BURNING))
				continue;

			Vec3 vAngles = Math::CalcAngle(vEyePos, pPlayer->GetCenter());
			if (!(Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::IgnoreFOV)
				&& Math::CalcFov(I::EngineClient->GetViewAngles(), vAngles) > Vars::Aimbot::General::AimFOV.Value)
				continue;

			if (CanAirblastEntity(pLocal, pWeapon, pPlayer, vAngles))
			{
				bShouldBlast = true;
				SDK::FixMovement(pCmd, vAngles);
				pCmd->viewangles = vAngles;
				G::PSilentAngles = true;
				F::Output.Automation("Auto airblast", std::format("apaga a {}", F::Output.PlayerName(pPlayer->entindex())));
				break;
			}
		}
	}

	if (!bShouldBlast && Vars::Aimbot::Projectile::AutoAirblast.Value & (Vars::Aimbot::Projectile::AutoAirblastEnum::ChargingDemoknights | Vars::Aimbot::Projectile::AutoAirblastEnum::UberchargedEnemies))
	{	// push away charging demoknights coming at us and ubercharged enemies
		const Vec3 vLocalOrigin = pLocal->m_vecOrigin();
		for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
		{
			auto pPlayer = pEntity->As<CTFPlayer>();
			if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost())
				continue;

			bool bTarget = false;
			if (Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::ChargingDemoknights
				&& pPlayer->InCond(TF_COND_SHIELD_CHARGE))
			{
				const Vec3 vVelocity = pPlayer->m_vecVelocity().To2D();
				const Vec3 vToLocal = (vLocalOrigin - pPlayer->m_vecOrigin()).To2D();
				bTarget = vVelocity.Length2D() > 100.f && vVelocity.Dot(vToLocal) > 0.f;
			}
			if (Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::UberchargedEnemies
				&& pPlayer->IsUbered())
				bTarget = true;
			if (!bTarget)
				continue;

			Vec3 vOrigin;
			if (!SDK::PredictOrigin(vOrigin, pPlayer->m_vecOrigin(), pPlayer->m_vecVelocity(), flLatency, true, pPlayer->m_vecMins() + PLAYER_ORIGIN_COMPRESSION, pPlayer->m_vecMaxs() - PLAYER_ORIGIN_COMPRESSION, pPlayer->SolidMask()))
				continue;

			const Vec3 vCenter = vOrigin + (pPlayer->m_vecMins() + pPlayer->m_vecMaxs()) / 2;
			Vec3 vAngles = Math::CalcAngle(vEyePos, vCenter);
			if (!(Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::IgnoreFOV)
				&& Math::CalcFov(I::EngineClient->GetViewAngles(), vAngles) > Vars::Aimbot::General::AimFOV.Value)
				continue;

			Vec3 vRestoreOrigin = pPlayer->GetAbsOrigin();
			pPlayer->SetAbsOrigin(vOrigin);
			bShouldBlast = CanAirblastEntity(pLocal, pWeapon, pPlayer, vAngles);
			pPlayer->SetAbsOrigin(vRestoreOrigin);

			if (bShouldBlast)
			{
				SDK::FixMovement(pCmd, vAngles);
				pCmd->viewangles = vAngles;
				G::PSilentAngles = true;
				const bool bUber = Vars::Aimbot::Projectile::AutoAirblast.Value & Vars::Aimbot::Projectile::AutoAirblastEnum::UberchargedEnemies && pPlayer->IsUbered();
				F::Output.Automation("Auto airblast", std::format("empuja a {} ({})", F::Output.PlayerName(pPlayer->entindex()), bUber ? "uber" : "demoknight"));
				break;
			}
		}
	}

	if (bShouldBlast)
	{
		G::Attacking = true;
		pCmd->buttons |= IN_ATTACK2;
	}
}
// projectile position after flTime seconds, each type falls with its own gravity
// (none for rockets, some for arrows and flares, full for grenades, jars, cleavers and balls)
static inline Vec3 ProjectileAt(CBaseEntity* pProjectile, const Vec3& vOrigin, const Vec3& vVelocity, float flTime)
{
	Vec3 vPos = vOrigin + vVelocity * flTime;
	vPos.z -= 0.5f * F::ProjSim.GetGravity(pProjectile) * flTime * flTime;
	return vPos;
}

static inline const char* ProjectileName(CBaseEntity* pProjectile)
{
	switch (pProjectile->GetClassID())
	{
	case ETFClassID::CTFProjectile_Rocket:
	case ETFClassID::CTFProjectile_SentryRocket:
	case ETFClassID::CTFProjectile_EnergyBall: return "cohete";
	case ETFClassID::CTFGrenadePipebombProjectile: return pProjectile->As<CTFGrenadePipebombProjectile>()->HasStickyEffects() ? "sticky" : "granada";
	case ETFClassID::CTFProjectile_Arrow:
	case ETFClassID::CTFProjectile_HealingBolt: return "flecha";
	case ETFClassID::CTFProjectile_Flare: return "flare";
	case ETFClassID::CTFProjectile_Jar:
	case ETFClassID::CTFProjectile_JarMilk:
	case ETFClassID::CTFProjectile_JarGas: return "frasco";
	case ETFClassID::CTFProjectile_Cleaver: return "cleaver";
	case ETFClassID::CTFStunBall:
	case ETFClassID::CTFBall_Ornament: return "pelota";
	}
	return "proyectil";
}

void CAutoAirblast::RunShortCircuit(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (!Vars::Aimbot::ShortCircuit::AutoShortCircuit.Value || !pWeapon || pWeapon->GetWeaponID() != TF_WEAPON_MECHANICAL_ARM
		|| !G::CanSecondaryAttack || !pLocal->IsAlive() || pLocal->IsTaunting() || pLocal->m_nWaterLevel() >= 3) // doesn't fire underwater
		return;

	// the orb costs 65 metal, keep at least the minimum for repairs
	const int iMetal = pLocal->GetAmmoCount(pWeapon->m_iPrimaryAmmoType());
	if (iMetal < std::max(Vars::Aimbot::ShortCircuit::MinMetal.Value, 65))
		return;

	// what we protect: ourselves and (optionally) our buildings
	std::vector<std::pair<Vec3, float>> vProtect = { { pLocal->GetCenter(), 60.f } };
	if (Vars::Aimbot::ShortCircuit::ProtectBuildings.Value)
	{
		for (auto pEntity : H::Entities.GetGroup(EntityEnum::BuildingTeam))
		{
			auto pBuilding = pEntity->As<CBaseObject>();
			if (pBuilding->m_hBuilder().GetEntryIndex() != pLocal->entindex() || pBuilding->m_bCarried() || pBuilding->m_bPlacing())
				continue;
			vProtect.emplace_back(pBuilding->GetCenter(), 70.f);
		}
	}

	constexpr float flOrbSpeed = 700.f, flOrbRadius = 100.f, flOrbLife = 1.2f, flLookAhead = 1.5f;
	const Vec3 vEyePos = pLocal->GetShootPos();
	const float flLatency = std::max(F::Backtrack.GetReal() - 0.03f, 0.f);

	float flBestTime = FLT_MAX;
	std::optional<Vec3> vBestAim = std::nullopt;
	CBaseEntity* pBestProjectile = nullptr;
	for (auto pProjectile : H::Entities.GetGroup(EntityEnum::WorldProjectile))
	{
		if (pProjectile->m_iTeamNum() == pLocal->m_iTeamNum())
			continue;

		switch (pProjectile->GetClassID())
		{
		case ETFClassID::CTFProjectile_EnergyRing: // bison and pomson can't be destroyed
		case ETFClassID::CTFProjectile_MechanicalArmOrb:
			continue;
		case ETFClassID::CTFGrenadePipebombProjectile:
			if (pProjectile->As<CTFGrenadePipebombProjectile>()->m_bTouched() && pProjectile->As<CTFGrenadePipebombProjectile>()->HasStickyEffects())
				continue; // stuck stickies
		}

		const Vec3 vVelocity = F::ProjSim.GetVelocity(pProjectile);
		if (vVelocity.Length() < 50.f)
			continue;
		const Vec3 vOrigin = pProjectile->m_vecOrigin();

		// is it coming at something we protect? find when it gets closest
		float flArrive = FLT_MAX;
		for (float flTime = 0.f; flTime <= flLookAhead; flTime += TICK_INTERVAL)
		{
			const Vec3 vPos = ProjectileAt(pProjectile, vOrigin, vVelocity, flTime);
			for (auto& [vCenter, flRadius] : vProtect)
			{
				if (vPos.DistTo(vCenter) < flRadius + 50.f)
				{
					flArrive = flTime;
					break;
				}
			}
			if (flArrive != FLT_MAX)
				break;
		}
		if (flArrive == FLT_MAX)
			continue;

		// earliest point the orb can reach before the projectile gets there
		for (float flTime = TICK_INTERVAL; flTime <= std::min(flOrbLife, flArrive); flTime += TICK_INTERVAL)
		{
			const Vec3 vPos = ProjectileAt(pProjectile, vOrigin, vVelocity, flTime + flLatency);
			const float flDist = vEyePos.DistTo(vPos);
			if (flDist > flOrbSpeed * flTime + flOrbRadius * 0.8f)
				continue;

			if (flTime >= flBestTime)
				break;

			const Vec3 vAngles = Math::CalcAngle(vEyePos, vPos);
			if (!Vars::Aimbot::ShortCircuit::IgnoreFOV.Value
				&& Math::CalcFov(I::EngineClient->GetViewAngles(), vAngles) > Vars::Aimbot::General::AimFOV.Value)
				break;

			// the orb blows up on the first surface it touches, and a wall right in front wastes the metal
			CGameTrace trace = {};
			CTraceFilterWorldAndPropsOnly filter = {};
			SDK::Trace(vEyePos, vEyePos + (vPos - vEyePos).Normalized() * std::max(flDist - flOrbRadius * 0.5f, 64.f), MASK_SOLID, &filter, &trace);
			if (trace.fraction < 1.f)
				break;

			flBestTime = flTime, vBestAim = vAngles, pBestProjectile = pProjectile;
			break;
		}
	}

	if (!vBestAim)
		return;

	Vec3 vAngles = *vBestAim;
	SDK::FixMovement(pCmd, vAngles);
	pCmd->viewangles = vAngles;
	G::PSilentAngles = true;
	G::Attacking = true;
	pCmd->buttons |= IN_ATTACK2;
	if (pBestProjectile)
		F::Output.Automation("Auto short circuit", std::format("bola contra {}", ProjectileName(pBestProjectile)));
}
