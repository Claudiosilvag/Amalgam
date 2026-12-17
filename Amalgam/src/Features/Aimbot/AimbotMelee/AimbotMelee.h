#pragma once
#include "../../../SDK/SDK.h"

#include "../AimbotGlobal/AimbotGlobal.h"

class CAimbotMelee
{
private:
	void UpdateInfo(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, const std::vector<Target_t>& vTargets);
	bool CanBackstab(CBaseEntity* pTarget, CTFPlayer* pLocal, Vec3 vEyeAngles, float& flMarginOut);
	int CanHit(Target_t& tTarget, CTFPlayer* pLocal, CTFWeaponBase* pWeapon);
	
	bool Aim(const Vec3& vCurAngle, const Vec3& vToAngle, Vec3& vOut, int iMethod = Vars::Aimbot::General::AimType.Value);
	void Aim(CUserCmd* pCmd, Vec3& vAngles, int iMethod = Vars::Aimbot::General::AimType.Value);

	bool FindNearestBuildPoint(CBaseObject* pBuilding, CTFPlayer* pLocal, Vec3& vPoint);
	bool RunSapper(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);

	Vec3 m_vEyePos = {};
	float m_flRange = 0.f;
	bool m_bShouldSwing = false;
	bool m_bSimulatedLocal = false;

	int m_iSwingTicks = 0;
	int m_iSimulatedTicks = 0;
	int m_iDoubletapTicks = 0;

	std::unordered_map<int, std::deque<TickRecord>> m_mRecordMap;
	TickRecord m_tTeamRecord = {}; // predicted position of a teammate, they aren't lag compensated
	std::unordered_map<int, std::vector<Vec3>> m_mPaths;

	int m_iPreviousWeapon = 0; // weapon auto melee switched away from, for switch back
	double m_dLastNearTime = 0.0; // last time auto melee saw an enemy close
	int m_iDashTarget = 0; // who auto dash / warp backstab is going for (for the automation log)

public:
	void Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);
	void RunAutoMelee(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);
	void ManualSwitch(); // the user picked a weapon by hand, auto melee stops forcing the melee for now
	static bool KeepDisguise(CTFPlayer* pLocal); // don't blow a disguise or a dead ringer feign
	void RunAutoDash(CTFPlayer* pLocal, CUserCmd* pCmd);
	int DrawDash(CTFPlayer* pLocal, int iLine); // returns how many alert lines it drew

	static bool IsWhip(CTFWeaponBase* pWeapon);
	static bool CanWhipTeammate(CTFPlayer* pLocal, CTFPlayer* pPlayer);

	bool m_bAutoMelee = false; // auto melee is engaged, run the melee aimbot even without the aim key
	bool m_bAutoMeleePaused = false; // the user switched weapons by hand, don't force the melee until nobody is close
	bool m_bWhipOnly = false; // auto whip is running the aimbot without the aim key, only target teammates
	int m_iDashState = 0; // 1 dash, 2 going around, 3 to the back, 4 warp backstab
	double m_dDashTime = 0.0;
	bool IsDashing() { return m_iDashState && SDK::PlatFloatTime() - m_dDashTime < 0.25; } // the dash moved us in the last moment
};

ADD_FEATURE(CAimbotMelee, AimbotMelee);