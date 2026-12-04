//! The C ABI of veilvest_ffi, exercised the way the C++ module calls it: JSON in, JSON out.

use std::ffi::{c_char, CStr, CString};
use std::str::FromStr;

use lee_core::account::AccountId;
use serde_json::{json, Value};
use vesting_core::{seeds, CreatorState, Message, Schedule, Shape};
use veilvest_ffi::*;

const VESTING: &str = "21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe";
const TOKEN: &str = "5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe";
const CREATOR: &str = "4GLtzDqoW6JFZwgHzAdjmyZCHFJprhATDuCsjvj3hdKr";
const SOURCE: &str = "GgqfkuJS1hVcedi8mseKtuJ4vdYrQS4oDmUfvCNqxv2m";
const DEFINITION: &str = "FuSRKwTyjLAviEZnkaBPMLmK7oYZbzUos4dmzuChhmkq";
const BOB: &str = "Hq5aRZGNAvaP8ARArLjALcuZinMPFv7BTxT3m1QBYUHz";
const CAROL: &str = "Cu1diYgax36GjmQpjUXyP13oUattGc4nXrfbD7eikfZx";
const BOB_PRIVATE: &str = "73wRVpvqzo3UL3UzgbDLMrs9iCA7PwjBnw95HptxyTUQ";
const S1: &str = "2AZKhnTgENAsSFo8HCeTd9G2Yx6aFmJioUk34BqcdhFF";
const S2: &str = "3V1puNqaVgq1KM563fdZ4xbTFdMNd4NnyicFc7Y1SRuw";
const NATIVE: &str = "11111111111111111111111111111111";

fn id(text: &str) -> AccountId {
    AccountId::from_str(text).unwrap()
}

/// Takes ownership of a returned string, frees it through the ABI and parses it.
fn take(ptr: *mut c_char) -> Value {
    assert!(!ptr.is_null());
    let text = unsafe { CStr::from_ptr(ptr) }.to_str().unwrap().to_owned();
    unsafe { veilvest_free_string(ptr) };
    serde_json::from_str(&text).unwrap()
}

fn call(f: unsafe extern "C" fn(*const c_char) -> *mut c_char, request: Value) -> Value {
    let request = CString::new(request.to_string()).unwrap();
    take(unsafe { f(request.as_ptr()) })
}

fn ok(v: &Value) -> &Value {
    assert_eq!(v["status"], "ok", "{v}");
    v
}

fn err(v: &Value) -> &str {
    assert_eq!(v["status"], "error", "{v}");
    v["error"].as_str().unwrap()
}

fn message(v: &Value) -> Message {
    borsh::from_slice(&hex::decode(v["message_hex"].as_str().unwrap()).unwrap()).unwrap()
}

fn s1(claimed: u128) -> Schedule {
    Schedule {
        creator: id(CREATOR),
        batch: 0,
        beneficiary: id(BOB),
        source: id(SOURCE),
        total: 600_000,
        claimed,
        shape: Shape::Linear { start: 1_796_334_701_937, end: 1_796_336_501_937 },
        cancelable: true,
        transferable: false,
        cancel_authority: id(CREATOR),
        milestone_authority: id(CREATOR),
        cancelled_at: None,
    }
}

fn s2() -> Schedule {
    Schedule {
        beneficiary: id(CAROL),
        total: 300_000,
        claimed: 0,
        shape: Shape::CliffLinear {
            start: 1_796_334_701_937,
            cliff: 1_796_335_001_937,
            end: 1_796_337_101_937,
        },
        ..s1(0)
    }
}

fn state_hex<T: borsh::BorshSerialize>(value: &T) -> String {
    hex::encode(borsh::to_vec(value).unwrap())
}

fn mention(v: &Value, i: usize) -> &Value {
    &v["mentions"][i]
}

fn create_request(csv: &str, state: &str) -> Value {
    json!({
        "vesting": VESTING, "token": TOKEN, "creator": CREATOR, "source": SOURCE,
        "definition": DEFINITION, "creator_state_hex": state, "now_ms": 1000,
        "csv": csv, "labels": { "vv-bob": BOB, "vv-carol": CAROL }
    })
}

