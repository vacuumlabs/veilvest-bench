# Veilvest on Logos: a client preview

The design proposed for RFP-017, running. This directory holds a Logos core module and a Logos UI app
that drive the bench's vesting program on the public LEZ v0.4.1 testnet: creating a batch of
schedules, claiming to a public account, claiming to a private account through a one-time address
with a real proof made on the user's machine, and cancelling with a refund. It was built after the
proposal was filed, to show the design working end to end. It is a preview and not the deliverable:
it has no audit and no SDK, its interface is a demo, and it covers part of the proposal's features
(below).

Every transaction listed at the end was sent from the app, and each can be checked on the testnet
with the RPC command next to it.

## What is here

| Path | What it is | In the proposal |
|---|---|---|
| `module/ffi` | `veilvest_ffi`, Rust with a C interface and no I/O. Plans a create, claim or cancel with the bench's own `vesting_core`: the message, and a description of every account the transaction touches (signers, the batch escrow and the schedules as program-derived accounts, the one-time address of a private claim). Also parses schedule CSVs and decodes schedules, holdings and the clock. | The SDK's transaction building (§10), with the program's own accrual code (§4) |
| `module` | `veilvest_module`, a Logos core module (C++, Qt-free). Owns one wallet handle of LEZ's wallet library (`core_ffi`), turns the descriptions into `core_ffi` account mentions, sends, waits for inclusion and reads the receipt over JSON-RPC. Methods: `connect`, `accounts`, `programInfo`, `chainTime`, `inspectSchedule`, `listSchedules`, `tokenBalance`, `privateBalance`, `dryRun`, `createBatch`, `claim`, `cancel`. Every method returns `status` and a stable `error` code. | `vesting_module` (§10) |
| `app` | `veilvest_ui`, a Logos UI app (QML view, C++ backend running as a module). Beneficiary side: schedules, vested and claimable amounts, private balances, public claim, private claim. Creator side: a batch from CSV with a dry-run preview, the creator's schedules, cancel with the split shown first. Every claim and cancel goes through a confirmation naming the amount, the recipient and who signs and pays, with the dry-run fee for public sends. A batch is created only as its dry run previewed it (batch, escrow, fee), for the same creator, funding holding and schedules. | The mini-app's recipient and creator views and the claim summary (§10, U.2, U.4) |
| `deployment` | `deployment.json` and both program binaries of testnet deployment `20261203-212809`. The module checks each binary's image id against `deployment.json` before it sends; on a mismatch it refuses to work. | |

The private claim works as in the proposal's §5: the beneficiary's public account signs and pays the
fee, the schedule pays a fresh one-time address of the beneficiary's private account, and the private
account's id is never published. In the run below, the one-time address appears twice in the raw
transaction (235,994 bytes) and the private account's id does not appear at all; the private balance
went from 90,000 to 94,000 after the wallet synced.

A cancel sends the split time its preview showed (ten minutes after the last block), so the refund
equals the preview. In the run below the funding holding's balance, read over RPC, rose by exactly
the 9,003 previewed.

## Built on

