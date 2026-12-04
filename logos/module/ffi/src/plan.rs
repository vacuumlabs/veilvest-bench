//! Each Veilvest transaction as a message and the accounts it mentions, exactly as the bench
//! client (`testnet/src/main.rs`) builds them, after the checks the program would revert on.

use std::collections::BTreeMap;

use lee_core::account::AccountId;
use serde::Deserialize;
use serde_json::{json, Value};
use vesting_core::{seeds, CreatorState, Message, Schedule, Timestamp};

use crate::{csv, decode::from_hex, mention::Mention, Error};

fn id(text: &str) -> Result<AccountId, Error> {
    text.parse().map_err(|_| Error::InvalidRequest)
}

fn encode(message: &Message) -> String {
    hex::encode(borsh::to_vec(message).expect("borsh serialization is infallible"))
}

#[derive(Deserialize)]
pub struct CreateRequest {
    vesting: String,
    token: String,
    creator: String,
    source: String,
    definition: String,
    #[serde(default)]
    creator_state_hex: String,
    now_ms: Timestamp,
    csv: String,
    #[serde(default)]
    labels: BTreeMap<String, String>,
}

pub fn create(request: &CreateRequest) -> Result<Value, Error> {
    let (vesting, creator) = (id(&request.vesting)?, id(&request.creator)?);
    let (source, definition) = (id(&request.source)?, id(&request.definition)?);
    let state = from_hex(&request.creator_state_hex)?;
    let batch = if state.is_empty() {
        0
    } else {
        borsh::from_slice::<CreatorState>(&state).map_err(|_| Error::InvalidState)?.next_batch
    };
    let schedules = csv::parse(&request.csv, request.now_ms, &request.labels)?;
    let count = u32::try_from(schedules.len()).map_err(|_| Error::InvalidSchedule)?;
    let token = id(&request.token)?;
    let mut mentions = vec![
        Mention::signer(creator, vesting),
        Mention::signer(source, token),
        Mention::reader(definition, token),
        Mention::pda(vesting, seeds::escrow(creator, batch), token),
    ];
    mentions.extend((0..count).map(|index| Mention::pda(vesting, seeds::schedule(creator, batch, index), vesting)));
    let ids: Vec<String> = (0..count)
        .map(|index| seeds::schedule_id(vesting, creator, batch, index).to_string())
        .collect();
    let message = Message::CreateBatch { token: definition, source, schedules };
    Ok(json!({
        "message_hex": encode(&message),
        "root": 0,
        "mentions": mentions,
        "batch": batch,
        "escrow": seeds::escrow_id(vesting, creator, batch).to_string(),
        "schedules": ids,
    }))
}

#[derive(Deserialize)]
pub struct ClaimRequest {
    vesting: String,
    token: String,
    beneficiary: String,
    schedule: String,
    schedule_state_hex: String,
    amount: String,
    as_of_ms: Timestamp,
    to: String,
    #[serde(default)]
    to_private: bool,
    #[serde(default)]
    open_holding: bool,
    #[serde(default)]
    definition: Option<String>,
    #[serde(default)]
    opening_hex: Option<String>,
}

fn schedule(state_hex: &str) -> Result<Schedule, Error> {
    let state = from_hex(state_hex)?;
    if state.is_empty() {
        return Err(Error::InvalidState);
    }
    borsh::from_slice(&state).map_err(|_| Error::InvalidState)
}

pub fn claim(request: &ClaimRequest) -> Result<Value, Error> {
    let (vesting, token) = (id(&request.vesting)?, id(&request.token)?);
    let (beneficiary, schedule_id, to) = (id(&request.beneficiary)?, id(&request.schedule)?, id(&request.to)?);
    let schedule = schedule(&request.schedule_state_hex)?;
    if schedule.beneficiary != beneficiary {
        return Err(Error::NotBeneficiary);
    }
    let claimable = schedule.claimable(request.as_of_ms);
    let amount = if request.amount == "all" {
        claimable
    } else {
        request.amount.parse::<u128>().map_err(|_| Error::InvalidRequest)?
    };
    if claimable == 0 {
        return Err(Error::NothingClaimable);
    }
    if amount == 0 {
        return Err(Error::InvalidRequest);
    }
    if amount > claimable {
        return Err(Error::ExceedsClaimable);
    }
    let open = if request.open_holding {
        Some(id(request.definition.as_deref().ok_or(Error::InvalidRequest)?)?)
    } else {
        None
    };
    let mut mentions = vec![
        Mention::signer(beneficiary, vesting),
        Mention::reader(schedule_id, vesting),
        Mention::pda(vesting, seeds::escrow(schedule.creator, schedule.batch), token),
    ];
    if let Some(definition) = open {
        mentions.push(Mention::reader(definition, token));
    }
    let mut result = json!({});
    let destination = if request.to_private {
        let opening: [u8; 32] = match &request.opening_hex {
            Some(text) => from_hex(text)?.try_into().map_err(|_| Error::InvalidRequest)?,
            None => rand::random(),
        };
        mentions.push(Mention::balance(beneficiary));
        mentions.push(Mention::private(to, token, open.is_some(), opening));
        let one_time = to.blinded(&opening);
        result["one_time_address"] = json!(one_time.to_string());
        result["fee_payer"] = json!(beneficiary.to_string());
        one_time
    } else {
        mentions.push(if open.is_some() { Mention::signer(to, token) } else { Mention::reader(to, token) });
        to
    };
    let message = Message::Claim { schedule: schedule_id, amount, as_of: request.as_of_ms, to: destination, open_holding: open };
    result["message_hex"] = json!(encode(&message));
    result["root"] = json!(0);
    result["mentions"] = json!(mentions);
    result["amount"] = json!(amount.to_string());
    Ok(result)
}

#[derive(Deserialize)]
pub struct CancelRequest {
    vesting: String,
    token: String,
    authority: String,
    schedule: String,
    schedule_state_hex: String,
    until_ms: Timestamp,
}

pub fn cancel(request: &CancelRequest) -> Result<Value, Error> {
    let (vesting, token) = (id(&request.vesting)?, id(&request.token)?);
    let (authority, schedule_id) = (id(&request.authority)?, id(&request.schedule)?);
    let schedule = schedule(&request.schedule_state_hex)?;
    if schedule.cancelled_at.is_some() {
        return Err(Error::AlreadyCancelled);
    }
    if !schedule.cancelable {
        return Err(Error::NotCancelable);
    }
    if schedule.cancel_authority != authority {
        return Err(Error::NotCancelAuthority);
    }
    let stays = schedule.vested(request.until_ms).max(schedule.claimed);
    let mentions = vec![
        Mention::signer(authority, vesting),
        Mention::reader(schedule_id, vesting),
        Mention::pda(vesting, seeds::escrow(schedule.creator, schedule.batch), token),
        Mention::reader(schedule.source, token),
    ];
    let message = Message::Cancel { schedule: schedule_id, until: request.until_ms };
    Ok(json!({
        "message_hex": encode(&message),
        "root": 0,
        "mentions": mentions,
        "stays_vested": stays.to_string(),
        "refund": (schedule.total - stays).to_string(),
    }))
}
