/** Applies bounded recovery geometry, fail-closed admission and pending-player identity rules. */
#pragma once

#include "Facilities/FacilityDefinition.h"
#include <cstdint>
#include <vector>

namespace Replay
{
/** Represents the live exit state needed to make one recovery decision. */
enum class PlayerRecoveryDoorEvidence : std::uint8_t
{
    Unknown,
    NoPower,
    Other
};

/** Distinguishes temporary evidence gaps from final rejection and relocation admission. */
enum class PlayerRecoveryCandidateDecision : std::uint8_t
{
    Defer,
    Retire,
    Relocate
};

/** Carries only resolved values needed by the shared recovery admission predicate. */
struct PlayerRecoveryEvidence
{
    bool AuthoritativeWorld = false;
    bool RestorationComplete = false;
    bool SavedFacilityArrival = false;
    bool RootPositionKnown = false;
    bool InsideRegion = false;
    bool ExecutionReady = false;
    PlayerRecoveryDoorEvidence Door = PlayerRecoveryDoorEvidence::Unknown;
};

/** Retains the qualified recovery region on the existing one-shot controller candidate. */
struct PlayerRecoveryCandidate
{
    std::uint64_t ControllerIdentity = 0;
    const PlayerRecoveryDefinition* QualifiedRegion = nullptr;
};

/** Owns the one-shot recovery candidates and pure safety predicates used by the shared service. */
class PlayerRecoveryPolicy final
{
public:
    /** Converts a root world position to aligned pixels and tests the configured box union. */
    static bool Contains(const PlayerRecoveryDefinition& definition,
        double worldX, double worldY, double worldZ, double* alignedU = nullptr,
        double* alignedV = nullptr, bool* insideHorizontalRegion = nullptr);

    /** Admits qualified position evidence with an execution-ready target and NoPower exit. */
    static bool MayRecover(const PlayerRecoveryEvidence& evidence);

    /** Keeps unresolved pre-mutation evidence pending and retires only definitive decisions. */
    static PlayerRecoveryCandidateDecision Decide(const PlayerRecoveryEvidence& evidence);

    /** Arms one current controller identity after the loader's PlayerJoined boundary. */
    bool Arm(std::uint64_t controllerIdentity);

    /** Removes and consumes one current candidate before any native relocation call. */
    bool Consume(std::uint64_t controllerIdentity);

    /** Retains the first qualified region on an existing pending candidate. */
    bool RetainQualifiedRegion(std::uint64_t controllerIdentity,
        const PlayerRecoveryDefinition* definition);

    /** Retires a candidate at the loader's player departure boundary. */
    void Retire(std::uint64_t controllerIdentity);

    /** Retires all candidates at world or plugin teardown. */
    void Clear();

    /** Exposes current candidates and their borrowed static recovery-region identities. */
    const std::vector<PlayerRecoveryCandidate>& PendingCandidates() const;

private:
    std::vector<PlayerRecoveryCandidate> _pendingCandidates;
};
}
