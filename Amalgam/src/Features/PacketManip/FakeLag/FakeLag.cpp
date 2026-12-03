#include "FakeLag.h"

#include "../../Ticks/Ticks.h"
#include "../../Aimbot/AutoRocketJump/AutoRocketJump.h"

static inline bool RayHitsBox(const Vec3& vStart, const Vec3& vDir, const Vec3& vMins, const Vec3& vMaxs)
{
	float flMin = 0.f, flMax = 8192.f;
	for (int i = 0; i < 3; i++)
	{
		if (fabsf(vDir[i]) < 0.0001f)
		{
			if (vStart[i] < vMins[i] || vStart[i] > vMaxs[i])
				return false;
			continue;
		}

		float flNear = (vMins[i] - vStart[i]) / vDir[i], flFar = (vMaxs[i] - vStart[i]) / vDir[i];
		if (flNear > flFar)
			std::swap(flNear, flFar);
		flMin = std::max(flMin, flNear), flMax = std::min(flMax, flFar);
		if (flMin > flMax)
			return false;
	}
	return true;
}

bool CFakeLag::AutoTriggered(CTFPlayer* pLocal)
{
	if (!Vars::Fakelag::AutoFakelag.Value || !Vars::Fakelag::AutoTriggers.Value || !pLocal->IsAlive())
		return false;

	const Vec3 vOrigin = pLocal->m_vecOrigin();
	const Vec3 vCenter = pLocal->GetCenter();
	const Vec3 vPad = { 8.f, 8.f, 8.f }; // a bit of leeway so a near miss still counts as aiming at us
	bool bClose = false;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		auto pPlayer = pEntity->As<CTFPlayer>();
		if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost())
			continue;

		if (Vars::Fakelag::AutoTriggers.Value & Vars::Fakelag::AutoTriggersEnum::EnemyClose
			&& vOrigin.DistTo(pPlayer->m_vecOrigin()) < Vars::Fakelag::AutoDistance.Value)
			bClose = true; // keep looking, a sniper aiming at us is the more important reason

		if (Vars::Fakelag::AutoTriggers.Value & Vars::Fakelag::AutoTriggersEnum::SniperAiming
			&& pPlayer->m_iClass() == TF_CLASS_SNIPER && pPlayer->InCond(TF_COND_ZOOMED))
		{
			const Vec3 vEye = pPlayer->m_vecOrigin() + pPlayer->GetViewOffset();
			Vec3 vForward; Math::AngleVectors(pPlayer->GetEyeAngles(), &vForward);
			if (RayHitsBox(vEye, vForward, vOrigin + pLocal->m_vecMins() - vPad, vOrigin + pLocal->m_vecMaxs() + vPad)
				&& SDK::VisPosWorld(pPlayer, pLocal, vEye, vCenter, MASK_SHOT))
			{
				m_iAutoReason = 1;
				return true;
			}
		}
	}

	if (bClose)
		m_iAutoReason = 2;
	return bClose;
}

bool CFakeLag::IsAllowed(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd)
{
	if (!pLocal->IsAlive() || pLocal->IsAGhost())
		return false;

	if (m_bPreservingBlast)
	{
		G::PSilentAngles = true; // prevent unchoking while grounded
		return true;
	}

	if (!(m_iMode || m_bUnducking)
		|| !F::Ticks.CanChoke(false, F::Ticks.m_iMaxShift)
		|| F::Ticks.m_iShiftedGoal != F::Ticks.m_iShiftedTicks || F::Ticks.m_bRecharge)
		return false;

	if (G::Attacking == 1 && Vars::Fakelag::UnchokeOnAttack.Value || F::AutoRocketJump.IsRunning()
		|| Vars::Fakelag::Options.Value & Vars::Fakelag::OptionsEnum::NotAirborne && !pLocal->m_hGroundEntity()
		|| pWeapon && pWeapon->m_iItemDefinitionIndex() == Soldier_m_TheBeggarsBazooka && pCmd->buttons & IN_ATTACK && !(G::LastUserCmd->buttons & IN_ATTACK)) // try to prevent issues
		return false;

	if (m_bUnducking)
		return true;
	
	const bool bMoving = !(Vars::Fakelag::Options.Value & Vars::Fakelag::OptionsEnum::OnlyMoving) || pLocal->m_vecVelocity().Length2D() > 10.f;
	if (!bMoving)
		return false;

	switch (m_iMode)
	{
	case Vars::Fakelag::FakelagEnum::Plain:
	case Vars::Fakelag::FakelagEnum::Random:
		return I::ClientState->chokedcommands < m_iGoal;
	case Vars::Fakelag::FakelagEnum::Adaptive:
	{
		static auto sv_lagcompensation_teleport_dist = H::ConVars.FindVar("sv_lagcompensation_teleport_dist");
		const float flDist = powf(sv_lagcompensation_teleport_dist->GetFloat(), 2.f);
		return (m_vLastPosition - pLocal->m_vecOrigin()).Length2DSqr() < flDist;
	}
	}

	return false;
}

