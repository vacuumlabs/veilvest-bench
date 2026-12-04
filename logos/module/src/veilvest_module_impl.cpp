#include "veilvest_module_impl.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "deployment.h"
#include "mentions.h"
#include "rpc.h"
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

// ---------------------------------------------------------------------------------------------
// Public sends
// ---------------------------------------------------------------------------------------------

namespace {

constexpr uint64_t kDefaultCancelDelayMs = 600000;

/// dryRun(true) applies to the next send method only, whether it sends or is refused first.
struct DryRunOnce {
    WalletSession& session;
    ~DryRunOnce() { session.setDryRun(false); }
};

std::vector<uint8_t> fromHex(const std::string& text) {
    std::vector<uint8_t> out;
    if (text.size() % 2 != 0) return out;
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < text.size(); i += 2) {
        const int high = digit(text[i]);
        const int low = digit(text[i + 1]);
        if (high < 0 || low < 0) return {};
        out.push_back(static_cast<uint8_t>(high << 4 | low));
    }
    return out;
}

/// How long a send keeps checking for its receipt after the wallet's own poll gives up. The wallet
/// polls for (seq_tx_poll_max_blocks - 1) x seq_poll_timeout, 48 s with its default config, while
/// testnet blocks can take minutes. VEILVEST_INCLUSION_WAIT_SECONDS overrides the ten minutes.
std::chrono::seconds inclusionWait() {
    if (const char* value = std::getenv("VEILVEST_INCLUSION_WAIT_SECONDS")) {
        char* end = nullptr;
        const unsigned long long seconds = std::strtoull(value, &end, 10);
        if (end != value && *end == '\0') return std::chrono::seconds(seconds);
    }
    return std::chrono::minutes(10);
}

/// Whether the sequencer has a receipt for the transaction, checking every 5 s until `wait` passes.
bool receiptAppears(const std::string& sequencer, const std::string& txHash, std::chrono::seconds wait) {
    const auto deadline = std::chrono::steady_clock::now() + wait;
    const std::string params = "[\"" + txHash + "\"]";
    for (;;) {
        std::string error;
        if (veilvest::parseReceipt(veilvest::rpcCall(sequencer, "getTransactionReceipt", params), error)) return true;
        const auto now = std::chrono::steady_clock::now();
        if (now >= deadline) return false;
        std::this_thread::sleep_for(
            std::min<std::chrono::steady_clock::duration>(std::chrono::seconds(5), deadline - now));
    }
}

/// The receipt of an included transaction, its block and the block's time, over JSON-RPC.
json fetchReceipt(const std::string& sequencer, const std::string& txHash) {
    const std::string params = "[\"" + txHash + "\"]";
    std::string error;
    const auto receipt = veilvest::parseReceipt(veilvest::rpcCall(sequencer, "getTransactionReceipt", params), error);
    if (!receipt) return nullptr;
    json out = {{"success", receipt->success},
                {"gasExec", receipt->gasExec},
                {"gasStor", receipt->gasStor},
                {"feeBase", receipt->feeBase},
                {"refund", receipt->refund},
                {"block", nullptr},
                {"blockTime", nullptr}};
    const auto block = veilvest::parseTransactionBlock(veilvest::rpcCall(sequencer, "getTransaction", params), error);
    if (block) {
        out["block"] = *block;
        const auto time = veilvest::parseBlockTimestamp(
            veilvest::rpcCall(sequencer, "getBlock", "[" + std::to_string(*block) + "]"), error);
        if (time) out["blockTime"] = *time;
    }
    return out;
}

}  // namespace

std::optional<std::string> VeilvestModuleImpl::definitionOf(const std::string& holding, const Deployment& d,
                                                            std::string& error) {
    const auto state = m_session->publicActorState(holding, d.token, error);
    if (!state) return std::nullopt;
    if (state->empty()) {
        error = "holding_not_found";
        return std::nullopt;
    }
    const std::string stateHex = hex(*state);
    const json decoded = takeFfi(veilvest_decode_holding(stateHex.c_str()));
    if (!ffiOk(decoded)) {
        error = ffiError(decoded);
        return std::nullopt;
    }
    return decoded.value("definition", "");
}

