/** Defines the small session-scoped playthrough-state packet. */
#pragma once

#include "Facilities/FacilityDefinition.h"

#include <cstdint>
#include <type_traits>

namespace Replay
{
inline constexpr std::uint8_t CompletionPresentationProtocolVersion = 3;
inline constexpr std::uint32_t CompletionPresentationWireId = 0x52500103u;

enum class PlaythroughStateUpdate : std::uint8_t
{
    Snapshot = 0,
    Classification = 1,
    Regeneration = 2
};

#pragma pack(push, 1)
struct PlaythroughStatePacket
{
    std::uint8_t SchemaVersion = CompletionPresentationProtocolVersion;
    CompletionMessageClassification Classification = CompletionMessageClassification::Unknown;
    PlaythroughStateUpdate Update = PlaythroughStateUpdate::Snapshot;
    std::uint8_t Reserved = 0;
    std::uint64_t SessionId = 0;
    std::uint64_t Revision = 0;
};
#pragma pack(pop)

static_assert(sizeof(PlaythroughStatePacket) == 20);
static_assert(std::is_trivially_copyable_v<PlaythroughStatePacket>);

/** Completion observations may update session state only with qualified playthrough evidence. */
constexpr bool IsQualifiedPlaythroughClassification(
    CompletionMessageClassification classification)
{
    return classification == CompletionMessageClassification::FirstPlaythrough
        || classification == CompletionMessageClassification::SubsequentPlaythrough;
}

/** Publishes a new snapshot only when the authoritative classification changes. */
constexpr bool ShouldPublishPlaythroughClassification(
    CompletionMessageClassification current,
    CompletionMessageClassification next)
{
    return current != next;
}

/** Advances the state revision for each publication, including repeated regenerations. */
constexpr std::uint64_t NextPlaythroughStateRevision(std::uint64_t revision)
{
    return revision == UINT64_MAX ? 1 : revision + 1;
}

/** Validates the complete state snapshot before it can affect Client presentation. */
constexpr bool IsValidPlaythroughStatePacket(const PlaythroughStatePacket& packet)
{
    return packet.SchemaVersion == CompletionPresentationProtocolVersion
        && packet.Reserved == 0 && packet.SessionId != 0 && packet.Revision != 0
        && (packet.Update == PlaythroughStateUpdate::Snapshot
            || packet.Update == PlaythroughStateUpdate::Classification
            || (packet.Update == PlaythroughStateUpdate::Regeneration
                && packet.Classification == CompletionMessageClassification::SubsequentPlaythrough))
        && (packet.Classification == CompletionMessageClassification::Unknown
            || IsQualifiedPlaythroughClassification(packet.Classification));
}

/** Only a newer regeneration in an already synchronized session produces a notice. */
constexpr bool ShouldShowRegenerationNotice(const PlaythroughStatePacket& packet,
    std::uint64_t currentSession, std::uint64_t currentRevision)
{
    return IsValidPlaythroughStatePacket(packet)
        && packet.Update == PlaythroughStateUpdate::Regeneration
        && currentSession != 0 && packet.SessionId == currentSession
        && currentRevision != 0 && packet.Revision > currentRevision;
}
}
