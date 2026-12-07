#include "FakeLag.h"

#include "../../Ticks/Ticks.h"
#include "../../Aimbot/AutoRocketJump/AutoRocketJump.h"
#include "../../Output/Output.h"
#include "../../Aimbot/AimbotMelee/AimbotMelee.h"

static inline bool RayHitsBox(const Vec3& vStart, const Vec3& vDir, const Vec3& vMins, const Vec3& vMaxs, float flLimit = 8192.f, float* pEntry = nullptr)
{
	float flMin = 0.f, flMax = flLimit;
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
	if (pEntry)
		*pEntry = flMin;
	return true;
}

// the laser dot is where the sniper is really aiming: no networking delay, and an antiaim can't
// lie about it the way it lies about their eye angles
static inline std::optional<Vec3> SniperDot(CTFPlayer* pPlayer)
{
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::SniperDots))
	{
		if (auto pOwner = pEntity->m_hOwnerEntity().Get(); pOwner == pPlayer)
			return pEntity->m_vecOrigin();
	}
	return std::nullopt;
}

bool CFakeLag::SniperAiming(CTFPlayer* pLocal, CTFPlayer* pPlayer)
{	// a scoped sniper whose sightline crosses us (a near miss counts) with no wall in between
	if (pPlayer->m_iClass() != TF_CLASS_SNIPER || !pPlayer->InCond(TF_COND_ZOOMED))
		return false;

	const Vec3 vOrigin = pLocal->m_vecOrigin();
	const Vec3 vMins = vOrigin + pLocal->m_vecMins(), vMaxs = vOrigin + pLocal->m_vecMaxs();
	const float flMargin = Vars::Fakelag::SniperMargin.Value; // leeway so a near miss still counts
	const Vec3 vPad = { flMargin, flMargin, flMargin };
	const Vec3 vEye = pPlayer->m_vecOrigin() + pPlayer->GetViewOffset();

	Vec3 vDir; float flLimit = 8192.f, flEntry = 0.f;
	if (auto vDot = SniperDot(pPlayer))
		vDir = *vDot - vEye, flLimit = 1.f; // the line stops at the dot, so anything past it is safe
	else
		Math::AngleVectors(pPlayer->GetEyeAngles(), &vDir); // no dot, fall back on their eye angles

	if (!RayHitsBox(vEye, vDir, vMins - vPad, vMaxs + vPad, flLimit, &flEntry))
		return false;

	// check for a wall where their line crosses us, not at our center: a sniper who only has our
	// head in view is still aiming at us
	Vec3 vHitPos = vEye + vDir * flEntry;
	vHitPos.x = std::clamp(vHitPos.x, vMins.x, vMaxs.x);
	vHitPos.y = std::clamp(vHitPos.y, vMins.y, vMaxs.y);
	vHitPos.z = std::clamp(vHitPos.z, vMins.z, vMaxs.z);
	return SDK::VisPosWorld(pPlayer, pLocal, vEye, vHitPos, MASK_SHOT);
}

bool CFakeLag::AutoTriggered(CTFPlayer* pLocal, CTFWeaponBase* pWeapon)
{
	if (!Vars::Fakelag::AutoFakelag.Value || !Vars::Fakelag::AutoTriggers.Value || !pLocal->IsAlive())
		return false;

	// warp backstab needs the stored ticks, choking would eat them (and fakelag can't choke while they're stored anyway)
	if (pWeapon && pWeapon->GetWeaponID() == TF_WEAPON_KNIFE
		&& Vars::Aimbot::Melee::AutoBackstab.Value && Vars::Aimbot::Melee::WarpBackstab.Value)
		return false;

	// with the spy the dash for the backstab wins: choking while it moves us sends the commands in
	// bursts and the stab lands late, and adaptive cuts out as soon as we get far enough anyway.
	// every other class keeps the fakelag, even while the dash is moving them
	if (pLocal->m_iClass() == TF_CLASS_SPY && F::AimbotMelee.m_iDashState
		&& SDK::PlatFloatTime() - F::AimbotMelee.m_dDashTime < 0.25)
		return false;

	const Vec3 vOrigin = pLocal->m_vecOrigin();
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
			&& SniperAiming(pLocal, pPlayer))
		{
			m_iAutoReason = 1;
			return true;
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

	// release ticks: let the auto fakelag use the whole command budget the server accepts, instead of
	// only the slice the doubletap's recharge leaves free
	const int iMaxChoke = m_iAutoReason && Vars::Fakelag::ReleaseTicks.Value
		? F::Ticks.m_iMaxUsrCmdProcessTicks : F::Ticks.m_iMaxShift;
	if (!(m_iMode || m_bUnducking)
		|| !F::Ticks.CanChoke(false, iMaxChoke)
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
	if (m_iLoggedReason && SDK::PlatFloatTime() - m_dLastAutoChoke > 1.0)
	{
		F::Output.Automation("Auto fakelag", "desactivado");
		m_iLoggedReason = 0;
	}

	m_iMode = Vars::Fakelag::Fakelag.Value;
	m_iAutoReason = 0;
	if (!m_iMode && AutoTriggered(pLocal, pWeapon))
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
	if (m_iAutoReason)
	{
		m_dLastAutoChoke = SDK::PlatFloatTime();
		if (m_iAutoReason != m_iLoggedReason)
		{	// report when the auto fakelag starts choking (or its reason changes)
			F::Output.Automation("Auto fakelag", m_iAutoReason == 1 ? "activado (sniper)" : "activado (enemigo cerca)");
			m_iLoggedReason = m_iAutoReason;
		}
	}
}

Color_t CFakeLag::AlertColor()
{	// gentle pulse between 70% and 100% brightness
	Color_t tColor = Vars::Colors::AlertIndicator.Value;
	const float flPulse = 0.85f + 0.15f * sinf(float(fmod(SDK::PlatFloatTime(), 1.0)) * 2.f * Math::PI);
	tColor.r = byte(tColor.r * flPulse), tColor.g = byte(tColor.g * flPulse), tColor.b = byte(tColor.b * flPulse);
	return tColor;
}

void CFakeLag::DrawAlert(const char* sText, int iLine)
{
	const auto& fFont = H::Fonts.GetFont(FONT_ALERT);
	const int y = H::Draw.m_nScreenH / 2 + H::Draw.Scale(40, Scale_Round) + iLine * (fFont.m_nTall + H::Draw.Scale(4, Scale_Round));
	H::Draw.String(fFont, H::Draw.m_nScreenW / 2, y, AlertColor(), ALIGN_TOP, sText);
}

int CFakeLag::Draw(CTFPlayer* pLocal)
{
	// only while the auto fakelag is really choking, not just when a trigger is active
	if (!Vars::Fakelag::AutoFakelag.Value || !Vars::Fakelag::AutoFakelagIndicator.Value
		|| !m_iAutoReason || Vars::Fakelag::Fakelag.Value || !pLocal->IsAlive()
		|| SDK::PlatFloatTime() - m_dLastAutoChoke > 0.25)
		return 0;

	DrawAlert(m_iAutoReason == 1 ? "FAKELAG: SNIPER" : "FAKELAG: ENEMIGO CERCA", 0);
	return 1;
}
