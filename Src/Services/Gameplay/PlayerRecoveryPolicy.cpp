/** Implements FE1-agnostic recovery region and one-shot pending-candidate rules. */
#include "PlayerRecoveryPolicy.h"

#include <algorithm>
#include <cmath>

namespace Replay
{
bool PlayerRecoveryPolicy::Contains(const PlayerRecoveryDefinition& definition,
    double worldX, double worldY, double worldZ, double* alignedU, double* alignedV,
    bool* insideHorizontalRegion)
{
    if (insideHorizontalRegion != nullptr)
    {
        *insideHorizontalRegion = false;
    }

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

    const bool horizontalMatch = std::any_of(definition.Regions.begin(),
        definition.Regions.end(), [u, v](const PlayerRecoveryRegion& region)
        {
            return u >= region.MinimumU && u < region.MaximumU
                && v >= region.MinimumV && v < region.MaximumV;
        });
    if (insideHorizontalRegion != nullptr)
    {
        *insideHorizontalRegion = horizontalMatch;
    }

    if (worldZ < definition.MinimumRootZ || worldZ >= definition.MaximumRootZ)
    {
        return false;
    }

    return horizontalMatch;
}

bool PlayerRecoveryPolicy::MayRecover(const PlayerRecoveryEvidence& evidence)
{
    return evidence.AuthoritativeWorld && (evidence.RestorationComplete || evidence.SavedFacilityArrival)
        && evidence.RootPositionKnown && evidence.InsideRegion
        && evidence.ExecutionReady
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

    if (evidence.Door == PlayerRecoveryDoorEvidence::Unknown || !evidence.ExecutionReady)
    {
        return PlayerRecoveryCandidateDecision::Defer;
    }

    return MayRecover(evidence)
        ? PlayerRecoveryCandidateDecision::Relocate
        : PlayerRecoveryCandidateDecision::Defer;
}

bool PlayerRecoveryPolicy::Arm(std::uint64_t controllerIdentity)
{
    const auto candidate = std::find_if(_pendingCandidates.begin(), _pendingCandidates.end(),
        [controllerIdentity](const PlayerRecoveryCandidate& pending)
        { return pending.ControllerIdentity == controllerIdentity; });
    if (controllerIdentity == 0 || candidate != _pendingCandidates.end())
    {
        return false;
    }

    _pendingCandidates.push_back({ controllerIdentity, nullptr });
    return true;
}

bool PlayerRecoveryPolicy::Consume(std::uint64_t controllerIdentity)
{
    const auto candidate = std::find_if(_pendingCandidates.begin(), _pendingCandidates.end(),
        [controllerIdentity](const PlayerRecoveryCandidate& pending)
        { return pending.ControllerIdentity == controllerIdentity; });
    if (candidate == _pendingCandidates.end())
    {
        return false;
    }

    _pendingCandidates.erase(candidate);
    return true;
}

bool PlayerRecoveryPolicy::RetainQualifiedRegion(std::uint64_t controllerIdentity,
    const PlayerRecoveryDefinition* definition)
{
    if (definition == nullptr)
    {
        return false;
    }

    const auto candidate = std::find_if(_pendingCandidates.begin(), _pendingCandidates.end(),
        [controllerIdentity](const PlayerRecoveryCandidate& pending)
        { return pending.ControllerIdentity == controllerIdentity; });
    if (candidate == _pendingCandidates.end() || candidate->QualifiedRegion != nullptr)
    {
        return false;
    }

    candidate->QualifiedRegion = definition;
    return true;
}

void PlayerRecoveryPolicy::Retire(std::uint64_t controllerIdentity)
{
    _pendingCandidates.erase(std::remove_if(_pendingCandidates.begin(), _pendingCandidates.end(),
        [controllerIdentity](const PlayerRecoveryCandidate& pending)
        { return pending.ControllerIdentity == controllerIdentity; }), _pendingCandidates.end());
}

void PlayerRecoveryPolicy::Clear()
{
    _pendingCandidates.clear();
}

const std::vector<PlayerRecoveryCandidate>& PlayerRecoveryPolicy::PendingCandidates() const
{
    return _pendingCandidates;
}
}
