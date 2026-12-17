#include "Misc.h"

#include "../Backtrack/Backtrack.h"
#include "../Ticks/Ticks.h"
#include "../Players/PlayerUtils.h"
#include "../Aimbot/AutoRocketJump/AutoRocketJump.h"
#include "../Aimbot/AimbotMelee/AimbotMelee.h"
#include "../AntiCheatCompatibility/AntiCheatCompatibility.h"
#include "../Output/Output.h"

void CMisc::RunPre(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	CheatsBypass();
	WeaponSway();
	AntiAFK(pLocal, pCmd);
	InstantRespawnMVM(pLocal);
	NoisemakerSpam(pLocal);
	AutoDeadRinger(pLocal, pCmd);
	AutoUber(pLocal, pCmd);
	AutoDisguise(pLocal);
	if (!pLocal->IsAlive() || pLocal->IsAGhost() || pLocal->m_MoveType() != MOVETYPE_WALK || pLocal->IsSwimming()
		|| pLocal->IsTaunting() || pLocal->InCond(TF_COND_SHIELD_CHARGE))
		return;

	AutoJump(pLocal, pCmd);
	EdgeJump(pLocal, pCmd);
	if (pLocal->InCond(TF_COND_HALLOWEEN_KART))
		return;

	AutoJumpbug(pLocal, pCmd);
	AutoFaNJump(pLocal, pCmd);
	AutoRevJump(pLocal, pCmd);
	AutoStrafe(pLocal, pCmd);
	F::AimbotMelee.RunAutoDash(pLocal, pCmd);
	AutoPeek(pLocal, pCmd);
	MovementLock(pLocal, pCmd);
	BreakJump(pLocal, pCmd);
}

void CMisc::RunPost(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!pLocal->IsAlive() || pLocal->IsAGhost() || pLocal->m_MoveType() != MOVETYPE_WALK || pLocal->IsSwimming()
		|| pLocal->InCond(TF_COND_SHIELD_CHARGE))
		return;

	if (pLocal->IsTaunting() || pLocal->InCond(TF_COND_HALLOWEEN_KART))
		TauntKartControl(pLocal, pCmd);
	else
	{
		EdgeJump(pLocal, pCmd, true);
		AutoPeek(pLocal, pCmd, true);
		FastMovement(pLocal, pCmd);
	}
}



void CMisc::AutoJump(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::Bunnyhop.Value)
		return;

	if (auto pWeapon = H::Entities.GetWeapon(); pWeapon && pWeapon->GetWeaponID() == TF_WEAPON_GRAPPLINGHOOK && pWeapon->As<CTFGrapplingHook>()->m_hProjectile())
		return;

	static bool bStaticAttempted = false, bStaticValid = false;
	bool bLastAttempted = bStaticAttempted, bLastValid = bStaticValid;
	bool bCurrAttempted = bStaticAttempted = G::OriginalCmd.buttons & IN_JUMP, bCurrValid = bStaticValid = pLocal->m_hGroundEntity() && !pLocal->IsDucking();
	if (!bCurrValid || bCurrValid && G::LastUserCmd->buttons & IN_JUMP)
		pCmd->buttons &= ~IN_JUMP;

	static float flLastAttempt = 0.f;
	bool bPressed = bCurrAttempted && !bLastAttempted;
	bool bParachute = SDK::AttribHookValue(0, "parachute_attribute", pLocal) && !pLocal->InCond(TF_COND_PARACHUTE_ACTIVE);
	bool bAllow = !bParachute || G::OriginalCmd.buttons & IN_DUCK; // evil we don't want to manual
	bool bManual = bAllow && (bPressed || bParachute && I::GlobalVars->curtime < flLastAttempt + 0.1f);
	if (bPressed && !bCurrValid)
		flLastAttempt = I::GlobalVars->curtime;
	if (bManual)
		pCmd->buttons |= IN_JUMP;

	F::AntiCheatCompatibility.BunnyHop(pCmd, bCurrValid, bLastValid);
}

void CMisc::AutoJumpbug(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::AutoJumpbug.Value || !(pCmd->buttons & IN_DUCK) || pLocal->m_hGroundEntity() || pLocal->m_vecVelocity().z > -650.f)
		return;

	float flUnduckHeight = 20 * pLocal->m_flModelScale();
	float flTraceDistance = flUnduckHeight + 2;

	CGameTrace trace = {};
	CTraceFilterWorldAndPropsOnly filter = {};

	Vec3 vOrigin = pLocal->m_vecOrigin();
	SDK::TraceHull(vOrigin, vOrigin - Vec3(0, 0, flTraceDistance), pLocal->m_vecMins(), pLocal->m_vecMaxs(), pLocal->SolidMask(), &filter, &trace);
	if (!trace.DidHit() || trace.fraction * flTraceDistance < flUnduckHeight) // don't try if we aren't in range to unduck or are too low
		return;

	pCmd->buttons &= ~IN_DUCK;
	pCmd->buttons |= IN_JUMP;
}

