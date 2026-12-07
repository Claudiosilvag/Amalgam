#include "AimbotMelee.h"

#include "../Aimbot.h"
#include "../../Simulation/MovementSimulation/MovementSimulation.h"
#include "../../EnginePrediction/EnginePrediction.h"
#include "../../Ticks/Ticks.h"
#include "../../Visuals/Visuals.h"
#include "../../AntiCheatCompatibility/AntiCheatCompatibility.h"
#include "../../PacketManip/FakeLag/FakeLag.h"
#include "../../Output/Output.h"

static inline bool AimFriendlyBuilding(CBaseObject* pBuilding)
{
	if (!pBuilding->m_bMiniBuilding() && pBuilding->m_iUpgradeLevel() != 3 || pBuilding->m_iHealth() < pBuilding->m_iMaxHealth() || pBuilding->m_bHasSapper())
		return true;

	if (pBuilding->IsSentrygun())
	{
		int iShells, iMaxShells, iRockets, iMaxRockets; pBuilding->As<CObjectSentrygun>()->GetAmmoCount(iShells, iMaxShells, iRockets, iMaxRockets);
		if (iShells < iMaxShells || iRockets < iMaxRockets)
			return true;
	}

	return false;
}

bool CAimbotMelee::IsWhip(CTFWeaponBase* pWeapon)
{	// disciplinary action, hitting a teammate speeds both of us up
	return pWeapon && !SDK::FriendlyFire() && SDK::AttribHookValue(0, "speed_buff_ally", pWeapon) > 0;
}

bool CAimbotMelee::CanWhipTeammate(CTFPlayer* pLocal, CTFPlayer* pPlayer)
{	// don't waste swings on teammates that already have the speed boost
	return pPlayer != pLocal && pPlayer->IsAlive() && !pPlayer->IsAGhost() && !pPlayer->InCond(TF_COND_SPEED_BOOST);
}

static inline std::vector<Target_t> GetTargets(CTFPlayer* pLocal, CTFWeaponBase* pWeapon)
{
	std::vector<Target_t> vTargets;

	const Vec3 vLocalPos = F::Ticks.GetShootPos();
	const Vec3 vLocalAngles = I::EngineClient->GetViewAngles();

	const bool bWhip = CAimbotMelee::IsWhip(pWeapon);
	const bool bWhipOnly = F::AimbotMelee.m_bWhipOnly;
	if (Vars::Aimbot::General::Target.Value & Vars::Aimbot::General::TargetEnum::Players || bWhipOnly)
	{
		auto eGroup = !SDK::FriendlyFire() || Vars::Aimbot::General::Ignore.Value & Vars::Aimbot::General::IgnoreEnum::Team ? EntityEnum::PlayerEnemy : EntityEnum::PlayerAll;
		if (bWhip && (Vars::Aimbot::Melee::WhipTeam.Value || Vars::Aimbot::Melee::AutoWhip.Value))
			eGroup = EntityEnum::PlayerAll;
		if (bWhipOnly)
			eGroup = EntityEnum::PlayerTeam;

		for (auto pEntity : H::Entities.GetGroup(eGroup))
		{
			if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pWeapon))
				continue;

			const bool bWhipTeammate = bWhip && pEntity->m_iTeamNum() == pLocal->m_iTeamNum();
			if (bWhipTeammate && !CAimbotMelee::CanWhipTeammate(pLocal, pEntity->As<CTFPlayer>()))
				continue;

			float flFOVTo; Vec3 vPos, vAngleTo;
			if (!F::AimbotGlobal.PlayerBoneInFOV(pEntity->As<CTFPlayer>(), vLocalPos, vLocalAngles, flFOVTo, vPos, vAngleTo))
			{
				if (!bWhipTeammate || !Vars::Aimbot::Melee::AutoWhip.Value)
					continue;

				// teammates next to or behind us still get whipped, it's a silent swing
				vPos = pEntity->GetCenter();
				vAngleTo = Math::CalcAngle(vLocalPos, vPos);
				flFOVTo = Math::CalcFov(vLocalAngles, vAngleTo);
			}

			float flDistTo = vLocalPos.DistToSqr(vPos);
			bool bTeam = pEntity->m_iTeamNum() == pLocal->m_iTeamNum();
			int iPriority = F::AimbotGlobal.GetPriority(pEntity->entindex());
			if (bTeam && !SDK::FriendlyFire())
				iPriority = 0;
			vTargets.emplace_back(pEntity, TargetEnum::Player, vPos, vAngleTo, flFOVTo, flDistTo, iPriority);
		}
	}

	if (bWhipOnly)
		return vTargets;

	{
		auto eGroup = EntityEnum::Invalid;
		if (Vars::Aimbot::General::Target.Value & Vars::Aimbot::General::TargetEnum::Building)
			eGroup = EntityEnum::BuildingEnemy;
		bool bWrench = pWeapon->GetWeaponID() == TF_WEAPON_WRENCH, bSapper = SDK::AttribHookValue(0, "set_dmg_apply_to_sapper", pWeapon);
		if (Vars::Aimbot::Healing::AutoRepair.Value && (bWrench || bSapper))
			eGroup = eGroup != EntityEnum::Invalid ? EntityEnum::BuildingAll : EntityEnum::BuildingTeam;
		for (auto pEntity : H::Entities.GetGroup(eGroup))
		{
			if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pWeapon))
				continue;

			bool bTeam = pEntity->m_iTeamNum() == pLocal->m_iTeamNum();
			if (bTeam && (bWrench && !AimFriendlyBuilding(pEntity->As<CBaseObject>()) || bSapper && !pEntity->As<CBaseObject>()->m_bHasSapper()))
				continue;

			float flFOVTo; Vec3 vPos, vAngleTo;
			if (!F::AimbotGlobal.EntityCenterInFOV(pEntity, vLocalPos, vLocalAngles, flFOVTo, vPos, vAngleTo))
				continue;

			int iPriority = 0;
			if (bTeam)
			{
				int iOwner = pEntity->As<CBaseObject>()->m_hBuilder().GetEntryIndex();
				switch (Vars::Aimbot::Healing::HealPriority.Value)
				{
				case Vars::Aimbot::Healing::HealPriorityEnum::PrioritizeFriends:
					if (iOwner == I::EngineClient->GetLocalPlayer() || H::Entities.IsFriend(iOwner) || H::Entities.InParty(iOwner))
						iPriority = std::numeric_limits<int>::max();
					break;
				case Vars::Aimbot::Healing::HealPriorityEnum::PrioritizeTeam:
					iPriority = std::numeric_limits<int>::max();
				}
			}

			float flDistTo = vLocalPos.DistToSqr(vPos);
			vTargets.emplace_back(pEntity, pEntity->IsSentrygun() ? TargetEnum::Sentry : pEntity->IsDispenser() ? TargetEnum::Dispenser : TargetEnum::Teleporter, vPos, vAngleTo, flFOVTo, flDistTo, iPriority);
		}
	}

	if (Vars::Aimbot::General::Target.Value & Vars::Aimbot::General::TargetEnum::NPCs)
	{
		for (auto pEntity : H::Entities.GetGroup(EntityEnum::WorldNPC))
		{
			if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pWeapon))
				continue;

			float flFOVTo; Vec3 vPos, vAngleTo;
			if (!F::AimbotGlobal.EntityCenterInFOV(pEntity, vLocalPos, vLocalAngles, flFOVTo, vPos, vAngleTo))
				continue;

			float flDistTo = vLocalPos.DistToSqr(vPos);
			vTargets.emplace_back(pEntity, TargetEnum::NPC, vPos, vAngleTo, flFOVTo, flDistTo);
		}
	}

	return vTargets;
}



