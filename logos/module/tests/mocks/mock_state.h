#pragma once

// What the mocked core_ffi, veilvest_ffi and JSON-RPC return to the module, and what the module
// passed them. Tests set it up with mock::reset() and read it back after the call.

#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

extern "C" {
#include "core_ffi.h"
}

namespace mock {

struct Sent {
    std::vector<FfiAccountMention> mentions;  // copied; address_openings point at freed memory
    std::vector<std::vector<FfiBytes32>> openings;
    uintptr_t root = 0;
    std::vector<uint8_t> message;
    bool payerNull = true;
    std::vector<FfiBytes32> catalogAccounts;   // private sends only
    std::vector<FfiProgramKind> catalogKinds;  // private sends only
};

struct FeeCall {
    bool isNull = true;
    bool hasPayer = false;
    bool payerIsPublic = false;
    FfiBytes32 payer{};
};

struct State {
    // core_ffi
    FfiOperationError openResult = FfiOperationError_Success;
    std::map<std::string, std::pair<std::string, bool>> labels;  // label -> (base58 id, public)
    std::vector<std::pair<std::string, bool>> accounts;          // (base58 id, public)
    std::vector<std::string> programsWithState;                   // base58 program ids
    std::set<std::string> emptyAccounts;                          // base58 ids with no state
    FfiOperationError sendResult = FfiOperationError_Success;
    bool dryRun = false;
    std::string txHash = std::string(64, 'a');
    bool included = true;
    int polls = 0;
    std::vector<Sent> publicSends;
    std::vector<Sent> privateSends;
    std::vector<FeeCall> feeCalls;
    std::vector<std::string> callOrder;  // set_fee_params / send_private / sync / save
    int syncs = 0;
    int saves = 0;

    // veilvest_ffi: function name -> JSON returned; requests seen per function
    std::map<std::string, std::string> ffi;
    std::map<std::string, std::vector<std::string>> ffiRequests;

    // JSON-RPC: method -> body returned; methods called in order
    std::map<std::string, std::string> rpc;
    std::vector<std::string> rpcMethods;
};

State& state();
void reset();

}  // namespace mock
