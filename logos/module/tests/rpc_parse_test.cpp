// The sequencer's JSON-RPC answers the module reads: receipts and block timestamps.

#include "rpc.h"

#include <string>

#include <logos_test.h>

using veilvest::parseBlockTimestamp;
using veilvest::parseReceipt;

LOGOS_TEST(receipt_from_the_testnet_run) {
    // The public claim of 2026-12-03, block 3781.
    std::string error;
    const auto receipt = parseReceipt(
        R"({"jsonrpc":"2.0","id":1,"result":{"success":true,"fee":{"gas_exec":111801,"gas_stor":855,"fee_base":901248,"tip":0,"refund":223608}}})",
        error);
    LOGOS_ASSERT_TRUE(receipt.has_value());
    LOGOS_ASSERT_TRUE(receipt->success);
    LOGOS_ASSERT_EQ(receipt->gasExec, std::string("111801"));
    LOGOS_ASSERT_EQ(receipt->gasStor, std::string("855"));
    LOGOS_ASSERT_EQ(receipt->feeBase, std::string("901248"));
    LOGOS_ASSERT_EQ(receipt->refund, std::string("223608"));
}

LOGOS_TEST(receipt_not_yet_known) {
    std::string error;
    LOGOS_ASSERT_FALSE(parseReceipt(R"({"jsonrpc":"2.0","id":1,"result":null})", error).has_value());
    LOGOS_ASSERT_EQ(error, std::string("not_found"));
}

LOGOS_TEST(receipt_garbage_is_an_error) {
    std::string error;
    LOGOS_ASSERT_FALSE(parseReceipt("<html>", error).has_value());
    LOGOS_ASSERT_EQ(error, std::string("rpc_error"));
}

LOGOS_TEST(block_timestamp_of_block_3778) {
    // getBlock(3778) on the testnet: Borsh, id u64 LE at 0, timestamp u64 LE at 72 (1796334701937).
    // The first 80 bytes of the real getBlock(3778) answer (the rest of the block is not read).
    const std::string body =
        R"({"jsonrpc":"2.0","id":1,"result":"wg4AAAAAAAAotFXfmirMB0Kq8rFaFA8vAGh99a1XPhcNkhZ2bQUsm+bylpsziFlxUndqxciJoKki/1oVbZtk+4oHktI91Q9DcU3kPaIBAAA="})";
    std::string error;
    const auto timestamp = parseBlockTimestamp(body, error);
    LOGOS_ASSERT_EQ(error, std::string());
    LOGOS_ASSERT_TRUE(timestamp.has_value());
    LOGOS_ASSERT_EQ(*timestamp, uint64_t(1796334701937));
}

LOGOS_TEST(block_too_short_is_an_error) {
    std::string error;
    LOGOS_ASSERT_FALSE(parseBlockTimestamp(R"({"jsonrpc":"2.0","id":1,"result":"AAAA"})", error).has_value());
    LOGOS_ASSERT_EQ(error, std::string("rpc_error"));
}

LOGOS_TEST(transaction_block_from_get_transaction) {
    // getTransaction answers [transaction, block]; the spike's public claim was in block 3933.
    std::string error;
    const auto block = veilvest::parseTransactionBlock(R"({"jsonrpc":"2.0","id":1,"result":["AAQAAAAR",3933]})", error);
    LOGOS_ASSERT_TRUE(block.has_value());
    LOGOS_ASSERT_EQ(*block, uint64_t(3933));
}

LOGOS_TEST(transaction_not_yet_known) {
    std::string error;
    LOGOS_ASSERT_FALSE(veilvest::parseTransactionBlock(R"({"jsonrpc":"2.0","id":1,"result":null})", error).has_value());
    LOGOS_ASSERT_EQ(error, std::string("not_found"));
}
