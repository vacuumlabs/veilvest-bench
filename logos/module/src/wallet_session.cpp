#include "wallet_session.h"

#include <cstring>


namespace veilvest {

namespace {

std::string takeCString(char* text) {
    if (text == nullptr) return {};
    std::string out(text);
    return out;
}

nlohmann::json dryRunJson(const FfiDryRunReport& report) {
    auto u128 = [](const FfiU128& value) {
        // Little-endian u128 as a decimal string.
        unsigned __int128 n = 0;
        for (int i = 15; i >= 0; --i) n = (n << 8) | value.data[i];
        std::string digits;
        do {
            digits.insert(digits.begin(), static_cast<char>('0' + static_cast<int>(n % 10)));
            n /= 10;
        } while (n != 0);
        return digits;
    };
    nlohmann::json out = {
        {"cycles", report.cycles},
        {"wireBytes", report.wire_bytes},
        {"feeAtHead", u128(report.fee_at_head)},
        {"reserveAtHead", u128(report.reserve_at_head)},
    };
    out["revertReason"] = report.revert_reason != nullptr ? std::string(report.revert_reason) : std::string();
    return out;
}

}  // namespace

WalletSession::~WalletSession() {
    std::lock_guard lock(m_mutex);
    if (m_handle != nullptr) {
        wallet_ffi_destroy(m_handle);
        m_handle = nullptr;
    }
}

std::string WalletSession::open(const std::string& home, const std::string& password) {
    std::lock_guard lock(m_mutex);
    if (m_handle != nullptr) {
        wallet_ffi_destroy(m_handle);
        m_handle = nullptr;
    }
    const std::string config = home + "/wallet_config.json";
    const std::string storage = home + "/storage.json";
    WalletHandle* handle = nullptr;
    const FfiOperationError result =
        wallet_ffi_open(config.c_str(), storage.c_str(), nullptr, password.c_str(), &handle);
    if (result != FfiOperationError_Success || handle == nullptr) return openErrorCode(result);
    m_handle = handle;
    return {};
}

bool WalletSession::isOpen() {
    std::lock_guard lock(m_mutex);
    return m_handle != nullptr;
}

nlohmann::json WalletSession::accounts(std::string& error) {
    std::lock_guard lock(m_mutex);
    error.clear();
    if (m_handle == nullptr) {
        error = "not_connected";
        return nlohmann::json::array();
    }
    FfiAccountList list{};
    if (wallet_ffi_list_accounts(m_handle, &list) != FfiOperationError_Success) {
        error = "backend_error";
        return nlohmann::json::array();
    }
    nlohmann::json out = nlohmann::json::array();
    for (uintptr_t i = 0; i < list.count; ++i) {
        const FfiAccountListEntry& entry = list.entries[i];
        nlohmann::json labels = nlohmann::json::array();
        FfiAccountIdWithPrivacy id{};
        id.account_id = entry.account_id;
        id.is_private = !entry.is_public;
        LabelList found = wallet_ffi_get_all_labels_for_account(m_handle, id);
        if (found.error == FfiOperationError_Success) {
            for (uintptr_t j = 0; j < found.labels_size; ++j) labels.push_back(std::string(found.labels_data[j]));
        }
        wallet_ffi_free_label_list(&found);
        out.push_back({{"id", bytes32ToBase58(entry.account_id)}, {"isPublic", entry.is_public}, {"labels", labels}});
    }
    wallet_ffi_free_account_list(&list);
    return out;
}

std::optional<std::pair<std::string, bool>> WalletSession::resolveLabel(const std::string& label) {
    std::lock_guard lock(m_mutex);
    if (m_handle == nullptr) return std::nullopt;
    const AccountIdResolvedFromLabel resolved = wallet_ffi_resolve_label(m_handle, label.c_str());
    if (resolved.error != FfiOperationError_Success) return std::nullopt;
    return std::make_pair(bytes32ToBase58(resolved.account_id.account_id), !resolved.account_id.is_private);
}

namespace {

std::optional<std::vector<uint8_t>> readActorState(WalletHandle* handle, bool isPrivate, const std::string& account,
                                                   const std::string& program, std::string& error) {
    error.clear();
    if (handle == nullptr) {
        error = "not_connected";
        return std::nullopt;
    }
    FfiBytes32 accountId{};
    FfiBytes32 programId{};
    if (!base58ToBytes32(account, accountId) || !base58ToBytes32(program, programId)) {
        error = "invalid_account_id";
        return std::nullopt;
    }
    FfiAccount data{};
    const FfiOperationError result = isPrivate ? wallet_ffi_get_account_private(handle, &accountId, &data)
                                               : wallet_ffi_get_account_public(handle, &accountId, &data);
    if (result != FfiOperationError_Success) {
        error = "account_read_failed";
        return std::nullopt;
    }
    std::vector<uint8_t> state;
    for (uintptr_t i = 0; i < data.actor_states_len; ++i) {
        const FfiActorState& actor = data.actor_states[i];
        if (std::memcmp(actor.program.data, programId.data, 32) == 0) {
            state.assign(actor.data, actor.data + actor.data_len);
            break;
        }
    }
    wallet_ffi_free_account_data(&data);
    return state;
}

}  // namespace

std::optional<std::vector<uint8_t>> WalletSession::publicActorState(const std::string& account,
                                                                    const std::string& program, std::string& error) {
    std::lock_guard lock(m_mutex);
    return readActorState(m_handle, false, account, program, error);
}

std::optional<std::vector<uint8_t>> WalletSession::privateActorState(const std::string& account,
                                                                     const std::string& program, std::string& error) {
    std::lock_guard lock(m_mutex);
    return readActorState(m_handle, true, account, program, error);
}

void WalletSession::setDryRun(bool dryRun) {
    std::lock_guard lock(m_mutex);
    m_dryRun = dryRun;
}

namespace {

WalletSession::Sent finish(FfiOperationError result, FfiTransactionResult& out) {
    WalletSession::Sent sent;
    if (result != FfiOperationError_Success) {
        sent.error = sendErrorCode(result);
    } else if (out.is_dry_run) {
        sent.dryRun = true;
        sent.dryRunReport = dryRunJson(out.dry_run);
    } else {
        sent.txHash = takeCString(out.tx_hash);
        if (sent.txHash.empty()) sent.error = "send_failed";
    }
    wallet_ffi_free_transaction_result(&out);
    return sent;
}

}  // namespace

WalletSession::Sent WalletSession::sendPublic(const MentionSet& mentions, uint64_t root,
                                              const std::vector<uint8_t>& message) {
    std::lock_guard lock(m_mutex);
    if (m_handle == nullptr) return {"not_connected", {}, false, {}};
    wallet_ffi_set_dry_run(m_handle, m_dryRun);
    FfiTransactionResult out{};
    const FfiOperationError result = wallet_ffi_send_generic_public_transaction(
        m_handle, mentions.data(), mentions.size(), root, message.data(), message.size(), nullptr, &out);
    m_dryRun = false;
    wallet_ffi_set_dry_run(m_handle, false);
    return finish(result, out);
}

WalletSession::Sent WalletSession::sendPrivate(const MentionSet& mentions, uint64_t root,
                                               const std::vector<uint8_t>& message, const FfiProgramCatalog& programs,
                                               const FfiBytes32& feePayer) {
    std::lock_guard lock(m_mutex);
    if (m_handle == nullptr) return {"not_connected", {}, false, {}};
    FfiFeeParams fee{};
    fee.has_payer = true;
    fee.payer_is_public = true;
    fee.payer = feePayer;
    if (wallet_ffi_set_fee_params(m_handle, &fee) != FfiOperationError_Success) return {"backend_error", {}, false, {}};
    wallet_ffi_set_dry_run(m_handle, m_dryRun);
    FfiTransactionResult out{};
    const FfiOperationError result = wallet_ffi_send_generic_private_transaction(
        m_handle, mentions.data(), mentions.size(), root, message.data(), message.size(), &programs, &out);
    // Fee parameters persist on the handle: always reset them, whatever the send did.
    const FfiOperationError reset = wallet_ffi_set_fee_params(m_handle, nullptr);
    (void)reset;
    m_dryRun = false;
    wallet_ffi_set_dry_run(m_handle, false);
    return finish(result, out);
}

bool WalletSession::waitIncluded(const std::string& txHashHex) {
    std::lock_guard lock(m_mutex);
    FfiBytes32 hash{};
    if (m_handle == nullptr || !hexToBytes32(txHashHex, hash)) return false;
    bool included = false;
    if (wallet_ffi_poll_transaction_status(m_handle, hash, &included) != FfiOperationError_Success) return false;
    return included;
}

std::string WalletSession::syncAndSave() {
    std::lock_guard lock(m_mutex);
    if (m_handle == nullptr) return "not_connected";
    uint64_t height = 0;
    if (wallet_ffi_get_current_block_height(m_handle, &height) != FfiOperationError_Success) return "sync_failed";
    if (wallet_ffi_sync_to_block(m_handle, height) != FfiOperationError_Success) return "sync_failed";
    if (wallet_ffi_save(m_handle) != FfiOperationError_Success) return "save_failed";
    return {};
}

}  // namespace veilvest