void CMisc::AutoFaNJump(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::AutoFaNJump.Value || G::Attacking == 1 || pLocal->m_bScattergunJump() || pLocal->m_vecVelocity().To2D().IsZero())
		return;

	if (auto pWeapon = H::Entities.GetWeapon(); SDK::AttribHookValue(0, "set_scattergun_has_knockback", pWeapon) != 1)
		return;

	Vec3 vAngles = { 45.f, Math::VectorAngles(pLocal->m_vecVelocity()).y };
	SDK::FixMovement(pCmd, vAngles);
	pCmd->viewangles = vAngles;
	pCmd->buttons |= IN_ATTACK;
	if (pLocal->m_hGroundEntity())
		pCmd->buttons |= IN_JUMP;
}

void CMisc::AutoRevJump(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::AutoRevJump.Value || !pLocal->m_hGroundEntity())
		return;

	if (auto pWeapon = H::Entities.GetWeapon(); !pWeapon || pWeapon->GetWeaponID() != TF_WEAPON_MINIGUN || pWeapon->As<CTFMinigun>()->m_iWeaponState() != AC_STATE_IDLE)
		return;

	if (!(pCmd->buttons & IN_ATTACK2) || G::LastUserCmd->buttons & IN_ATTACK2)
		return;

	pCmd->buttons |= IN_JUMP;
}

void CMisc::AutoStrafe(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::AutoStrafe.Value || pLocal->m_hGroundEntity() || !(pLocal->m_afButtonLast() & IN_JUMP) && (pCmd->buttons & IN_JUMP))
		return;

	switch (Vars::Misc::Movement::AutoStrafe.Value)
	{
	case Vars::Misc::Movement::AutoStrafeEnum::Legit:
	{
		static auto cl_sidespeed = H::ConVars.FindVar("cl_sidespeed");
		const float flSideSpeed = cl_sidespeed->GetFloat();

		if (pCmd->mousedx)
		{
			pCmd->forwardmove = 0.f;
			pCmd->sidemove = pCmd->mousedx > 0 ? flSideSpeed : -flSideSpeed;
		}
		break;
	}
	case Vars::Misc::Movement::AutoStrafeEnum::Directional:
	{
		// credits: KGB
		if (!(pCmd->buttons & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)))
			break;

		float flForward = pCmd->forwardmove, flSide = pCmd->sidemove;
		Vec3 vForward, vRight; Math::AngleVectors(pCmd->viewangles, &vForward, &vRight, nullptr);
		vForward.Normalize2D(), vRight.Normalize2D();

		Vec3 vWishDir = Math::VectorAngles({ vForward.x * flForward + vRight.x * flSide, vForward.y * flForward + vRight.y * flSide, 0.f });
		Vec3 vCurDir = Math::VectorAngles(pLocal->m_vecVelocity());
		float flDirDelta = Math::NormalizeAngle(vWishDir.y - vCurDir.y);
		if (fabsf(flDirDelta) > Vars::Misc::Movement::AutoStrafeMaxDelta.Value)
			break;

		float flTurnScale = Math::RemapVal(Vars::Misc::Movement::AutoStrafeTurnScale.Value, 0.f, 1.f, 0.9f, 1.f);
		float flRotation = Math::Deg2Rad((flDirDelta > 0.f ? -90.f : 90.f) + flDirDelta * flTurnScale);
		float flCosRot = cosf(flRotation), flSinRot = sinf(flRotation);

		pCmd->forwardmove = flCosRot * flForward - flSinRot * flSide;
		pCmd->sidemove = flSinRot * flForward + flCosRot * flSide;
	}
	}
}

void CMisc::MovementLock(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	static bool bLock = false;

	if (!Vars::Misc::Movement::MovementLock.Value)
	{
		bLock = false;
		return;
	}

	static Vec3 vMove = {}, vView = {};
	if (!bLock)
	{
		bLock = true;
		vMove = { pCmd->forwardmove, pCmd->sidemove, pCmd->upmove };
		vView = pCmd->viewangles;
	}

	pCmd->forwardmove = vMove.x, pCmd->sidemove = vMove.y, pCmd->upmove = vMove.z;
	SDK::FixMovement(pCmd, vView, pCmd->viewangles);
}

