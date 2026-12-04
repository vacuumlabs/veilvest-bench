#pragma once

// The deployment the module drives: program ids and image ids from deployment.json, and the two
// deployed binaries beside it (a private send needs the exact ELFs). Each binary's image id must
// match deployment.json.

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace veilvest {

struct Deployment {
    std::string sequencer;
    std::string zone;
    std::string source;
    std::string vesting;
    std::string token;
    std::string vestingImageId;
    std::string tokenImageId;
    std::vector<uint8_t> vestingElf;
    std::vector<uint8_t> tokenElf;
};

/// 64 hex digits for a binary, as LEZ computes a program's image id.
using ImageIdFn = std::function<std::string(const std::vector<uint8_t>&)>;

/// Loads `jsonPath` and the binaries it names (relative to its directory). Errors:
/// config_missing (no file, unreadable, a field or binary missing), config_mismatch (a binary's
/// image id differs from deployment.json).
std::optional<Deployment> loadDeployment(const std::string& jsonPath, const ImageIdFn& imageId, std::string& error);

}  // namespace veilvest
