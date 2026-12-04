#pragma once

#include <memory>
#include <mutex>
#include <cstdint>
#include <optional>
#include <string>

#include <logos_json.h>
#include <logos_module_context.h>

namespace veilvest {
class WalletSession;
struct Deployment;
}  // namespace veilvest

// Universal Logos core module for the Veilvest token vesting program on LEZ (preview).
// Public methods form the generated API, so this header uses only standard C++ and Logos JSON
// types. veilvest_ffi (Rust) plans transactions and decodes accounts; LEZ v0.4.1's core_ffi
// holds the wallet and sends, unmodified. Every method returns {status: "ok"|"error", error: <code>}
// plus its payload. Accounts are base58 ids or wallet labels.
//
// Configuration: VEILVEST_DEPLOYMENT names deployment.json (its binaries beside it);
// LEE_WALLET_HOME_DIR the wallet (default ~/.lee/wallet).
class VeilvestModuleImpl : public LogosModuleContext {
public:
    VeilvestModuleImpl();
    ~VeilvestModuleImpl();

    /// Opens the wallet. An empty password reads LEE_WALLET_PASSWORD. Errors: wrong_password,
    /// wallet_not_found, backend_error.
    LogosMap connect(const std::string& password);

    /// The wallet's accounts: accounts: [{id, isPublic, labels}].
    LogosMap accounts();

    /// Both program ids and image ids, the zone, sequencer and source commit of the deployment.
    /// Errors: config_missing, config_mismatch.
    LogosMap programInfo();

    /// The last block's id and time (ms), from the chain's clock account.
    LogosMap chainTime();

    /// A schedule, with what has vested and is claimable at the last block's time.
    LogosMap inspectSchedule(const std::string& schedule_id);

    /// The schedules of wallet accounts as `role` ("beneficiary" or "creator"), found through the
    /// batches of creators that are wallet accounts (there is no global registry).
    LogosMap listSchedules(const std::string& role);

    /// A public token holding's balance.
    LogosMap tokenBalance(const std::string& holding);

    /// A private account's token balance, from the wallet's synced state.
    LogosMap privateBalance(const std::string& account);

    /// The next send method only simulates (core_ffi's dry run), and only that one, even if it is
    /// refused before sending: it returns {dryRun: true, cycles, wireBytes,
    /// feeAtHead, reserveAtHead, revertReason} and nothing reaches the chain.
    LogosMap dryRun(bool enabled);

    /// Creates a batch of schedules from `csv` (the bench's schedules format; labels or ids), funded
    /// from `source`, a public holding of `creator`. An empty `definition` is read from `source`.
    /// Returns {transactionId, batch, escrow, schedules: [id], receipt}.
    LogosMap createBatch(const std::string& creator, const std::string& source, const std::string& definition,
                         const std::string& csv);

    /// Claims `amount` (a number, a decimal string or "all") from a schedule to `to` (empty: the beneficiary's own
    /// holding), opening the holding first if `open_holding`. Returns {transactionId, amount, receipt}.
    /// A private `to` (one of the wallet's private accounts) receives at a fresh one-time address,
    /// proven locally (minutes) with the beneficiary paying the fee in the clear; the result adds
    /// oneTimeAddress, and the wallet is synced and saved once the claim is included.
    LogosMap claim(const std::string& beneficiary, const std::string& schedule_id, const nlohmann::json& amount,
                   const std::string& to, bool open_holding);

    /// Cancels a schedule from `until_ms` (0: ten minutes after the last block's time).
    /// Returns {transactionId, staysVested, refund, receipt}.
    LogosMap cancel(const std::string& authority, const std::string& schedule_id, int64_t until_ms);

private:
    struct Resolved {
        std::string id;
        bool isPublic = true;
    };
    std::optional<Resolved> resolve(const std::string& account);
    const veilvest::Deployment* deployment(std::string& error);
    std::optional<std::pair<uint64_t, uint64_t>> clock(std::string& error);
    std::optional<std::string> definitionOf(const std::string& holding, const veilvest::Deployment& d,
                                            std::string& error);
    LogosMap sendPlan(const nlohmann::json& plan, const veilvest::Deployment& d, LogosMap result,
                      const std::string& privateFeePayer = "");

    std::unique_ptr<veilvest::WalletSession> m_session;
    // Held from planning to inclusion, so sends never overlap (a second send by the same signer
    // before the first is included is refused on its nonce) and plans use fresh state.
    std::mutex m_sendMutex;
    std::mutex m_configMutex;
    std::unique_ptr<veilvest::Deployment> m_deployment;
    std::string m_configError;
};