#[test]
fn plan_create_matches_bench_client() {
    let csv = "# beneficiary,total,shape,cancelable,transferable\nvv-bob,600000,linear:now:now+30m,true,false\n\nvv-carol,300000,cliff:now:now+5m:now+40m,true,false\n";
    let v = call(veilvest_plan_create, create_request(csv, ""));
    ok(&v);
    assert_eq!(v["batch"], 0);
    assert_eq!(v["root"], 0);
    assert_eq!(v["escrow"], seeds::escrow_id(id(VESTING), id(CREATOR), 0).to_string());
    let expect = [
        ("public", CREATOR, VESTING, true),
        ("public", SOURCE, TOKEN, true),
        ("public_no_sign", DEFINITION, TOKEN, false),
        ("public_pda", &seeds::escrow_id(id(VESTING), id(CREATOR), 0).to_string(), TOKEN, false),
    ];
    for (i, (kind, account, program, authorizes)) in expect.iter().enumerate() {
        let m = mention(&v, i);
        assert_eq!(m["kind"], *kind, "mention {i}");
        assert_eq!(m["account_id"], *account, "mention {i}");
        assert_eq!(m["program"], *program, "mention {i}");
        assert_eq!(m["authorizes"], *authorizes, "mention {i}");
    }
    assert_eq!(mention(&v, 3)["pda_authority"], VESTING);
    assert_eq!(
        mention(&v, 3)["pda_seed_hex"],
        hex::encode(seeds::escrow(id(CREATOR), 0).as_bytes())
    );
    for index in 0..2u32 {
        let m = mention(&v, 4 + index as usize);
        assert_eq!(m["kind"], "public_pda");
        assert_eq!(m["program"], VESTING);
        assert_eq!(m["authorizes"], false);
        assert_eq!(m["account_id"], seeds::schedule_id(id(VESTING), id(CREATOR), 0, index).to_string());
        assert_eq!(v["schedules"][index as usize], m["account_id"]);
    }
    assert_eq!(v["mentions"].as_array().unwrap().len(), 6);
    match message(&v) {
        Message::CreateBatch { token, source, schedules } => {
            assert_eq!(token, id(DEFINITION));
            assert_eq!(source, id(SOURCE));
            assert_eq!(schedules.len(), 2);
        }
        other => panic!("{other:?}"),
    }
}

#[test]
fn plan_create_next_batch_from_state() {
    let v = call(
        veilvest_plan_create,
        create_request("vv-bob,1000,linear:now:now+1d,true,false", &state_hex(&CreatorState { next_batch: 1 })),
    );
    ok(&v);
    assert_eq!(v["batch"], 1);
    assert_eq!(v["escrow"], seeds::escrow_id(id(VESTING), id(CREATOR), 1).to_string());
}

#[test]
fn csv_parses_bench_format() {
    let csv = "vv-bob,600000,linear:now:now+30m,true,false\nvv-carol,300000,cliff:now:now+5m:now+40m,true,false\n# comment\nvv-bob,6,milestones:1/2/3,false,false";
    let v = call(veilvest_plan_create, create_request(csv, ""));
    ok(&v);
    let Message::CreateBatch { schedules, .. } = message(&v) else { panic!() };
    assert_eq!(schedules[0].beneficiary, id(BOB));
    assert_eq!(schedules[0].shape, Shape::Linear { start: 1_000, end: 1_801_000 });
    assert_eq!(schedules[1].beneficiary, id(CAROL));
    assert_eq!(schedules[1].shape, Shape::CliffLinear { start: 1_000, cliff: 301_000, end: 2_401_000 });
    assert_eq!(schedules[2].shape, Shape::Milestones { tranches: vec![1, 2, 3], signalled: 0 });
    assert!(schedules[0].cancelable && !schedules[2].cancelable);
}

#[test]
fn csv_accepts_base58_beneficiary() {
    let v = call(veilvest_plan_create, create_request(&format!("{CAROL},5,linear:now:now+1h,true,false"), ""));
    let Message::CreateBatch { schedules, .. } = message(ok(&v)) else { panic!() };
    assert_eq!(schedules[0].beneficiary, id(CAROL));
}