LogosMap VeilvestModuleImpl::sendPlan(const json& plan, const Deployment& d, LogosMap result,
                                      const std::string& privateFeePayer) {
    std::string error;
    veilvest::MentionSet mentions = veilvest::MentionSet::fromJson(plan.value("mentions", json::array()), error);
    if (!error.empty()) return publicError("internal_error");
    const std::vector<uint8_t> message = fromHex(plan.value("message_hex", ""));
    if (message.empty()) return publicError("internal_error");
    const uint64_t root = plan.value("root", uint64_t(0));
    const bool isPrivate = !privateFeePayer.empty();

    WalletSession::Sent sent;
    if (isPrivate) {
        // Both programs disclosed, from the binaries whose image ids deployment.json pins.
        FfiBytes32 vestingId{};
        FfiBytes32 tokenId{};
        FfiBytes32 payer{};
        if (!veilvest::base58ToBytes32(d.vesting, vestingId) || !veilvest::base58ToBytes32(d.token, tokenId) ||
            !veilvest::base58ToBytes32(privateFeePayer, payer)) {
            return publicError("internal_error");
        }
        const auto dependency = [](const std::vector<uint8_t>& elf, const FfiBytes32& id) {
            FfiDependency out{};
            out.program.elf_data = elf.data();
            out.program.elf_size = elf.size();
            out.account_id = id;
            out.kind = FfiProgramKind_ProgramDisclosed;
            return out;
        };
        const FfiDependency programs[] = {dependency(d.vestingElf, vestingId), dependency(d.tokenElf, tokenId)};
        const FfiProgramCatalog catalog{programs, 2};
        sent = m_session->sendPrivate(mentions, root, message, catalog, payer);
    } else {
        sent = m_session->sendPublic(mentions, root, message);
    }
    if (!sent.error.empty()) return publicError(sent.error);
    if (sent.dryRun) {
        result["dryRun"] = true;
        for (const auto& [key, value] : sent.dryRunReport.items()) result[key] = value;
        return result;
    }
    result["dryRun"] = false;
    result["transactionId"] = sent.txHash;
    if (!m_session->waitIncluded(sent.txHash) && !receiptAppears(d.sequencer, sent.txHash, inclusionWait())) {
        // Still what was sent (amount, batch, split), so the caller can show it with the id.
        LogosMap pending = result;
        pending["status"] = "error";
        pending["error"] = "not_included";
        return pending;
    }
    if (isPrivate) {
        // The new private state is the wallet's to find: sync it and save, so balances are current.
        const std::string synced = m_session->syncAndSave();
        if (!synced.empty()) result["syncError"] = synced;
    }
    result["receipt"] = fetchReceipt(d.sequencer, sent.txHash);
    return result;
}

LogosMap VeilvestModuleImpl::dryRun(bool enabled) {
    return guarded([&]() -> LogosMap {
        m_session->setDryRun(enabled);
        LogosMap result = publicOk();
        result["dryRun"] = enabled;
        return result;
    });
}

LogosMap VeilvestModuleImpl::createBatch(const std::string& creator_name, const std::string& source_name,
                                         const std::string& definition_name, const std::string& csv) {
    return guarded([&]() -> LogosMap {
        std::lock_guard send(m_sendMutex);
        DryRunOnce once{*m_session};
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto creator = resolve(creator_name);
        const auto source = resolve(source_name);
        if (!creator || !source) return publicError("unknown_account");
        if (!creator->isPublic || !source->isPublic) return publicError("invalid_request");
        std::string definition;
        if (definition_name.empty()) {
            const auto found = definitionOf(source->id, *d, error);
            if (!found) return publicError(error);
            definition = *found;
        } else {
            const auto resolved = resolve(definition_name);
            if (!resolved) return publicError("unknown_account");
            definition = resolved->id;
        }
        const auto now = clock(error);
        if (!now) return publicError(error);
        const auto creatorState = m_session->publicActorState(creator->id, d->vesting, error);
        if (!creatorState) return publicError(error);

        // The labels of the wallet's public accounts, so the CSV may name beneficiaries by label. A
        // private account's label is left out: as a beneficiary its id would be published.
        json labels = json::object();
        const json wallet = m_session->accounts(error);
        if (!error.empty()) return publicError(error);
        for (const json& entry : wallet) {
            if (!entry.value("isPublic", true)) continue;
            for (const json& label : entry.value("labels", json::array())) labels[label.get<std::string>()] = entry["id"];
        }
        const json request = {{"vesting", d->vesting},          {"token", d->token},
                              {"creator", creator->id},         {"source", source->id},
                              {"definition", definition},       {"creator_state_hex", hex(*creatorState)},
                              {"now_ms", now->second},          {"csv", csv},
                              {"labels", labels}};
        const json plan = takeFfi(veilvest_plan_create(request.dump().c_str()));
        if (!ffiOk(plan)) return publicError(ffiError(plan));
        LogosMap result = publicOk();
        result["batch"] = plan["batch"];
        result["escrow"] = plan["escrow"];
        result["schedules"] = plan["schedules"];
        return sendPlan(plan, *d, result);
    });
}

