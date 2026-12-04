//! Account states read from the chain, decoded with the bench's own types.

use serde_json::{json, Value};
use vesting_core::{seeds, CreatorState, Schedule, Shape, Timestamp};

use crate::Error;

pub fn from_hex(text: &str) -> Result<Vec<u8>, Error> {
    hex::decode(text).map_err(|_| Error::InvalidRequest)
}

fn shape(shape: &Shape) -> Value {
    match shape {
        Shape::Linear { start, end } => json!({ "kind": "linear", "start": start, "end": end }),
        Shape::CliffLinear { start, cliff, end } => {
            json!({ "kind": "cliff", "start": start, "cliff": cliff, "end": end })
        }
        Shape::Milestones { tranches, signalled } => json!({
            "kind": "milestones",
            "tranches": tranches.iter().map(u128::to_string).collect::<Vec<_>>(),
            "signalled": signalled,
        }),
    }
}

pub fn schedule(state_hex: &str, at: Timestamp) -> Result<Value, Error> {
    let state = from_hex(state_hex)?;
    if state.is_empty() {
        return Err(Error::InvalidState);
    }
    let s: Schedule = borsh::from_slice(&state).map_err(|_| Error::InvalidState)?;
    Ok(json!({
        "schedule": {
            "creator": s.creator.to_string(),
            "batch": s.batch,
            "beneficiary": s.beneficiary.to_string(),
            "source": s.source.to_string(),
            "total": s.total.to_string(),
            "claimed": s.claimed.to_string(),
            "shape": shape(&s.shape),
            "cancelable": s.cancelable,
            "transferable": s.transferable,
            "cancel_authority": s.cancel_authority.to_string(),
            "cancelled_at": s.cancelled_at,
        },
        "vested": s.vested(at).to_string(),
        "claimable": s.claimable(at).to_string(),
    }))
}

pub fn creator_state(state_hex: &str) -> Result<Value, Error> {
    let state = from_hex(state_hex)?;
    let next_batch = if state.is_empty() {
        0
    } else {
        borsh::from_slice::<CreatorState>(&state).map_err(|_| Error::InvalidState)?.next_batch
    };
    Ok(json!({ "next_batch": next_batch }))
}

pub fn clock(state_hex: &str) -> Result<Value, Error> {
    let data: clock_core::ClockAccountData =
        borsh::from_slice(&from_hex(state_hex)?).map_err(|_| Error::InvalidState)?;
    Ok(json!({ "block_id": data.block_id, "timestamp": data.timestamp }))
}

/// Where the chain keeps the last block's id and time: this account, this program's actor state.
pub fn clock_ids() -> Value {
    json!({
        "account": clock_core::CLOCK_PROGRAM_ACCOUNT_ID.to_string(),
        "program": clock_core::clock_account_id().to_string(),
    })
}

pub fn holding(state_hex: &str) -> Result<Value, Error> {
    let state = from_hex(state_hex)?;
    match borsh::from_slice::<token_core::TokenState>(&state) {
        Ok(token_core::TokenState::Holding(holding)) => Ok(json!({
            "definition": holding.definition_id.to_string(),
            "balance": holding.balance.to_string(),
        })),
        _ => Err(Error::InvalidState),
    }
}

pub fn schedule_ids(vesting: &str, creator: &str, batch: u64, count: u32) -> Result<Value, Error> {
    let vesting = vesting.parse().map_err(|_| Error::InvalidRequest)?;
    let creator = creator.parse().map_err(|_| Error::InvalidRequest)?;
    let ids: Vec<String> = (0..count)
        .map(|index| seeds::schedule_id(vesting, creator, batch, index).to_string())
        .collect();
    Ok(json!({ "escrow": seeds::escrow_id(vesting, creator, batch).to_string(), "schedules": ids }))
}

/// The image id LEZ gives a program binary (`lee::program::Program::new` computes it this way).
pub fn image_id(elf: &[u8]) -> Result<Value, Error> {
    let id = risc0_binfmt::ProgramBinary::decode(elf)
        .and_then(|binary| binary.compute_image_id())
        .map_err(|_| Error::InvalidRequest)?;
    Ok(json!({ "image_id": hex::encode(id.as_bytes()) }))
}
