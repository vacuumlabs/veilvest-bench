// The module's sends with core_ffi, veilvest_ffi and the JSON-RPC mocked: what reaches core_ffi
// for a planned transaction, and what never does.

#include "veilvest_module_impl.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include <logos_test.h>
#include <nlohmann/json.hpp>

#include "mentions.h"
#include "mock_state.h"

namespace fs = std::filesystem;
using nlohmann::json;

namespace {

const std::string VESTING = "21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe";
const std::string TOKEN = "5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe";
const std::string NATIVE = "11111111111111111111111111111111";
const std::string BOB = "Hq5aRZGNAvaP8ARArLjALcuZinMPFv7BTxT3m1QBYUHz";
const std::string CREATOR = "4GLtzDqoW6JFZwgHzAdjmyZCHFJprhATDuCsjvj3hdKr";
const std::string BOB_PRIVATE = "73wRVpvqzo3UL3UzgbDLMrs9iCA7PwjBnw95HptxyTUQ";
const std::string S1 = "2AZKhnTgENAsSFo8HCeTd9G2Yx6aFmJioUk34BqcdhFF";
const uint64_t NOW = 1796374655933;

// A deployment whose binaries' content is their image id (the mock's veilvest_image_id).
void writeDeployment() {
    const fs::path dir = fs::temp_directory_path() / "veilvest-module-test";
    fs::create_directories(dir);
    std::ofstream(dir / "deployment.json") << R"({
      "sequencer": "https://testnet.lez.logos.co/", "zone": "z", "source": "s",
      "token": ")" + TOKEN + R"(", "token_image_id": "token-image", "token_bin": "token.bin",
      "vesting": ")" + VESTING + R"(", "vesting_image_id": "vesting-image", "vesting_bin": "vesting.bin"
    })";
    std::ofstream(dir / "vesting.bin", std::ios::binary) << "vesting-image";
    std::ofstream(dir / "token.bin", std::ios::binary) << "token-image";
    setenv("VEILVEST_DEPLOYMENT", (dir / "deployment.json").c_str(), 1);
}

// A connected module on a chain at NOW, with every account holding state for every program.
void setUp(VeilvestModuleImpl& module) {
    mock::reset();
    writeDeployment();
    setenv("VEILVEST_INCLUSION_WAIT_SECONDS", "0", 1);  // one receipt check, no waiting
    auto& s = mock::state();
    s.programsWithState = {VESTING, TOKEN, NATIVE};
    s.labels["vv-bob"] = {BOB, true};
    s.labels["vv-creator"] = {CREATOR, true};
    s.ffi["veilvest_clock_ids"] = R"({"status":"ok","account":")" + TOKEN + R"(","program":")" + NATIVE + R"("})";
    s.ffi["veilvest_decode_clock"] = R"({"status":"ok","block_id":4388,"timestamp":)" + std::to_string(NOW) + "}";
    s.rpc["getTransactionReceipt"] =
        R"({"jsonrpc":"2.0","id":1,"result":{"success":true,"fee":{"gas_exec":62896,"gas_stor":725,"fee_base":508968,"tip":0,"refund":125792}}})";
    s.rpc["getTransaction"] = R"({"jsonrpc":"2.0","id":1,"result":["AAQAAAAR",3933]})";
    s.rpc["getBlock"] =
        R"({"jsonrpc":"2.0","id":1,"result":"wg4AAAAAAAAotFXfmirMB0Kq8rFaFA8vAGh99a1XPhcNkhZ2bQUsm+bylpsziFlxUndqxciJoKki/1oVbZtk+4oHktI91Q9DcU3kPaIBAAA="})";
    LOGOS_ASSERT_EQ(module.connect("pw")["error"].get<std::string>(), std::string());
}

std::string mention(const std::string& kind, const std::string& id, const std::string& program, bool authorizes,
                    const std::string& extra = "") {
    return R"({"kind":")" + kind + R"(","account_id":")" + id + R"(","program":")" + program +
           R"(","authorizes":)" + (authorizes ? "true" : "false") + extra + "}";
}