void CMisc::BreakJump(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!Vars::Misc::Movement::BreakJump.Value || F::AutoRocketJump.IsRunning())
		return;

	static bool bStaticJump = false;
	const bool bLastJump = bStaticJump;
	const bool bCurrJump = bStaticJump = pCmd->buttons & IN_JUMP;

	static int iTickSinceGrounded = -1;
	if (pLocal->m_hGroundEntity().Get())
		iTickSinceGrounded = -1;
	iTickSinceGrounded++;

	switch (iTickSinceGrounded)
	{
	case 0:
		if (bLastJump || !bCurrJump || pLocal->IsDucking())
			return;
		break;
	case 1:
		break;
	default:
		return;
	}

	pCmd->buttons |= IN_DUCK;
}

void CMisc::AntiAFK(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	static Timer tTimer = {};

	if (pCmd->buttons & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT) || !pLocal->IsAlive())
		tTimer.Update();
	else if (Vars::Misc::Automation::AntiAFK.Value && tTimer.Run(25.f))
		pCmd->buttons |= IN_FORWARD;
}

void CMisc::InstantRespawnMVM(CTFPlayer* pLocal)
{
	if (!Vars::Misc::MannVsMachine::InstantRespawn.Value || pLocal->IsAlive())
		return;

	KeyValues* kv = new KeyValues("MVM_Revive_Response");
	kv->SetBool("accepted", true);
	I::EngineClient->ServerCmdKeyValues(kv);
}

void CMisc::NoisemakerSpam(CTFPlayer* pLocal)
{
	if (!Vars::Misc::Exploits::NoisemakerSpam.Value || !pLocal->IsAlive() || pLocal->IsAGhost()
		|| pLocal->m_bUsingActionSlot() || pLocal->m_flNextNoiseMakerTime() > I::GlobalVars->curtime)
		return;

	KeyValues* kv = new KeyValues("use_action_slot_item_server");
	I::EngineClient->ServerCmdKeyValues(kv);
}

void CMisc::CheatsBypass()
{
	static bool bCheatSet = false;
	static auto sv_cheats = H::ConVars.FindVar("sv_cheats");
	if (Vars::Misc::Exploits::CheatsBypass.Value)
	{
		sv_cheats->m_nValue = 1;
		bCheatSet = true;
	}
	else if (bCheatSet)
	{
		sv_cheats->m_nValue = 0;
		bCheatSet = false;
	}
}

void CMisc::WeaponSway()
{
	static auto cl_wpn_sway_interp = H::ConVars.FindVar("cl_wpn_sway_interp");
	static auto cl_wpn_sway_scale = H::ConVars.FindVar("cl_wpn_sway_scale");

	bool bSway = Vars::Visuals::Viewmodel::SwayInterp.Value || Vars::Visuals::Viewmodel::SwayScale.Value;
	cl_wpn_sway_interp->SetValue(bSway ? Vars::Visuals::Viewmodel::SwayInterp.Value : 0.f);
	cl_wpn_sway_scale->SetValue(bSway ? Vars::Visuals::Viewmodel::SwayScale.Value : 0.f);
}



void CMisc::TauntKartControl(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (Vars::Misc::Automation::TauntControl.Value && pLocal->IsTaunting() && pLocal->m_bAllowMoveDuringTaunt())
	{
		if (pLocal->m_bTauntForceMoveForward())
		{
			if (pCmd->buttons & IN_BACK)
				pCmd->viewangles.x = 91.f;
			else if (!(pCmd->buttons & IN_FORWARD))
				pCmd->viewangles.x = 90.f;
		}
		if (pCmd->buttons & IN_MOVELEFT)
			pCmd->sidemove = pCmd->viewangles.x == 90.f ? -450.f : -pLocal->m_flTauntForceMoveForwardSpeed();
		else if (pCmd->buttons & IN_MOVERIGHT)
			pCmd->sidemove = pCmd->viewangles.x == 90.f ? 450.f : pLocal->m_flTauntForceMoveForwardSpeed();
	}
	else if (Vars::Misc::Automation::KartControl.Value && pLocal->InCond(TF_COND_HALLOWEEN_KART))
	{
		bool bChoke = I::ClientState->chokedcommands < 3 && F::Ticks.CanChoke(true);
		float flForward = fabsf(pCmd->forwardmove), flSide = pCmd->sidemove * (!bChoke ? 0.f : pCmd->forwardmove < 0.f ? -1 : 1);

		Vec3 vForward, vRight; Math::AngleVectors(pCmd->viewangles, &vForward, &vRight, nullptr);
		vForward.Normalize2D(), vRight.Normalize2D();

		pCmd->viewangles.x = 90.f;
		G::SilentAngles = true;

		if (!(pCmd->buttons & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)))
			return;

		if (pCmd->forwardmove < 0.f)
			pCmd->viewangles.x = 91.f;
		else if (pCmd->forwardmove > 0.f || flSide)
			pCmd->viewangles.x = 10.f;
		pCmd->forwardmove = 0.f;

		if (!flForward && !flSide)
			return;

		pCmd->forwardmove = 450.f;
		if (flSide)
		{
			Vec3 vWishDir = Math::VectorAngles({ vForward.x * flForward + vRight.x * flSide, vForward.y * flForward + vRight.y * flSide, 0.f });
			pCmd->viewangles.y = vWishDir.y;
			G::PSilentAngles = true;
		}
	}
}