LogosMap VeilvestModuleImpl::claim(const std::string& beneficiary_name, const std::string& schedule_id,
                                   const json& amount, const std::string& to_name, bool open_holding) {
    return guarded([&]() -> LogosMap {
        std::lock_guard send(m_sendMutex);
        DryRunOnce once{*m_session};
        std::string amountText;
        if (amount.is_number_unsigned() || (amount.is_number_integer() && amount.get<int64_t>() >= 0)) {
            amountText = std::to_string(amount.get<uint64_t>());
        } else if (amount.is_string()) {
            amountText = amount.get<std::string>().empty() ? std::string("all") : amount.get<std::string>();
        } else if (amount.is_null()) {
            amountText = "all";
        } else {
            return publicError("invalid_request");
        }
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto beneficiary = resolve(beneficiary_name);
        if (!beneficiary) return publicError("unknown_account");
        const auto to = to_name.empty() ? beneficiary : resolve(to_name);
        if (!to) return publicError("unknown_account");
        const auto now = clock(error);
        if (!now) return publicError(error);
        const auto state = m_session->publicActorState(schedule_id, d->vesting, error);
        if (!state) return publicError(error);
        if (state->empty()) return publicError("schedule_not_found");
        const std::string stateHex = hex(*state);

        json request = {{"vesting", d->vesting},     {"token", d->token},         {"beneficiary", beneficiary->id},
                        {"schedule", schedule_id},   {"schedule_state_hex", stateHex},
                        {"amount", amountText},
                        {"as_of_ms", now->second},   {"to", to->id},              {"to_private", !to->isPublic},
                        {"open_holding", open_holding}};
        if (open_holding) {
            // The token's definition, from the escrow holding the schedule is paid from.
            const json decoded = takeFfi(veilvest_decode_schedule(stateHex.c_str(), now->second));
            if (!ffiOk(decoded)) return publicError(ffiError(decoded));
            const json& schedule = decoded["schedule"];
            const json ids = takeFfi(veilvest_schedule_ids(d->vesting.c_str(),
                                                           schedule.value("creator", "").c_str(),
                                                           schedule.value("batch", uint64_t(0)), 0));
            if (!ffiOk(ids)) return publicError(ffiError(ids));
            const auto definition = definitionOf(ids.value("escrow", ""), *d, error);
            if (!definition) return publicError(error);
            request["definition"] = *definition;
        }
        const json plan = takeFfi(veilvest_plan_claim(request.dump().c_str()));
        if (!ffiOk(plan)) return publicError(ffiError(plan));
        LogosMap result = publicOk();
        result["amount"] = plan["amount"];
        if (to->isPublic) return sendPlan(plan, *d, result);
        result["oneTimeAddress"] = plan["one_time_address"];
        return sendPlan(plan, *d, result, plan.value("fee_payer", beneficiary->id));
    });
}

LogosMap VeilvestModuleImpl::cancel(const std::string& authority_name, const std::string& schedule_id,
                                    int64_t until_ms) {
    return guarded([&]() -> LogosMap {
        std::lock_guard send(m_sendMutex);
        DryRunOnce once{*m_session};
        if (until_ms < 0) return publicError("invalid_request");
        std::string error;
        const Deployment* d = deployment(error);
        if (d == nullptr) return publicError(error);
        const auto authority = resolve(authority_name);
        if (!authority) return publicError("unknown_account");
        const auto now = clock(error);
        if (!now) return publicError(error);
        const auto state = m_session->publicActorState(schedule_id, d->vesting, error);
        if (!state) return publicError(error);
        if (state->empty()) return publicError("schedule_not_found");
        const uint64_t until = until_ms == 0 ? now->second + kDefaultCancelDelayMs : static_cast<uint64_t>(until_ms);
        const json request = {{"vesting", d->vesting},   {"token", d->token},
                              {"authority", authority->id}, {"schedule", schedule_id},
                              {"schedule_state_hex", hex(*state)}, {"until_ms", until}};
        const json plan = takeFfi(veilvest_plan_cancel(request.dump().c_str()));
        if (!ffiOk(plan)) return publicError(ffiError(plan));
        LogosMap result = publicOk();
        result["until"] = until;
        result["staysVested"] = plan["stays_vested"];
        result["refund"] = plan["refund"];
        return sendPlan(plan, *d, result);
    });
}