// What veilvest_plan_claim answers for a public claim of 10000 from S1 to vv-bob.
std::string publicClaimPlan() {
    return R"({"status":"ok","error":"","amount":"10000","root":0,"message_hex":"0102","mentions":[)" +
           mention("public", BOB, VESTING, true) + "," + mention("public_no_sign", S1, VESTING, false) + "," +
           mention("public_pda", CREATOR, TOKEN, false,
                   R"(,"pda_authority":")" + VESTING + R"(","pda_seed_hex":")" + std::string(64, '0') + R"(")") +
           "," + mention("public_no_sign", BOB, TOKEN, false) + "]}";
}

}  // namespace

LOGOS_TEST(create_batch_unknown_label_sends_nothing) {
    VeilvestModuleImpl module;
    setUp(module);
    const auto result = module.createBatch("no-such-label", "vv-creator", "", "vv-bob,1000,linear,0,600000");
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string("unknown_account"));
    LOGOS_ASSERT_TRUE(mock::state().publicSends.empty());
    LOGOS_ASSERT_TRUE(mock::state().ffiRequests["veilvest_plan_create"].empty());
}

LOGOS_TEST(claim_public_calls_public_send_with_plan_mentions) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    const auto result = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());

    const json request = json::parse(mock::state().ffiRequests["veilvest_plan_claim"].at(0));
    LOGOS_ASSERT_EQ(request["beneficiary"].get<std::string>(), BOB);
    LOGOS_ASSERT_EQ(request["to"].get<std::string>(), BOB);
    LOGOS_ASSERT_EQ(request["as_of_ms"].get<uint64_t>(), NOW);
    LOGOS_ASSERT_FALSE(request["to_private"].get<bool>());

    LOGOS_ASSERT_EQ(mock::state().publicSends.size(), size_t(1));
    const mock::Sent& sent = mock::state().publicSends[0];
    LOGOS_ASSERT_EQ(sent.mentions.size(), size_t(4));
    LOGOS_ASSERT_EQ(sent.mentions[0].identity.kind, FfiAccountIdentityKind_Public);
    LOGOS_ASSERT_TRUE(sent.mentions[0].authorizes);
    LOGOS_ASSERT_EQ(sent.mentions[1].identity.kind, FfiAccountIdentityKind_PublicNoSign);
    LOGOS_ASSERT_EQ(sent.mentions[2].identity.kind, FfiAccountIdentityKind_PublicPda);
    LOGOS_ASSERT_EQ(sent.mentions[3].identity.kind, FfiAccountIdentityKind_PublicNoSign);
    LOGOS_ASSERT_TRUE(sent.payerNull);
    LOGOS_ASSERT_TRUE(sent.message == (std::vector<uint8_t>{0x01, 0x02}));
    LOGOS_ASSERT_TRUE(mock::state().privateSends.empty());

    LOGOS_ASSERT_EQ(result["transactionId"].get<std::string>(), mock::state().txHash);
    LOGOS_ASSERT_EQ(result["amount"].get<std::string>(), std::string("10000"));
    LOGOS_ASSERT_TRUE(result["receipt"]["success"].get<bool>());
    LOGOS_ASSERT_EQ(result["receipt"]["feeBase"].get<std::string>(), std::string("508968"));
    LOGOS_ASSERT_EQ(result["receipt"]["block"].get<uint64_t>(), uint64_t(3933));
    LOGOS_ASSERT_EQ(result["receipt"]["blockTime"].get<uint64_t>(), uint64_t(1796334701937));
}

