#include "Aimbot.h"

#include "AimbotHitscan/AimbotHitscan.h"
#include "AimbotProjectile/AimbotProjectile.h"
#include "AimbotMelee/AimbotMelee.h"
#include "AutoDetonate/AutoDetonate.h"
#include "AutoAirblast/AutoAirblast.h"
#include "AutoHeal/AutoHeal.h"
#include "AutoRocketJump/AutoRocketJump.h"
#include "../Misc/Misc.h"
#include "../Visuals/Visuals.h"
#include "../Output/Output.h"

bool CAimbot::ShouldRun(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (!pWeapon || !pLocal->CanAttack()
		|| !SDK::AttribHookValue(1, "mult_dmg", pWeapon)
		|| I::EngineVGui->IsGameUIVisible()
		|| pCmd->weaponselect)
		return false;

	return true;
}

void CAimbot::RunAimbot(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, bool bSecondaryType)
{
	m_bRunningSecondary = bSecondaryType;
	EWeaponType eWeaponType = !m_bRunningSecondary ? G::PrimaryWeaponType : G::SecondaryWeaponType;

	bool bOriginal;
	if (m_bRunningSecondary)
		bOriginal = G::CanPrimaryAttack, G::CanPrimaryAttack = G::CanSecondaryAttack;

	switch (eWeaponType)
	{
	case EWeaponType::HITSCAN: F::AimbotHitscan.Run(pLocal, pWeapon, pCmd); break;
	case EWeaponType::PROJECTILE:
	{
		// emergency heal with the crossbow: shoot the teammate about to die by itself (silent, auto shoot)
		// same for extinguish throw (jarate/mad milk on a burning teammate) and auto arrow team (hurt teammates near the crosshair)
		const int iAimType = Vars::Aimbot::General::AimType.Value;
		bool bAutoHeal = false, bJar = false;
		switch (pWeapon->GetWeaponID())
		{
		case TF_WEAPON_CROSSBOW: bAutoHeal = F::AutoHeal.m_iEmergencyArrow || F::AutoHeal.m_bTeamArrow; break;
		case TF_WEAPON_JAR:
		case TF_WEAPON_JAR_MILK: bAutoHeal = bJar = F::AutoHeal.m_iEmergencyArrow != 0; break;
		}
		if (!m_bRunningSecondary && bAutoHeal)
		{
			const bool bAutoShoot = Vars::Aimbot::General::AutoShoot.Value;
			const int iSplash = Vars::Aimbot::Projectile::SplashPrediction.Value;
			Vars::Aimbot::General::AimType.Value = Vars::Aimbot::General::AimTypeEnum::Silent;
			Vars::Aimbot::General::AutoShoot.Value = true;
			if (bJar) // jars may pass through teammates, so prefer splashing them
				Vars::Aimbot::Projectile::SplashPrediction.Value = Vars::Aimbot::Projectile::SplashPredictionEnum::Prefer;
			F::AimbotProjectile.Run(pLocal, pWeapon, pCmd);
			Vars::Aimbot::General::AimType.Value = iAimType, Vars::Aimbot::General::AutoShoot.Value = bAutoShoot;
			Vars::Aimbot::Projectile::SplashPrediction.Value = iSplash;

			// only the aimbot finding the teammate and firing counts, not our own attack button
			const bool bShot = m_bRan;
			if (bShot && G::AimTarget.m_iEntIndex)
			{
				const int iTarget = G::AimTarget.m_iEntIndex;
				auto pEntity = I::ClientEntityList->GetClientEntity(iTarget);
				auto pTarget = pEntity && pEntity->GetClassID() == ETFClassID::CTFPlayer ? pEntity->As<CTFPlayer>() : nullptr;
				const std::string sName = F::Output.PlayerName(iTarget);
				if (bJar)
					F::Output.Automation("Extinguish throw", std::format("{} a {} (se quema)", pWeapon->GetWeaponID() == TF_WEAPON_JAR ? "Jarate" : "Mad Milk", sName));
				else if (pTarget)
					F::Output.Automation(F::AutoHeal.m_iEmergencyArrow ? "Emergency heal" : "Auto arrow team",
						std::format("flecha a {} ({}/{})", sName, pTarget->m_iHealth(), pTarget->GetMaxHealth()));
			}
			F::AutoHeal.m_iEmergencyArrow = 0, F::AutoHeal.m_bTeamArrow = false;
			if (bShot || !iAimType)
				break; // shot them (or no aim key held); otherwise let the aim key do its normal thing
		}
		F::AimbotProjectile.Run(pLocal, pWeapon, pCmd);
		break;
	}
	case EWeaponType::MELEE:
	{
		// auto melee swings by itself: silent aim and auto shoot while it's engaged
		const bool bAutoMelee = F::AimbotMelee.m_bAutoMelee;
		const int iAimType = Vars::Aimbot::General::AimType.Value;
		const bool bAutoShoot = Vars::Aimbot::General::AutoShoot.Value;

		// auto whip: without the aim key, whip teammates in reach by itself (only teammates, enemies still need the aim key)
		static bool s_bWhipSwing = false; // the swing in progress was started by auto whip, keep aiming it
		bool bAutoWhip = false;
		if (!bAutoMelee && !iAimType && Vars::Aimbot::Melee::AutoWhip.Value && CAimbotMelee::IsWhip(pWeapon)
			&& pLocal->IsAlive() && !pLocal->IsTaunting())
		{
			if (pWeapon->m_flSmackTime() > 0.f)
				bAutoWhip = s_bWhipSwing;
			else if (!(pCmd->buttons & IN_ATTACK)) // don't hijack our own swings
				bAutoWhip = true;
		}
		if (pWeapon->m_flSmackTime() < 0.f)
			s_bWhipSwing = false;
		F::AimbotMelee.m_bWhipOnly = bAutoWhip;

		if (bAutoMelee || bAutoWhip)
		{
			if (!iAimType)
				Vars::Aimbot::General::AimType.Value = Vars::Aimbot::General::AimTypeEnum::Silent;
			Vars::Aimbot::General::AutoShoot.Value = true;
		}

		F::AimbotMelee.Run(pLocal, pWeapon, pCmd);

		if (bAutoWhip && pCmd->buttons & IN_ATTACK)
		{
			if (!s_bWhipSwing && G::AimTarget.m_iEntIndex)
				F::Output.Automation("Auto whip", std::format("azota a {}", F::Output.PlayerName(G::AimTarget.m_iEntIndex)));
			s_bWhipSwing = true;
		}
		F::AimbotMelee.m_bWhipOnly = false;
		if (bAutoMelee || bAutoWhip)
			Vars::Aimbot::General::AimType.Value = iAimType, Vars::Aimbot::General::AutoShoot.Value = bAutoShoot;
		break;
	}
	}

	if (m_bRunningSecondary)
		G::CanPrimaryAttack = bOriginal;
}

