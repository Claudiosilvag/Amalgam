#include "OffscreenArrows.h"

#include "../Groups/Groups.h"
#include "../../PacketManip/FakeLag/FakeLag.h"

void COffscreenArrows::DrawArrowTo(const Vec3& vFromPos, const Vec3& vToPos, Color_t tColor, int iOffset, float flMaxDistance)
{
	tColor.a *= Math::RemapVal(vFromPos.DistTo(vToPos), flMaxDistance, flMaxDistance * 0.9f, 0.f, 1.f);
	if (!tColor.a)
		return;

	Vec2 vCenter = { H::Draw.m_nScreenW / 2.f, H::Draw.m_nScreenH / 2.f };
	Vec3 vScreen;
	if (SDK::W2S(vToPos, vScreen, true))
	{
		float flMin = std::min(vCenter.x, vCenter.y), flMax = std::max(vCenter.x, vCenter.y);
		float flDist = sqrt(powf(vScreen.x - vCenter.x, 2) + powf(vScreen.y - vCenter.y, 2));
		tColor.a *= std::clamp((flDist - flMin) / (flMin != flMax ? flMax - flMin : 1), 0.f, 1.f);
		if (!tColor.a)
			return;
	}

	Vec3 vAngle = Math::VectorAngles({ vCenter.x - vScreen.x, vCenter.y - vScreen.y, 0 });
	const float flDeg = Math::Deg2Rad(vAngle.y);
	const float flCos = cos(flDeg);
	const float flSin = sin(flDeg);

	float flOffset = -iOffset;
	float flScale = H::Draw.Scale(25);

	Vec2 vPos = { flOffset * flCos, flOffset * flSin };
	if (fabs(vPos.x) > vCenter.x - flScale || fabs(vPos.y) > vCenter.y - flScale)
	{
		Vec2 a = { -(vCenter.x - flScale) / vPos.x, -(vCenter.y - flScale) / vPos.y };
		Vec2 b = { (vCenter.x - flScale) / vPos.x, (vCenter.y - flScale) / vPos.y };
		Vec2 c = { std::min(a.x, b.x), std::min(a.y, b.y) };
		vPos *= fabsf(std::max(c.x, c.y));
	}
	vPos += vCenter;

	Vec2 v1 = { 0, flScale / 2 },
		v2 = { 0, -flScale / 2 },
		v3 = { -flScale * sqrt(3.f) / 2, 0 };
	H::Draw.FillPolygon(
		{
			{ { vPos.x + v1.x * flCos - v1.y * flSin, vPos.y + v1.y * flCos + v1.x * flSin } },
			{ { vPos.x + v2.x * flCos - v2.y * flSin, vPos.y + v2.y * flCos + v2.x * flSin } },
			{ { vPos.x + v3.x * flCos - v3.y * flSin, vPos.y + v3.y * flCos + v3.x * flSin } }
		}, tColor
	);
}

void COffscreenArrows::Store()
{
	m_mCache.clear();
	if (!F::Groups.GroupsActive())
		return;

	for (auto& [pEntity, pGroup] : F::Groups.GetGroup(false))
	{
		if (!pGroup->m_bOffscreenArrows
			|| pEntity->entindex() == I::EngineClient->GetLocalPlayer())
			continue;

		ArrowCache_t& tCache = m_mCache[pEntity];
		tCache.m_tColor = F::Groups.GetColor(pEntity, pGroup);
		tCache.m_iOffset = pGroup->m_iOffscreenArrowsOffset;
		tCache.m_flMaxDistance = pGroup->m_flOffscreenArrowsMaxDistance;
	}
}

void COffscreenArrows::Draw(CTFPlayer* pLocal)
{
	if (m_mCache.empty())
		return;

	Vec3 vLocalPos = pLocal->GetEyePosition();
	for (auto& [pEntity, tCache] : m_mCache)
		DrawArrowTo(vLocalPos, pEntity->GetCenter(), tCache.m_tColor, tCache.m_iOffset, tCache.m_flMaxDistance);
}

bool COffscreenArrows::Alerted(std::unordered_map<int, double>& mAlerted, int iIndex, double dTime)
{
	auto it = mAlerted.find(iIndex);
	const bool bNew = it == mAlerted.end() || dTime - it->second > 2.0;
	mAlerted[iIndex] = dTime;
	return bNew;
}

static inline void DrawDiamond(const Vec3& vPos, Color_t tColor)
{	// small diamond with a dark border over a world position
	Vec3 vScreen;
	if (!SDK::W2S(vPos, vScreen))
		return;

	const float flSize = H::Draw.Scale(9), flBorder = H::Draw.Scale(2);
	auto Diamond = [&](float flHalf, Color_t tFill)
		{
			H::Draw.FillPolygon(
				{
					{ { vScreen.x, vScreen.y - flHalf } },
					{ { vScreen.x + flHalf, vScreen.y } },
					{ { vScreen.x, vScreen.y + flHalf } },
					{ { vScreen.x - flHalf, vScreen.y } }
				}, tFill
			);
		};
	Diamond(flSize + flBorder, { 0, 0, 0, byte(tColor.a * 0.7f) });
	Diamond(flSize, tColor);
}