static inline int GetSwingTime(CTFWeaponBase* pWeapon, bool bVar = true)
{
	return pWeapon->GetWeaponID() == TF_WEAPON_KNIFE ? 0
		: bVar ? Vars::Aimbot::Melee::SwingTicks.Value
		: ceilf(pWeapon->GetSmackDelay() / TICK_INTERVAL);
}

void CAimbotMelee::UpdateInfo(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, const std::vector<Target_t>& vTargets)
{
	m_mRecordMap.clear(); m_mPaths.clear();
	m_vEyePos = pLocal->GetShootPos();
	m_flRange = pWeapon->GetSwingRange();
	m_iSimulatedTicks = GetSwingTime(pWeapon), m_iSwingTicks = GetSwingTime(pWeapon, false);
	m_iDoubletapTicks = F::Ticks.GetTicks(pWeapon);
	m_bShouldSwing = m_iDoubletapTicks <= m_iSwingTicks || Vars::Doubletap::AntiWarp.Value && pLocal->m_hGroundEntity();
	m_bSimulatedLocal = false;

	if ((!Vars::Aimbot::Melee::SwingPrediction.Value || !m_iSimulatedTicks) && !m_iDoubletapTicks || !G::CanPrimaryAttack || pWeapon->m_flSmackTime() > 0.f)
	{
		m_iSimulatedTicks = m_iSwingTicks = 0;
		return;
	}

	std::unordered_map<int, MoveStorage> mMoveStorage;

	F::MoveSim.Initialize(pLocal, mMoveStorage[pLocal->entindex()], false, !m_iDoubletapTicks, false);
	for (auto& tTarget : vTargets)
		F::MoveSim.Initialize(tTarget.m_pEntity, mMoveStorage[tTarget.m_pEntity->entindex()], false, true, false);

	int iMax = std::max(m_iSimulatedTicks, m_iDoubletapTicks), iTicks = iMax; bool bSwung = false;
	Vec3 vLocalOrigin = mMoveStorage[pLocal->entindex()].m_MoveData.m_vecAbsOrigin;
	for (int i = 0; i < iTicks; i++) // intended for plocal to collide with targets
	{
		{
			auto& tMoveStorage = mMoveStorage[pLocal->entindex()];
			if (!bSwung && (!m_iDoubletapTicks || Vars::Doubletap::AntiWarp.Value && pLocal->m_hGroundEntity() || iMax - i <= m_iSwingTicks))
			{
				iTicks = std::min(i + m_iSwingTicks, iMax), bSwung = true;
				if (!m_iSwingTicks)
					break;

				if (pLocal->InCond(TF_COND_SHIELD_CHARGE))
				{	// demo charge fix for swing pred
					pLocal->RemoveCond(TF_COND_SHIELD_CHARGE);
					tMoveStorage.m_MoveData.m_flMaxSpeed = tMoveStorage.m_MoveData.m_flClientMaxSpeed = SDK::MaxSpeed(pLocal);
					pLocal->m_flMaxspeed() = tMoveStorage.m_MoveData.m_flMaxSpeed;
				}
			}
			if (m_iDoubletapTicks && Vars::Doubletap::AntiWarp.Value && pLocal->m_hGroundEntity())
				F::Ticks.AntiWarp(pLocal, pCmd->viewangles.y, tMoveStorage.m_MoveData.m_flForwardMove, tMoveStorage.m_MoveData.m_flSideMove, iMax - i - 1);

			F::MoveSim.RunTick(tMoveStorage);

			vLocalOrigin = tMoveStorage.m_MoveData.m_vecAbsOrigin;
			m_bSimulatedLocal = true;
		}

		if (i < m_iSimulatedTicks - m_iDoubletapTicks)
		{
			for (auto& tTarget : vTargets)
			{
				auto& tMoveStorage = mMoveStorage[tTarget.m_pEntity->entindex()];
				if (tMoveStorage.m_bFailed)
					continue;

				F::MoveSim.RunTick(tMoveStorage);
				if (Vars::Aimbot::Melee::SwingPredictLag.Value && !tMoveStorage.m_bPredictNetworked)
					continue;

				Vec3 vOrigin = Vars::Aimbot::Melee::SwingPredictLag.Value ? tMoveStorage.m_vPredictedOrigin : tMoveStorage.m_MoveData.m_vecAbsOrigin;
				m_mRecordMap[tTarget.m_pEntity->entindex()].emplace_front(
					tTarget.m_pEntity->m_flSimulationTime() + TICKS_TO_TIME(i + 1), vOrigin, tTarget.m_pEntity->m_vecMins(), tTarget.m_pEntity->m_vecMaxs()
				);
			}
		}
	}
	m_vEyePos = vLocalOrigin + pLocal->m_vecViewOffset();
	m_flRange = pWeapon->GetSwingRange();

	if (Vars::Visuals::Prediction::SwingLines.Value && Vars::Visuals::Prediction::PlayerPath.Value)
	{
		for (auto& [iIndex, tMoveStorage] : mMoveStorage)
			m_mPaths[iIndex] = tMoveStorage.m_vPath;

		const bool bAlwaysDraw = !Vars::Aimbot::General::AutoShoot.Value || Vars::Debug::Info.Value;
		if (bAlwaysDraw)
		{
			G::LineStorage.clear();
			G::BoxStorage.clear();
			G::PathStorage.clear();

			for (auto& vPath : m_mPaths | std::views::values)
			{
				float flDuration = Vars::Visuals::Prediction::PlayerDrawDuration.Value;
				if (Vars::Colors::PlayerPathIgnoreZ.Value.a)
					G::PathStorage.emplace_back(vPath, !flDuration ? -int(vPath.size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPathIgnoreZ.Value, Vars::Visuals::Prediction::PlayerPath.Value);
				if (Vars::Colors::PlayerPath.Value.a)
					G::PathStorage.emplace_back(vPath, !flDuration ? -int(vPath.size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPath.Value, Vars::Visuals::Prediction::PlayerPath.Value, true);
			}
		}
	}

	for (auto& tMoveStorage : mMoveStorage | std::views::values)
		F::MoveSim.Restore(tMoveStorage);
}

bool CAimbotMelee::CanBackstab(CBaseEntity* pTarget, CTFPlayer* pLocal, Vec3 vEyeAngles, float* pMargin)
{
	if (!pTarget->IsPlayer() || pTarget->m_iTeamNum() == pLocal->m_iTeamNum())
		return false;

	if (Vars::Aimbot::Melee::IgnoreRazorback.Value)
	{
		CUtlVector<CBaseEntity*> itemList;
		int iBackstabShield = SDK::AttribHookValue(0, "set_blockbackstab_once", pTarget, &itemList);
		if (iBackstabShield && itemList.Count())
		{
			CBaseEntity* pEntity = itemList.Element(0);
			if (pEntity && pEntity->ShouldDraw())
				return false;
		}
	}

	Vec3 vEyePos = m_vEyePos;
	const float flCompDist = PLAYER_ORIGIN_COMPRESSION / 2;
	const float flSqCompDist = 0.0884f;

	if (auto pCmd = G::CurrentUserCmd;
		!m_bSimulatedLocal && pCmd->viewangles != vEyeAngles && G::CanPrimaryAttack)
	{	// repredict, prevent prediction error potentially causing miss
		CUserCmd tOldCmd = *pCmd;
		Vec3 vOldAngles = I::EngineClient->GetViewAngles();
		int iOldAttacking = G::Attacking;
		bool bOldSilent = G::PSilentAngles;
		F::EnginePrediction.End(pLocal, pCmd);

		G::Attacking = true;
		Aim(pCmd, vEyeAngles);
		F::Ticks.Start(pLocal, pCmd);
		vEyePos = pLocal->GetShootPos();
		F::EnginePrediction.End(pLocal, pCmd);

		*pCmd = tOldCmd;
		I::EngineClient->SetViewAngles(vOldAngles);
		G::Attacking = iOldAttacking;
		G::PSilentAngles = bOldSilent;
		F::Ticks.Start(pLocal, pCmd);
	}

	Vec3 vToTarget = (pTarget->GetAbsOrigin() - vEyePos).To2D();
	const float flDist = vToTarget.Normalize();
	if (flDist < flSqCompDist)
		return false;

	const float flExtra = 2.f * flCompDist / flDist; // account for origin compression
	float flPosVsTargetViewMinDot = 0.f + 0.0031f + flExtra;
	float flPosVsOwnerViewMinDot = 0.5f + flExtra;
	float flViewAnglesMinDot = -0.3f + 0.0031f; // 0.00306795676297 ?

	// slack in degrees of the tightest of the three server checks, positive means the check passes
	float flMargin = FLT_MAX;
	auto fSlack = [](float flDot, float flMinDot)
	{
		return Math::Rad2Deg(acosf(std::clamp(flMinDot, -1.f, 1.f)) - acosf(std::clamp(flDot, -1.f, 1.f)));
	};

	auto fTestDots = [&](Vec3 vTargetAngles)
	{
		Vec3 vOwnerForward; Math::AngleVectors(vEyeAngles, &vOwnerForward);
		vOwnerForward.Normalize2D();

		Vec3 vTargetForward; Math::AngleVectors(vTargetAngles, &vTargetForward);
		vTargetForward.Normalize2D();

		const float flPosVsTargetViewDot = vToTarget.Dot(vTargetForward); // Behind?
		const float flPosVsOwnerViewDot = vToTarget.Dot(vOwnerForward); // Facing?
		const float flViewAnglesDot = vTargetForward.Dot(vOwnerForward); // Facestab?

		flMargin = std::min({ flMargin,
			fSlack(flPosVsTargetViewDot, flPosVsTargetViewMinDot),
			fSlack(flPosVsOwnerViewDot, flPosVsOwnerViewMinDot),
			fSlack(flViewAnglesDot, flViewAnglesMinDot) });

		return flPosVsTargetViewDot > flPosVsTargetViewMinDot && flPosVsOwnerViewDot > flPosVsOwnerViewMinDot && flViewAnglesDot > flViewAnglesMinDot;
	};

	Vec3 vTargetAngles = { 0.f, H::Entities.GetEyeAngles(pTarget->entindex()).y, 0.f };
	if (!(Vars::Aimbot::Melee::BackstabFlags.Value & Vars::Aimbot::Melee::BackstabFlagsEnum::AccountPing))
	{
		if (!fTestDots(vTargetAngles))
			return false;
	}
	else
	{
		if (Vars::Aimbot::Melee::BackstabFlags.Value & Vars::Aimbot::Melee::BackstabFlagsEnum::DoubleTest && !fTestDots(vTargetAngles))
			return false;

		vTargetAngles.y += H::Entities.GetDeltaAngles(pTarget->entindex()).y;
		if (!fTestDots(vTargetAngles))
			return false;
	}

	if (pMargin)
		*pMargin = flMargin;
	return flMargin >= Vars::Aimbot::Melee::BackstabMargin.Value;
}

int CAimbotMelee::CanHit(Target_t& tTarget, CTFPlayer* pLocal, CTFWeaponBase* pWeapon)
{
	if (Vars::Aimbot::General::Ignore.Value & Vars::Aimbot::General::IgnoreEnum::Unsimulated && H::Entities.GetChoke(tTarget.m_pEntity->entindex()) > Vars::Aimbot::General::TickTolerance.Value)
		return false;

	float flRange = SDK::AttribHookValue(m_flRange, "melee_range_multiplier", pWeapon);
	float flHull = SDK::AttribHookValue(18, "melee_bounds_multiplier", pWeapon);
	if (pLocal->m_flModelScale() > 1.0f)
	{
		flRange *= pLocal->m_flModelScale();
		flHull *= pLocal->m_flModelScale();
	}
	if (pWeapon->GetWeaponID() == TF_WEAPON_WRENCH && tTarget.m_pEntity->m_iTeamNum() == pLocal->m_iTeamNum())
	{
		flRange = 70;
		flHull = 18;
	}
	Vec3 vSwingMins = { -flHull, -flHull, -flHull };
	Vec3 vSwingMaxs = { flHull, flHull, flHull };
	auto& vSimRecords = m_mRecordMap[tTarget.m_pEntity->entindex()];

	// the server doesn't lag compensate teammates, so backtrack records would miss them:
	// aim where they'll be when the swing lands instead (our latency + the swing delay)
	const bool bTeammate = tTarget.m_iTargetType == TargetEnum::Player && tTarget.m_pEntity->m_iTeamNum() == pLocal->m_iTeamNum() && !SDK::FriendlyFire();

	std::vector<TickRecord*> vRecords = {};
	if (bTeammate)
	{
		auto pPlayer = tTarget.m_pEntity->As<CTFPlayer>();
		const float flTime = F::Backtrack.GetReal() + TICKS_TO_TIME(m_iSwingTicks);
		const Vec3 vOrigin = SDK::PredictOrigin(pPlayer->m_vecOrigin(), pPlayer->m_vecVelocity(), flTime, true,
			pPlayer->m_vecMins() + PLAYER_ORIGIN_COMPRESSION, pPlayer->m_vecMaxs() - PLAYER_ORIGIN_COMPRESSION, pPlayer->SolidMask());
		m_tTeamRecord = { pPlayer->m_flSimulationTime(), vOrigin, pPlayer->m_vecMins(), pPlayer->m_vecMaxs() };
		pPlayer->SetupBones(m_tTeamRecord.m_aBones, MAXSTUDIOBONES, BONE_USED_BY_ANYTHING, pPlayer->m_flSimulationTime()); // only for visuals
		vRecords = { &m_tTeamRecord };
	}
	else if (F::Backtrack.GetRecords(tTarget.m_pEntity, vRecords))
	{
		std::vector<int> vTimeMods = {};
		switch (Vars::Aimbot::Melee::SwingValidateMode.Value)
		{
		case Vars::Aimbot::Melee::SwingValidateModeEnum::Both:
			if (m_iSimulatedTicks != m_iSwingTicks)
				vTimeMods.push_back(m_iSimulatedTicks);
			[[fallthrough]];
		case Vars::Aimbot::Melee::SwingValidateModeEnum::Swing:
			vTimeMods.push_back(m_iSwingTicks);
			break;
		case Vars::Aimbot::Melee::SwingValidateModeEnum::Simulated:
			vTimeMods.push_back(m_iSimulatedTicks);
			break;
		}

		for (auto& tRecord : vSimRecords)
			vRecords.push_back(&tRecord);
		for (auto iTimeMod : vTimeMods)
			vRecords = F::Backtrack.GetValidRecords(vRecords, pLocal, true, -TICKS_TO_TIME(iTimeMod));
		if (vRecords.empty())
			return false;
	}
	else
	{
		F::Backtrack.m_tRecord = { tTarget.m_pEntity->m_flSimulationTime(), tTarget.m_pEntity->m_vecOrigin(), tTarget.m_pEntity->m_vecMins(), tTarget.m_pEntity->m_vecMaxs() };
		if (!tTarget.m_pEntity->SetupBones(F::Backtrack.m_tRecord.m_aBones, MAXSTUDIOBONES, BONE_USED_BY_ANYTHING, tTarget.m_pEntity->m_flSimulationTime()))
			return false;

		vRecords = { &F::Backtrack.m_tRecord };
	}

	CGameTrace trace = {};
	CTraceFilterHitscan filter = {};
	filter.pSkip = pLocal;

	// safest backstab: check every record and keep the one with the most margin instead of the first
	const bool bBackstab = Vars::Aimbot::Melee::AutoBackstab.Value && pWeapon->GetWeaponID() == TF_WEAPON_KNIFE;
	const bool bSafest = bBackstab && Vars::Aimbot::Melee::SafestBackstab.Value && vRecords.size() > 1;
	TickRecord* pBestRecord = nullptr;
	Vec3 vBestPos = {}, vBestAngle = {};
	float flBestMargin = -FLT_MAX, flBestCenter = FLT_MAX;
	const float flMid = (vRecords.size() - 1) / 2.f;

	for (size_t i = 0; i < vRecords.size(); i++)
	{
		auto pRecord = vRecords[i];
		// possibly account melee bounds as well?
		tTarget.m_vPos = m_vEyePos.Clamp(pRecord->m_vOrigin + pRecord->m_vMins, pRecord->m_vOrigin + pRecord->m_vMaxs);
		if (Vars::Aimbot::Melee::AutoBackstab.Value && pWeapon->GetWeaponID() == TF_WEAPON_KNIFE)
			tTarget.m_vPos.x = pRecord->m_vOrigin.x, tTarget.m_vPos.y = pRecord->m_vOrigin.y;
		Aim(G::CurrentUserCmd->viewangles, Math::CalcAngle(m_vEyePos, tTarget.m_vPos), tTarget.m_vAngleTo);
		if (!F::AimbotGlobal.ShouldAimAtAngle(tTarget.m_vAngleTo))
			continue;

		Vec3 vRestoreOrigin = tTarget.m_pEntity->GetAbsOrigin();
		Vec3 vRestoreMins = tTarget.m_pEntity->m_vecMins();
		Vec3 vRestoreMaxs = tTarget.m_pEntity->m_vecMaxs();

		tTarget.m_pEntity->SetAbsOrigin(pRecord->m_vOrigin);
		tTarget.m_pEntity->m_vecMins() = pRecord->m_vMins + PLAYER_ORIGIN_COMPRESSION;
		tTarget.m_pEntity->m_vecMaxs() = pRecord->m_vMaxs - PLAYER_ORIGIN_COMPRESSION;

		Vec3 vForward; Math::AngleVectors(tTarget.m_vAngleTo, &vForward);
		Vec3 vTraceEnd = m_vEyePos + vForward * flRange;

		SDK::TraceHull(m_vEyePos, vTraceEnd, {}, {}, MASK_SOLID, &filter, &trace);
		bool bReturn = trace.m_pEnt == tTarget.m_pEntity;
		if (!bReturn)
		{
			SDK::TraceHull(m_vEyePos, vTraceEnd, vSwingMins, vSwingMaxs, MASK_SOLID, &filter, &trace);
			bReturn = trace.m_pEnt == tTarget.m_pEntity;
		}

		float flMargin = 0.f;
		if (bReturn && bBackstab)
			bReturn = CanBackstab(tTarget.m_pEntity, pLocal, tTarget.m_vAngleTo, &flMargin);
		
		tTarget.m_pEntity->SetAbsOrigin(vRestoreOrigin);
		tTarget.m_pEntity->m_vecMins() = vRestoreMins;
		tTarget.m_pEntity->m_vecMaxs() = vRestoreMaxs;

		if (bReturn && bSafest)
		{	// most margin wins, records closer to the middle of the backtrack window break near ties
			const float flCenter = fabsf(float(i) - flMid);
			if (flMargin > flBestMargin + 1.f || fabsf(flMargin - flBestMargin) <= 1.f && flCenter < flBestCenter)
			{
				pBestRecord = pRecord, vBestPos = tTarget.m_vPos, vBestAngle = tTarget.m_vAngleTo;
				flBestMargin = flMargin, flBestCenter = flCenter;
			}
			continue;
		}

		if (bReturn)
		{
			tTarget.m_pRecord = pRecord;
			tTarget.m_bBacktrack = tTarget.m_iTargetType == TargetEnum::Player && !bTeammate;
			
			return true;
		}
		else if (!pBestRecord) switch (Vars::Aimbot::General::AimType.Value)
		{
		case Vars::Aimbot::General::AimTypeEnum::Smooth:
		case Vars::Aimbot::General::AimTypeEnum::Assistive:
		{
			auto vAngle = Math::CalcAngle(m_vEyePos, tTarget.m_vPos);

			Math::AngleVectors(vAngle, &vForward);
			vTraceEnd = m_vEyePos + vForward * flRange;

			SDK::TraceHull(m_vEyePos, vTraceEnd, vSwingMins, vSwingMaxs, MASK_SOLID, &filter, &trace);
			if (trace.m_pEnt == tTarget.m_pEntity)
				return 2;
		}
		}
	}

	if (pBestRecord)
	{
		tTarget.m_pRecord = pBestRecord;
		tTarget.m_vPos = vBestPos, tTarget.m_vAngleTo = vBestAngle;
		tTarget.m_bBacktrack = tTarget.m_iTargetType == TargetEnum::Player;
		return true;
	}

	return false;
}



bool CAimbotMelee::Aim(const Vec3& vCurAngle, const Vec3& vToAngle, Vec3& vOut, int iMethod)
{
	/*
	if (Vec3* pHoldAngle = F::Ticks.GetShootAngle())
	{
		vOut = *pHoldAngle;
		return true;
	}
	*/

	bool bReturn = false;
	switch (iMethod)
	{
	case Vars::Aimbot::General::AimTypeEnum::Plain:
	case Vars::Aimbot::General::AimTypeEnum::Silent:
	case Vars::Aimbot::General::AimTypeEnum::Locking:
		vOut = vToAngle;
		break;
	case Vars::Aimbot::General::AimTypeEnum::Smooth:
		vOut = vCurAngle.LerpAngle(vToAngle, Vars::Aimbot::General::AssistStrength.Value / 100.f);
		bReturn = true;
		break;
	case Vars::Aimbot::General::AimTypeEnum::Assistive:
		Vec3 vMouseDelta = G::CurrentUserCmd->viewangles.DeltaAngle(G::LastUserCmd->viewangles);
		Vec3 vTargetDelta = vToAngle.DeltaAngle(G::LastUserCmd->viewangles);
		float flMouseDelta = vMouseDelta.Length2DSqr(), flTargetDelta = vTargetDelta.Length2DSqr();
		vTargetDelta = vTargetDelta.Normalized() * sqrtf(std::min(flMouseDelta, flTargetDelta));
		vOut = vCurAngle - vMouseDelta + vMouseDelta.LerpAngle(vTargetDelta, Vars::Aimbot::General::AssistStrength.Value / 100.f);
		bReturn = true;
		break;
	}

	if (iMethod != Vars::Aimbot::General::AimTypeEnum::Silent || F::AntiCheatCompatibility.Active())
		Math::ClampAngles(vOut);
	return bReturn;
}

// assume angle calculated outside with other overload
void CAimbotMelee::Aim(CUserCmd* pCmd, Vec3& vAngles, int iMethod)
{
	bool bUnsure = F::Ticks.IsTimingUnsure();
	switch (iMethod)
	{
	case Vars::Aimbot::General::AimTypeEnum::Plain:
		if (G::Attacking != 1 && !bUnsure)
			break;
		[[fallthrough]];
	case Vars::Aimbot::General::AimTypeEnum::Smooth:
	case Vars::Aimbot::General::AimTypeEnum::Assistive:
		pCmd->viewangles = vAngles;
		I::EngineClient->SetViewAngles(vAngles);
		break;
	case Vars::Aimbot::General::AimTypeEnum::Silent:
		if (G::Attacking == 1 || bUnsure)
		{
			SDK::FixMovement(pCmd, vAngles);
			pCmd->viewangles = vAngles;
			G::PSilentAngles = true;
		}
		break;
	case Vars::Aimbot::General::AimTypeEnum::Locking:
		SDK::FixMovement(pCmd, vAngles);
		pCmd->viewangles = vAngles;
		G::SilentAngles = true;
	}
}

static inline void DrawVisuals(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, Target_t& tTarget, std::unordered_map<int, std::vector<Vec3>>& mPaths)
{
	G::AimTarget = { tTarget.m_pEntity->entindex(), I::GlobalVars->tickcount };
	G::AimPoint = { tTarget.m_vPos, I::GlobalVars->tickcount };

	bool bPath = Vars::Visuals::Prediction::SwingLines.Value && Vars::Visuals::Prediction::PlayerPath.Value;
	//bool bLine = Vars::Visuals::Line::TracersEnabled.Value;
	bool bBoxes = Vars::Visuals::Hitbox::BonesEnabled.Value & Vars::Visuals::Hitbox::BonesEnabledEnum::OnShot;
	bool bRealPath = Vars::Visuals::Prediction::RealPath.Value;
	if (bPath /*|| bLine*/ || bBoxes || bRealPath)
	{
		if (pCmd->buttons & IN_ATTACK && G::CanPrimaryAttack && pWeapon->m_flSmackTime() < 0.f)
		{
			G::LineStorage.clear();
			G::BoxStorage.clear();
			G::PathStorage.clear();

			if (bPath)
			{
				float flDuration = Vars::Visuals::Prediction::PlayerDrawDuration.Value;
				if (Vars::Colors::PlayerPathIgnoreZ.Value.a)
				{
					G::PathStorage.emplace_back(mPaths[pLocal->entindex()], !flDuration ? -int(mPaths[pLocal->entindex()].size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPathIgnoreZ.Value, Vars::Visuals::Prediction::PlayerPath.Value);
					G::PathStorage.emplace_back(mPaths[tTarget.m_pEntity->entindex()], !flDuration ? -int(mPaths[tTarget.m_pEntity->entindex()].size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPathIgnoreZ.Value, Vars::Visuals::Prediction::PlayerPath.Value);
				}
				if (Vars::Colors::PlayerPath.Value.a)
				{
					G::PathStorage.emplace_back(mPaths[pLocal->entindex()], !flDuration ? -int(mPaths[pLocal->entindex()].size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPath.Value, Vars::Visuals::Prediction::PlayerPath.Value, true);
					G::PathStorage.emplace_back(mPaths[tTarget.m_pEntity->entindex()], !flDuration ? -int(mPaths[tTarget.m_pEntity->entindex()].size()) : I::GlobalVars->curtime + flDuration, Vars::Colors::PlayerPath.Value, Vars::Visuals::Prediction::PlayerPath.Value, true);
				}
			}
			if (int iSwingTime = GetSwingTime(pWeapon, false); bRealPath && iSwingTime)
			{
				F::Aimbot.Store(pLocal, iSwingTime);
				F::Aimbot.Store(tTarget.m_pEntity, iSwingTime);
			}
		}
		if (G::Attacking == 1)
		{
			//if (bLine)
			//{
			//	Vec3 vEyePos = pLocal->GetShootPos();
			//	float flDist = vEyePos.DistTo(tTarget.m_vPos);
			//	Vec3 vForward; Math::AngleVectors(tTarget.m_vAngleTo, &vForward);

			//	if (Vars::Colors::LineIgnoreZ.Value.a)
			//		G::LineStorage.emplace_back(std::pair<Vec3, Vec3>(vEyePos, vEyePos + vForward * flDist), I::GlobalVars->curtime + Vars::Visuals::Line::DrawDuration.Value, Vars::Colors::LineIgnoreZ.Value);
			//	if (Vars::Colors::Line.Value.a)
			//		G::LineStorage.emplace_back(std::pair<Vec3, Vec3>(vEyePos, vEyePos + vForward * flDist), I::GlobalVars->curtime + Vars::Visuals::Line::DrawDuration.Value, Vars::Colors::Line.Value, true);
			//}
			if (bBoxes)
			{
				auto vBoxes = F::Visuals.GetHitboxes(tTarget.m_pRecord->m_aBones, tTarget.m_pEntity->As<CBaseAnimating>());
				G::BoxStorage.insert(G::BoxStorage.end(), vBoxes.begin(), vBoxes.end());

				//if (Vars::Colors::BoneHitboxEdgeIgnoreZ.Value.a || Vars::Colors::BoneHitboxFaceIgnoreZ.Value.a)
				//	G::BoxStorage.emplace_back(tTarget.m_pRecord->m_vOrigin, tTarget.m_pRecord->m_vMins, tTarget.m_pRecord->m_vMaxs, Vec3(), I::GlobalVars->curtime + Vars::Visuals::Hitbox::DrawDuration.Value, Vars::Colors::BoneHitboxEdgeIgnoreZ.Value, Vars::Colors::BoneHitboxFaceIgnoreZ.Value);
				//if (Vars::Colors::BoneHitboxEdge.Value.a || Vars::Colors::BoneHitboxFace.Value.a)
				//	G::BoxStorage.emplace_back(tTarget.m_pRecord->m_vOrigin, tTarget.m_pRecord->m_vMins, tTarget.m_pRecord->m_vMaxs, Vec3(), I::GlobalVars->curtime + Vars::Visuals::Hitbox::DrawDuration.Value, Vars::Colors::BoneHitboxEdge.Value, Vars::Colors::BoneHitboxFace.Value, true);
			}
		}
	}
}

void CAimbotMelee::Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	static int iStaticAimType = Vars::Aimbot::General::AimType.Value;
	const int iLastAimType = iStaticAimType;
	const int iRealAimType = Vars::Aimbot::General::AimType.Value;

	if (pWeapon->m_flSmackTime() > 0.f && !iRealAimType && iLastAimType)
		Vars::Aimbot::General::AimType.Value = iLastAimType;
	iStaticAimType = Vars::Aimbot::General::AimType.Value;

	if (F::AimbotGlobal.ShouldHoldAttack(pWeapon))
		pCmd->buttons |= IN_ATTACK;
	if (!Vars::Aimbot::General::AimType.Value
		|| !F::AimbotGlobal.ShouldAim() && pWeapon->m_flSmackTime() < 0.f)
		return;

	if (RunSapper(pLocal, pWeapon, pCmd))
		return;

	auto vTargets = F::AimbotGlobal.ManageTargets(GetTargets, pLocal, pWeapon, Vars::Aimbot::General::TargetSelectionEnum::Distance);
	if (vTargets.empty())
		return;

	//if (!G::AimTarget.m_iEntIndex)
	//	G::AimTarget = { vTargets.front().m_pEntity->entindex(), I::GlobalVars->tickcount, 0 };

	UpdateInfo(pLocal, pWeapon, pCmd, vTargets);
	for (auto& tTarget : vTargets)
	{
		const auto iResult = CanHit(tTarget, pLocal, pWeapon);
		if (!iResult) continue;
		if (iResult == 2)
		{
			G::AimTarget = { tTarget.m_pEntity->entindex(), I::GlobalVars->tickcount, 0 };
			Aim(pCmd, tTarget.m_vAngleTo);
			break;
		}

		if (Vars::Aimbot::General::AutoShoot.Value && pWeapon->m_flSmackTime() < 0.f)
		{
			if (m_bShouldSwing)
				pCmd->buttons |= IN_ATTACK;
			if (m_iDoubletapTicks)
				F::Ticks.m_bDoubletap = true;
		}

		G::Attacking = SDK::IsAttacking(pLocal, pWeapon, pCmd, true);
		if (G::Attacking == 1)
		{
			if (tTarget.m_bBacktrack)
				pCmd->tick_count = TIME_TO_TICKS(tTarget.m_pRecord->m_flSimTime) + TIME_TO_TICKS(F::Backtrack.GetFakeInterp());
			// bug: fast old records seem to be progressively more unreliable ?
		}
		else
		{
			m_vEyePos = pLocal->GetShootPos();
			Aim(G::CurrentUserCmd->viewangles, Math::CalcAngle(m_vEyePos, tTarget.m_vPos), tTarget.m_vAngleTo);
		}
		DrawVisuals(pLocal, pWeapon, pCmd, tTarget, m_mPaths);

		Aim(pCmd, tTarget.m_vAngleTo);
		break;
	}
}

static inline int GetAttachment(CBaseObject* pBuilding, int i)
{
	int iAttachment = pBuilding->GetBuildPointAttachmentIndex(i);
	if (pBuilding->IsSentrygun() && pBuilding->m_iUpgradeLevel() > 1)
		iAttachment = 3; // idk why this is needed
	return iAttachment;
}
bool CAimbotMelee::FindNearestBuildPoint(CBaseObject* pBuilding, CTFPlayer* pLocal, Vec3& vPoint)
{
	bool bFoundPoint = false;

	m_vEyePos = pLocal->GetShootPos();
	static auto tf_obj_max_attach_dist = H::ConVars.FindVar("tf_obj_max_attach_dist");
	float flNearestPoint = tf_obj_max_attach_dist->GetFloat();

	for (int i = 0; i < pBuilding->GetNumBuildPoints(); i++)
	{
		Vector vOrigin;
		if (pBuilding->GetAttachment(GetAttachment(pBuilding, i), vOrigin))
		{
			if (!SDK::VisPos(pLocal, pBuilding, m_vEyePos, vOrigin))
				continue;

			float flDist = (vOrigin - pLocal->m_vecOrigin()).Length();
			if (flDist < flNearestPoint)
			{
				flNearestPoint = flDist;
				vPoint = vOrigin;
				bFoundPoint = true;
			}
		}
	}

	return bFoundPoint;
}

bool CAimbotMelee::RunSapper(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (pWeapon->GetWeaponID() != TF_WEAPON_BUILDER)
		return false;

	const Vec3 vLocalPos = F::Ticks.GetShootPos();
	const Vec3 vLocalAngles = I::EngineClient->GetViewAngles();

	std::vector<Target_t> vTargets;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::BuildingEnemy))
	{
		if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pWeapon))
			continue;

		auto pBuilding = pEntity->As<CBaseObject>();
		if (pBuilding->m_bHasSapper() || !pBuilding->IsInValidTeam())
			continue;

		Vec3 vPoint;
		if (!FindNearestBuildPoint(pBuilding, pLocal, vPoint))
			continue;

		Vec3 vAngleTo = Math::CalcAngle(vLocalPos, vPoint);
		const float flFOVTo = Math::CalcFov(vLocalAngles, vAngleTo);
		const float flDistTo = vLocalPos.DistToSqr(vPoint);
		if (flFOVTo > Vars::Aimbot::General::AimFOV.Value)
			continue;

		vTargets.emplace_back(pBuilding, TargetEnum::Unknown, vPoint, vAngleTo, flFOVTo, flDistTo);
	}
	F::AimbotGlobal.SortTargetsPre(vTargets, Vars::Aimbot::General::TargetSelectionEnum::Distance);
	if (vTargets.empty())
		return true;

	auto& tTarget = vTargets.front();

	bool bShouldAim = true;
	if (Vars::Aimbot::General::AutoShoot.Value)
		pCmd->buttons |= IN_ATTACK;
	else
		bShouldAim = pCmd->buttons & IN_ATTACK;
	if (Vars::Aimbot::General::AimType.Value == Vars::Aimbot::General::AimTypeEnum::Silent)
		bShouldAim &= !I::ClientState->chokedcommands && F::Ticks.CanChoke(true);
		
	if (bShouldAim)
	{
		G::AimTarget = { tTarget.m_pEntity->entindex(), I::GlobalVars->tickcount };
		G::AimPoint = { tTarget.m_vPos, I::GlobalVars->tickcount };

		G::Attacking = true;

		Aim(pCmd->viewangles, Math::CalcAngle(m_vEyePos, tTarget.m_vPos), tTarget.m_vAngleTo);
		tTarget.m_vAngleTo.x = pCmd->viewangles.x; // we don't need to care about pitch
		Aim(pCmd, tTarget.m_vAngleTo);
	}

	return true;
}