void CMisc::FastMovement(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	if (!pLocal->m_hGroundEntity() || pLocal->InCond(TF_COND_HALLOWEEN_KART))
		return;

	const float flSpeed = pLocal->m_vecVelocity().Length2D();
	const int flMaxSpeed = std::min(pLocal->m_flMaxspeed() * 0.9f, 520.f) - 10.f;
	const int iRun = !pCmd->forwardmove && !pCmd->sidemove ? 0 : flSpeed < flMaxSpeed ? 1 : 2;

	switch (iRun)
	{
	case 0:
	{
		if (!Vars::Misc::Movement::FastStop.Value || !flSpeed)
			return;

		Vec3 vDirection = pLocal->m_vecVelocity().ToAngle();
		vDirection.y = pCmd->viewangles.y - vDirection.y;
		Vec3 vNegatedDirection = vDirection.FromAngle() * -flSpeed;
		pCmd->forwardmove = vNegatedDirection.x;
		pCmd->sidemove = vNegatedDirection.y;

		break;
	}
	case 1:
	{
		if ((pLocal->IsDucking() ? !Vars::Misc::Movement::DuckSpeed.Value : !Vars::Misc::Movement::FastAccelerate.Value)
			|| F::AntiCheatCompatibility.Active()
			|| G::Attacking == 1 || F::Ticks.m_bDoubletap || F::Ticks.m_bSpeedhack || F::Ticks.m_bRecharge || G::AntiAim)
			return;

		if (!(pCmd->buttons & (IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT)))
			return;

		bool bChoke = !I::ClientState->chokedcommands && F::Ticks.CanChoke(true);
		if (!bChoke)
			return;

		Vec3 vMove = { pCmd->forwardmove, pCmd->sidemove, 0.f };
		Vec3 vAngMoveReverse = Math::VectorAngles(-vMove);
		pCmd->forwardmove = -vMove.Length();
		pCmd->sidemove = 0.f;
		pCmd->viewangles.y = fmodf(pCmd->viewangles.y - vAngMoveReverse.y, 360.f);
		pCmd->viewangles.z = 270.f;
		G::PSilentAngles = true;

		break;
	}
	}
}

void CMisc::AutoPeek(CTFPlayer* pLocal, CUserCmd* pCmd, bool bPost)
{
	static bool bReturning = false;

	if (!bPost)
	{
		if (Vars::AutoPeek::Enabled.Value)
		{
			Vec3 vLocalPos = pLocal->m_vecOrigin();

			if (bReturning)
			{
				if (vLocalPos.DistTo2D(m_vPeekReturnPos) < 8.f)
				{
					bReturning = false;
					return;
				}

				SDK::WalkTo(pCmd, pLocal, m_vPeekReturnPos);
				pCmd->buttons &= ~IN_JUMP;
			}
			else if (!pLocal->m_hGroundEntity())
				m_bPeekPlaced = false;

			if (!m_bPeekPlaced)
			{
				m_vPeekReturnPos = vLocalPos;
				m_bPeekPlaced = true;
			}
			else
			{
				static Timer tTimer = {};
				if (tTimer.Run(0.7f))
					H::Particles.DispatchParticleEffect("ping_circle", m_vPeekReturnPos, {});
			}
		}
		else
			m_bPeekPlaced = bReturning = false;
	}
	else if (G::Attacking && m_bPeekPlaced)
		bReturning = true;
}

void CMisc::EdgeJump(CTFPlayer* pLocal, CUserCmd* pCmd, bool bPost)
{
	if (!Vars::Misc::Movement::EdgeJump.Value)
		return;

	static bool bStaticGround = false;
	if (!bPost)
		bStaticGround = pLocal->m_hGroundEntity();
	else if (bStaticGround && !pLocal->m_hGroundEntity())
		pCmd->buttons |= IN_JUMP;
}