#[test]
fn parse_rejects_unknown_label() {
    let v = call(veilvest_plan_create, create_request("vv-dave,5,linear:now:now+1h,true,false", ""));
    assert_eq!(err(&v), "unknown_account");
}

#[test]
fn plan_create_rejects_invalid_shape() {
    let v = call(veilvest_plan_create, create_request("vv-bob,5,linear:now+5m:now,true,false", ""));
    assert_eq!(err(&v), "invalid_schedule");
}

#[test]
fn plan_create_rejects_empty_csv() {
    let v = call(veilvest_plan_create, create_request("# nothing\n", ""));
    assert_eq!(err(&v), "invalid_schedule");
}

fn claim_request(schedule: &Schedule, amount: &str, as_of: u64, to: &str, private: bool, open: bool) -> Value {
    json!({
        "vesting": VESTING, "token": TOKEN, "beneficiary": BOB, "schedule": S1,
        "schedule_state_hex": state_hex(schedule), "amount": amount, "as_of_ms": as_of,
        "to": to, "to_private": private, "open_holding": open, "definition": DEFINITION,
    })
}

#[test]
fn plan_claim_public() {
    let v = call(veilvest_plan_claim, claim_request(&s1(90_000), "all", 1_796_336_501_937, BOB, false, false));
    ok(&v);
    assert_eq!(v["amount"], "510000");
    let kinds: Vec<(&str, &str, &str, bool)> = v["mentions"]
        .as_array()
        .unwrap()
        .iter()
        .map(|m| {
            (
                m["kind"].as_str().unwrap(),
                m["account_id"].as_str().unwrap(),
                m["program"].as_str().unwrap(),
                m["authorizes"].as_bool().unwrap(),
            )
        })
        .collect();
    let escrow = seeds::escrow_id(id(VESTING), id(CREATOR), 0).to_string();
    assert_eq!(
        kinds,
        vec![
            ("public", BOB, VESTING, true),
            ("public_no_sign", S1, VESTING, false),
            ("public_pda", escrow.as_str(), TOKEN, false),
            ("public_no_sign", BOB, TOKEN, false),
        ]
    );
    assert!(v.get("fee_payer").is_none_or(Value::is_null));
    match message(&v) {
        Message::Claim { schedule, amount, as_of, to, open_holding } => {
            assert_eq!((schedule, amount, as_of, to, open_holding), (id(S1), 510_000, 1_796_336_501_937, id(BOB), None));
        }
        other => panic!("{other:?}"),
    }
}

#[test]
fn plan_claim_public_opening_holding() {
    let v = call(veilvest_plan_claim, claim_request(&s1(0), "10", 1_796_336_501_937, BOB, false, true));
    ok(&v);
    let m = mention(&v, 3);
    assert_eq!((m["kind"].as_str(), m["account_id"].as_str(), m["program"].as_str()), (Some("public_no_sign"), Some(DEFINITION), Some(TOKEN)));
    let m = mention(&v, 4);
    assert_eq!((m["kind"].as_str(), m["account_id"].as_str(), m["authorizes"].as_bool()), (Some("public"), Some(BOB), Some(true)));
    let Message::Claim { open_holding, .. } = message(&v) else { panic!() };
    assert_eq!(open_holding, Some(id(DEFINITION)));
}

#[test]
fn plan_claim_private() {
    let opening = "ab".repeat(32);
    let mut request = claim_request(&s1(0), "10000", 1_796_336_501_937, BOB_PRIVATE, true, false);
    request["opening_hex"] = json!(opening);
    let v = call(veilvest_plan_claim, request);
    ok(&v);
    let n = v["mentions"].as_array().unwrap().len();
    let balance = mention(&v, n - 2);
    assert_eq!((balance["kind"].as_str(), balance["account_id"].as_str(), balance["program"].as_str(), balance["authorizes"].as_bool()), (Some("public"), Some(BOB), Some(NATIVE), Some(false)));
    let dest = mention(&v, n - 1);
    assert_eq!((dest["kind"].as_str(), dest["account_id"].as_str(), dest["program"].as_str(), dest["authorizes"].as_bool()), (Some("private_owned"), Some(BOB_PRIVATE), Some(TOKEN), Some(false)));
    assert_eq!(dest["openings_hex"], json!([opening]));
    let one_time = id(BOB_PRIVATE).blinded(&[0xab; 32]);
    assert_eq!(v["one_time_address"], one_time.to_string());
    assert_eq!(v["fee_payer"], BOB);
    let Message::Claim { to, .. } = message(&v) else { panic!() };
    assert_eq!(to, one_time);
    assert_ne!(to, id(BOB_PRIVATE));
}

