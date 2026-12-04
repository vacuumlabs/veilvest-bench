// core_ffi replaced at link time (mockCLibs): the functions the module calls, backed by mock::State.

#include <cstring>
#include <string>
#include <vector>

#include "mentions.h"
#include "mock_state.h"

using mock::state;

namespace {

char g_handle;
WalletHandle* handle() {
    return reinterpret_cast<WalletHandle*>(&g_handle);
}

std::string idOf(const FfiBytes32& bytes) {
    return veilvest::bytes32ToBase58(bytes);
}

FfiBytes32 bytesOf(const std::string& id) {
    FfiBytes32 out{};
    veilvest::base58ToBytes32(id, out);
    return out;
}

const uint8_t kStateByte = 0x01;
std::vector<FfiActorState> g_actorStates;
std::vector<FfiAccountListEntry> g_entries;

mock::Sent capture(const FfiAccountMention* mentions, uintptr_t size, uintptr_t root, const uint8_t* message,
                   uintptr_t messageSize) {
    mock::Sent sent;
    for (uintptr_t i = 0; i < size; ++i) {
        sent.mentions.push_back(mentions[i]);
        sent.openings.emplace_back(mentions[i].address_openings,
                                   mentions[i].address_openings + mentions[i].address_openings_size);
    }
    sent.root = root;
    sent.message.assign(message, message + messageSize);
    return sent;
}

FfiOperationError answer(FfiTransactionResult* out) {
    *out = FfiTransactionResult{};
    if (state().sendResult != FfiOperationError_Success) return state().sendResult;
    if (state().dryRun) {
        out->is_dry_run = true;
        out->dry_run.cycles = 123;
        out->dry_run.wire_bytes = 456;
        out->dry_run.fee_at_head.data[0] = 7;
    } else {
        out->tx_hash = strdup(state().txHash.c_str());
        out->success = true;
    }
    return FfiOperationError_Success;
}

}  // namespace

extern "C" {

void wallet_ffi_destroy(WalletHandle*) {}

FfiOperationError wallet_ffi_open(const char*, const char*, const SequencerServiceFFI*, const char*,
                                  WalletHandle** out) {
    if (state().openResult != FfiOperationError_Success) return state().openResult;
    *out = handle();
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_list_accounts(WalletHandle*, FfiAccountList* out) {
    g_entries.clear();
    for (const auto& [id, isPublic] : state().accounts) g_entries.push_back({bytesOf(id), isPublic});
    out->entries = g_entries.data();
    out->count = g_entries.size();
    return FfiOperationError_Success;
}

void wallet_ffi_free_account_list(FfiAccountList*) {}

LabelList wallet_ffi_get_all_labels_for_account(WalletHandle*, FfiAccountIdWithPrivacy account) {
    // The labels of state().labels whose id and privacy match; valid until the next call.
    static std::vector<std::string> names;
    static std::vector<const char*> pointers;
    names.clear();
    pointers.clear();
    const std::string id = idOf(account.account_id);
    for (const auto& [label, entry] : state().labels) {
        if (entry.first == id && entry.second == !account.is_private) names.push_back(label);
    }
    for (const std::string& name : names) pointers.push_back(name.c_str());
    return LabelList{pointers.data(), pointers.size(), FfiOperationError_Success};
}

FfiOperationError wallet_ffi_free_label_list(LabelList*) {
    return FfiOperationError_Success;
}

AccountIdResolvedFromLabel wallet_ffi_resolve_label(WalletHandle*, const char* label) {
    AccountIdResolvedFromLabel out{};
    const auto it = state().labels.find(label);
    if (it == state().labels.end()) {
        out.error = FfiOperationError_InvalidAccountId;
        return out;
    }
    out.account_id.account_id = bytesOf(it->second.first);
    out.account_id.is_private = !it->second.second;
    out.error = FfiOperationError_Success;
    return out;
}

static FfiOperationError readAccount(const FfiBytes32* id, FfiAccount* out) {
    *out = FfiAccount{};
    g_actorStates.clear();
    if (state().emptyAccounts.count(idOf(*id)) == 0) {
        for (const std::string& program : state().programsWithState)
            g_actorStates.push_back(FfiActorState{bytesOf(program), &kStateByte, 1});
    }
    out->actor_states = g_actorStates.data();
    out->actor_states_len = g_actorStates.size();
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_get_account_public(WalletHandle*, const FfiBytes32* id, FfiAccount* out) {
    return readAccount(id, out);
}

FfiOperationError wallet_ffi_get_account_private(WalletHandle*, const FfiBytes32* id, FfiAccount* out) {
    return readAccount(id, out);
}

void wallet_ffi_free_account_data(FfiAccount*) {}

FfiOperationError wallet_ffi_set_dry_run(WalletHandle*, bool dryRun) {
    state().dryRun = dryRun;
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_send_generic_public_transaction(WalletHandle*, const FfiAccountMention* mentions,
                                                             uintptr_t size, uintptr_t root, const uint8_t* message,
                                                             uintptr_t messageSize, const FfiBytes32* payer,
                                                             FfiTransactionResult* out) {
    mock::Sent sent = capture(mentions, size, root, message, messageSize);
    sent.payerNull = payer == nullptr;
    state().publicSends.push_back(sent);
    return answer(out);
}

FfiOperationError wallet_ffi_send_generic_private_transaction(WalletHandle*, const FfiAccountMention* mentions,
                                                              uintptr_t size, uintptr_t root, const uint8_t* message,
                                                              uintptr_t messageSize, const FfiProgramCatalog* programs,
                                                              FfiTransactionResult* out) {
    mock::Sent sent = capture(mentions, size, root, message, messageSize);
    if (programs != nullptr) {
        for (uintptr_t i = 0; i < programs->programs_size; ++i) {
            sent.catalogAccounts.push_back(programs->programs[i].account_id);
            sent.catalogKinds.push_back(programs->programs[i].kind);
        }
    }
    state().privateSends.push_back(sent);
    state().callOrder.push_back("send_private");
    return answer(out);
}

void wallet_ffi_free_transaction_result(FfiTransactionResult* result) {
    free(result->tx_hash);
    result->tx_hash = nullptr;
}

FfiOperationError wallet_ffi_set_fee_params(WalletHandle*, const FfiFeeParams* params) {
    mock::FeeCall call;
    call.isNull = params == nullptr;
    if (params != nullptr) {
        call.hasPayer = params->has_payer;
        call.payerIsPublic = params->payer_is_public;
        call.payer = params->payer;
    }
    state().feeCalls.push_back(call);
    state().callOrder.push_back(call.isNull ? "reset_fee" : "set_fee");
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_poll_transaction_status(WalletHandle*, FfiBytes32, bool* included) {
    ++state().polls;
    *included = state().included;
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_get_current_block_height(WalletHandle*, uint64_t* height) {
    *height = 4400;
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_sync_to_block(WalletHandle*, uint64_t) {
    ++state().syncs;
    state().callOrder.push_back("sync");
    return FfiOperationError_Success;
}

FfiOperationError wallet_ffi_save(WalletHandle*) {
    ++state().saves;
    state().callOrder.push_back("save");
    return FfiOperationError_Success;
}

}  // extern "C"
