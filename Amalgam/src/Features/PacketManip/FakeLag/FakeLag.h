#pragma once
#include "../../../SDK/SDK.h"

class CFakeLag
{
private:
	bool IsAllowed(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);
	void Prediction(CTFPlayer* pLocal, CUserCmd* pCmd);
	void PreserveBlastJump(CTFPlayer* pLocal);
	void Unduck(CTFPlayer* pLocal, CUserCmd* pCmd);
	bool AutoTriggered(CTFPlayer* pLocal, CTFWeaponBase* pWeapon);

	Vec3 m_vLastPosition = {};
	bool m_bPreservingBlast = false;
	bool m_bUnducking = false;
	int m_iMode = 0; // manual mode, or adaptive while an auto fakelag trigger is active
	int m_iLoggedReason = 0; // auto fakelag reason last reported to the automation log

public:
	void Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, bool* pSendPacket);
	bool SniperAiming(CTFPlayer* pLocal, CTFPlayer* pPlayer); // scoped enemy sniper with us in their sightline

	int Draw(CTFPlayer* pLocal); // returns how many alert lines it drew
	void DrawAlert(const char* sText, int iLine); // bold, bright text stacked below the crosshair
	Color_t AlertColor(); // alert indicator color with a gentle pulse

	int m_iGoal = 0;
	int m_iAutoReason = 0; // 0 none, 1 sniper aiming, 2 enemy close
	double m_dLastAutoChoke = 0.0; // last time the auto fakelag actually choked a packet
};

ADD_FEATURE(CFakeLag, FakeLag);