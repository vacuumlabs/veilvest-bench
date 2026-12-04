// deployment.json and the two program binaries beside it.

#include "deployment.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include <logos_test.h>

namespace fs = std::filesystem;
using veilvest::Deployment;
using veilvest::loadDeployment;

namespace {

const std::string VESTING_IMAGE = "5b6fe9a58ddccd314cd4a3b9eae0c05e198c01a18a0d33b248d79b762dc9d467";
const std::string TOKEN_IMAGE = "07721ff76286becec8a53c3c34436ffdf662c48859b4d3aad032a5b543a022e0";

// A deployment directory with fake binaries whose "image id" is their content.
fs::path writeDeployment(const std::string& vestingBin, const std::string& tokenBin) {
    const fs::path dir = fs::temp_directory_path() / ("veilvest-test-" + std::to_string(std::rand()));
    fs::create_directories(dir);
    std::ofstream(dir / "deployment.json") << R"({
      "sequencer": "https://testnet.lez.logos.co/",
      "zone": "52a0e23142834d7fd34215a14622015982d3c0b2e5c0252a74addf9bb6671bcb",
      "source": "9df9f37719d14cf2d1e4dbd1df3a4d400b74e235",
      "token": "5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe",
      "token_image_id": ")" + TOKEN_IMAGE + R"(", "token_bin": "token.bin",
      "vesting": "21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe",
      "vesting_image_id": ")" + VESTING_IMAGE + R"(", "vesting_bin": "vesting.bin"
    })";
    std::ofstream(dir / "vesting.bin", std::ios::binary) << vestingBin;
    std::ofstream(dir / "token.bin", std::ios::binary) << tokenBin;
    return dir;
}

std::string contentAsImageId(const std::vector<uint8_t>& elf) {
    return std::string(elf.begin(), elf.end());
}

}  // namespace

LOGOS_TEST(config_loads_ids) {
    const fs::path dir = writeDeployment(VESTING_IMAGE, TOKEN_IMAGE);
    std::string error;
    const auto deployment = loadDeployment((dir / "deployment.json").string(), contentAsImageId, error);
    LOGOS_ASSERT_EQ(error, std::string());
    LOGOS_ASSERT_TRUE(deployment.has_value());
    LOGOS_ASSERT_EQ(deployment->vesting, std::string("21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe"));
    LOGOS_ASSERT_EQ(deployment->token, std::string("5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe"));
    LOGOS_ASSERT_EQ(deployment->vestingImageId, VESTING_IMAGE);
    LOGOS_ASSERT_EQ(deployment->tokenImageId, TOKEN_IMAGE);
    LOGOS_ASSERT_EQ(deployment->sequencer, std::string("https://testnet.lez.logos.co/"));
    LOGOS_ASSERT_EQ(deployment->source, std::string("9df9f37719d14cf2d1e4dbd1df3a4d400b74e235"));
    LOGOS_ASSERT_EQ(deployment->vestingElf.size(), VESTING_IMAGE.size());
    fs::remove_all(dir);
}

LOGOS_TEST(config_rejects_image_mismatch) {
    const fs::path dir = writeDeployment(VESTING_IMAGE, std::string(64, '0'));
    std::string error;
    const auto deployment = loadDeployment((dir / "deployment.json").string(), contentAsImageId, error);
    LOGOS_ASSERT_FALSE(deployment.has_value());
    LOGOS_ASSERT_EQ(error, std::string("config_mismatch"));
    fs::remove_all(dir);
}

LOGOS_TEST(config_missing_file) {
    std::string error;
    const auto deployment = loadDeployment("/nonexistent/deployment.json", contentAsImageId, error);
    LOGOS_ASSERT_FALSE(deployment.has_value());
    LOGOS_ASSERT_EQ(error, std::string("config_missing"));
}

LOGOS_TEST(config_missing_binary) {
    const fs::path dir = writeDeployment(VESTING_IMAGE, TOKEN_IMAGE);
    fs::remove(dir / "token.bin");
    std::string error;
    LOGOS_ASSERT_FALSE(loadDeployment((dir / "deployment.json").string(), contentAsImageId, error).has_value());
    LOGOS_ASSERT_EQ(error, std::string("config_missing"));
    fs::remove_all(dir);
}
