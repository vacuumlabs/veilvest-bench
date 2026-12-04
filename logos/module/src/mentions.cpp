#include "mentions.h"

#include <array>
#include <cstring>

namespace veilvest {

namespace {

constexpr const char* kBase58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";

int hexDigit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

bool stringField(const nlohmann::json& object, const char* key, std::string& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string()) return false;
    out = it->get<std::string>();
    return true;
}

bool idField(const nlohmann::json& object, const char* key, FfiBytes32& out) {
    std::string text;
    return stringField(object, key, text) && base58ToBytes32(text, out);
}

}  // namespace

bool base58ToBytes32(const std::string& text, FfiBytes32& out) {
    if (text.empty() || text.size() > 44) return false;
    // Big-endian base-256 accumulator, wide enough to detect overflow past 32 bytes.
    std::array<uint8_t, 33> value{};
    for (char c : text) {
        const char* position = std::strchr(kBase58, c);
        if (c == '\0' || position == nullptr) return false;
        unsigned carry = static_cast<unsigned>(position - kBase58);
        for (auto it = value.rbegin(); it != value.rend(); ++it) {
            carry += static_cast<unsigned>(*it) * 58;
            *it = static_cast<uint8_t>(carry & 0xff);
            carry >>= 8;
        }
        if (carry != 0) return false;
    }
    if (value[0] != 0) return false;
    std::memcpy(out.data, value.data() + 1, 32);
    return true;
}

std::string bytes32ToBase58(const FfiBytes32& bytes) {
    std::array<uint8_t, 32> value{};
    std::memcpy(value.data(), bytes.data, 32);
    std::string reversed;
    // Repeated division of the big-endian number by 58.
    while (true) {
        bool zero = true;
        unsigned remainder = 0;
        for (uint8_t& byte : value) {
            const unsigned current = remainder * 256 + byte;
            byte = static_cast<uint8_t>(current / 58);
            remainder = current % 58;
            if (byte != 0) zero = false;
        }
        reversed.push_back(kBase58[remainder]);
        if (zero) break;
    }
    // Each leading zero byte is written as '1'. An all-zero id is only those; the single '1' the
    // loop above wrote for the number zero is not used.
    size_t leadingZeros = 0;
    while (leadingZeros < 32 && bytes.data[leadingZeros] == 0) ++leadingZeros;
    std::string out(leadingZeros, '1');
    if (leadingZeros < 32) out.append(reversed.rbegin(), reversed.rend());
    return out;
}

std::string bytesToHex(const uint8_t* bytes, std::size_t length) {
    static const char* digits = "0123456789abcdef";
    std::string out;
    out.reserve(length * 2);
    for (std::size_t i = 0; i < length; ++i) {
        out.push_back(digits[bytes[i] >> 4]);
        out.push_back(digits[bytes[i] & 0x0f]);
    }
    return out;
}

bool hexToBytes32(const std::string& text, FfiBytes32& out) {
    if (text.size() != 64) return false;
    for (size_t i = 0; i < 32; ++i) {
        const int high = hexDigit(text[2 * i]);
        const int low = hexDigit(text[2 * i + 1]);
        if (high < 0 || low < 0) return false;
        out.data[i] = static_cast<uint8_t>(high << 4 | low);
    }
    return true;
}

MentionSet MentionSet::fromJson(const nlohmann::json& mentions, std::string& error) {
    error.clear();
    MentionSet set;
    const auto fail = [&error]() {
        error = "invalid_request";
        return MentionSet{};
    };
    if (!mentions.is_array()) return fail();

    for (const nlohmann::json& entry : mentions) {
        if (!entry.is_object()) return fail();
        FfiAccountMention mention{};
        std::string kind;
        if (!stringField(entry, "kind", kind)) return fail();
        if (kind == "public") {
            mention.identity.kind = FfiAccountIdentityKind_Public;
        } else if (kind == "public_no_sign") {
            mention.identity.kind = FfiAccountIdentityKind_PublicNoSign;
        } else if (kind == "public_pda") {
            mention.identity.kind = FfiAccountIdentityKind_PublicPda;
            std::string seed;
            if (!idField(entry, "pda_authority", mention.identity.authority)) return fail();
            if (!stringField(entry, "pda_seed_hex", seed) || !hexToBytes32(seed, mention.identity.seed)) return fail();
        } else if (kind == "private_owned") {
            mention.identity.kind = FfiAccountIdentityKind_PrivateOwned;
        } else {
            return fail();
        }
        if (!idField(entry, "account_id", mention.identity.account_id)) return fail();
        if (!idField(entry, "program", mention.program_account_id)) return fail();
        const auto authorizes = entry.find("authorizes");
        if (authorizes == entry.end() || !authorizes->is_boolean()) return fail();
        mention.authorizes = authorizes->get<bool>();

        const auto openings = entry.find("openings_hex");
        if (openings != entry.end()) {
            if (!openings->is_array()) return fail();
            auto block = std::make_unique<std::vector<FfiBytes32>>();
            for (const nlohmann::json& opening : *openings) {
                FfiBytes32 bytes{};
                if (!opening.is_string() || !hexToBytes32(opening.get<std::string>(), bytes)) return fail();
                block->push_back(bytes);
            }
            if (!block->empty()) {
                mention.address_openings = block->data();
                mention.address_openings_size = block->size();
                set.m_openings.push_back(std::move(block));
            }
        }
        set.m_mentions.push_back(mention);
    }
    return set;
}

}  // namespace veilvest
