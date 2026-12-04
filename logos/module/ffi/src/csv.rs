//! The schedules file of the bench client: `beneficiary,total,shape,cancelable,transferable`.

use std::{collections::BTreeMap, str::FromStr};

use lee_core::account::AccountId;
use vesting_core::{ScheduleSpec, Shape, Timestamp};

use crate::Error;

/// Parses every non-blank, non-comment row. A beneficiary is a base58 id or a label in `labels`.
pub fn parse(text: &str, now: Timestamp, labels: &BTreeMap<String, String>) -> Result<Vec<ScheduleSpec>, Error> {
    let specs = text
        .lines()
        .map(str::trim)
        .filter(|line| !line.is_empty() && !line.starts_with('#'))
        .map(|line| row(line, now, labels))
        .collect::<Result<Vec<_>, _>>()?;
    if specs.is_empty() {
        return Err(Error::InvalidSchedule);
    }
    Ok(specs)
}

fn row(line: &str, now: Timestamp, labels: &BTreeMap<String, String>) -> Result<ScheduleSpec, Error> {
    let fields: Vec<&str> = line.split(',').map(str::trim).collect();
    let [beneficiary, total, shape, cancelable, transferable] = fields[..] else {
        return Err(Error::InvalidSchedule);
    };
    let total: u128 = total.parse().map_err(|_| Error::InvalidSchedule)?;
    let shape = parse_shape(shape, now)?;
    if total == 0 || !shape.is_valid(total) {
        return Err(Error::InvalidSchedule);
    }
    Ok(ScheduleSpec {
        beneficiary: resolve(beneficiary, labels)?,
        total,
        shape,
        cancelable: cancelable.parse().map_err(|_| Error::InvalidSchedule)?,
        transferable: transferable.parse().map_err(|_| Error::InvalidSchedule)?,
        cancel_authority: None,
        milestone_authority: None,
    })
}

/// A label of the wallet, or a base58 account id.
pub fn resolve(text: &str, labels: &BTreeMap<String, String>) -> Result<AccountId, Error> {
    if let Some(id) = labels.get(text) {
        return AccountId::from_str(id).map_err(|_| Error::UnknownAccount);
    }
    AccountId::from_str(text).map_err(|_| Error::UnknownAccount)
}

fn parse_shape(text: &str, now: Timestamp) -> Result<Shape, Error> {
    let parts: Vec<&str> = text.split(':').collect();
    Ok(match parts[..] {
        ["linear", start, end] => Shape::Linear { start: time(start, now)?, end: time(end, now)? },
        ["cliff", start, cliff, end] => Shape::CliffLinear {
            start: time(start, now)?,
            cliff: time(cliff, now)?,
            end: time(end, now)?,
        },
        ["milestones", tranches] => Shape::Milestones {
            tranches: tranches
                .split('/')
                .map(str::parse)
                .collect::<Result<_, _>>()
                .map_err(|_| Error::InvalidSchedule)?,
            signalled: 0,
        },
        _ => return Err(Error::InvalidSchedule),
    })
}

/// Unix milliseconds, `now`, or `now+<n><s|m|h|d>`; `now` is the last block's time.
fn time(text: &str, now: Timestamp) -> Result<Timestamp, Error> {
    if text == "now" {
        return Ok(now);
    }
    if let Some(offset) = text.strip_prefix("now+") {
        if offset.len() < 2 {
            return Err(Error::InvalidSchedule);
        }
        let (number, unit) = offset.split_at(offset.len() - 1);
        let unit: u64 = match unit {
            "s" => 1_000,
            "m" => 60_000,
            "h" => 3_600_000,
            "d" => 86_400_000,
            _ => return Err(Error::InvalidSchedule),
        };
        let number: u64 = number.parse().map_err(|_| Error::InvalidSchedule)?;
        return number
            .checked_mul(unit)
            .and_then(|offset| now.checked_add(offset))
            .ok_or(Error::InvalidSchedule);
    }
    text.parse().map_err(|_| Error::InvalidSchedule)
}