void CFakeLag::PreserveBlastJump(CTFPlayer* pLocal)
{
	m_bPreservingBlast = false;

	if (!Vars::Fakelag::RetainBlastJump.Value || Vars::Misc::Movement::AutoRocketJump.Value || Vars::Misc::Movement::AutoCTap.Value
		|| !pLocal->IsAlive() || pLocal->IsAGhost() || Vars::Fakelag::RetainSoldierOnly.Value && pLocal->m_iClass() != TF_CLASS_SOLDIER)
		return;

	static bool bStaticGround = true;
	const bool bLastGround = bStaticGround;
	const bool bCurrGround = bStaticGround = pLocal->m_hGroundEntity();
	if (!pLocal->InCond(TF_COND_BLASTJUMPING) || bLastGround || !bCurrGround)
		return;

	m_bPreservingBlast = true;
}

void CFakeLag::Unduck(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	m_bUnducking = false;

	if (!(Vars::Fakelag::Options.Value & Vars::Fakelag::OptionsEnum::OnUnduck)
		|| !pLocal->IsAlive() || pLocal->IsAGhost())
		return;

	if (!(pLocal->m_hGroundEntity() && pLocal->IsDucking() && !(pCmd->buttons & IN_DUCK)))
		return;

	m_bUnducking = true;
}

void CFakeLag::Prediction(CTFPlayer* pLocal, CUserCmd* pCmd)
{
	PreserveBlastJump(pLocal);
	Unduck(pLocal, pCmd);
}

void CFakeLag::Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, bool* pSendPacket)
{
	m_iMode = Vars::Fakelag::Fakelag.Value;
	m_iAutoReason = 0;
	if (!m_iMode && AutoTriggered(pLocal))
		m_iMode = Vars::Fakelag::FakelagEnum::Adaptive;

	if (!m_iGoal)
	{
		switch (m_iMode)
		{
		case Vars::Fakelag::FakelagEnum::Off: m_iGoal = 0; break;
		case Vars::Fakelag::FakelagEnum::Plain: m_iGoal = Vars::Fakelag::PlainTicks.Value; break;
		case Vars::Fakelag::FakelagEnum::Random: m_iGoal = SDK::StdRandomInt(Vars::Fakelag::RandomTicks.Value.Min, Vars::Fakelag::RandomTicks.Value.Max); break;
		case Vars::Fakelag::FakelagEnum::Adaptive: m_iGoal = 22; break;
		}
	}

	Prediction(pLocal, pCmd);
	if (!IsAllowed(pLocal, pWeapon, pCmd))
	{
		m_iGoal = 0;
		m_vLastPosition = pLocal->m_vecOrigin();
		return;
	}

	*pSendPacket = false;
}

void CFakeLag::Draw(CTFPlayer* pLocal)
{
	if (!Vars::Fakelag::AutoFakelag.Value || !Vars::Fakelag::AutoFakelagIndicator.Value
		|| !m_iAutoReason || Vars::Fakelag::Fakelag.Value || !pLocal->IsAlive())
		return;

	const auto& fFont = H::Fonts.GetFont(FONT_INDICATORS);
	const char* sText = m_iAutoReason == 1 ? "FAKELAG: SNIPER" : "FAKELAG: ENEMIGO CERCA";
	H::Draw.StringOutlined(fFont, H::Draw.m_nScreenW / 2, H::Draw.m_nScreenH / 2 + H::Draw.Scale(40, Scale_Round), Vars::Menu::Theme::Active.Value, Vars::Menu::Theme::Background.Value, ALIGN_TOP, sText);
}