void CMisc::Event(IGameEvent* pEvent, uint32_t uHash)
{
	switch (uHash)
	{
	case FNV1A::Hash32Const("player_spawn"):
	{
		if (I::EngineClient->GetPlayerForUserID(pEvent->GetInt("userid")) != I::EngineClient->GetLocalPlayer())
			return;

		m_bPeekPlaced = false;
		break;
	}
	case FNV1A::Hash32Const("player_death"):
		AutoRage(pEvent);
		break;
	case FNV1A::Hash32Const("game_newmap"):
		m_mRageKills.clear();
	}
}

void CMisc::AutoRage(IGameEvent* pEvent)
{
	if (!Vars::Misc::Automation::AutoRage.Value || pEvent->GetInt("death_flags") & TF_DEATH_FEIGN_DEATH)
		return;

	const int iLocal = I::EngineClient->GetLocalPlayer();
	const int iAttacker = I::EngineClient->GetPlayerForUserID(pEvent->GetInt("attacker"));
	if (I::EngineClient->GetPlayerForUserID(pEvent->GetInt("userid")) != iLocal || !iAttacker || iAttacker == iLocal)
		return;

	auto pResource = H::Entities.GetResource();
	if (!pResource || pResource->m_iTeam(iAttacker) == pResource->m_iTeam(iLocal))
		return;

	uint32_t uAccountID = F::PlayerUtils.GetAccountID(iAttacker);
	if (!uAccountID || ++m_mRageKills[uAccountID] < Vars::Misc::Automation::AutoRageKills.Value)
		return;

	int iRage = F::PlayerUtils.GetTag(RAGE_TAG_NAME);
	if (iRage == -1)
	{
		F::PlayerUtils.m_vTags.push_back({ RAGE_TAG_NAME, { 255, 0, 0, 255 }, 2 });
		F::PlayerUtils.m_bSave = true;
		iRage = int(F::PlayerUtils.m_vTags.size()) - 1;
	}
	const bool bNew = !F::PlayerUtils.HasTag(uAccountID, iRage);
	const std::string sName = F::Output.PlayerName(iAttacker);
	F::PlayerUtils.AddTag(uAccountID, iRage, true, F::PlayerUtils.GetPlayerName(iAttacker));
	if (bNew)
		F::Output.Automation("Auto rage", std::format("{} etiquetado Rage ({} muertes)", sName, m_mRageKills[uAccountID]));
}