LOGOS_TEST(cancel_default_until_is_ten_minutes_after_chain_time) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_cancel"] =
        R"({"status":"ok","error":"","stays_vested":"600000","refund":"0","root":0,"message_hex":"03","mentions":[)" +
        mention("public", CREATOR, VESTING, true) + "]}";
    const auto result = module.cancel("vv-creator", S1, 0);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());
    const json request = json::parse(mock::state().ffiRequests["veilvest_plan_cancel"].at(0));
    LOGOS_ASSERT_EQ(request["until_ms"].get<uint64_t>(), NOW + 600000);
    LOGOS_ASSERT_EQ(request["authority"].get<std::string>(), CREATOR);
    LOGOS_ASSERT_EQ(result["staysVested"].get<std::string>(), std::string("600000"));
    LOGOS_ASSERT_EQ(mock::state().publicSends.size(), size_t(1));
}

LOGOS_TEST(send_failure_maps_error) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    mock::state().sendResult = FfiOperationError_NetworkError;
    const auto result = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_EQ(result["status"].get<std::string>(), std::string("error"));
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string("send_failed"));
    LOGOS_ASSERT_FALSE(result.contains("receipt"));
    LOGOS_ASSERT_EQ(mock::state().polls, 0);
    LOGOS_ASSERT_TRUE(mock::state().rpcMethods.empty());
}

LOGOS_TEST(claim_amount_as_number_string_or_all) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    module.claim("vv-bob", S1, json(10000), "", false);
    module.claim("vv-bob", S1, json("all"), "", false);
    LOGOS_ASSERT_EQ(module.claim("vv-bob", S1, json(-5), "", false)["error"].get<std::string>(),
                    std::string("invalid_request"));
    const auto& requests = mock::state().ffiRequests["veilvest_plan_claim"];
    LOGOS_ASSERT_EQ(requests.size(), size_t(2));
    LOGOS_ASSERT_EQ(json::parse(requests[0])["amount"].get<std::string>(), std::string("10000"));
    LOGOS_ASSERT_EQ(json::parse(requests[1])["amount"].get<std::string>(), std::string("all"));
}

LOGOS_TEST(planning_refusal_sends_nothing) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = R"({"status":"error","error":"exceeds_claimable"})";
    const auto result = module.claim("vv-bob", S1, "99999999", "", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string("exceeds_claimable"));
    LOGOS_ASSERT_TRUE(mock::state().publicSends.empty());
}

LOGOS_TEST(dry_run_reports_without_waiting_and_applies_once) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    module.dryRun(true);
    const auto result = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());
    LOGOS_ASSERT_TRUE(result["dryRun"].get<bool>());
    LOGOS_ASSERT_EQ(result["cycles"].get<uint64_t>(), uint64_t(123));
    LOGOS_ASSERT_EQ(result["feeAtHead"].get<std::string>(), std::string("7"));
    LOGOS_ASSERT_EQ(mock::state().polls, 0);
    LOGOS_ASSERT_FALSE(mock::state().dryRun);  // reset after the send

    const auto real = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_FALSE(real["dryRun"].get<bool>());
    LOGOS_ASSERT_EQ(mock::state().polls, 1);
}

LOGOS_TEST(not_included_returns_the_transaction_id_and_what_was_sent) {
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    mock::state().included = false;
    mock::state().rpc["getTransactionReceipt"] = R"({"jsonrpc":"2.0","id":1,"result":null})";
    const auto result = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string("not_included"));
    LOGOS_ASSERT_EQ(result["transactionId"].get<std::string>(), mock::state().txHash);
    LOGOS_ASSERT_EQ(result["amount"].get<std::string>(), std::string("10000"));
}

LOGOS_TEST(a_receipt_after_the_wallet_stops_polling_counts_as_included) {
    // The wallet polls for 48 s with its default config; testnet blocks can take minutes.
    VeilvestModuleImpl module;
    setUp(module);
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    mock::state().included = false;
    const auto result = module.claim("vv-bob", S1, "10000", "", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());
    LOGOS_ASSERT_EQ(mock::state().polls, 1);
    LOGOS_ASSERT_TRUE(result["receipt"]["success"].get<bool>());
    LOGOS_ASSERT_EQ(result["receipt"]["block"].get<uint64_t>(), uint64_t(3933));
}

