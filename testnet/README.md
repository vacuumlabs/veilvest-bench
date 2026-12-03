# Veilvest on a LEZ chain

`deploy.sh` deploys the token program and the vesting program, both immutable, and `veilvest` sends
the vesting program's transactions through a LEZ v0.4.1 wallet. A demo client, not the product's
SDK.

## Build

```
cd testnet && cargo build --release      # Rust 1.98.1, from rust-toolchain.toml
```

## Deploy

```
export LEE_WALLET_HOME_DIR=~/.lee/wallet  # the wallet asks for its password, or reads LEE_WALLET_PASSWORD
testnet/deploy.sh <funded public account>
```

It writes `testnet/deployments/<time>/`: `deployment.json` (addresses, image ids, the bench commit),
both program binaries, and each deploy's wallet log. A chain reset only needs another run.

## Flows

`V="testnet/target/release/veilvest --deployment testnet/deployments/<time>/deployment.json"`

| Step | Command |
|---|---|
| Token | `$V token define --definition <acct> --holding <acct> --name <name> --supply <n>` |
| Batch | `$V create --creator <acct> --source <holding> --definition <token> --schedules <csv>` |
| Public claim | `$V claim --beneficiary <acct> --schedule <id> --amount all --to <holding> [--open <token>]` |
| Private claim | `$V claim --beneficiary <acct> --schedule <id> --amount <n> --to <private acct> [--open <token>]` |
| Cancel | `$V cancel --authority <acct> --schedule <id> [--until now+10m]` |
| Dry run | `$V --dry-run <command> ...`: simulates against the chain's state and prints gas and fee; sends nothing |
| Read | `$V show --schedule <id>`, `$V token balance --holding <acct>`, `$V token private-balance --account <acct>` |

A schedules file has one `beneficiary,total,shape,cancelable,transferable` row per schedule; a shape
is `linear:<start>:<end>`, `cliff:<start>:<cliff>:<end>` or `milestones:<a>/<b>/...`, and a time is
Unix milliseconds, `now` or `now+<n><s|m|h|d>` (from the last block's time). A private claim pays a
fresh one-time address of the account; its fee is paid by the beneficiary in the clear.

## Fees seen on a local v0.4.1 sequencer (base fees at the floor, 8)

| Transaction | Base units |
|---|---|
| Deploy the token program (4 transactions) | 4,293,008 |
| Deploy the vesting program (4 transactions) | 4,954,064 |
| Define a token | 254,224 |
| Create a batch of 3 schedules | 1,321,384 |
| Public claim, opening the holding | 899,232 |
| Private claim, opening the private holding | 5,740,592 |
| Private claim | 5,573,192 |
| Cancel with refund | 515,280 |

The local sequencer ran with `RISC0_DEV_MODE=1`: these flows were not proven for real there.

## On the public testnet (2026-12-03)

Run `deployments/20261203-212809/` on `https://testnet.lez.logos.co/` (zone `52a0e231…671bcb`), base
fees at the floor (8) throughout. Its `flows.md` holds every receipt with gas; the explorer had no
blocks indexed during the run, so the RPC receipts (`getTransactionReceipt`) are the record.

| Deployment | |
|---|---|
| Source | `9df9f37` |
| Token program | `5rhUUW8esPCZaUBVH3MFuGwJGLz2hKut8UcVz255iYhe`, image id `07721ff76286becec8a53c3c34436ffdf662c48859b4d3aad032a5b543a022e0` |
| Vesting program | `21Nq6ixbQ7oyGU4RNUEx78jsCxVVaMyjwrrDza3A9dbe`, image id `5b6fe9a58ddccd314cd4a3b9eae0c05e198c01a18a0d33b248d79b762dc9d467` |
| Blocks | 3756 (first token segment) to 3765 (vesting header), 8 transactions |

| Transaction | Hash | Block | Send to inclusion | Fee |
|---|---|---|---|---|
| Deploy the token program (4 transactions) | see `flows.md` | 3756–3759 | | 4,293,008 |
| Deploy the vesting program (4 transactions) | see `flows.md` | 3761–3765 | | 4,954,064 |
| Define a token | `254a600c33baeff0307bceb4d1cbe0b4f771197514934c2c1c22033c64ed7de7` | 3778 | 51 s | 254,224 |
| Create a batch of 3 schedules | `d8007e62d400bd83f202ff05acb9c3ced093a63ac2a9f3f5460c7cc531829266` | 3779 | 51 s | 1,321,384 |
| Public claim of 40,000, opening the holding | `fc4a9d877da4af60456fcf02ad54550842855f557c303d543c8a30daedd922f3` | 3781 | 64 s | 901,248 |
| Cancel with refund (188,251 back to the funding holding) | `36053a557ac7602e933c45887b4dd888bf318f292098f9bc0cae32c271f51c12` | 3782 | 125 s | 514,768 |
| Private claim of 50,000, opening the private holding | `502b0a472bb7c2eaeb979ff2fa85539a7f625d8f5a7169a76b629f447f3b5c5b` | 3807 | 124 s after proving | 5,742,608 |
| Private claim of 20,000 | `e07fbea07acde8f3851651107ce6be31d2004fd21a27de4893bd092a137f7a58` | 3810 | 50 s after proving | 5,561,168 |

Blocks came about every 60 s, with some gaps of 2–4 minutes. The cancel split at 10 minutes after
the last block; 111,749 of the 300,000 had vested by then, and the funding holding went from
999,000,000 to 999,188,251. The private account held 70,000 after both private claims.

Fees against the local table: the deploys, the token and the batch are equal; the public claim is
2,016 more, the cancel 512 less, the first private claim 2,016 more and the second 12,024 less.

**Proving.** Each private claim was proven on the client with RISC Zero's CPU prover (r0vm 3.1.0)
on an AMD Ryzen 7 9800X3D (16 threads, WSL2 with 15 GB): 290.6 s and 220.9 s from start to send,
9.18 GiB peak memory for each.

**What a private claim shows.** Searched in each transaction's raw bytes (`getTransaction`):

- visible: the beneficiary's public account, which signs and pays the fee; the schedule and its
  escrow; the token definition; both program ids; the amount, since the schedule's `claimed`
  counter is public; and the one-time address credited, a different one for each claim;
- not visible: the id of the private account, in neither transaction. The second transaction does
  not contain the first claim's one-time address, and `getAccount` returns nothing for the one-time
  addresses or the private account.

**Wallet polling.** The v0.4.1 wallet waits `(seq_tx_poll_max_blocks − 1) × seq_poll_timeout` for a
transaction, 48 s with its defaults (5, 12 s), and gives up while the transaction still lands. The
run used `"seq_tx_poll_max_blocks": 40` in `wallet_config.json`. Two earlier deploy runs stopped
this way after writing token segments, which stay unused on the chain.

**Largest batch, simulated.** `--dry-run create` against the testnet's state at blocks 3837–3839,
one linear schedule per row, nothing sent:

| Schedules | Metered cycles | Wire bytes | Fee at head | Result |
|---|---|---|---|---|
| 3 | 163,520 | 1,579 | 1,320,792 | applies (the batch of 3 sent earlier paid 1,321,384) |
| 100 | 2,585,101 | 20,882 | 20,847,864 | applies |
| 300 | 7,603,754 | 60,682 | 61,315,488 | applies |
| 397 | 9,951,290 | 79,985 | 80,250,200 | applies |
| 398 | 10,000,000 | 80,184 | 80,641,472 | reverts: out of cycles |

397 is also the local limit. Storage stays far below the block's 1,000,000 cap. The batch of 397
was not sent: it would pay about 80M base units.