#[test]
fn plan_claim_private_opening_authorizes() {
    let v = call(veilvest_plan_claim, claim_request(&s1(0), "10", 1_796_336_501_937, BOB_PRIVATE, true, true));
    let n = v["mentions"].as_array().unwrap().len();
    assert_eq!(mention(ok(&v), n - 1)["authorizes"], true);
}

#[test]
fn plan_claim_private_random_opening() {
    let a = call(veilvest_plan_claim, claim_request(&s1(0), "10", 1_796_336_501_937, BOB_PRIVATE, true, false));
    let b = call(veilvest_plan_claim, claim_request(&s1(0), "10", 1_796_336_501_937, BOB_PRIVATE, true, false));
    assert_ne!(ok(&a)["one_time_address"], ok(&b)["one_time_address"]);
}

#[test]
fn plan_claim_rejects_over_claimable() {
    let v = call(veilvest_plan_claim, claim_request(&s1(90_000), "510001", 1_796_336_501_937, BOB, false, false));
    assert_eq!(err(&v), "exceeds_claimable");
}

#[test]
fn plan_claim_rejects_zero_claimable() {
    let v = call(veilvest_plan_claim, claim_request(&s1(0), "all", 1_796_334_701_937, BOB, false, false));
    assert_eq!(err(&v), "nothing_claimable");
}

#[test]
fn plan_claim_rejects_not_beneficiary() {
    let mut request = claim_request(&s1(0), "10", 1_796_336_501_937, BOB, false, false);
    request["beneficiary"] = json!(CAROL);
    assert_eq!(err(&call(veilvest_plan_claim, request)), "not_beneficiary");
}

fn cancel_request(schedule: &Schedule, authority: &str, until: u64) -> Value {
    json!({
        "vesting": VESTING, "token": TOKEN, "authority": authority, "schedule": S2,
        "schedule_state_hex": state_hex(schedule), "until_ms": until,
    })
}

#[test]
fn plan_cancel_refund() {
    let v = call(veilvest_plan_cancel, cancel_request(&s2(), CREATOR, 1_796_335_595_933));
    ok(&v);
    assert_eq!(v["stays_vested"], "111749");
    assert_eq!(v["refund"], "188251");
    let escrow = seeds::escrow_id(id(VESTING), id(CREATOR), 0).to_string();
    let kinds: Vec<(&str, &str)> = v["mentions"]
        .as_array()
        .unwrap()
        .iter()
        .map(|m| (m["kind"].as_str().unwrap(), m["account_id"].as_str().unwrap()))
        .collect();
    assert_eq!(kinds, vec![("public", CREATOR), ("public_no_sign", S2), ("public_pda", escrow.as_str()), ("public_no_sign", SOURCE)]);
    match message(&v) {
        Message::Cancel { schedule, until } => assert_eq!((schedule, until), (id(S2), 1_796_335_595_933)),
        other => panic!("{other:?}"),
    }
}

#[test]
fn plan_cancel_rejects_not_cancelable() {
    let schedule = Schedule { cancelable: false, ..s2() };
    assert_eq!(err(&call(veilvest_plan_cancel, cancel_request(&schedule, CREATOR, 1_796_335_595_933))), "not_cancelable");
}

#[test]
fn plan_cancel_rejects_already_cancelled() {
    let schedule = Schedule { cancelled_at: Some(1_796_335_595_933), ..s2() };
    assert_eq!(err(&call(veilvest_plan_cancel, cancel_request(&schedule, CREATOR, 1_796_335_600_000))), "already_cancelled");
}

