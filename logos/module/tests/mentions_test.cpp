// veilvest_ffi's account descriptions, turned into core_ffi's FfiAccountMention structs.

#include "mentions.h"

#include <string>

#include <logos_test.h>
#include <nlohmann/json.hpp>

using nlohmann::json;
using veilvest::MentionSet;

namespace {

const std::string VESTING = "21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe";
const std::string VESTING_HEX = "0ef45e8fb89692aa201ef7d71e8c80bb9d3cb5c3f5b323d37e9727b25b01f1b9";
const std::string TOKEN = "5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe";
const std::string TOKEN_HEX = "4829f89a08005303d5b10ef862166506980046f08bdf5f85c12adc91f14a3679";
const std::string ESCROW = "E7wv4bt7PjruDLd7suL6nrxLrh4zsbUv1fXWec5X4Gg6";
const std::string ESCROW_HEX = "c2ef81e077801a33104ccf4815f548c6b110c32c40afa0f32500367fa70e4b0f";
const std::string PRIVATE = "73wRVpvqzo3UL3UzgbDLMrs9iCA7PwjBnw95HptxyTUQ";
const std::string PRIVATE_HEX = "59e6d198c568078015c52690a6ab6c60b578b03b2f7ef94a3cfd54bc6a60f3ad";
const std::string NATIVE = "11111111111111111111111111111111";

std::string hex(const FfiBytes32& bytes) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    for (uint8_t b : bytes.data) {
        out.push_back(digits[b >> 4]);
        out.push_back(digits[b & 0x0f]);
    }
    return out;
}

MentionSet one(const json& mention) {
    std::string error;
    MentionSet set = MentionSet::fromJson(json::array({mention}), error);
    LOGOS_ASSERT_EQ(error, std::string());
    LOGOS_ASSERT_EQ(set.size(), size_t(1));
    return set;
}

}  // namespace

LOGOS_TEST(public_signer) {
    MentionSet set = one({{"kind", "public"}, {"account_id", TOKEN}, {"program", VESTING}, {"authorizes", true}});
    const FfiAccountMention& m = set.data()[0];
    LOGOS_ASSERT_EQ(int(m.identity.kind), int(FfiAccountIdentityKind_Public));
    LOGOS_ASSERT_EQ(hex(m.identity.account_id), TOKEN_HEX);
    LOGOS_ASSERT_EQ(hex(m.program_account_id), VESTING_HEX);
    LOGOS_ASSERT_TRUE(m.authorizes);
    LOGOS_ASSERT_EQ(m.address_openings_size, uintptr_t(0));
}

LOGOS_TEST(public_no_sign) {
    MentionSet set = one({{"kind", "public_no_sign"}, {"account_id", TOKEN}, {"program", VESTING}, {"authorizes", false}});
    LOGOS_ASSERT_EQ(int(set.data()[0].identity.kind), int(FfiAccountIdentityKind_PublicNoSign));
    LOGOS_ASSERT_FALSE(set.data()[0].authorizes);
}

LOGOS_TEST(public_pda) {
    const std::string seed(64, 'a');
    MentionSet set = one({{"kind", "public_pda"}, {"account_id", ESCROW}, {"program", TOKEN}, {"authorizes", false},
                          {"pda_authority", VESTING}, {"pda_seed_hex", seed}});
    const FfiAccountMention& m = set.data()[0];
    LOGOS_ASSERT_EQ(int(m.identity.kind), int(FfiAccountIdentityKind_PublicPda));
    LOGOS_ASSERT_EQ(hex(m.identity.account_id), ESCROW_HEX);
    LOGOS_ASSERT_EQ(hex(m.identity.authority), VESTING_HEX);
    LOGOS_ASSERT_EQ(hex(m.identity.seed), seed);
    LOGOS_ASSERT_EQ(hex(m.program_account_id), TOKEN_HEX);
}

LOGOS_TEST(native_program) {
    MentionSet set = one({{"kind", "public"}, {"account_id", TOKEN}, {"program", NATIVE}, {"authorizes", false}});
    LOGOS_ASSERT_EQ(hex(set.data()[0].program_account_id), std::string(64, '0'));
}

LOGOS_TEST(private_owned_with_opening) {
    const std::string opening(64, 'b');
    MentionSet set = one({{"kind", "private_owned"}, {"account_id", PRIVATE}, {"program", TOKEN}, {"authorizes", true},
                          {"openings_hex", json::array({opening})}});
    const FfiAccountMention& m = set.data()[0];
    LOGOS_ASSERT_EQ(int(m.identity.kind), int(FfiAccountIdentityKind_PrivateOwned));
    LOGOS_ASSERT_EQ(hex(m.identity.account_id), PRIVATE_HEX);
    LOGOS_ASSERT_TRUE(m.authorizes);
    LOGOS_ASSERT_EQ(m.address_openings_size, uintptr_t(1));
    LOGOS_ASSERT_EQ(hex(m.address_openings[0]), opening);
}

LOGOS_TEST(rejects_unknown_kind) {
    std::string error;
    MentionSet set = MentionSet::fromJson(
        json::array({{{"kind", "public_keycard"}, {"account_id", TOKEN}, {"program", VESTING}, {"authorizes", true}}}),
        error);
    LOGOS_ASSERT_EQ(error, std::string("invalid_request"));
    LOGOS_ASSERT_EQ(set.size(), size_t(0));
}

LOGOS_TEST(rejects_bad_base58) {
    std::string error;
    MentionSet::fromJson(json::array({{{"kind", "public"}, {"account_id", "0OIl"}, {"program", VESTING}, {"authorizes", true}}}),
                         error);
    LOGOS_ASSERT_EQ(error, std::string("invalid_request"));
}

LOGOS_TEST(pointers_survive_move) {
    const std::string opening(64, 'c');
    MentionSet first = one({{"kind", "private_owned"}, {"account_id", PRIVATE}, {"program", TOKEN}, {"authorizes", false},
                            {"openings_hex", json::array({opening})}});
    MentionSet moved = std::move(first);
    LOGOS_ASSERT_EQ(hex(moved.data()[0].address_openings[0]), opening);
}

LOGOS_TEST(base58_encodes_account_ids) {
    FfiBytes32 bytes{};
    LOGOS_ASSERT_TRUE(veilvest::base58ToBytes32(VESTING, bytes));
    LOGOS_ASSERT_EQ(veilvest::bytes32ToBase58(bytes), VESTING);
    LOGOS_ASSERT_TRUE(veilvest::base58ToBytes32(NATIVE, bytes));
    LOGOS_ASSERT_EQ(veilvest::bytes32ToBase58(bytes), NATIVE);
}

LOGOS_TEST(hex_encodes_bytes) {
    FfiBytes32 bytes{};
    LOGOS_ASSERT_TRUE(veilvest::base58ToBytes32(TOKEN, bytes));
    LOGOS_ASSERT_EQ(veilvest::bytesToHex(bytes.data, 32), TOKEN_HEX);
}