LOGOS_TEST(create_batch_csv_labels_name_public_accounts_only) {
    // A private account as beneficiary would publish its id.
    VeilvestModuleImpl module;
    setUp(module);
    auto& s = mock::state();
    s.accounts = {{BOB, true}, {CREATOR, true}, {BOB_PRIVATE, false}};
    s.labels["vv-bob-private"] = {BOB_PRIVATE, false};
    s.ffi["veilvest_plan_create"] = R"({"status":"error","error":"unknown_beneficiary"})";
    module.createBatch("vv-creator", "vv-creator", BOB, "vv-bob-private,1000,linear:0:600000,true,false");
    const json request = json::parse(s.ffiRequests["veilvest_plan_create"].at(0));
    LOGOS_ASSERT_EQ(request["labels"]["vv-bob"].get<std::string>(), BOB);
    LOGOS_ASSERT_FALSE(request["labels"].contains("vv-bob-private"));
    LOGOS_ASSERT_TRUE(s.publicSends.empty());
}

// ---------------------------------------------------------------------------------------------
// Private claim
// ---------------------------------------------------------------------------------------------

namespace {

const std::string ONE_TIME = "9Mzs6vmxohrL4w7fogj18pnaymQWrnRY7Wuj5aaEPeGN";

// What veilvest_plan_claim answers for a claim of 10000 to a one-time address of vv-bob-private.
std::string privateClaimPlan() {
    return R"({"status":"ok","error":"","amount":"10000","root":0,"message_hex":"0405","one_time_address":")" +
           ONE_TIME + R"(","fee_payer":")" + BOB + R"(","mentions":[)" + mention("public", BOB, VESTING, true) + "," +
           mention("public_no_sign", S1, VESTING, false) + "," + mention("public", BOB, NATIVE, false) + "," +
           mention("private_owned", BOB_PRIVATE, TOKEN, false, R"(,"openings_hex":[")" + std::string(64, 'b') + R"("])") +
           "]}";
}

void setUpPrivate(VeilvestModuleImpl& module) {
    setUp(module);
    mock::state().labels["vv-bob-private"] = {BOB_PRIVATE, false};
    mock::state().ffi["veilvest_plan_claim"] = privateClaimPlan();
}

}  // namespace

LOGOS_TEST(claim_private_sets_and_resets_fee_payer) {
    VeilvestModuleImpl module;
    setUpPrivate(module);
    const auto result = module.claim("vv-bob", S1, json(10000), "vv-bob-private", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());
    const auto& fees = mock::state().feeCalls;
    LOGOS_ASSERT_EQ(fees.size(), size_t(2));
    LOGOS_ASSERT_FALSE(fees[0].isNull);
    LOGOS_ASSERT_TRUE(fees[0].hasPayer);
    LOGOS_ASSERT_TRUE(fees[0].payerIsPublic);
    LOGOS_ASSERT_EQ(veilvest::bytes32ToBase58(fees[0].payer), BOB);
    LOGOS_ASSERT_TRUE(fees[1].isNull);
    LOGOS_ASSERT_TRUE(mock::state().publicSends.empty());
    LOGOS_ASSERT_EQ(mock::state().privateSends.size(), size_t(1));
    LOGOS_ASSERT_EQ(mock::state().privateSends[0].openings[3].size(), size_t(1));
    LOGOS_ASSERT_EQ(result["oneTimeAddress"].get<std::string>(), ONE_TIME);
    const json request = json::parse(mock::state().ffiRequests["veilvest_plan_claim"].at(0));
    LOGOS_ASSERT_TRUE(request["to_private"].get<bool>());
    LOGOS_ASSERT_EQ(request["to"].get<std::string>(), BOB_PRIVATE);

    // A failed send resets the fee payer too.
    mock::state().feeCalls.clear();
    mock::state().sendResult = FfiOperationError_NetworkError;
    LOGOS_ASSERT_EQ(module.claim("vv-bob", S1, json(10000), "vv-bob-private", false)["error"].get<std::string>(),
                    std::string("send_failed"));
    LOGOS_ASSERT_EQ(mock::state().feeCalls.size(), size_t(2));
    LOGOS_ASSERT_TRUE(mock::state().feeCalls[1].isNull);
}

