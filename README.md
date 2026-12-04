# veilvest-bench

A minimal token vesting program for [LEZ](https://github.com/logos-blockchain/logos-execution-zone)
0.4, with the tests and measurements behind Vacuumlabs' Veilvest proposal for Logos RFP-017.

It is a design check and not the product. It has no SDK, no transfer of roles, one error code for
every malformed schedule, and no audit. A Logos client preview, a core module and a UI app that run
every flow on the public testnet, is in [`logos/`](logos/README.md).

## What it shows

- **A claim to a private account is one transaction.** It credits a fresh one-time address of the
  account, and creates the account's holding the first time. Two claims with real proofs settled.
- **What others do while a claim is being proven does not invalidate it.** Tested for a cancel of
  the same schedule, other claims from the same escrow in any order, a new batch and the passing of
  time. When the beneficiary's own transaction moves the nonce, the same proof is signed again.
- **No clock is read.** A claim states the time it is computed for and a cancel the time it splits
  at. The transaction's validity window holds both to the block's time.
- **One escrow per batch.** Up to 397 linear schedules fit in one transaction of 10M gas.
- **It runs on the public LEZ testnet.** Both programs deployed and a batch, a public claim, a cancel
  and two private claims with real proofs settled there on 2026-12-03
  ([`testnet/README.md`](testnet/README.md#on-the-public-testnet-2026-12-03)).
- **A Logos app drives it.** A batch, a public claim, a private claim to a one-time address with a
  real proof and a cancel with its refund, sent from a Logos UI app through LEZ v0.4.1's unmodified
  wallet library on 2026-12-04 ([`logos/README.md`](logos/README.md#transactions)).

## Results

| File | What it is |
|---|---|
| `results/gas.txt` | Cycles and bytes per operation, and the largest batch of each shape |
| `results/real-proofs.txt` | Two private claims, proven and settled on a desktop CPU: 283 s and 193 s |
| `results/faults.txt` | Single faults put into the program, and the tests that each one fails |
| `results/vesting-idl.json` | The IDL that SPEL's generator produces from `core` |

Cycles are what LEZ charges as execution gas for the whole transaction. No fee is declared, and a
fee declaration would add bytes. The guests are built locally, and the build embeds source paths, so
counts on another machine may differ slightly.

## Layout

| Path | What it is |
|---|---|
| `core` | Messages, state, accrual, events, addresses |
| `program` | The handlers, on LEZ's actor interface |
| `methods` | The RISC Zero guest |
| `tests` | The vesting and token guests on a LEZ `V03State` |
| `vendor/token` | LEZ's token program from `lez-programs`, its source unchanged and its pins adjusted (below) |
| `faults.py` | Puts each fault into a copy of the bench and runs the tests |
| `testnet` | A deploy script and a demo client for a LEZ chain, and the public testnet run |
| `logos` | A Logos core module and UI app for the testnet deployment, with their transactions |

The tests use LEZ's own public execution, privacy circuit and settlement. They have no sequencer, no
network and no fees.

## Running it

Needs Rust 1.94 and RISC Zero 3.1.0 (`rzup install r0vm 3.1.0` and `rzup install rust`).

```
# every test; the privacy circuit runs, its receipt is not a real proof
RISC0_DEV_MODE=1 cargo test

# cycles and the largest batches, about 12 minutes
RISC0_DEV_MODE=1 cargo test -q -p vesting_tests --test gas -- --ignored --nocapture --test-threads 1

# two real proofs, about 8 minutes and 9.2 GiB of memory on the machine in results/real-proofs.txt;
# needs an r0vm 3.1 (RISC0_SERVER_PATH names it if the default one is another version)
cargo test -p vesting_tests --test private real_proofs -- --ignored --nocapture

# the faults; the copy in the work directory is kept
python3 faults.py <work directory> > results/faults.txt
```

## Pins

| Dependency | Version |
|---|---|
| LEZ | [`v0.4.1`](https://github.com/logos-blockchain/logos-execution-zone/tree/347821138182b9daf09b5a8472ef003d959f51b2) |
| Token program | [`lez-programs@472ea41`](https://github.com/logos-blockchain/lez-programs/tree/472ea4125ba0950c42c6db399942b960e977e3fd/programs/token), in `vendor/token` |
| RISC Zero | 3.1.0 |
| SPEL, for the IDL only | [`v0.8.0`](https://github.com/logos-co/spel/tree/21b8028197cf8e38f404baf74601aa3e967c85ee) |

The token program's branch pins LEZ v0.4.0-rc6, and two pins of LEZ's core crate cannot be built
together. `vendor/token` is the program at that commit with its LEZ pin set to v0.4.1, its
workspace lints dropped and its IDL marker crate pinned in place; the program's interface did not
change between the two releases.

## Building for a chain

The vesting program accepts escrows of one token program only, whose address it is built with.
The tests deploy the token program at `a2a2…a2`. For a chain, set the address as 64 hex digits:

```
VEILVEST_TOKEN_PROGRAM=<hex> cargo build --release -p vesting-methods
```

## Licence

[MIT](LICENSE-MIT) OR [Apache-2.0](LICENSE-APACHE), at your option.