int CMisc::AntiBackstab(CTFPlayer* pLocal, CUserCmd* pCmd, bool bSendPacket)
{
	if (!Vars::Misc::Automation::AntiBackstab.Value || !bSendPacket || G::Attacking == 1 || !pLocal || pLocal->m_MoveType() != MOVETYPE_WALK || pLocal->InCond(TF_COND_HALLOWEEN_KART))
		return 0;

	std::vector<std::pair<Vec3, CBaseEntity*>> vTargets = {};
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		auto pPlayer = pEntity->As<CTFPlayer>();
		if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost() || pPlayer->InCond(TF_COND_STEALTHED))
			continue;

		auto pWeapon = pPlayer->m_hActiveWeapon()->As<CTFWeaponBase>();
		if (!pWeapon
			|| pWeapon->GetWeaponID() != TF_WEAPON_KNIFE
			&& !(G::PrimaryWeaponType == EWeaponType::MELEE && SDK::AttribHookValue(0, "crit_from_behind", pWeapon) > 0)
			&& !(pWeapon->GetWeaponID() == TF_WEAPON_FLAMETHROWER && SDK::AttribHookValue(0, "set_flamethrower_back_crit", pWeapon) == 1)
			|| F::PlayerUtils.IsIgnored(pPlayer->entindex()))
			continue;

		Vec3 vLocalPos = pLocal->GetCenter();
		Vec3 vTargetPos1 = pPlayer->GetCenter();
		Vec3 vTargetPos2 = vTargetPos1 + pPlayer->m_vecVelocity() * F::Backtrack.GetReal();
		float flDistance = std::max(std::max(SDK::MaxSpeed(pPlayer), SDK::MaxSpeed(pLocal)), pPlayer->m_vecVelocity().Length());
		float flDistanceSqr = powf(flDistance, 2);
		if ((vLocalPos.DistToSqr(vTargetPos1) > flDistanceSqr || !SDK::VisPosWorld(pLocal, pPlayer, vLocalPos, vTargetPos1))
			&& (vLocalPos.DistToSqr(vTargetPos2) > flDistanceSqr || !SDK::VisPosWorld(pLocal, pPlayer, vLocalPos, vTargetPos2)))
			continue;

		vTargets.emplace_back(vTargetPos2, pEntity);
	}
	if (vTargets.empty())
		return 0;

	std::sort(vTargets.begin(), vTargets.end(), [&](const auto& a, const auto& b) -> bool
	{
		return pLocal->GetCenter().DistToSqr(a.first) < pLocal->GetCenter().DistToSqr(b.first);
	});

	auto& pTargetPos = vTargets.front();
	switch (Vars::Misc::Automation::AntiBackstab.Value)
	{
	case Vars::Misc::Automation::AntiBackstabEnum::Yaw:
	{
		Vec3 vAngleTo = Math::CalcAngle(pLocal->m_vecOrigin(), pTargetPos.first);
		vAngleTo.x = pCmd->viewangles.x;
		SDK::FixMovement(pCmd, vAngleTo);
		pCmd->viewangles = vAngleTo;
		
		return 1;
	}
	case Vars::Misc::Automation::AntiBackstabEnum::Pitch:
	case Vars::Misc::Automation::AntiBackstabEnum::Fake:
	{
		bool bCheater = F::PlayerUtils.HasTag(pTargetPos.second->entindex(), F::PlayerUtils.TagToIndex(CHEATER_TAG));
		// if the closest spy is a cheater, assume auto stab is being used, otherwise don't do anything if target is in front
		if (!bCheater)
		{
			auto fTargetIsBehind = [&]()
			{
				const float flCompDist = PLAYER_ORIGIN_COMPRESSION / 2;
				const float flSqCompDist = 0.0884f;

				Vec3 vToTarget = (pLocal->m_vecOrigin() - pTargetPos.first).To2D();
				const float flDist = vToTarget.Normalize();
				if (flDist < flSqCompDist)
					return true;

				const float flExtra = 2.f * flCompDist / flDist; // account for origin compression
				float flPosVsTargetViewMinDot = 0.f - 0.0031f - flExtra;

				Vec3 vTargetForward; Math::AngleVectors(pCmd->viewangles, &vTargetForward);
				vTargetForward.Normalize2D();

				const float flPosVsTargetViewDot = vToTarget.Dot(vTargetForward); // Behind?

				return flPosVsTargetViewDot > flPosVsTargetViewMinDot;
			};

			if (!fTargetIsBehind())
				return 0;
		}

		if (!bCheater || Vars::Misc::Automation::AntiBackstab.Value == Vars::Misc::Automation::AntiBackstabEnum::Pitch)
		{
			pCmd->forwardmove *= -1;
			pCmd->viewangles.x = 269.f;
		}
		else
		{
			pCmd->viewangles.x = 271.f;
		}
		// may slip up some auto backstabs depending on mode, though we are still able to be stabbed

		return 2;
	}
	}

	return 0;
}

void CMisc::PingReducer()
{
	static Timer tTimer = {};
	if (!tTimer.Run(0.1f))
		return;

	static auto cl_cmdrate = H::ConVars.FindVar("cl_cmdrate");
	int iTarget = Vars::Misc::Exploits::PingReducer.Value ? Vars::Misc::Exploits::PingTarget.Value : cl_cmdrate->GetInt();
	if (m_iWishCmdrate != iTarget)
	{
		m_iWishCmdrate = iTarget;

		auto pNetChan = reinterpret_cast<CNetChannel*>(I::EngineClient->GetNetChannelInfo());
		if (pNetChan && I::EngineClient->IsConnected())
		{
			NET_SetConVar tConvar = { "cl_cmdrate", std::to_string(m_iWishCmdrate).c_str() };
			pNetChan->SendNetMsg(tConvar);
		}
	}

	static auto sv_maxupdaterate = H::ConVars.FindVar("sv_maxupdaterate"); // force highest cl_updaterate command possible
	iTarget = sv_maxupdaterate->GetInt();
	if (m_iWishUpdaterate != iTarget)
	{
		m_iWishUpdaterate = iTarget;

		auto pNetChan = reinterpret_cast<CNetChannel*>(I::EngineClient->GetNetChannelInfo());
		if (pNetChan && I::EngineClient->IsConnected())
		{
			NET_SetConVar tConvar = { "cl_updaterate", std::to_string(m_iWishUpdaterate).c_str() };
			pNetChan->SendNetMsg(tConvar);
		}
	}
}

void CMisc::UnlockAchievements()
{
	const auto pAchievementMgr = U::Memory.CallVirtual<114, IAchievementMgr*>(I::EngineClient);
	if (pAchievementMgr)
	{
		I::SteamUserStats->RequestCurrentStats();
		for (int i = 0; i < pAchievementMgr->GetAchievementCount(); i++)
			pAchievementMgr->AwardAchievement(pAchievementMgr->GetAchievementByIndex(i)->GetAchievementID());
		I::SteamUserStats->StoreStats();
		I::SteamUserStats->RequestCurrentStats();
	}
}