LOGOS_TEST(claim_private_catalog_has_both_programs_disclosed) {
    VeilvestModuleImpl module;
    setUpPrivate(module);
    module.claim("vv-bob", S1, json(10000), "vv-bob-private", false);
    LOGOS_ASSERT_EQ(mock::state().privateSends.size(), size_t(1));
    const mock::Sent& sent = mock::state().privateSends[0];
    LOGOS_ASSERT_EQ(sent.catalogAccounts.size(), size_t(2));
    LOGOS_ASSERT_EQ(veilvest::bytes32ToBase58(sent.catalogAccounts[0]), VESTING);
    LOGOS_ASSERT_EQ(veilvest::bytes32ToBase58(sent.catalogAccounts[1]), TOKEN);
    LOGOS_ASSERT_EQ(sent.catalogKinds[0], FfiProgramKind_ProgramDisclosed);
    LOGOS_ASSERT_EQ(sent.catalogKinds[1], FfiProgramKind_ProgramDisclosed);
}

LOGOS_TEST(claim_private_syncs_and_saves_after_success) {
    VeilvestModuleImpl module;
    setUpPrivate(module);
    const auto result = module.claim("vv-bob", S1, json(10000), "vv-bob-private", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string());
    const std::vector<std::string> expected = {"set_fee", "send_private", "reset_fee", "sync", "save"};
    LOGOS_ASSERT_TRUE(mock::state().callOrder == expected);
    LOGOS_ASSERT_EQ(mock::state().polls, 1);
    LOGOS_ASSERT_TRUE(result["receipt"]["success"].get<bool>());

    // Not included: no sync.
    mock::state().callOrder.clear();
    mock::state().included = false;
    mock::state().rpc["getTransactionReceipt"] = R"({"jsonrpc":"2.0","id":1,"result":null})";
    module.claim("vv-bob", S1, json(10000), "vv-bob-private", false);
    LOGOS_ASSERT_EQ(mock::state().syncs, 1);
}

LOGOS_TEST(claim_private_refused_on_config_mismatch) {
    VeilvestModuleImpl module;
    setUpPrivate(module);
    // A token binary that no longer matches deployment.json's image id.
    const fs::path dir = fs::temp_directory_path() / "veilvest-module-test";
    std::ofstream(dir / "token.bin", std::ios::binary) << "tampered";
    VeilvestModuleImpl fresh;
    fresh.connect("pw");
    const auto result = fresh.claim("vv-bob", S1, json(10000), "vv-bob-private", false);
    LOGOS_ASSERT_EQ(result["error"].get<std::string>(), std::string("config_mismatch"));
    LOGOS_ASSERT_TRUE(mock::state().privateSends.empty());
    LOGOS_ASSERT_TRUE(mock::state().feeCalls.empty());
}

LOGOS_TEST(dry_run_flag_does_not_outlive_a_refused_plan) {
    VeilvestModuleImpl module;
    setUp(module);
    module.dryRun(true);
    mock::state().ffi["veilvest_plan_claim"] = R"({"status":"error","error":"exceeds_claimable"})";
    module.claim("vv-bob", S1, json("99999999"), "", false);
    // The next send is real.
    mock::state().ffi["veilvest_plan_claim"] = publicClaimPlan();
    const auto result = module.claim("vv-bob", S1, json(10000), "", false);
    LOGOS_ASSERT_FALSE(result["dryRun"].get<bool>());
    LOGOS_ASSERT_EQ(mock::state().polls, 1);
}
