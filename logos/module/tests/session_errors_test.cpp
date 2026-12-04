// core_ffi's error codes as the module's stable error codes.

#include "wallet_session.h"

#include <string>

#include <logos_test.h>

using veilvest::openErrorCode;
using veilvest::sendErrorCode;

LOGOS_TEST(connect_wrong_password_maps_error) {
    LOGOS_ASSERT_EQ(openErrorCode(FfiOperationError_WrongPassword), std::string("wrong_password"));
    LOGOS_ASSERT_EQ(openErrorCode(FfiOperationError_PasswordRequired), std::string("wrong_password"));
}

LOGOS_TEST(connect_missing_wallet_maps_error) {
    LOGOS_ASSERT_EQ(openErrorCode(FfiOperationError_ConfigError), std::string("wallet_not_found"));
    LOGOS_ASSERT_EQ(openErrorCode(FfiOperationError_StorageError), std::string("wallet_not_found"));
}

LOGOS_TEST(connect_other_errors_are_backend_errors) {
    LOGOS_ASSERT_EQ(openErrorCode(FfiOperationError_NetworkError), std::string("backend_error"));
}

LOGOS_TEST(send_errors_map_to_stable_codes) {
    LOGOS_ASSERT_EQ(sendErrorCode(FfiOperationError_InsufficientFunds), std::string("insufficient_funds"));
    LOGOS_ASSERT_EQ(sendErrorCode(FfiOperationError_PayerCannotFund), std::string("insufficient_funds"));
    LOGOS_ASSERT_EQ(sendErrorCode(FfiOperationError_WouldRevert), std::string("would_revert"));
    LOGOS_ASSERT_EQ(sendErrorCode(FfiOperationError_NetworkError), std::string("send_failed"));
}
