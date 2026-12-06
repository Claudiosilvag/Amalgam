#include "../SDK/SDK.h"

#include "../Features/Visuals/ESP/ESP.h"
#include "../Features/Visuals/OffscreenArrows/OffscreenArrows.h"
#include "../Features/Visuals/CameraWindow/CameraWindow.h"
#include "../Features/Visuals/Visuals.h"
#include "../Features/Ticks/Ticks.h"
#include "../Features/CritHack/CritHack.h"
#include "../Features/Visuals/SpectatorList/SpectatorList.h"
#include "../Features/Backtrack/Backtrack.h"
#include "../Features/Visuals/PlayerConditions/PlayerConditions.h"
#include "../Features/NoSpread/NoSpreadHitscan/NoSpreadHitscan.h"
#include "../Features/Aimbot/Aimbot.h"
#include "../Features/PacketManip/AntiAim/AntiAim.h"
#include "../Features/Aimbot/AutoHeal/AutoHeal.h"
#include "../Features/Debug/Debug.h"
#include "../Features/PacketManip/FakeLag/FakeLag.h"
#include "../Features/Aimbot/AimbotMelee/AimbotMelee.h"

MAKE_HOOK(IEngineVGui_Paint, U::Memory.GetVirtual(I::EngineVGui, 14), void,
	void* rcx, int iMode)
{
	DEBUG_RETURN(IEngineVGui_Paint, rcx, iMode);

	if (G::Unload)
		return CALL_ORIGINAL(rcx, iMode);

	if (iMode & PAINT_UIPANELS)
	{
		H::Draw.UpdateKeyStrings();
	}
	else if (iMode & PAINT_INGAMEPANELS && !SDK::CleanScreenshot())
	{
		H::Draw.UpdateScreenSize();
		H::Draw.UpdateW2SMatrix();

		H::Draw.Start(true);
		if (auto pLocal = H::Entities.GetLocal())
		{
			F::CameraWindow.Draw();

			F::AntiAim.Draw(pLocal);
			F::Visuals.DrawPickupTimers();
			F::ESP.Draw();
			F::OffscreenArrows.Draw(pLocal);
			F::OffscreenArrows.DrawSpyAlert(pLocal);
			F::Aimbot.Draw(pLocal);

#ifdef DEBUG_VACCINATOR
			F::AutoHeal.Draw(pLocal);
#endif
			F::NoSpreadHitscan.Draw(pLocal);
			F::PlayerConditions.Draw(pLocal);
			F::Backtrack.Draw(pLocal);
			F::SpectatorList.Draw(pLocal);
			F::CritHack.Draw(pLocal);
			F::Ticks.Draw(pLocal);
			{	// alert lines stack below the crosshair
				int iLine = F::FakeLag.Draw(pLocal);
				iLine += F::AimbotMelee.DrawDash(pLocal, iLine);
				iLine += F::OffscreenArrows.DrawSniperAlert(pLocal, iLine);
				F::OffscreenArrows.DrawUberAlert(pLocal, iLine);
			}

#ifdef DEBUG_INFO
			F::Debug.Draw(pLocal);
#endif
		}
		H::Draw.End();
	}

	CALL_ORIGINAL(rcx, iMode);

}