void CMisc::LockAchievements()
{
	const auto pAchievementMgr = U::Memory.CallVirtual<114, IAchievementMgr*>(I::EngineClient);
	if (pAchievementMgr)
	{
		I::SteamUserStats->RequestCurrentStats();
		for (int i = 0; i < pAchievementMgr->GetAchievementCount(); i++)
			I::SteamUserStats->ClearAchievement(pAchievementMgr->GetAchievementByIndex(i)->GetName());
		I::SteamUserStats->StoreStats();
		I::SteamUserStats->RequestCurrentStats();
	}
}
void CMisc::AutoDeadRinger(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	static int s_iLastHealth = 0, s_iLastDamage = 0;
	static double s_dLastDamageTime = 0.0, s_dLastPressTime = 0.0;

	if (!Vars::Aimbot::DeadRinger::AutoDeadRinger.Value || !pLocal->IsAlive() || pLocal->IsAGhost()
		|| pLocal->m_iClass() != TF_CLASS_SPY)
	{
		s_iLastHealth = s_iLastDamage = 0;
		return;
	}

	const double dTime = SDK::PlatFloatTime();

	// remember the last hit so a second one like it can be anticipated
	const int iHealth = pLocal->m_iHealth();
	if (s_iLastHealth > iHealth)
		s_iLastDamage = s_iLastHealth - iHealth, s_dLastDamageTime = dTime;
	s_iLastHealth = iHealth;
	if (dTime - s_dLastDamageTime > 3.0)
		s_iLastDamage = 0;

	// cloak button with the dead ringer out readies it; pressing it while ready or cloaked would undo it
	if (pLocal->m_bFeignDeathReady() || pLocal->InCond(TF_COND_STEALTHED) || pLocal->InCond(TF_COND_FEIGN_DEATH)
		|| pLocal->IsTaunting())
		return;

	bool bDeadRinger = false;
	for (int i = 0; i < MAX_WEAPONS; i++)
	{
		auto pSlotWeapon = pLocal->GetWeaponFromSlot(i);
		if (pSlotWeapon && pSlotWeapon->GetWeaponID() == TF_WEAPON_INVIS
			&& (pSlotWeapon->m_iItemDefinitionIndex() == Spy_w_TheDeadRinger || SDK::AttribHookValue(0, "set_weapon_mode", pSlotWeapon) == 1))
		{
			bDeadRinger = true;
			break;
		}
	}
	if (!bDeadRinger)
		return;

	const int iThreshold = Vars::Aimbot::DeadRinger::HealthThreshold.Value;
	if (iHealth > iThreshold && iHealth - s_iLastDamage > iThreshold)
		return;

	if (Vars::Aimbot::DeadRinger::EnemiesNearbyOnly.Value)
	{
		const Vec3 vEyePos = pLocal->GetShootPos();
		bool bEnemy = false;
		for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
		{
			auto pPlayer = pEntity->As<CTFPlayer>();
			if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost())
				continue;

			// close by, or in line of sight from any distance (snipers)
			const Vec3 vEnemyEye = pPlayer->GetShootPos();
			if (vEyePos.DistTo(vEnemyEye) < 1000.f || SDK::VisPosWorld(pLocal, pPlayer, vEyePos, vEnemyEye, MASK_SHOT))
			{
				bEnemy = true;
				break;
			}
		}
		if (!bEnemy)
			return;
	}

	// single press, then wait for the ready state to come back from the server
	if (dTime - s_dLastPressTime < 1.0)
		return;
	pCmd->buttons |= IN_ATTACK2;
	s_dLastPressTime = dTime;
	F::Output.Automation("Auto dead ringer", std::format("listo (vida {}/{})", iHealth, pLocal->GetMaxHealth()));
}

