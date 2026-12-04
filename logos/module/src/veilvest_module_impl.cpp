#include "veilvest_module_impl.h"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "deployment.h"
#include "mentions.h"
#include "wallet_session.h"

extern "C" {
#include "veilvest_ffi.h"
}

using nlohmann::json;
using veilvest::Deployment;
using veilvest::WalletSession;

namespace {

constexpr uint32_t kMaxSchedulesPerBatch = 397;

LogosMap publicOk() {
    return {{"status", "ok"}, {"error", ""}};
}

LogosMap publicError(const std::string& error) {
    return {{"status", "error"}, {"error", error}};
}

template <typename Operation>
LogosMap guarded(Operation&& operation) noexcept {
    try {
        return operation();
    } catch (...) {
    }
    return publicError("backend_error");
}

/// Calls a veilvest_ffi function returning a JSON string and frees it.
json takeFfi(char* text) {
    if (text == nullptr) return {{"status", "error"}, {"error", "internal_error"}};
    json value = json::parse(text, nullptr, false);
    veilvest_free_string(text);
    if (!value.is_object()) return {{"status", "error"}, {"error", "internal_error"}};
    return value;
}

bool ffiOk(const json& value) {
    return value.value("status", "") == "ok";
}

std::string ffiError(const json& value) {
    return value.value("error", "internal_error");
}

std::string hex(const std::vector<uint8_t>& bytes) {
    return veilvest::bytesToHex(bytes.data(), bytes.size());
}

std::string walletHome() {
    if (const char* home = std::getenv("LEE_WALLET_HOME_DIR"); home != nullptr && *home != '\0') return home;
    const char* user = std::getenv("HOME");
    return std::string(user != nullptr ? user : "") + "/.lee/wallet";
}

std::string imageIdOf(const std::vector<uint8_t>& elf) {
    const json value = takeFfi(veilvest_image_id(elf.data(), elf.size()));
    return ffiOk(value) ? value.value("image_id", "") : std::string();
}

}  // namespace

VeilvestModuleImpl::VeilvestModuleImpl() : m_session(std::make_unique<WalletSession>()) {}

VeilvestModuleImpl::~VeilvestModuleImpl() = default;

const Deployment* VeilvestModuleImpl::deployment(std::string& error) {
    std::lock_guard lock(m_configMutex);
    if (m_deployment) return m_deployment.get();
    const char* path = std::getenv("VEILVEST_DEPLOYMENT");
    if (path == nullptr || *path == '\0') {
        error = "config_missing";
        return nullptr;
    }
    auto loaded = veilvest::loadDeployment(path, imageIdOf, error);
    if (!loaded) return nullptr;
    m_deployment = std::make_unique<Deployment>(std::move(*loaded));
    return m_deployment.get();
}

std::optional<VeilvestModuleImpl::Resolved> VeilvestModuleImpl::resolve(const std::string& account) {
    FfiBytes32 bytes{};
    if (veilvest::base58ToBytes32(account, bytes)) {
        // An id the wallet holds as a private account counts as private.
        std::string error;
        const json list = m_session->accounts(error);
        for (const json& entry : list) {
            if (entry.value("id", "") == account) return Resolved{account, entry.value("isPublic", true)};
        }
        return Resolved{account, true};
    }
    const auto label = m_session->resolveLabel(account);
    if (!label) return std::nullopt;
    return Resolved{label->first, label->second};
}

std::optional<std::pair<uint64_t, uint64_t>> VeilvestModuleImpl::clock(std::string& error) {
    const json ids = takeFfi(veilvest_clock_ids());
    if (!ffiOk(ids)) {
        error = ffiError(ids);
        return std::nullopt;
    }
    const auto state = m_session->publicActorState(ids.value("account", ""), ids.value("program", ""), error);
    if (!state) return std::nullopt;
    const std::string stateHex = hex(*state);
    const json decoded = takeFfi(veilvest_decode_clock(stateHex.c_str()));
    if (!ffiOk(decoded)) {
        error = "chain_time_unavailable";
        return std::nullopt;
    }
    return std::make_pair(decoded.value("block_id", uint64_t(0)), decoded.value("timestamp", uint64_t(0)));
}

LogosMap VeilvestModuleImpl::connect(const std::string& password) {
    return guarded([&]() -> LogosMap {
        std::string secret = password;
        if (secret.empty()) {
            if (const char* env = std::getenv("LEE_WALLET_PASSWORD"); env != nullptr) secret = env;
        }
        const std::string error = m_session->open(walletHome(), secret);
        if (!error.empty()) return publicError(error);
        return publicOk();
    });
}

LogosMap VeilvestModuleImpl::accounts() {
    return guarded([&]() -> LogosMap {
        std::string error;
        json list = m_session->accounts(error);
        if (!error.empty()) return publicError(error);
        LogosMap result = publicOk();
        result["accounts"] = list;
        return result;
    });
}

LogosMap VeilvestModuleImpl::programInfo() {
    return guarded([&]() -> LogosMap {
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        LogosMap result = publicOk();
        result["vesting"] = d->vesting;
        result["token"] = d->token;
        result["vestingImageId"] = d->vestingImageId;
        result["tokenImageId"] = d->tokenImageId;
        result["zone"] = d->zone;
        result["sequencer"] = d->sequencer;
        result["source"] = d->source;
        return result;
    });
}