#[test]
fn plan_cancel_rejects_not_cancel_authority() {
    assert_eq!(err(&call(veilvest_plan_cancel, cancel_request(&s2(), BOB, 1_796_335_595_933))), "not_cancel_authority");
}

#[test]
fn invalid_json_is_an_error_not_a_crash() {
    let request = CString::new("{not json").unwrap();
    let v = take(unsafe { veilvest_plan_claim(request.as_ptr()) });
    assert_eq!(err(&v), "invalid_request");
}

#[test]
fn decode_schedule_reports_vested_and_claimable() {
    let state = CString::new(state_hex(&s1(90_000))).unwrap();
    let v = take(unsafe { veilvest_decode_schedule(state.as_ptr(), 1_796_336_501_937) });
    ok(&v);
    assert_eq!(v["vested"], "600000");
    assert_eq!(v["claimable"], "510000");
    assert_eq!(v["schedule"]["beneficiary"], BOB);
    assert_eq!(v["schedule"]["claimed"], "90000");
}

#[test]
fn decode_creator_state() {
    let state = CString::new(state_hex(&CreatorState { next_batch: 2 })).unwrap();
    let v = take(unsafe { veilvest_decode_creator_state(state.as_ptr()) });
    assert_eq!(ok(&v)["next_batch"], 2);
    let empty = CString::new("").unwrap();
    assert_eq!(take(unsafe { veilvest_decode_creator_state(empty.as_ptr()) })["next_batch"], 0);
}

#[test]
fn decode_clock() {
    let data = clock_core::ClockAccountData { block_id: 3810, timestamp: 1_796_336_981_937 };
    let state = CString::new(hex::encode(data.to_bytes())).unwrap();
    let v = take(unsafe { veilvest_decode_clock(state.as_ptr()) });
    ok(&v);
    assert_eq!((v["block_id"].as_u64(), v["timestamp"].as_u64()), (Some(3810), Some(1_796_336_981_937)));
}

#[test]
fn clock_ids_match_the_chain() {
    let v = take(veilvest_clock_ids());
    ok(&v);
    // Verified on the testnet in the spike: the state is on this account, under this program.
    assert_eq!(v["account"], clock_core::CLOCK_PROGRAM_ACCOUNT_ID.to_string());
    assert_eq!(v["program"], clock_core::clock_account_id().to_string());
}

#[test]
fn decode_holding() {
    let holding = token_core::TokenState::Holding(token_core::TokenHolding { definition_id: id(DEFINITION), balance: 40_000 });
    let state = CString::new(hex::encode(holding.encode())).unwrap();
    let v = take(unsafe { veilvest_decode_holding(state.as_ptr()) });
    ok(&v);
    assert_eq!((v["definition"].as_str(), v["balance"].as_str()), (Some(DEFINITION), Some("40000")));
}

#[test]
fn schedule_ids_of_a_batch() {
    let (vesting, creator) = (CString::new(VESTING).unwrap(), CString::new(CREATOR).unwrap());
    let v = take(unsafe { veilvest_schedule_ids(vesting.as_ptr(), creator.as_ptr(), 0, 3) });
    ok(&v);
    assert_eq!(v["schedules"][0], S1);
    assert_eq!(v["schedules"][1], S2);
    assert_eq!(v["schedules"][2], "9Mzs6vmxohrL4w7fogj18pnaymQWrnRY7Wuj5aaEPeGN");
    assert_eq!(v["escrow"], "E7wv4bt7PjruDLd7suL6nrxLrh4zsbUv1fXWec5X4Gg6");
}

#[test]
fn image_id_of_deployed_token() {
    let elf = std::fs::read(concat!(env!("CARGO_MANIFEST_DIR"), "/../../deployment/token.bin")).unwrap();
    let v = take(unsafe { veilvest_image_id(elf.as_ptr(), elf.len()) });
    assert_eq!(ok(&v)["image_id"], "07721ff76286becec8a53c3c34436ffdf662c48859b4d3aad032a5b543a022e0");
}

#[test]
fn free_string_null_is_safe() {
    unsafe { veilvest_free_string(std::ptr::null_mut()) };
}
