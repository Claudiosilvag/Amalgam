#pragma once
#include "../../../SDK/SDK.h"

class CFakeLag
{
private:
	bool IsAllowed(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd);
	void Prediction(CTFPlayer* pLocal, CUserCmd* pCmd);
	void PreserveBlastJump(CTFPlayer* pLocal);
	void Unduck(CTFPlayer* pLocal, CUserCmd* pCmd);
	bool AutoTriggered(CTFPlayer* pLocal);

	Vec3 m_vLastPosition = {};
	bool m_bPreservingBlast = false;
	bool m_bUnducking = false;
	int m_iMode = 0; // manual mode, or adaptive while an auto fakelag trigger is active

public:
	void Run(CTFPlayer* pLocal, CTFWeaponBase* pWeapon, CUserCmd* pCmd, bool* pSendPacket);

	int m_iGoal = 0;
};

ADD_FEATURE(CFakeLag, FakeLag);