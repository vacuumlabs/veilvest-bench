#pragma once

#include <memory>
#include <mutex>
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

private:
    struct Resolved {
        std::string id;
        bool isPublic = true;
    };
    std::optional<Resolved> resolve(const std::string& account);
    const veilvest::Deployment* deployment(std::string& error);
    std::optional<std::pair<uint64_t, uint64_t>> clock(std::string& error);

    std::unique_ptr<veilvest::WalletSession> m_session;
    std::mutex m_configMutex;
    std::unique_ptr<veilvest::Deployment> m_deployment;
    std::string m_configError;
};
