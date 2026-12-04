#pragma once

// The one core_ffi wallet handle the module holds, and core_ffi's error codes as the module's
// stable codes.

#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "mentions.h"

extern "C" {
#include "core_ffi.h"
}

namespace veilvest {

/// The single core_ffi wallet handle. Every call takes the session's lock, so sends never overlap
/// (a second send by the same signer before the first is included is refused on its nonce).
class WalletSession {
public:
    WalletSession() = default;
    ~WalletSession();
    WalletSession(const WalletSession&) = delete;
    WalletSession& operator=(const WalletSession&) = delete;

    /// Opens `<home>/wallet_config.json` and `<home>/storage.json`. Returns "" or an error code
    /// (wrong_password, wallet_not_found, backend_error). The password is never logged or kept.
    std::string open(const std::string& home, const std::string& password);
    bool isOpen();

    /// The wallet's accounts: [{id, isPublic, labels: [..]}].
    nlohmann::json accounts(std::string& error);
    /// A label of the wallet as a base58 id and whether it is public.
    std::optional<std::pair<std::string, bool>> resolveLabel(const std::string& label);

    /// `program`'s actor state on a public account (empty if none). Errors: not_connected,
    /// invalid_account_id, account_read_failed.
    std::optional<std::vector<uint8_t>> publicActorState(const std::string& account, const std::string& program,
                                                         std::string& error);
    /// Same for one of the wallet's private accounts, from its synced local state.
    std::optional<std::vector<uint8_t>> privateActorState(const std::string& account, const std::string& program,
                                                          std::string& error);

    struct Sent {
        std::string error;      // "" on success
        std::string txHash;     // hex
        bool dryRun = false;
        nlohmann::json dryRunReport;
    };
    void setDryRun(bool dryRun);
    Sent sendPublic(const MentionSet& mentions, uint64_t root, const std::vector<uint8_t>& message);
    /// A private send with `feePayer` (public, signing) paying in the clear; resets the fee payer after.
    Sent sendPrivate(const MentionSet& mentions, uint64_t root, const std::vector<uint8_t>& message,
                     const FfiProgramCatalog& programs, const FfiBytes32& feePayer);
    /// Blocks until the transaction is included (the wallet's own polling limits).
    bool waitIncluded(const std::string& txHashHex);
    /// Syncs private state to the current block and saves the wallet. Returns "" or an error code.
    std::string syncAndSave();

private:
    std::mutex m_mutex;
    WalletHandle* m_handle = nullptr;
    bool m_dryRun = false;
};

/// wallet_ffi_open's result: wrong_password, wallet_not_found or backend_error.
std::string openErrorCode(FfiOperationError error);

/// A send's result: insufficient_funds, would_revert or send_failed.
std::string sendErrorCode(FfiOperationError error);

}  // namespace veilvest