void CAimbot::RunMain(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (F::AimbotProjectile.m_iLastTickCancel)
	{
		pCmd->weaponselect = F::AimbotProjectile.m_iLastTickCancel;
		F::AimbotProjectile.m_iLastTickCancel = 0;
	}

	m_bRan = false;
	if (abs(G::AimTarget.m_iTickCount - I::GlobalVars->tickcount) > G::AimTarget.m_iDuration)
		G::AimTarget = {};
	if (abs(G::AimPoint.m_iTickCount - I::GlobalVars->tickcount) > G::AimPoint.m_iDuration)
		G::AimPoint = {};

	F::AutoRocketJump.Run(pLocal, pWeapon, pCmd);
	F::AimbotHitscan.TrackSentryRockets(pLocal);
	if (G::OriginalCmd.weaponselect)
		F::AimbotMelee.ManualSwitch(); // the user picked a weapon by hand, auto melee shouldn't fight it
	if (!ShouldRun(pLocal, pWeapon, pCmd))
		return;

	F::AutoDetonate.Run(pLocal, pCmd);
	F::AutoAirblast.Run(pLocal, pWeapon, pCmd);
	F::AutoAirblast.RunShortCircuit(pLocal, pWeapon, pCmd);
	F::AutoHeal.Run(pLocal, pWeapon, pCmd);
	F::AutoHeal.RunEmergency(pLocal, pWeapon, pCmd);
	F::AimbotMelee.RunAutoMelee(pLocal, pWeapon, pCmd);

	if (F::AutoHeal.m_bEmergencyMedigun)
		return; // emergency heal is switching the medigun to someone, don't let the aimbot fight it

	RunAimbot(pLocal, pWeapon, pCmd);
	RunAimbot(pLocal, pWeapon, pCmd, true);

	F::AimbotHitscan.RunTriggerbot(pLocal, pWeapon, pCmd);
}

