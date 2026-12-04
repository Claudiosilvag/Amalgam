#pragma once
#include "../../../SDK/SDK.h"

//#define DEBUG_VACCINATOR

class CAutoHeal
{
private:
	void AutoHeal(CUserCmd* pCmd);
	void ActivateOnVoice(CUserCmd* pCmd);
	void AutoVaccinator(CUserCmd* pCmd);
	void GetDangers(CTFPlayer* pTarget, bool bVaccinator, float& flBulletDanger, float& flBlastDanger, float& flFireDanger);
	void SwapResistType(CUserCmd* pCmd, int iType);
	void ActivateResistType(CUserCmd* pCmd, int iType);

	float EmergencySeverity(CTFPlayer* pPlayer);
	bool IsEmergency(CTFPlayer* pPlayer);
	CTFPlayer* FindEmergency(CTFPlayer* pLocal, float flRange, bool bBurningOnly = false);
	void EmergencyMedigun(CTFPlayer* pLocal, CWeaponMedigun* pWeapon, CUserCmd* pCmd);
	void AimSilent(CTFPlayer* pLocal, CUserCmd* pCmd, CTFPlayer* pTarget, bool bChoke = true);

	int m_iEmergencyHold = 0; // teammate emergency heal put the medigun on
	double m_dEmergencyStart = 0.0;

	CTFPlayer* m_pLocal = nullptr;
	CWeaponMedigun* m_pWeapon = nullptr;

	int m_iResistType = -1;
	float m_flChargeLevel = 0.f;
	float m_flSwapTime = 0.f;
	bool m_bPreventResistSwap = false;
	bool m_bPreventResistCharge = false;

	int m_iDamagedType = -1;
	float m_flDamagedDPS = -1;
	float m_flDamagedTime = 0.f;

#ifdef DEBUG_VACCINATOR
	std::array<float, MEDIGUN_NUM_RESISTS> vResistDangers = {};
#endif

public:
	void Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);
	void Event(IGameEvent* pEvent, uint32_t uHash);
	void RunEmergency(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);

	bool m_bEmergencyMedigun = false; // emergency heal is switching the medigun this tick, skip the aimbot
	int m_iEmergencyArrow = 0; // teammate the crossbow (or jarate/mad milk, to put out a fire) should shoot this tick
	bool m_bTeamArrow = false; // auto arrow team: crossbow heals hurt teammates near the crosshair this tick, without the aim key
#ifdef DEBUG_VACCINATOR
	void Draw(CTFPlayer* pLocal);
#endif

	std::unordered_mapset<int> m_mMedicCallers = {};
};

ADD_FEATURE(CAutoHeal, AutoHeal);