Official, unmodified releases only: LEZ
[`v0.4.1`](https://github.com/logos-blockchain/logos-execution-zone/tree/347821138182b9daf09b5a8472ef003d959f51b2)
and its `core_ffi`, [`logos-module-builder`](https://github.com/logos-co/logos-module-builder/tree/5f74cdb3cecacde054c68d72fcc0d2cfe2195900),
and Logos Basecamp
[`7c102763`](https://github.com/logos-co/logos-basecamp/tree/7c102763d1e1ce1cfa4ef3ce77bec54d9d5bba6b). The client patches and forks nothing from Logos; its
unit tests compile against a copy of LEZ's `core_ffi.h`, with the library mocked. The token program
it calls is the bench's [`vendor/token`](../vendor/token): LEZ's token program, its source unchanged
and its LEZ pin set to v0.4.1 (see the bench's [README](../README.md#pins)).

Sends go through LEZ v0.4.1's wallet library (`core_ffi`) directly, because `lez_core` 0.8.0's
generic sends do not yet sign or describe program-derived accounts (see
[logos-blockchain/logos-execution-zone-module PR 76](https://github.com/logos-blockchain/logos-execution-zone-module/pull/76)).
The module therefore opens the wallet itself, and the app runs alone in Basecamp rather than next
to a `lez_core` that holds the same wallet.

## Running it

Needs Nix with flakes, a LEZ v0.4.1 wallet (`LEE_WALLET_HOME_DIR`, default `~/.lee/wallet`), and
for private claims RISC Zero's `r0vm` 3.1.0. The first build compiles `core_ffi` and Basecamp and
takes a long time.

```
cd logos/app
export VEILVEST_DEPLOYMENT=$PWD/../deployment/deployment.json
export RISC0_SERVER_PATH=$HOME/.risc0/extensions/v3.1.0-cargo-risczero-x86_64-unknown-linux-gnu/r0vm
export LOGOS_BASECAMP=github:logos-co/logos-basecamp/7c102763d1e1ce1cfa4ef3ce77bec54d9d5bba6b
nix run .        # the app alone in Logos Basecamp
```

`LOGOS_BASECAMP` names the Basecamp the app was tested with; without it the launcher takes
Basecamp's latest. Nix may ask to use Logos' binary cache (`cache.nix.logos.co`); with it, Basecamp
is downloaded instead of compiled.

Connect asks for the wallet's password; left empty, the module reads `LEE_WALLET_PASSWORD`. The
password is not logged or stored. Do not run the `wallet` CLI or the bench's `testnet` client on the
same wallet while the app is connected.

A send waits for its block: first the wallet's own poll, then the sequencer's receipt, for up to
ten minutes (`VEILVEST_INCLUSION_WAIT_SECONDS` changes that).

Read-only use needs no funds: schedules, vested and claimable amounts, balances and every preview
(a dry run sends nothing). Sends need public accounts with native tokens for fees: the creator pays
for a batch (about 1.3M for three schedules) and a cancel (about 0.5M), the beneficiary for a public
claim (about 0.5M) and a private claim (about 5.6M). A private claim is proven on the machine:
about 9 GiB of memory, a few minutes on a desktop CPU. `RISC0_DEV_MODE` must not be set. The app
claims into token holdings that already exist, public or private; the bench's `testnet` client
opens one with a claim (`claim --open`).

Tests, none of which touch the network:

```
cargo test -p veilvest_ffi                     # from the bench root
cd logos/module && nix build .#unit-tests -L    # the module, with core_ffi mocked
```

## What it does not do

- No audit. The program is the bench's, deployed immutable; nothing here changes it.
- No SDK, CLI or catalogue package: the module is the only programmatic interface.
- One token and one deployment, from `deployment.json`.
- None of the proposal's role transfers, milestone schedules and signalling, conversion to
  non-cancelable, schedule history or events.
- The app finds schedules through the batches of creators that are wallet accounts (there is no
  global registry), so it lists only schedules whose creator is in the wallet. In the
  demo one wallet holds every account (creator, beneficiaries, the private account), so the app
  offers any of them where a real user would have only their own.
- No funding flow: accounts are funded with the `wallet` CLI.

## Transactions

Sent from the app on 2026-12-04, LEZ v0.4.1 public testnet, deployment `20261203-212809`. Every
receipt shows `success: true`. Fees are in native base units.

| What | Hash | Block | Fee |
|---|---|---|---|
| Create batch 2 (three schedules) from the example CSV | `6b7bfc868fc66dafeb8a85256365c22732e4aeec5f0a81a09901ca14e470c752` | 4612 | 1,322,984 |
| Public claim, 2,000 from `Ck1Z19…FF18` to vv-bob's holding | `adbf27419afdd7eb5aa0ae5cee4c26846bf1e523d33adbcc696826c526b6173d` | 4615 | 518,976 |
| Private claim, 4,000 from `2vLwLS…kkKT` to one-time address `1kmzGPooikAs8oNzTGRo7uJCwFSV6DJ1UXaDqjMmzt4` | `1cb2b7e97e5198d0a9266510c90a407e4e46709581100716e4c3ecfc2a506503` | 4621 | 5,571,680 |
| Cancel `Ck1Z19…FF18`: 20,997 stays vested, 9,003 refunded | `c973df3f1b267e7888637107ffc356f54d22d980fc9b719b74eface9967e021c` | 4624 | 513,384 |

The video's take, sent from the app on 2026-12-04 (batch 3 of vv-creator, created in the take).
Each card in the app gives the time from the click to inclusion, proving included for the private
claim. The private claim's transaction (235,994 bytes) holds its one-time address twice and the
private account's id not at all; vv-bob-private went from 100,000 to 106,000.

| What | Hash | Block | Fee | Time |
|---|---|---|---|---|
| Create batch 3 (three schedules) from the example CSV | `504f710bb0586ed52cbfa316cd563a84ee531b3ad5a9911550aef181031b9393` | 5103 | 1,322,984 | 0:40 |
| Public claim, 3,000 from `8iuv45…9ifo` to vv-bob's holding | `66621cb3338e8c87387b74df6c911db4a8ef4bc3f4c6195c238d87dbce107b22` | 5107 | 521,024 | 2:18 |
| Private claim, 6,000 from `FDPkTC…X3Pa` to one-time address `DLxuKdBbz1aEwkoTsX2LPuFrSh4seFmc6z6jgNYLe7c3` | `86502c72214fc8aac1fadf515c5dad12ff8045a681f2e1954ac6f3107a93ecc6` | 5115 | 5,573,224 | 6:34 |
| Cancel `8iuv45…9ifo`: 24,103 stays vested, 5,897 refunded | `d92c11ccb38d27e41eb17dd02928ac8a3d648c60837b27175a01481ad3a9a652` | 5117 | 513,384 | 0:52 |

To check a receipt:

```
curl -s https://testnet.lez.logos.co/ -H 'content-type: application/json' \
  -d '{"jsonrpc":"2.0","id":1,"method":"getTransactionReceipt","params":["<hash>"]}'
```

`getTransaction` with the same parameter returns the transaction (Borsh, base64) and its block.
