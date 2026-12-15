/** Implements FE1-agnostic recovery region and one-shot pending-candidate rules. */
#include "PlayerRecoveryPolicy.h"

#include <algorithm>
#include <cmath>

namespace Replay
{
bool PlayerRecoveryPolicy::Contains(const PlayerRecoveryDefinition& definition,
    double worldX, double worldY, double worldZ, double* alignedU, double* alignedV)
{
    const double determinant = definition.AlignedUAxisX * definition.AlignedVAxisY
        - definition.AlignedUAxisY * definition.AlignedVAxisX;
    if (definition.Regions.empty() || !std::isfinite(worldX) || !std::isfinite(worldY)
        || !std::isfinite(worldZ) || !std::isfinite(determinant) || determinant == 0.0)
    {
        return false;
    }

    const double deltaX = worldX - definition.AlignedOriginX;
    const double deltaY = worldY - definition.AlignedOriginY;
    const double u = (deltaX * definition.AlignedVAxisY
        - deltaY * definition.AlignedVAxisX) / determinant;
    const double v = (definition.AlignedUAxisX * deltaY
        - definition.AlignedUAxisY * deltaX) / determinant;
    if (!std::isfinite(u) || !std::isfinite(v))
    {
        return false;
    }

    if (alignedU != nullptr)
    {
        *alignedU = u;
    }
    if (alignedV != nullptr)
    {
        *alignedV = v;
    }

    if (worldZ < definition.MinimumRootZ || worldZ >= definition.MaximumRootZ)
    {
        return false;
    }

    return std::any_of(definition.Regions.begin(), definition.Regions.end(),
        [u, v](const PlayerRecoveryRegion& region)
        {
            return u >= region.MinimumU && u < region.MaximumU
                && v >= region.MinimumV && v < region.MaximumV;
        });
}

bool PlayerRecoveryPolicy::MayRecover(const PlayerRecoveryEvidence& evidence)
{
    return evidence.AuthoritativeWorld && (evidence.RestorationComplete || evidence.SavedFacilityArrival)
        && evidence.RootPositionKnown && evidence.InsideRegion
        && evidence.DestinationLevelResident
        && evidence.Door == PlayerRecoveryDoorEvidence::NoPower;
}

PlayerRecoveryCandidateDecision PlayerRecoveryPolicy::Decide(
    const PlayerRecoveryEvidence& evidence)
{
    if (!evidence.AuthoritativeWorld)
    {
        return PlayerRecoveryCandidateDecision::Retire;
    }

    if ((!evidence.RestorationComplete && !evidence.SavedFacilityArrival) || !evidence.RootPositionKnown)
    {
        return PlayerRecoveryCandidateDecision::Defer;
    }

    if (!evidence.InsideRegion || evidence.Door == PlayerRecoveryDoorEvidence::Other)
    {
        return PlayerRecoveryCandidateDecision::Retire;
    }

    if (evidence.Door == PlayerRecoveryDoorEvidence::Unknown
        || !evidence.DestinationLevelResident)
    {
        return PlayerRecoveryCandidateDecision::Defer;
    }

    return MayRecover(evidence)
        ? PlayerRecoveryCandidateDecision::Relocate
        : PlayerRecoveryCandidateDecision::Defer;
}

bool PlayerRecoveryPolicy::Arm(std::uint64_t controllerIdentity)
{
    if (controllerIdentity == 0
        || std::find(_pendingControllers.begin(), _pendingControllers.end(), controllerIdentity)
            != _pendingControllers.end())
    {
        return false;
    }

    _pendingControllers.push_back(controllerIdentity);
    return true;
}

bool PlayerRecoveryPolicy::Consume(std::uint64_t controllerIdentity)
{
    const auto candidate = std::find(_pendingControllers.begin(), _pendingControllers.end(),
        controllerIdentity);
    if (candidate == _pendingControllers.end())
    {
        return false;
    }

    _pendingControllers.erase(candidate);
    return true;
}

void PlayerRecoveryPolicy::Retire(std::uint64_t controllerIdentity)
{
    _pendingControllers.erase(std::remove(_pendingControllers.begin(), _pendingControllers.end(),
        controllerIdentity), _pendingControllers.end());
}

void PlayerRecoveryPolicy::Clear()
{
    _pendingControllers.clear();
}

const std::vector<std::uint64_t>& PlayerRecoveryPolicy::PendingControllers() const
{
    return _pendingControllers;
}
}
