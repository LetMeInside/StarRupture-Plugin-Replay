/** Tracks independent login attempts and their accepted native connections. */
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Replay
{
/** Owns copied login identities and borrowed connection identities within one world. */
class ConnectionAdmissionPolicy final
{
public:
    /** Identifies whether teardown matched a joined connection or an unhanded-off attempt. */
    enum class CleanupMatch
    {
        None,
        AcceptedConnection,
        PendingAttempt
    };

    /** Adds one attempt even when its native identity is not yet usable. */
    bool ArmLogin(std::uint64_t worldIdentity, const std::vector<std::uint8_t>& identity)
    {
        if (worldIdentity == 0)
        {
            return false;
        }

        _attempts.push_back({ worldIdentity, identity });
        return true;
    }

    /** Associates PostLogin with its exact connection and retires one matching attempt. */
    bool HandoffLogin(std::uint64_t worldIdentity, std::uintptr_t connectionIdentity,
        const std::vector<std::uint8_t>& identity)
    {
        if (worldIdentity == 0 || connectionIdentity == 0)
        {
            return false;
        }

        AddConnection(worldIdentity, connectionIdentity);
        const auto attempt = std::find_if(_attempts.begin(), _attempts.end(),
            [worldIdentity, &identity](const Entry& entry)
            {
                return entry.WorldIdentity == worldIdentity
                    && (identity.empty() ? entry.Identity.empty() : entry.Identity == identity);
            });
        if (attempt == _attempts.end())
        {
            return false;
        }

        _attempts.erase(attempt);
        return true;
    }

    /** Retires an accepted connection by pointer, or one pre-PostLogin matching attempt. */
    CleanupMatch RetireConnection(std::uint64_t worldIdentity, std::uintptr_t connectionIdentity,
        const std::vector<std::uint8_t>& identity)
    {
        const auto connection = std::find_if(_connections.begin(), _connections.end(),
            [worldIdentity, connectionIdentity](const Entry& entry)
            {
                return entry.WorldIdentity == worldIdentity
                    && entry.ConnectionIdentity == connectionIdentity;
            });
        if (connection != _connections.end())
        {
            _connections.erase(connection);
            return CleanupMatch::AcceptedConnection;
        }

        const auto attempt = std::find_if(_attempts.begin(), _attempts.end(),
            [worldIdentity, &identity](const Entry& entry)
            {
                return entry.WorldIdentity == worldIdentity && !identity.empty()
                    && entry.Identity == identity;
            });
        if (attempt == _attempts.end())
        {
            return CleanupMatch::None;
        }

        _attempts.erase(attempt);
        return CleanupMatch::PendingAttempt;
    }

    /** Reports pending or unqualified login attempts only for their authoritative world. */
    bool HasPending(std::uint64_t worldIdentity) const
    {
        return worldIdentity != 0 && std::any_of(_attempts.begin(), _attempts.end(),
            [worldIdentity](const Entry& entry)
            {
                return entry.WorldIdentity == worldIdentity;
            });
    }

    /** Counts unresolved attempts in one world for bounded diagnostics. */
    std::size_t PendingAttemptCount(std::uint64_t worldIdentity) const
    {
        return static_cast<std::size_t>(std::count_if(_attempts.begin(), _attempts.end(),
            [worldIdentity](const Entry& entry) { return entry.WorldIdentity == worldIdentity; }));
    }

    /** Retires attempts and connection associations at the world's native end boundary. */
    void RetireWorld(std::uint64_t worldIdentity)
    {
        _attempts.erase(std::remove_if(_attempts.begin(), _attempts.end(),
            [worldIdentity](const Entry& entry) { return entry.WorldIdentity == worldIdentity; }),
            _attempts.end());
        _connections.erase(std::remove_if(_connections.begin(), _connections.end(),
            [worldIdentity](const Entry& entry) { return entry.WorldIdentity == worldIdentity; }),
            _connections.end());
    }

    /** Clears borrowed and copied identities during session shutdown. */
    void Clear()
    {
        _attempts.clear();
        _connections.clear();
    }

private:
    struct Entry
    {
        std::uint64_t WorldIdentity = 0;
        std::vector<std::uint8_t> Identity;
        std::uintptr_t ConnectionIdentity = 0;
    };

    void AddConnection(std::uint64_t worldIdentity, std::uintptr_t connectionIdentity)
    {
        const auto found = std::find_if(_connections.begin(), _connections.end(),
            [worldIdentity, connectionIdentity](const Entry& entry)
            {
                return entry.WorldIdentity == worldIdentity
                    && entry.ConnectionIdentity == connectionIdentity;
            });
        if (found == _connections.end())
        {
            _connections.push_back({ worldIdentity, {}, connectionIdentity });
        }
    }

    std::vector<Entry> _attempts;
    std::vector<Entry> _connections;
};
}