LogosMap VeilvestModuleImpl::chainTime() {
    return guarded([&]() -> LogosMap {
        std::string error;
        const auto now = clock(error);
        if (!now) return publicError(error);
        LogosMap result = publicOk();
        result["blockId"] = now->first;
        result["timestamp"] = now->second;
        return result;
    });
}

LogosMap VeilvestModuleImpl::inspectSchedule(const std::string& schedule_id) {
    return guarded([&]() -> LogosMap {
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto now = clock(error);
        if (!now) return publicError(error);
        const auto state = m_session->publicActorState(schedule_id, d->vesting, error);
        if (!state) return publicError(error);
        if (state->empty()) return publicError("schedule_not_found");
        const std::string stateHex = hex(*state);
        const json decoded = takeFfi(veilvest_decode_schedule(stateHex.c_str(), now->second));
        if (!ffiOk(decoded)) return publicError(ffiError(decoded));
        LogosMap result = publicOk();
        result["id"] = schedule_id;
        result["schedule"] = decoded["schedule"];
        result["vested"] = decoded["vested"];
        result["claimable"] = decoded["claimable"];
        result["asOf"] = now->second;
        return result;
    });
}

LogosMap VeilvestModuleImpl::listSchedules(const std::string& role) {
    return guarded([&]() -> LogosMap {
        if (role != "beneficiary" && role != "creator") return publicError("invalid_request");
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto now = clock(error);
        if (!now) return publicError(error);
        const json wallet = m_session->accounts(error);
        if (!error.empty()) return publicError(error);

        std::vector<std::string> mine;
        for (const json& entry : wallet) {
            if (entry.value("isPublic", false)) mine.push_back(entry.value("id", ""));
        }
        const auto isMine = [&mine](const std::string& id) {
            return std::find(mine.begin(), mine.end(), id) != mine.end();
        };

        json schedules = json::array();
        for (const std::string& creator : mine) {
            const auto creatorState = m_session->publicActorState(creator, d->vesting, error);
            if (!creatorState || creatorState->empty()) continue;
            const std::string creatorHex = hex(*creatorState);
            const json batches = takeFfi(veilvest_decode_creator_state(creatorHex.c_str()));
            if (!ffiOk(batches)) continue;
            const uint64_t nextBatch = batches.value("next_batch", uint64_t(0));
            for (uint64_t batch = 0; batch < nextBatch; ++batch) {
                const json ids = takeFfi(
                    veilvest_schedule_ids(d->vesting.c_str(), creator.c_str(), batch, kMaxSchedulesPerBatch));
                if (!ffiOk(ids)) continue;
                for (const json& id : ids["schedules"]) {
                    const std::string scheduleId = id.get<std::string>();
                    const auto state = m_session->publicActorState(scheduleId, d->vesting, error);
                    if (!state || state->empty()) break;  // schedules of a batch are consecutive
                    const std::string stateHex = hex(*state);
                    const json decoded = takeFfi(veilvest_decode_schedule(stateHex.c_str(), now->second));
                    if (!ffiOk(decoded)) continue;
                    const std::string party = role == "creator" ? decoded["schedule"].value("creator", "")
                                                                : decoded["schedule"].value("beneficiary", "");
                    if (!isMine(party)) continue;
                    schedules.push_back({{"id", scheduleId},
                                         {"batch", batch},
                                         {"schedule", decoded["schedule"]},
                                         {"vested", decoded["vested"]},
                                         {"claimable", decoded["claimable"]}});
                }
            }
        }
        LogosMap result = publicOk();
        result["schedules"] = schedules;
        result["asOf"] = now->second;
        return result;
    });
}

LogosMap VeilvestModuleImpl::tokenBalance(const std::string& holding) {
    return guarded([&]() -> LogosMap {
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto account = resolve(holding);
        if (!account) return publicError("unknown_account");
        const auto state = m_session->publicActorState(account->id, d->token, error);
        if (!state) return publicError(error);
        LogosMap result = publicOk();
        result["holding"] = account->id;
        if (state->empty()) {
            result["balance"] = "0";
            return result;
        }
        const std::string stateHex = hex(*state);
        const json decoded = takeFfi(veilvest_decode_holding(stateHex.c_str()));
        if (!ffiOk(decoded)) return publicError(ffiError(decoded));
        result["balance"] = decoded["balance"];
        result["definition"] = decoded["definition"];
        return result;
    });
}

LogosMap VeilvestModuleImpl::privateBalance(const std::string& account_name) {
    return guarded([&]() -> LogosMap {
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto account = resolve(account_name);
        if (!account) return publicError("unknown_account");
        if (account->isPublic) return publicError("not_private");
        const auto state = m_session->privateActorState(account->id, d->token, error);
        if (!state) return publicError(error);
        LogosMap result = publicOk();
        result["account"] = account->id;
        if (state->empty()) {
            result["balance"] = "0";
            return result;
        }
        const std::string stateHex = hex(*state);
        const json decoded = takeFfi(veilvest_decode_holding(stateHex.c_str()));
        if (!ffiOk(decoded)) return publicError(ffiError(decoded));
        result["balance"] = decoded["balance"];
        return result;
    });
}