void COffscreenArrows::DrawSpyAlert(CTFPlayer* pLocal)
{	// arrow around the crosshair pointing at enemy spies close by that we can't see (behind or to the sides, cloaked too)
	if (!Vars::Visuals::Line::SpyAlert.Value || !pLocal->IsAlive())
	{
		m_mSpyAlerted.clear();
		return;
	}

	const Vec3 vEyePos = pLocal->GetEyePosition();
	const Vec3 vViewAngles = I::EngineClient->GetViewAngles();
	const float flRange = Vars::Visuals::Line::SpyAlertDistance.Value;
	const double dTime = SDK::PlatFloatTime();
	const Color_t tColor = F::FakeLag.AlertColor();

	bool bNew = false;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		auto pPlayer = pEntity->As<CTFPlayer>();
		if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost() || pPlayer->m_iClass() != TF_CLASS_SPY)
			continue;

		const Vec3 vCenter = pPlayer->GetCenter();
		if (vEyePos.DistTo(vCenter) > flRange)
			continue;

		// in front of us (roughly on screen) we can already see them, unless they are cloaked
		if (Math::CalcFov(vViewAngles, Math::CalcAngle(vEyePos, vCenter)) < 60.f)
		{
			if (!Vars::Visuals::Line::SpyAlertCloaked.Value || pPlayer->GetEffectiveInvisibilityLevel() < 0.75f)
				continue;

			DrawDiamond(vCenter, tColor);
		}
		else // full brightness all the way out to the alert distance
			DrawArrowTo(vEyePos, vCenter, tColor, int(H::Draw.Scale(80, Scale_Round)), flRange / 0.9f);

		if (Alerted(m_mSpyAlerted, pPlayer->entindex(), dTime))
			bNew = true;
	}

	if (bNew && Vars::Visuals::Line::SpyAlertSound.Value)
		I::EngineClient->ClientCmd_Unrestricted("play buttons/blip1");
}

int COffscreenArrows::DrawSniperAlert(CTFPlayer* pLocal, int iLine)
{	// text below the crosshair and an arrow towards each scoped enemy sniper whose sightline crosses us
	if (!Vars::Visuals::Line::SniperAlert.Value || !pLocal->IsAlive())
	{
		m_mSniperAlerted.clear();
		return 0;
	}

	const Vec3 vEyePos = pLocal->GetEyePosition();
	const double dTime = SDK::PlatFloatTime();
	const Color_t tColor = F::FakeLag.AlertColor();

	bool bAiming = false, bNew = false;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		auto pPlayer = pEntity->As<CTFPlayer>();
		if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost()
			|| !F::FakeLag.SniperAiming(pLocal, pPlayer))
			continue;

		bAiming = true;
		// view offset isn't networked for other players, GetViewOffset works it out
		DrawArrowTo(vEyePos, pPlayer->m_vecOrigin() + pPlayer->GetViewOffset(), tColor, int(H::Draw.Scale(100, Scale_Round)), 100000.f);
		if (Alerted(m_mSniperAlerted, pPlayer->entindex(), dTime))
			bNew = true;
	}

	if (bNew && Vars::Visuals::Line::SniperAlertSound.Value)
		I::EngineClient->ClientCmd_Unrestricted("play buttons/blip2");
	if (!bAiming)
		return 0;

	F::FakeLag.DrawAlert("SNIPER TE APUNTA", iLine);
	return 1;
}

int COffscreenArrows::DrawUberAlert(CTFPlayer* pLocal, int iLine)
{	// text below the crosshair and an arrow towards each enemy close by with uber (invulnerable) or kritz
	if (!Vars::Visuals::Line::UberAlert.Value || !pLocal->IsAlive())
	{
		m_mUberAlerted.clear();
		return 0;
	}

	const Vec3 vEyePos = pLocal->GetEyePosition();
	const float flRange = Vars::Visuals::Line::UberAlertDistance.Value;
	const double dTime = SDK::PlatFloatTime();
	const Color_t tColor = F::FakeLag.AlertColor();

	bool bUber = false, bKritz = false, bNew = false;
	for (auto pEntity : H::Entities.GetGroup(EntityEnum::PlayerEnemy))
	{
		auto pPlayer = pEntity->As<CTFPlayer>();
		if (pPlayer->IsDormant() || !pPlayer->IsAlive() || pPlayer->IsAGhost())
			continue;

		const bool bInvulnerable = pPlayer->IsUbered();
		if (!bInvulnerable && !pPlayer->InCond(TF_COND_CRITBOOSTED))
			continue;

		const Vec3 vCenter = pPlayer->GetCenter();
		if (vEyePos.DistTo(vCenter) > flRange)
			continue;

		if (bInvulnerable)
			bUber = true;
		else
			bKritz = true;
		// full brightness all the way out to the alert distance
		DrawArrowTo(vEyePos, vCenter, tColor, int(H::Draw.Scale(120, Scale_Round)), flRange / 0.9f);
		if (Alerted(m_mUberAlerted, pPlayer->entindex(), dTime))
			bNew = true;
	}

	if (bNew && Vars::Visuals::Line::UberAlertSound.Value)
		I::EngineClient->ClientCmd_Unrestricted("play common/warning");
	if (!bUber && !bKritz)
		return 0;

	F::FakeLag.DrawAlert(bUber ? "UBER ENEMIGO" : "KRITZ ENEMIGO", iLine);
	return 1;
}