void CAimbotMelee::ManualSwitch()
{	// the user picked a weapon themselves: stop forcing the melee until nobody has been close for a moment
	if (!Vars::Aimbot::Melee::AutoMelee.Value)
		return;

	const double dTime = SDK::PlatFloatTime();
	if (!m_bAutoMeleePaused && (m_bAutoMelee || dTime - m_dLastNearTime < 0.5))
		F::Output.Automation("Auto melee", "en pausa (cambio de arma manual)");
	m_bAutoMeleePaused = true, m_bAutoMelee = false;
	m_iPreviousWeapon = 0; // they chose their weapon, nothing to switch back to
	m_dLastNearTime = dTime;
}

bool CAimbotMelee::KeepDisguise(CTFPlayer* pLocal)
{	// pulling the knife out or running at someone gives a disguised spy away, and moving while
	// feigning death with the dead ringer undoes the whole point of it (cloaked is fine though)
	return Vars::Aimbot::Melee::KeepDisguise.Value
		&& (pLocal->InCond(TF_COND_DISGUISED) || pLocal->InCond(TF_COND_DISGUISING) || pLocal->InCond(TF_COND_FEIGN_DEATH));
}

void CAimbotMelee::RunAutoMelee(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (!Vars::Aimbot::Melee::AutoMelee.Value || !pLocal->IsAlive())
	{
		m_bAutoMelee = m_bAutoMeleePaused = false;
		return;
	}
	if (pLocal->IsTaunting() || pLocal->IsInvulnerable() || KeepDisguise(pLocal))
	{
		m_bAutoMelee = false;
		return;
	}

	CTFWeaponBase* pMelee = nullptr;
	for (int i = 0; i < MAX_WEAPONS; i++)
	{
		auto pSlotWeapon = pLocal->GetWeaponFromSlot(i);
		if (pSlotWeapon && pSlotWeapon->GetSlot() == SLOT_MELEE)
		{
			pMelee = pSlotWeapon;
			break;
		}
	}
	if (!pMelee)
	{
		m_bAutoMelee = false;
		return;
	}

	// is a valid enemy close, visible and inside the aim fov
	const Vec3 vEyePos = pLocal->GetShootPos();
	const Vec3 vAngles = I::EngineClient->GetViewAngles();
	int iNear = 0; float flNearDist = 0.f;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pMelee))
			continue;

		const Vec3 vCenter = pEntity->GetCenter();
		const float flDist = vEyePos.DistTo(vCenter);
		if (flDist > Vars::Aimbot::Melee::AutoMeleeDistance.Value
			|| Math::CalcFov(vAngles, Math::CalcAngle(vEyePos, vCenter)) > F::AimbotGlobal.GetAimFOV()
			|| !SDK::VisPosWorld(pLocal, pEntity, vEyePos, vCenter, MASK_SHOT))
			continue;

		iNear = pEntity->entindex(), flNearDist = flDist;
		break;
	}
	const bool bNear = iNear != 0;

	const double dTime = SDK::PlatFloatTime();
	if (bNear)
		m_dLastNearTime = dTime;
	else if (m_bAutoMeleePaused && dTime - m_dLastNearTime > 0.5)
		m_bAutoMeleePaused = false;

	if (bNear)
	{
		if (pWeapon != pMelee)
		{
			// the user switched away by hand, don't fight them while enemies are still close
			if (m_bAutoMeleePaused)
			{
				m_bAutoMelee = false;
				return;
			}
			// keep healing: don't drop the medigun while it heals someone or has the uber ready (or running)
			if (Vars::Aimbot::Melee::KeepHealing.Value && pWeapon->GetWeaponID() == TF_WEAPON_MEDIGUN)
			{
				auto pMedigun = pWeapon->As<CWeaponMedigun>();
				if (pMedigun->m_hHealingTarget().Get() || pMedigun->m_flChargeLevel() >= 1.f || pMedigun->m_bChargeRelease())
				{
					m_bAutoMelee = false;
					return;
				}
			}
			// can't switch weapons while charging with a shield
			if (pLocal->InCond(TF_COND_SHIELD_CHARGE) || !pMelee->CanBeSelected())
			{
				m_bAutoMelee = false;
				return;
			}
			if (!m_bAutoMelee)
			{
				m_iPreviousWeapon = pWeapon->entindex();
				F::Output.Automation("Auto melee", std::format("saca la melee ({} a {:.0f} u)", F::Output.PlayerName(iNear), flNearDist));
			}
			pCmd->weaponselect = pMelee->entindex();
		}
		else if (!m_bAutoMelee)
			m_iPreviousWeapon = 0; // melee was already out, nothing to switch back to
		m_bAutoMelee = true;
	}
	else if (m_bAutoMelee && dTime - m_dLastNearTime > 0.5)
	{
		m_bAutoMelee = false;
		if (Vars::Aimbot::Melee::AutoMeleeSwitchBack.Value && pWeapon == pMelee && m_iPreviousWeapon)
		{
			for (int i = 0; i < MAX_WEAPONS; i++)
			{
				auto pSlotWeapon = pLocal->GetWeaponFromSlot(i);
				if (pSlotWeapon && pSlotWeapon->entindex() == m_iPreviousWeapon && pSlotWeapon->CanBeSelected())
				{
					pCmd->weaponselect = m_iPreviousWeapon;
					F::Output.Automation("Auto melee", "vuelve al arma anterior");
					break;
				}
			}
		}
		m_iPreviousWeapon = 0;
	}
}

