#include "rpc.h"

#include <vector>

#include <nlohmann/json.hpp>

namespace veilvest {

namespace {

std::optional<std::vector<uint8_t>> base64Decode(const std::string& text) {
    static const std::string alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::vector<uint8_t> out;
    uint32_t buffer = 0;
    int bits = 0;
    for (char c : text) {
        if (c == '=') break;
        const auto value = alphabet.find(c);
        if (value == std::string::npos) return std::nullopt;
        buffer = (buffer << 6) | static_cast<uint32_t>(value);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8_t>((buffer >> bits) & 0xff));
        }
    }
    return out;
}

std::string number(const nlohmann::json& object, const char* key) {
    const auto it = object.find(key);
    if (it == object.end() || !it->is_number_unsigned()) return {};
    return std::to_string(it->get<uint64_t>());
}

}  // namespace

std::optional<Receipt> parseReceipt(const std::string& body, std::string& error) {
    error.clear();
    const nlohmann::json document = nlohmann::json::parse(body, nullptr, false);
    if (!document.is_object() || !document.contains("result")) {
        error = "rpc_error";
        return std::nullopt;
    }
    const nlohmann::json& result = document["result"];
    if (result.is_null()) {
        error = "not_found";
        return std::nullopt;
    }
    if (!result.is_object() || !result.contains("success") || !result["success"].is_boolean() ||
        !result.contains("fee") || !result["fee"].is_object()) {
        error = "rpc_error";
        return std::nullopt;
    }
    const nlohmann::json& fee = result["fee"];
    Receipt receipt;
    receipt.success = result["success"].get<bool>();
    receipt.gasExec = number(fee, "gas_exec");
    receipt.gasStor = number(fee, "gas_stor");
    receipt.feeBase = number(fee, "fee_base");
    receipt.refund = number(fee, "refund");
    if (receipt.feeBase.empty()) {
        error = "rpc_error";
        return std::nullopt;
    }
    return receipt;
}

std::optional<uint64_t> parseBlockTimestamp(const std::string& body, std::string& error) {
    error.clear();
    const nlohmann::json document = nlohmann::json::parse(body, nullptr, false);
    if (!document.is_object() || !document.contains("result")) {
        error = "rpc_error";
        return std::nullopt;
    }
    if (document["result"].is_null()) {
        error = "not_found";
        return std::nullopt;
    }
    if (!document["result"].is_string()) {
        error = "rpc_error";
        return std::nullopt;
    }
    const auto bytes = base64Decode(document["result"].get<std::string>());
    if (!bytes || bytes->size() < 80) {
        error = "rpc_error";
        return std::nullopt;
    }
    uint64_t timestamp = 0;
    for (int i = 7; i >= 0; --i) timestamp = (timestamp << 8) | (*bytes)[72 + i];
    return timestamp;
}

std::optional<uint64_t> parseTransactionBlock(const std::string& body, std::string& error) {
    error.clear();
    const nlohmann::json document = nlohmann::json::parse(body, nullptr, false);
    if (!document.is_object() || !document.contains("result")) {
        error = "rpc_error";
        return std::nullopt;
    }
    const nlohmann::json& result = document["result"];
    if (result.is_null()) {
        error = "not_found";
        return std::nullopt;
    }
    if (!result.is_array() || result.size() < 2 || !result[1].is_number_unsigned()) {
        error = "rpc_error";
        return std::nullopt;
    }
    return result[1].get<uint64_t>();
}

}  // namespace veilvest
