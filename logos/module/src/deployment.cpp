#include "deployment.h"

#include <filesystem>
#include <fstream>
#include <iterator>

#include <nlohmann/json.hpp>

namespace veilvest {

namespace {

bool readFile(const std::filesystem::path& path, std::vector<uint8_t>& out) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !out.empty();
}

bool field(const nlohmann::json& object, const char* key, std::string& out) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_string() || it->get<std::string>().empty()) return false;
    out = it->get<std::string>();
    return true;
}

}  // namespace

std::optional<Deployment> loadDeployment(const std::string& jsonPath, const ImageIdFn& imageId, std::string& error) {
    error.clear();
    const auto missing = [&error]() -> std::optional<Deployment> {
        error = "config_missing";
        return std::nullopt;
    };
    std::ifstream in(jsonPath);
    if (!in) return missing();
    const nlohmann::json document = nlohmann::json::parse(in, nullptr, false);
    if (!document.is_object()) return missing();

    Deployment deployment;
    std::string vestingBin;
    std::string tokenBin;
    if (!field(document, "sequencer", deployment.sequencer) || !field(document, "zone", deployment.zone) ||
        !field(document, "source", deployment.source) || !field(document, "vesting", deployment.vesting) ||
        !field(document, "token", deployment.token) ||
        !field(document, "vesting_image_id", deployment.vestingImageId) ||
        !field(document, "token_image_id", deployment.tokenImageId) ||
        !field(document, "vesting_bin", vestingBin) || !field(document, "token_bin", tokenBin)) {
        return missing();
    }
    const std::filesystem::path dir = std::filesystem::path(jsonPath).parent_path();
    if (!readFile(dir / vestingBin, deployment.vestingElf) || !readFile(dir / tokenBin, deployment.tokenElf)) {
        return missing();
    }
    if (imageId(deployment.vestingElf) != deployment.vestingImageId ||
        imageId(deployment.tokenElf) != deployment.tokenImageId) {
        error = "config_mismatch";
        return std::nullopt;
    }
    return deployment;
}

}  // namespace veilvest