void CAimbotMelee::RunAutoDash(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Aimbot::General::AimType.Value && !m_bAutoMelee)
		return;

	auto pWeapon = H::Entities.GetWeapon();
	if (!pWeapon || SDK::GetWeaponType(pWeapon) != EWeaponType::MELEE || KeepDisguise(pLocal))
		return;

	const bool bKnife = pWeapon->GetWeaponID() == TF_WEAPON_KNIFE && Vars::Aimbot::Melee::AutoBackstab.Value;
	const bool bDash = Vars::Aimbot::Melee::AutoDash.Value;
	const bool bWarp = bKnife && Vars::Aimbot::Melee::WarpBackstab.Value
		&& F::Ticks.m_iShiftedTicks >= 4 && !F::Ticks.m_bDoubletap && !F::Ticks.m_bRecharge && !F::Ticks.m_bSpeedhack;
	const bool bBack = bKnife && (bDash && Vars::Aimbot::Melee::DashToBack.Value || bWarp);
	if (!bDash && !bWarp)
		return;

	const Vec3 vOrigin = pLocal->m_vecOrigin();
	const Vec3 vEyePos = pLocal->GetShootPos();
	const Vec3 vAngles = I::EngineClient->GetViewAngles();
	const float flReach = SDK::AttribHookValue(float(pWeapon->GetSwingRange()), "melee_range_multiplier", pWeapon) + 24.f;

	// how far a warp takes us: it runs at most "warp rate" ticks, speeding up from our current speed (on the ground)
	static auto sv_accelerate = H::ConVars.FindVar("sv_accelerate");
	auto WarpDistance = [&](const Vec3* pDir)
	{
		const int iTicks = std::min(F::Ticks.m_iShiftedTicks, Vars::Doubletap::WarpRate.Value);
		const float flMaxSpeed = pLocal->m_flMaxspeed();
		const float flAccel = pLocal->IsOnGround() && sv_accelerate ? sv_accelerate->GetFloat() * flMaxSpeed * TICK_INTERVAL : 0.f;
		const Vec3 vVelocity = pLocal->m_vecVelocity().To2D();
		float flSpeed = pDir ? std::max(vVelocity.Dot(*pDir), 0.f) : vVelocity.Length2D();
		float flDist = 0.f;
		for (int i = 0; i < iTicks; i++)
		{
			flSpeed = std::min(flSpeed + flAccel, std::max(flMaxSpeed, flSpeed));
			flDist += flSpeed * TICK_INTERVAL;
		}
		return flDist;
	};
	const float flWarpDist = bWarp ? WarpDistance(nullptr) : 0.f;

	float flBestDist = bDash ? Vars::Aimbot::Melee::AutoDashRange.Value : 0.f;
	if (bWarp)
		flBestDist = std::max(flBestDist, flWarpDist);
	std::optional<Vec3> vBestPos = std::nullopt, vBestBack = std::nullopt;
	int iBest = 0;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		if (F::AimbotGlobal.ShouldIgnore(pEntity, pLocal, pWeapon))
			continue;

		const Vec3 vCenter = pEntity->GetCenter();
		if (Math::CalcFov(vAngles, Math::CalcAngle(vEyePos, vCenter)) > F::AimbotGlobal.GetAimFOV()
			|| !SDK::VisPosWorld(pLocal, pEntity, vEyePos, vCenter, MASK_SHOT))
			continue;

		std::vector<Vec3> vPositions = { pEntity->m_vecOrigin() };
		std::vector<TickRecord*> vRecords = {};
		if (F::Backtrack.GetRecords(pEntity, vRecords))
		{
			for (auto pRecord : F::Backtrack.GetValidRecords(vRecords, pLocal))
				vPositions.push_back(pRecord->m_vOrigin);
		}

		if (!bBack)
		{	// walk to the closest position the backtrack can still hit
			Vec3 vPos = vPositions.front();
			for (auto& vRecord : vPositions)
			{
				if (vOrigin.DistTo2D(vRecord) < vOrigin.DistTo2D(vPos))
					vPos = vRecord;
			}

			const float flDist = vOrigin.DistTo(vPos);
			if (flDist > flBestDist)
				continue;

			flBestDist = flDist;
			vBestPos = flDist > flReach ? std::optional<Vec3>(vPos) : std::nullopt;
			iBest = pEntity->entindex();
			if (!vBestPos)
				break; // someone is already in reach, let the melee aimbot swing
			continue;
		}

		// the server rewinds positions but not where the target looks, so use its current (predicted) view
		const int iIndex = pEntity->entindex();
		const float flYaw = Math::Deg2Rad(H::Entities.GetEyeAngles(iIndex).y + H::Entities.GetDeltaAngles(iIndex).y);
		const Vec3 vForward = { cosf(flYaw), sinf(flYaw), 0.f };
		const Vec3 vRight = { vForward.y, -vForward.x, 0.f };

		bool bInPosition = false;
		for (auto& vRecord : vPositions)
		{
			Vec3 vToLocal = (vOrigin - vRecord).To2D();
			const float flRecordDist = vToLocal.Normalize();
			if (flRecordDist <= flReach && vForward.Dot(vToLocal) < -0.5f)
			{
				bInPosition = true; // already behind this record, let the auto backstab stab
				break;
			}

			const Vec3 vBack = vRecord - vForward * 40.f;
			const float flDist = vOrigin.DistTo2D(vBack);
			if (flDist > flBestDist)
				continue;

			// coming from the front, go around the side first so we don't walk into their view
			Vec3 vGoal = vBack;
			if (vForward.Dot(vToLocal) > 0.f)
			{
				const Vec3 vSide = vRecord + (vRight.Dot(vToLocal) >= 0.f ? vRight : vRight * -1.f) * 60.f;
				if (vOrigin.DistTo2D(vSide) > 24.f)
					vGoal = vSide;
			}

			flBestDist = flDist;
			vBestPos = vGoal, vBestBack = vBack;
			iBest = pEntity->entindex();
		}
		if (bInPosition)
		{
			vBestPos = vBestBack = std::nullopt;
			break;
		}
	}

	if (!vBestPos)
		return;

	// close enough to cover the distance with the stored ticks (moving towards their back)
	bool bWarpNow = false;
	if (bWarp && vBestBack)
	{
		Vec3 vDir = (*vBestBack - vOrigin).To2D();
		const float flDist = vDir.Normalize();
		bWarpNow = flDist <= WarpDistance(&vDir);
	}

	int iState = 0;
	if (bWarpNow)
	{	// warp straight to their back
		SDK::WalkTo(pCmd, pLocal, *vBestBack);
		F::Ticks.m_bForceWarp = true;
		iState = 4;
	}
	else if (bDash)
	{
		SDK::WalkTo(pCmd, pLocal, *vBestPos);
		iState = !vBestBack ? 1 : vBestPos->DistTo2D(*vBestBack) > 1.f ? 2 : 3;
	}

	if (iState)
	{
		const double dTime = SDK::PlatFloatTime();
		if (iState != m_iDashState || iBest != m_iDashTarget || dTime - m_dDashTime > 0.5)
		{	// report when it starts or changes what it's doing
			const std::string sName = F::Output.PlayerName(iBest);
			switch (iState)
			{
			case 1: F::Output.Automation("Auto dash", std::format("corre hacia {}", sName)); break;
			case 2: F::Output.Automation("Auto dash", std::format("rodea a {}", sName)); break;
			case 3: F::Output.Automation("Auto dash", std::format("va a la espalda de {}", sName)); break;
			case 4: F::Output.Automation("Warp backstab", std::format("warp a la espalda de {}", sName)); break;
			}
		}
		m_iDashState = iState, m_iDashTarget = iBest, m_dDashTime = dTime;
	}
}

int CAimbotMelee::DrawDash(CTFPlayer* pLocal, int iLine)
{
	if (!Vars::Aimbot::Melee::DashIndicator.Value || !m_iDashState || !pLocal->IsAlive()
		|| SDK::PlatFloatTime() - m_dDashTime > 0.25)
		return 0;

	const char* sText = "DASH";
	switch (m_iDashState)
	{
	case 2: sText = "DASH: RODEANDO"; break;
	case 3: sText = "DASH: ESPALDA"; break;
	case 4: sText = "WARP BACKSTAB"; break;
	}
	F::FakeLag.DrawAlert(sText, iLine);
	return 1;
}
