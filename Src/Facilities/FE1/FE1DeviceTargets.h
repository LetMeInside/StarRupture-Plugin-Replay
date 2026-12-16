/** Supplies FE1's authored generator and Central Core Mass spawner identities. */
#pragma once

#include <array>
#include <cstdint>

#include "Services/Regeneration/MassSpawnerRearm.h"

namespace Replay
{
/** Stores the native targets used by the FE1 progression reset. */
class FE1DeviceTargets final
{
public:
    /** Native timeline GUID of the placed backup generator. */
    static constexpr std::array<std::uint32_t, 4> BackupGenerator{
        0x7984FF2Eu, 0x4A0214FEu, 0x8233C399u, 0xEE6D251Cu};

    /** Native timeline GUID of the placed Control Station. */
    static constexpr std::array<std::uint32_t, 4> ControlStation{
        0xF1406BABu, 0x4354DEA6u, 0x91B4FA9Fu, 0xE5D0CD88u};

    /** Central Core spawner, preserved Entry Terminal key, config path and native class. */
    static constexpr MassSpawnerRearmTarget CentralCore{
        {0x2C18AEDCu, 0x4CC56626u, 0x391DF599u, 0xC2720697u},
        {0x24D90FDEu, 0x4DA53C03u, 0xCBB0C6ACu, 0x48278D3Du},
        L"/Game/Chimera/Buildings/ForgottenEngine/MegaMachine/EngineControlStation/"
        L"DA_ForgottenEngine_EngineControlStation."
        L"DA_ForgottenEngine_EngineControlStation",
        "CrSimpleBuildingMassSpawner"
    };
};
}
