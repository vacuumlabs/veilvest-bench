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
