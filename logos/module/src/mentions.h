#pragma once

// veilvest_ffi's account descriptions (JSON) as core_ffi FfiAccountMention structs.

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

extern "C" {
#include "core_ffi.h"
}

namespace veilvest {

/// Mentions for one send. Owns every buffer the mentions point into (the address openings), so it
/// must outlive the core_ffi call it is passed to. Move-only.
class MentionSet {
public:
    /// Builds the set from veilvest_ffi's `mentions` array. On a malformed entry the set is empty
    /// and `error` is `invalid_request`.
    static MentionSet fromJson(const nlohmann::json& mentions, std::string& error);

    MentionSet() = default;
    MentionSet(MentionSet&&) noexcept = default;
    MentionSet& operator=(MentionSet&&) noexcept = default;
    MentionSet(const MentionSet&) = delete;
    MentionSet& operator=(const MentionSet&) = delete;

    const FfiAccountMention* data() const { return m_mentions.data(); }
    std::size_t size() const { return m_mentions.size(); }

private:
    std::vector<FfiAccountMention> m_mentions;
    // One heap block per mention with openings, so moving the set never moves them.
    std::vector<std::unique_ptr<std::vector<FfiBytes32>>> m_openings;
};

/// Decodes a base58 account id into 32 bytes; false if it is not one.
bool base58ToBytes32(const std::string& text, FfiBytes32& out);

/// Encodes 32 bytes as a base58 account id.
std::string bytes32ToBase58(const FfiBytes32& bytes);

/// Lowercase hex of `length` bytes.
std::string bytesToHex(const uint8_t* bytes, std::size_t length);

/// Decodes 64 hex digits into 32 bytes; false otherwise.
bool hexToBytes32(const std::string& text, FfiBytes32& out);

}  // namespace veilvest