void CAimbot::Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	Store(false);

	RunMain(pLocal, pWeapon, pCmd);

	G::Attacking = SDK::IsAttacking(pLocal, pWeapon, pCmd, true);
}

void CAimbot::Draw(CTFPlayer* pLocal)
{
	if (!Vars::Aimbot::General::FOVCircle.Value || !Vars::Colors::FOVCircle.Value.a || !pLocal->CanAttack(false))
		return;

	auto pWeapon = H::Entities.GetWeapon();
	if (pWeapon && !SDK::AttribHookValue(1, "mult_dmg", pWeapon))
		return;

	if (Vars::Aimbot::General::AimFOV.Value >= 90.f)
		return;

	float flRadius = tanf(Math::Deg2Rad(Vars::Aimbot::General::AimFOV.Value)) / tanf(Math::Deg2Rad(G::FOV) / 2) * float(H::Draw.m_nScreenW) * (4.f / 6.f) / (16.f / 9.f);
	H::Draw.LineCircle(H::Draw.m_nScreenW / 2, H::Draw.m_nScreenH / 2, flRadius, 68, Vars::Colors::FOVCircle.Value);
}

void CAimbot::Store(CBaseEntity* pEntity, size_t iSize)
{
	if (!Vars::Visuals::Prediction::RealPath.Value)
		return;

	if (!pEntity->IsPlayer())
		return;

	auto pResource = H::Entities.GetResource();
	if (!pResource)
		return;

	int iUserID = pResource->m_iUserID(pEntity->entindex());
	float flDuration = Vars::Visuals::Prediction::PlayerDrawDuration.Value ? Vars::Visuals::Prediction::PlayerDrawDuration.Value : 5.f;
	m_mRealPaths[iUserID] = {
		{ { pEntity->m_vecOrigin() }, I::GlobalVars->curtime + flDuration, Color_t(), Vars::Visuals::Prediction::RealPath.Value },
		iSize
	};
}

void CAimbot::Store(bool bFrameStageNotify)
{
	if (!Vars::Visuals::Prediction::RealPath.Value)
		return;

	int iLag = 1;
	if (bFrameStageNotify)
	{
		static int iStaticTickcout = I::GlobalVars->tickcount;
		iLag = I::GlobalVars->tickcount - iStaticTickcout;
		iStaticTickcout = I::GlobalVars->tickcount;
	}

	for (auto& [iUserID, tPath] : m_mRealPaths)
	{
		if (tPath.m_tPath.m_vPath.size() >= tPath.m_iSize || tPath.m_tPath.m_flTime < I::GlobalVars->curtime)
		{
			if (tPath.m_tPath.m_tColor = Vars::Colors::RealPath.Value, tPath.m_tPath.m_bZBuffer = true; tPath.m_tPath.m_tColor.a)
				G::PathStorage.push_back(tPath.m_tPath);
			if (tPath.m_tPath.m_tColor = Vars::Colors::RealPathIgnoreZ.Value, tPath.m_tPath.m_bZBuffer = false; tPath.m_tPath.m_tColor.a)
				G::PathStorage.push_back(tPath.m_tPath);
			m_mRealPaths.erase(iUserID);
			continue;
		}

		int iIndex = I::EngineClient->GetPlayerForUserID(iUserID);
		if (bFrameStageNotify ? iIndex == I::EngineClient->GetLocalPlayer() : iIndex != I::EngineClient->GetLocalPlayer())
			continue;

		auto pPlayer = I::ClientEntityList->GetClientEntity(iIndex)->As<CTFPlayer>();
		if (!pPlayer)
			continue;

		for (int i = 0; i < iLag; i++)
			tPath.m_tPath.m_vPath.push_back(pPlayer->m_vecOrigin());
	}
}