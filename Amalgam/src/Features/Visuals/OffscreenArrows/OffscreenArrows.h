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
	std::unordered_map<int, double> m_mSniperAlerted = {}; // sniper alert: last time each sniper was aiming at us
	std::unordered_map<int, double> m_mUberAlerted = {}; // uber alert: last time each enemy had uber or kritz

	bool Alerted(std::unordered_map<int, double>& mAlerted, int iIndex, double dTime); // true when not flagged in the last 2 s

public:
	void DrawArrowTo(const Vec3& vFromPos, const Vec3& vToPos, Color_t tColor, int iOffset, float flMaxDistance);
	void DrawSpyAlert(CTFPlayer* pLocal);
	int DrawSniperAlert(CTFPlayer* pLocal, int iLine); // returns how many alert lines it drew
	int DrawUberAlert(CTFPlayer* pLocal, int iLine); // returns how many alert lines it drew
	void Store();
	void Draw(CTFPlayer* pLocal);
};

ADD_FEATURE(COffscreenArrows, OffscreenArrows);