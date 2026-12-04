// core_ffi error codes as the module's stable codes (kept apart from the session so unit tests need no core_ffi).

#include "wallet_session.h"

namespace veilvest {

std::string openErrorCode(FfiOperationError error) {
    switch (error) {
        case FfiOperationError_WrongPassword:
        case FfiOperationError_PasswordRequired:
            return "wrong_password";
        case FfiOperationError_ConfigError:
        case FfiOperationError_StorageError:
            return "wallet_not_found";
        default:
            return "backend_error";
    }
}

std::string sendErrorCode(FfiOperationError error) {
    switch (error) {
        case FfiOperationError_InsufficientFunds:
        case FfiOperationError_PayerCannotFund:
            return "insufficient_funds";
        case FfiOperationError_WouldRevert:
            return "would_revert";
        default:
            return "send_failed";
    }
}

}  // namespace veilvest
