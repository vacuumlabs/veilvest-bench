# Testnet run 20261203-212809

Public LEZ v0.4.1 testnet (`https://testnet.lez.logos.co/`, zone `52a0e231…671bcb`), 2026-12-03. Base fees 8/8 throughout.
Source commit `9df9f37`. Every receipt below was read over RPC with `getTransactionReceipt` and shows `success: true`.
The explorer (`https://explorer.testnet.lez.logos.co/transaction/<hash>`) had no blocks or transactions indexed during the run, so the receipts are the record.

## Deployment

| Step | Hash | Block | Block time | gas_exec | gas_stor | Fee |
|---|---|---|---|---|---|---|
| Token: segment 3 | `54f65434ecdd7a46678fabadedca5ae7c273d92afeed212db41555fbd225c8e7` | 3756 | 21:28:35 UTC | 0 | 14,732 | 117,856 |
| Token: segment 2 | `f516ad0d0485058472a56e763c240326e20dbbe2ed5c26a5cac2447350edd1de` | 3757 | 21:29:35 UTC | 14,046 | 99,028 | 904,592 |
| Token: segment 1 | `d290be29b6ca1f1b8ea86ac579a44e1e34482da02ab7634766643561decc0386` | 3758 | 21:30:35 UTC | 98,342 | 99,028 | 1,578,960 |
| Token: header (immutable) | `35da899531fa2eb8280b117fdf7e919ede856c9a2a89df19b6e8a03787fc8a60` | 3759 | 21:31:35 UTC | 210,730 | 720 | 1,691,600 |
| Vesting: segment 3 | `e58ce41c438b1cd4750e51dd786ef9fd04a0e74301089d93a69a70097cba9b75` | 3761 | 21:34:35 UTC | 0 | 42,276 | 338,208 |
| Vesting: segment 2 | `b53b1022419c07f313a6d8327d94281af21af5a41081623ffd230274f183f94d` | 3762 | 21:35:35 UTC | 41,590 | 99,028 | 1,124,944 |
| Vesting: segment 1 | `343729fefbe6e1f1c35e3e11a95687afb6ea001332d15db722563e5a0d005598` | 3764 | 21:37:35 UTC | 98,342 | 99,028 | 1,578,960 |
| Vesting: header (immutable) | `a901b5d5bb5faaed3dc0db00e90b05047a5e435e6344ef664993edacc5376946` | 3765 | 21:38:35 UTC | 238,274 | 720 | 1,911,952 |

Deployment total: 9,247,072.

## Public flows

| Step | Hash | Block | Block time | Send to inclusion (s) | gas_exec | gas_stor | Fee |
|---|---|---|---|---|---|---|---|
| Fund vv-creator 5,000,000 | `4385a399984198029c0adf664958cb63afce9b5b79ad3209d1ac566e2b375f7c` | 3773 | 21:46:41 UTC | 63 | 0 | 588 | 4,704 |
| Fund vv-def 2,000,000 | `5207513940e04689e92f7133affa7bab696e6d8ba0a0e5e291ff776436ce0107` | 3774 | 21:47:41 UTC | 62 | 0 | 588 | 4,704 |
| Fund vv-source 2,000,000 | `da3eb03f5673ea006aa57ba9ef1c7d691b56c8b0867082006b01ccff76f59db2` | 3775 | 21:48:41 UTC | 62 | 0 | 588 | 4,704 |
| Fund vv-bob 25,000,000 | `9d391be0252f80f1487f5601ea7918f74e1844bda62bee7e47f954fb75812661` | 3776 | 21:49:41 UTC | 51 | 0 | 588 | 4,704 |
| Fund vv-carol 3,000,000 | `a88a7cadd730441a17f916da0899c02840b3e853dc2d8c5ec59d21550b0bfdeb` | 3777 | 21:50:41 UTC | 62 | 0 | 588 | 4,704 |
| Define token (supply 1,000,000,000) | `254a600c33baeff0307bceb4d1cbe0b4f771197514934c2c1c22033c64ed7de7` | 3778 | 21:51:41 UTC | 50.8 | 30,927 | 851 | 254,224 |
| Create batch of 3 schedules | `d8007e62d400bd83f202ff05acb9c3ced093a63ac2a9f3f5460c7cc531829266` | 3779 | 21:52:41 UTC | 51.3 | 163,553 | 1,620 | 1,321,384 |
| Public claim s1, 40,000, opening the holding | `fc4a9d877da4af60456fcf02ad54550842855f557c303d543c8a30daedd922f3` | 3781 | 21:56:35 UTC | 63.5 | 111,801 | 855 | 901,248 |
| Cancel s2, refund 188,251 | `36053a557ac7602e933c45887b4dd888bf318f292098f9bc0cae32c271f51c12` | 3782 | 21:57:35 UTC | 125.1 | 63,670 | 676 | 514,768 |

Public flows total: 3,015,144.

## Private claims (real proofs, CPU prover, RISC Zero r0vm 3.1.0)

| Step | Hash | Block | Block time | Proving + submit (s) | Send to inclusion (s) | Peak memory | gas_exec | gas_stor | Fee |
|---|---|---|---|---|---|---|---|---|---|
| Private claim s1, 50,000, opening the private holding | `502b0a472bb7c2eaeb979ff2fa85539a7f625d8f5a7169a76b629f447f3b5c5b` | 3807 | 22:23:35 UTC | 290.6 | 123.9 | 9.18 GiB | 480,970 | 236,856 | 5,742,608 |
| Private claim s3, 20,000 | `e07fbea07acde8f3851651107ce6be31d2004fd21a27de4893bd092a137f7a58` | 3810 | 22:27:35 UTC | 220.9 | 49.8 | 9.18 GiB | 459,152 | 235,994 | 5,561,168 |

`vv-bob-private` holds 70,000 after both claims (`veilvest token private-balance`).

What each private claim's transaction shows (raw `getTransaction` bytes, searched for each account id and amount):

- Visible: the beneficiary `vv-bob` (it signs and pays the fee in the clear), the schedule and its escrow,
  the token definition, both program ids, the amount (the schedule's `claimed` counter is public), and the
  one-time address credited: `D2p7DzBcwh4i4Tj2dBQh3QrqDzQWwkArNZhLBKPmP7RM` for the first claim,
  `CaGikh5YbPS63tNVGXXEaWrpgFveuucP59T9tZGYiKSN` for the second.
- Not visible: the id of `vv-bob-private` (`73wRVpvqzo3UL3UzgbDLMrs9iCA7PwjBnw95HptxyTUQ`), in neither transaction.
  The second transaction does not contain the first one-time address. `getAccount` returns nothing for
  either one-time address or for `vv-bob-private`.
