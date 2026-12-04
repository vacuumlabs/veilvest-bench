#pragma once

// The sequencer's JSON-RPC, for what core_ffi does not return: a transaction's receipt (the fee
// actually charged) and a block's time.

#include <cstdint>
#include <optional>
#include <string>

namespace veilvest {

struct Receipt {
    bool success = false;
    std::string gasExec;
    std::string gasStor;
    std::string feeBase;
    std::string refund;
};

/// A `getTransactionReceipt` answer. Errors: not_found (null result), rpc_error.
std::optional<Receipt> parseReceipt(const std::string& body, std::string& error);

/// A `getBlock` answer's timestamp (Borsh block: id u64 LE at 0, timestamp u64 LE at 72).
/// Errors: not_found, rpc_error.
std::optional<uint64_t> parseBlockTimestamp(const std::string& body, std::string& error);

/// A `getTransaction` answer's block number. Errors: not_found, rpc_error.
std::optional<uint64_t> parseTransactionBlock(const std::string& body, std::string& error);

/// POSTs one JSON-RPC call (30 s timeout) and returns the body; empty on transport failure.
std::string rpcCall(const std::string& url, const std::string& method, const std::string& paramsJson);

}  // namespace veilvest
