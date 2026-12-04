#pragma once
#include "../../../SDK/SDK.h"

struct ArrowCache_t
{
	Color_t m_tColor = {};
	int m_iOffset = 0;
	float m_flMaxDistance = 0.f;
};

class COffscreenArrows
{
private:
	std::unordered_map<CBaseEntity*, ArrowCache_t> m_mCache = {};
	std::unordered_map<int, double> m_mSpyAlerted = {}; // spy alert: last time each spy was flagged, for the sound

public:
	void DrawArrowTo(const Vec3& vFromPos, const Vec3& vToPos, Color_t tColor, int iOffset, float flMaxDistance);
	void DrawSpyAlert(CTFPlayer* pLocal);
	void Store();
	void Draw(CTFPlayer* pLocal);
};

ADD_FEATURE(COffscreenArrows, OffscreenArrows);