void CMisc::AutoUber(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	static std::unordered_map<int, std::pair<int, double>> s_mLastHealth = {}; // entindex -> health, time of last damage
	static std::unordered_map<int, int> s_mLastDamage = {};
	static double s_dLastPressTime = 0.0;

	if (!Vars::Aimbot::Healing::AutoUber.Value || !pLocal->IsAlive() || pLocal->IsAGhost()
		|| pLocal->m_iClass() != TF_CLASS_MEDIC)
	{
		s_mLastHealth.clear(), s_mLastDamage.clear();
		return;
	}

	auto pWeapon = H::Entities.GetWeapon();
	if (!pWeapon || pWeapon->GetWeaponID() != TF_WEAPON_MEDIGUN)
		return;

	auto pMedigun = pWeapon->As<CWeaponMedigun>();
	const auto eChargeType = pMedigun->GetChargeType();
	if (eChargeType != MEDIGUN_CHARGE_INVULN && eChargeType != MEDIGUN_CHARGE_MEGAHEAL) // only life saving charges
		return;

	auto pTarget = pMedigun->m_hHealingTarget().Get();
	auto pPatient = pTarget && pTarget->IsPlayer() ? pTarget->As<CTFPlayer>() : nullptr;

	const double dTime = SDK::PlatFloatTime();
	auto fInDanger = [&](CTFPlayer* pPlayer)
	{
		if (!pPlayer || !pPlayer->IsAlive() || pPlayer->IsAGhost())
			return false;

		// remember the last hit so a second one like it can be anticipated
		const int iIndex = pPlayer->entindex(), iHealth = pPlayer->m_iHealth();
		auto& [iLastHealth, dLastDamageTime] = s_mLastHealth[iIndex];
		int& iLastDamage = s_mLastDamage[iIndex];
		if (iLastHealth > iHealth)
			iLastDamage = iLastHealth - iHealth, dLastDamageTime = dTime;
		iLastHealth = iHealth;
		if (dTime - dLastDamageTime > 1.0)
			return false; // not under fire, no reason to pop

		const int iThreshold = std::max(pPlayer->GetMaxHealth(), 1) * Vars::Aimbot::Healing::AutoUberHealth.Value / 100;
		return iHealth <= iThreshold || iHealth - iLastDamage <= 0;
	};
	const bool bLocalDanger = fInDanger(pLocal);
	const bool bPatientDanger = fInDanger(pPatient);

	if (pMedigun->m_flChargeLevel() < 1.f || pMedigun->m_bChargeRelease() || pLocal->IsUbered())
		return;

	if (!bLocalDanger && !bPatientDanger || dTime - s_dLastPressTime < 0.5)
		return;

	pCmd->buttons |= IN_ATTACK2;
	s_dLastPressTime = dTime;
	if (bLocalDanger)
		F::Output.Automation("Auto uber", std::format("uber (vida {}/{})", pLocal->m_iHealth(), pLocal->GetMaxHealth()));
	else
		F::Output.Automation("Auto uber", std::format("uber por {} (vida {}/{})", F::Output.PlayerName(pPatient->entindex()), pPatient->m_iHealth(), pPatient->GetMaxHealth()));
}

void CMisc::AutoDisguise(CTFPlayer* pLocal)
{
	static double s_dLastTime = 0.0;
	static bool s_bLogged = false; // report once per undisguised stretch, even if the command keeps failing

	if (!Vars::Aimbot::Disguise::AutoDisguise.Value || !pLocal->IsAlive() || pLocal->IsAGhost()
		|| pLocal->m_iClass() != TF_CLASS_SPY)
		return;

	if (pLocal->InCond(TF_COND_DISGUISED) || pLocal->InCond(TF_COND_DISGUISING))
	{
		s_bLogged = false;
		return;
	}
	if (pLocal->IsTaunting())
		return;

	// disguising while cloaked (dead ringer too) is allowed: we come out of the cloak already disguised
	const bool bCloaked = pLocal->InCond(TF_COND_STEALTHED) || pLocal->InCond(TF_COND_FEIGN_DEATH);
	if (bCloaked && !Vars::Aimbot::Disguise::DisguiseWhileCloaked.Value)
		return;

	const double dTime = SDK::PlatFloatTime();
	if (dTime - s_dLastTime < 1.0)
		return;
	s_dLastTime = dTime;

	static constexpr int aClasses[] = { // menu order -> tf class
		TF_CLASS_SCOUT, TF_CLASS_SOLDIER, TF_CLASS_PYRO, TF_CLASS_DEMOMAN, TF_CLASS_HEAVY,
		TF_CLASS_ENGINEER, TF_CLASS_MEDIC, TF_CLASS_SNIPER, TF_CLASS_SPY
	};
	static constexpr const char* aNames[] = { "Scout", "Soldier", "Pyro", "Demoman", "Heavy", "Engineer", "Medic", "Sniper", "Spy" };
	const int iOption = std::clamp(Vars::Aimbot::Disguise::DisguiseClass.Value, 0, 8);
	I::EngineClient->ClientCmd_Unrestricted(std::format("disguise {} -1", aClasses[iOption]).c_str()); // -1 = enemy team
	if (!s_bLogged)
	{
		F::Output.Automation("Auto disguise", std::format("disfraz de {}{}", aNames[iOption], bCloaked ? " (invisible)" : ""));
		s_bLogged = true;
	}
}
