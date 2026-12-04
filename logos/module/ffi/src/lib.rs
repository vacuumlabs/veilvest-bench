//! `veilvest_ffi`: plans Veilvest transactions for a C caller (the `veilvest_module` Logos core
//! module) and decodes the accounts it reads. No I/O: the caller reads the chain, sends through
//! LEZ's `core_ffi`, and passes states in.
//!
//! Every function returns a JSON object `{"status":"ok"|"error","error":"<code>",...}` that the
//! caller frees with [`veilvest_free_string`]. Amounts are decimal strings, ids base58.

mod csv;
mod decode;
mod mention;
mod plan;

use std::ffi::{c_char, CStr, CString};
use std::panic::{catch_unwind, AssertUnwindSafe};

use serde_json::{json, Value};

/// Stable error codes.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Error {
    InvalidRequest,
    UnknownAccount,
    InvalidSchedule,
    ExceedsClaimable,
    NothingClaimable,
    NotBeneficiary,
    NotCancelable,
    AlreadyCancelled,
    NotCancelAuthority,
    InvalidState,
    Internal,
}

impl Error {
    pub const fn code(self) -> &'static str {
        match self {
            Self::InvalidRequest => "invalid_request",
            Self::UnknownAccount => "unknown_account",
            Self::InvalidSchedule => "invalid_schedule",
            Self::ExceedsClaimable => "exceeds_claimable",
            Self::NothingClaimable => "nothing_claimable",
            Self::NotBeneficiary => "not_beneficiary",
            Self::NotCancelable => "not_cancelable",
            Self::AlreadyCancelled => "already_cancelled",
            Self::NotCancelAuthority => "not_cancel_authority",
            Self::InvalidState => "invalid_state",
            Self::Internal => "internal_error",
        }
    }
}

fn respond(result: Result<Value, Error>) -> *mut c_char {
    let value = match result {
        Ok(mut value) => {
            value["status"] = json!("ok");
            value["error"] = json!("");
            value
        }
        Err(error) => json!({ "status": "error", "error": error.code() }),
    };
    CString::new(value.to_string()).expect("JSON has no NUL").into_raw()
}

/// Runs `f`, turning a panic into `internal_error`: nothing unwinds into C.
fn guarded(f: impl FnOnce() -> Result<Value, Error>) -> *mut c_char {
    respond(catch_unwind(AssertUnwindSafe(f)).unwrap_or(Err(Error::Internal)))
}

/// # Safety
/// `text` is null or a valid NUL-terminated string.
unsafe fn text<'a>(text: *const c_char) -> Result<&'a str, Error> {
    if text.is_null() {
        return Err(Error::InvalidRequest);
    }
    unsafe { CStr::from_ptr(text) }.to_str().map_err(|_| Error::InvalidRequest)
}

/// # Safety
/// `request` is null or a valid NUL-terminated string.
unsafe fn request<T: serde::de::DeserializeOwned>(request: *const c_char) -> Result<T, Error> {
    serde_json::from_str(unsafe { text(request) }?).map_err(|_| Error::InvalidRequest)
}

/// Plans `CreateBatch`. See the module README for the request fields.
///
/// # Safety
/// `request_json` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_plan_create(request_json: *const c_char) -> *mut c_char {
    guarded(|| plan::create(&unsafe { request(request_json) }?))
}

/// Plans `Claim`, public or to a one-time address of a private account.
///
/// # Safety
/// `request_json` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_plan_claim(request_json: *const c_char) -> *mut c_char {
    guarded(|| plan::claim(&unsafe { request(request_json) }?))
}

/// Plans `Cancel`.
///
/// # Safety
/// `request_json` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_plan_cancel(request_json: *const c_char) -> *mut c_char {
    guarded(|| plan::cancel(&unsafe { request(request_json) }?))
}

/// Decodes a schedule's vesting actor state and what has vested and is claimable at `at_ms`.
///
/// # Safety
/// `state_hex` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_decode_schedule(state_hex: *const c_char, at_ms: u64) -> *mut c_char {
    guarded(|| decode::schedule(unsafe { text(state_hex) }?, at_ms))
}

/// Decodes a creator's vesting actor state; empty means no batch yet.
///
/// # Safety
/// `state_hex` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_decode_creator_state(state_hex: *const c_char) -> *mut c_char {
    guarded(|| decode::creator_state(unsafe { text(state_hex) }?))
}

/// Decodes the clock's state: the last block's id and time.
///
/// # Safety
/// `state_hex` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_decode_clock(state_hex: *const c_char) -> *mut c_char {
    guarded(|| decode::clock(unsafe { text(state_hex) }?))
}

/// The account and program under which the chain keeps its clock.
#[no_mangle]
pub extern "C" fn veilvest_clock_ids() -> *mut c_char {
    guarded(|| Ok(decode::clock_ids()))
}

/// Decodes a fungible token holding.
///
/// # Safety
/// `state_hex` is null or a valid NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn veilvest_decode_holding(state_hex: *const c_char) -> *mut c_char {
    guarded(|| decode::holding(unsafe { text(state_hex) }?))
}

/// The escrow and the first `count` schedule ids of a creator's batch.
///
/// # Safety
/// `vesting` and `creator` are null or valid NUL-terminated strings.
#[no_mangle]
pub unsafe extern "C" fn veilvest_schedule_ids(
    vesting: *const c_char,
    creator: *const c_char,
    batch: u64,
    count: u32,
) -> *mut c_char {
    guarded(|| decode::schedule_ids(unsafe { text(vesting) }?, unsafe { text(creator) }?, batch, count))
}

/// The RISC Zero image id of a program binary, as 64 hex digits.
///
/// # Safety
/// `elf` points to `len` readable bytes, or is null with `len` 0.
#[no_mangle]
pub unsafe extern "C" fn veilvest_image_id(elf: *const u8, len: usize) -> *mut c_char {
    guarded(|| {
        if elf.is_null() {
            return Err(Error::InvalidRequest);
        }
        decode::image_id(unsafe { std::slice::from_raw_parts(elf, len) })
    })
}

/// Frees a string this library returned. Null is ignored.
///
/// # Safety
/// `text` is null or was returned by this library and not freed yet.
#[no_mangle]
pub unsafe extern "C" fn veilvest_free_string(text: *mut c_char) {
    if !text.is_null() {
        drop(unsafe { CString::from_raw(text) });
    }
}
