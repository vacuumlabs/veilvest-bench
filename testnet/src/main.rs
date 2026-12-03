//! `veilvest`: sends the vesting program's transactions to a LEZ chain through the LEZ wallet's
//! keys and fee handling. A demo client for the testnet, not the product's SDK.
//!
//! The wallet is the one `LEE_WALLET_HOME_DIR` names; its password comes from
//! `LEE_WALLET_PASSWORD` or a prompt. The programs' addresses and binaries come from a deployment
//! file that `deploy_testnet.sh` writes.

use std::{borrow::Cow, collections::BTreeSet, path::PathBuf, str::FromStr};

use anyhow::{anyhow, bail, ensure, Context as _, Result};
use clap::{Parser, Subcommand};
use common::HashType;
use lee::{privacy_preserving_transaction::circuit::ProgramCatalog, program::Program};
use lee_core::{account::AccountId, program::PdaSeed};
use serde::Deserialize;
use vesting_core::{seeds, CreatorState, Message, Schedule, ScheduleSpec, Shape, Timestamp};
use wallet::{
    account::AccountIdWithPrivacy, cli::CliAccountMention, AccountIdentity, AccountMention,
    AsyncDelivery, ExecutionFailureKind, WalletCore, WalletSequencerClient as _,
};

#[derive(Parser)]
struct Args {
    /// The deployment file: program addresses and binaries.
    #[arg(long, default_value = "deployment.json")]
    deployment: PathBuf,
    /// Simulates each transaction against the chain's state and prints its gas and fee; sends
    /// nothing and proves nothing.
    #[arg(long)]
    dry_run: bool,
    #[command(subcommand)]
    command: Command,
}

/// Needs no wallet and no deployment.
#[derive(Parser)]
enum Offline {
    /// Prints how many loader segments a program binary needs.
    Segments { bin: PathBuf },
    /// Prints a program binary's image id, as hex.
    ImageId { bin: PathBuf },
}

fn offline(command: Offline) -> Result<()> {
    match command {
        Offline::Segments { bin } => {
            let bytes = std::fs::read(&bin)?;
            let user_elf = risc0_binfmt::ProgramBinary::decode(&bytes)
                .map_err(|error| anyhow!("{error}"))?
                .user_elf;
            println!("{}", program_loader_core::segment_count(user_elf));
        }
        Offline::ImageId { bin } => {
            let program =
                Program::new(Cow::Owned(std::fs::read(&bin)?)).map_err(|error| anyhow!("{error:?}"))?;
            let id = program.id();
            println!("{}", hex::encode(id.iter().flat_map(|word| word.to_le_bytes()).collect::<Vec<u8>>()));
        }
    }
    Ok(())
}

#[derive(Subcommand)]
enum Command {
    /// Token program calls the demo needs.
    #[command(subcommand)]
    Token(TokenCommand),
    /// Opens a batch: an escrow funded from `source` and one schedule per row of `schedules`.
    ///
    /// A row is `beneficiary,total,shape,cancelable,transferable`. A shape is
    /// `linear:<start>:<end>`, `cliff:<start>:<cliff>:<end>` or `milestones:<a>/<b>/...`; a time
    /// is Unix milliseconds, `now`, or `now+<n><s|m|h|d>`.
    Create {
        #[arg(long)]
        creator: String,
        #[arg(long)]
        source: String,
        #[arg(long)]
        definition: String,
        #[arg(long)]
        schedules: PathBuf,
    },
    /// Claims from a schedule as its beneficiary: to a public holding, or to a private account at
    /// a fresh one-time address, proven locally.
    Claim {
        #[arg(long)]
        beneficiary: String,
        #[arg(long)]
        schedule: String,
        /// Base units, or `all` for everything claimable at the last block's time.
        #[arg(long)]
        amount: String,
        /// A public holding, or a private account of this wallet (`Private/<id>` or its label).
        #[arg(long)]
        to: String,
        /// Creates the destination's holding of this token in the same transaction.
        #[arg(long)]
        open: Option<String>,
    },
    /// Cancels a schedule as its cancel authority, splitting at `until` (default: 10 minutes
    /// after the last block). What has not vested by then goes back to the funding holding.
    Cancel {
        #[arg(long)]
        authority: String,
        #[arg(long)]
        schedule: String,
        #[arg(long)]
        until: Option<String>,
    },
    /// Prints a schedule and what is claimable at the last block's time.
    Show {
        #[arg(long)]
        schedule: String,
    },
    /// Prints the escrow and schedule addresses of a creator's batch.
    Addresses {
        #[arg(long)]
        creator: String,
        #[arg(long)]
        batch: u64,
        #[arg(long, default_value_t = 1)]
        count: u32,
    },
}

#[derive(Subcommand)]
enum TokenCommand {
    /// Creates a token whose whole supply goes to `holding`. Both accounts sign.
    Define {
        #[arg(long)]
        definition: String,
        #[arg(long)]
        holding: String,
        #[arg(long)]
        name: String,
        #[arg(long)]
        supply: u128,
    },
    /// Opens a public holding of a token. The holding signs.
    Open {
        #[arg(long)]
        holding: String,
        #[arg(long)]
        definition: String,
    },
    /// Prints a public holding's balance.
    Balance {
        #[arg(long)]
        holding: String,
    },
    /// Prints the token balance of a private account of this wallet, as the wallet last synced it.
    PrivateBalance {
        #[arg(long)]
        account: String,
    },
}

#[derive(Deserialize)]
struct Deployment {
    vesting: String,
    token: String,
    vesting_bin: PathBuf,
    token_bin: PathBuf,
}

struct Programs {
    vesting: AccountId,
    token: AccountId,
    catalog: ProgramCatalog,
}

impl Programs {
    fn load(path: &PathBuf) -> Result<Self> {
        let text = std::fs::read_to_string(path)
            .with_context(|| format!("reading the deployment file {}", path.display()))?;
        let deployment: Deployment = serde_json::from_str(&text)?;
        let dir = path.parent().unwrap_or(std::path::Path::new("."));
        let vesting = AccountId::from_str(&deployment.vesting)?;
        let token = AccountId::from_str(&deployment.token)?;
        let load = |bin: &PathBuf| -> Result<Program> {
            let bytes = std::fs::read(dir.join(bin))
                .with_context(|| format!("reading the program binary {}", bin.display()))?;
            Program::new(Cow::Owned(bytes)).map_err(|error| anyhow!("{error:?}"))
        };
        let catalog = [
            (vesting, load(&deployment.vesting_bin)?),
            (token, load(&deployment.token_bin)?),
        ]
        .into();
        Ok(Self {
            vesting,
            token,
            catalog,
        })
    }
}

type Wallet = WalletCore<sequencer_service_rpc::SequencerClient>;

#[tokio::main]
async fn main() -> Result<()> {
    if let Ok(command) = Offline::try_parse() {
        return offline(command);
    }
    let args = Args::parse();
    let programs = Programs::load(&args.deployment)?;
    let mut wallet = WalletCore::from_env().context("opening the wallet")?;
    wallet.set_dry_run(args.dry_run);
    match args.command {
        Command::Token(command) => token(&mut wallet, &programs, command).await,
        Command::Create {
            creator,
            source,
            definition,
            schedules,
        } => {
            let creator = public(&wallet, &creator)?;
            let source = public(&wallet, &source)?;
            let definition = public(&wallet, &definition)?;
            let now = last_block_time(&wallet).await?;
            let schedules = read_schedules(&wallet, &schedules, now)?;
            create(&mut wallet, &programs, creator, source, definition, schedules).await
        }
        Command::Claim {
            beneficiary,
            schedule,
            amount,
            to,
            open,
        } => {
            let beneficiary = public(&wallet, &beneficiary)?;
            let schedule = public(&wallet, &schedule)?;
            let to = account(&wallet, &to)?;
            let open = open.map(|definition| public(&wallet, &definition)).transpose()?;
            claim(&mut wallet, &programs, beneficiary, schedule, &amount, to, open).await
        }
        Command::Cancel {
            authority,
            schedule,
            until,
        } => {
            let authority = public(&wallet, &authority)?;
            let schedule = public(&wallet, &schedule)?;
            let now = last_block_time(&wallet).await?;
            let until = match until {
                Some(text) => time(&text, now)?,
                None => now + 600_000,
            };
            cancel(&mut wallet, &programs, authority, schedule, until).await
        }
        Command::Show { schedule } => {
            let id = public(&wallet, &schedule)?;
            let schedule = read_schedule(&wallet, &programs, id).await?;
            let now = last_block_time(&wallet).await?;
            let escrow = seeds::escrow_id(programs.vesting, schedule.creator, schedule.batch);
            println!("schedule      {id}");
            println!("escrow        {escrow}");
            println!("{schedule:#?}");
            println!("last block at {now}: vested {}, claimable {}", schedule.vested(now), schedule.claimable(now));
            Ok(())
        }
        Command::Addresses {
            creator,
            batch,
            count,
        } => {
            let creator = public(&wallet, &creator)?;
            println!("escrow    {}", seeds::escrow_id(programs.vesting, creator, batch));
            for index in 0..count {
                println!(
                    "schedule {index} {}",
                    seeds::schedule_id(programs.vesting, creator, batch, index)
                );
            }
            Ok(())
        }
    }
}

async fn token(wallet: &mut Wallet, programs: &Programs, command: TokenCommand) -> Result<()> {
    let token = programs.token;
    match command {
        TokenCommand::Define {
            definition,
            holding,
            name,
            supply,
        } => {
            let definition = public(wallet, &definition)?;
            let holding = public(wallet, &holding)?;
            let accounts = vec![signer(definition, token), signer(holding, token)];
            let message = token_core::Message::NewDefinition {
                name,
                total_supply: supply,
                mint_authority: None,
                holding,
            };
            send(wallet, programs, accounts, &message, false).await
        }
        TokenCommand::Open {
            holding,
            definition,
        } => {
            let holding = public(wallet, &holding)?;
            let definition = public(wallet, &definition)?;
            let accounts = vec![signer(holding, token), reader(definition, token)];
            let message = token_core::Message::InitializeHolding { definition };
            send(wallet, programs, accounts, &message, false).await
        }
        TokenCommand::PrivateBalance { account: name } => {
            let AccountIdWithPrivacy::Private(id) = account(wallet, &name)? else {
                bail!("{name} is not a private account");
            };
            let state = wallet
                .private_account_state(id)
                .ok_or_else(|| anyhow!("the wallet holds no state for {name}"))?
                .data
                .actor_state(token)
                .to_vec();
            match token_core::TokenState::decode(&state) {
                Some(token_core::TokenState::Holding(holding)) => println!("{}", holding.balance),
                None => println!("no holding"),
                Some(token_core::TokenState::Definition(_)) => bail!("a token definition"),
            }
            Ok(())
        }
        TokenCommand::Balance { holding } => {
            let holding = public(wallet, &holding)?;
            let state = actor_state(wallet, holding, token).await?;
            match token_core::TokenState::decode(&state) {
                Some(token_core::TokenState::Holding(holding)) => println!("{}", holding.balance),
                None => println!("no holding"),
                Some(token_core::TokenState::Definition(_)) => bail!("a token definition"),
            }
            Ok(())
        }
    }
}

async fn create(
    wallet: &mut Wallet,
    programs: &Programs,
    creator: AccountId,
    source: AccountId,
    definition: AccountId,
    schedules: Vec<ScheduleSpec>,
) -> Result<()> {
    let state = actor_state(wallet, creator, programs.vesting).await?;
    let batch = if state.is_empty() {
        0
    } else {
        borsh::from_slice::<CreatorState>(&state)?.next_batch
    };
    let mut accounts = vec![
        signer(creator, programs.vesting),
        signer(source, programs.token),
        reader(definition, programs.token),
        pda(programs.vesting, seeds::escrow(creator, batch), programs.token),
    ];
    for index in 0..u32::try_from(schedules.len())? {
        accounts.push(pda(
            programs.vesting,
            seeds::schedule(creator, batch, index),
            programs.vesting,
        ));
    }
    println!("batch {batch}, escrow {}", seeds::escrow_id(programs.vesting, creator, batch));
    for index in 0..u32::try_from(schedules.len())? {
        println!(
            "schedule {index} {}",
            seeds::schedule_id(programs.vesting, creator, batch, index)
        );
    }
    let message = Message::CreateBatch {
        token: definition,
        source,
        schedules,
    };
    send(wallet, programs, accounts, &message, false).await
}

async fn claim(
    wallet: &mut Wallet,
    programs: &Programs,
    beneficiary: AccountId,
    schedule_id: AccountId,
    amount: &str,
    to: AccountIdWithPrivacy,
    open: Option<AccountId>,
) -> Result<()> {
    let schedule = read_schedule(wallet, programs, schedule_id).await?;
    let as_of = last_block_time(wallet).await?;
    let amount = if amount == "all" {
        schedule.claimable(as_of)
    } else {
        amount.parse()?
    };
    ensure!(amount > 0, "nothing to claim at {as_of}");
    let escrow_seed = seeds::escrow(schedule.creator, schedule.batch);
    let mut accounts = vec![
        signer(beneficiary, programs.vesting),
        reader(schedule_id, programs.vesting),
        pda(programs.vesting, escrow_seed, programs.token),
    ];
    if let Some(definition) = open {
        accounts.push(reader(definition, programs.token));
    }
    let (destination, private) = match to {
        AccountIdWithPrivacy::Public(holding) => {
            if open.is_some() {
                accounts.push(signer(holding, programs.token));
            } else {
                accounts.push(reader(holding, programs.token));
            }
            (holding, false)
        }
        AccountIdWithPrivacy::Private(account) => {
            // The beneficiary signs anyway and pays the fee in the clear; a private payer would
            // need a native balance of its own.
            wallet.set_fee_params(wallet::FeeParams {
                payer: Some(AccountIdWithPrivacy::Public(beneficiary)),
                ..wallet::FeeParams::default()
            });
            // Declared for the wallet to see the payer's balance; no program gets its grant.
            accounts.push(
                AccountIdentity::Public(beneficiary)
                    .balance()
                    .without_authorization(),
            );
            // A fresh one-time address: the claim's public part names it, not the account.
            let opening: [u8; 32] = rand::random();
            accounts.push(AccountMention {
                identity: AccountIdentity::PrivateOwned(account),
                program_account_id: programs.token,
                authorizes: open.is_some(),
                address_openings: BTreeSet::from([opening]),
            });
            (account.blinded(&opening), true)
        }
    };
    println!("claiming {amount} as of {as_of} to {destination}");
    let message = Message::Claim {
        schedule: schedule_id,
        amount,
        as_of,
        to: destination,
        open_holding: open,
    };
    send(wallet, programs, accounts, &message, private).await
}

async fn cancel(
    wallet: &mut Wallet,
    programs: &Programs,
    authority: AccountId,
    schedule_id: AccountId,
    until: Timestamp,
) -> Result<()> {
    let schedule = read_schedule(wallet, programs, schedule_id).await?;
    let accounts = vec![
        signer(authority, programs.vesting),
        reader(schedule_id, programs.vesting),
        pda(
            programs.vesting,
            seeds::escrow(schedule.creator, schedule.batch),
            programs.token,
        ),
        reader(schedule.source, programs.token),
    ];
    println!("cancelling at {until}: {} stays vested", schedule.vested(until).max(schedule.claimed));
    let message = Message::Cancel {
        schedule: schedule_id,
        until,
    };
    send(wallet, programs, accounts, &message, false).await
}

/// Sends a transaction rooted at the first account, waits for its block, and prints its receipt.
async fn send(
    wallet: &mut Wallet,
    programs: &Programs,
    accounts: Vec<AccountMention>,
    message: &impl borsh::BorshSerialize,
    private: bool,
) -> Result<()> {
    let started = std::time::Instant::now();
    let result = wallet
        .send_tx(
            accounts,
            0,
            borsh::to_vec(message)?,
            &programs.catalog,
            None,
            AsyncDelivery::default(),
        )
        .await;
    let (hash, _) = match result {
        Err(ExecutionFailureKind::DryRun(report)) => {
            print!("{report}");
            return Ok(());
        }
        other => other.map_err(|error| anyhow!("{error}"))?,
    };
    let sent = started.elapsed();
    println!("sent {hash} after {:.1} s", sent.as_secs_f64());
    let (_, block) = wallet.poll_transaction(hash).await?;
    report(wallet, hash, block, started).await?;
    if private {
        wallet.sync_to_latest_block().await?;
        wallet.store_persistent_data()?;
    }
    Ok(())
}

async fn report(
    wallet: &Wallet,
    hash: HashType,
    block: u64,
    started: std::time::Instant,
) -> Result<()> {
    let receipt = wallet
        .client_owned()
        .get_transaction_receipt(hash)
        .await
        .map_err(|error| anyhow!("{error:?}"))?
        .ok_or_else(|| anyhow!("{hash} has no receipt"))?;
    let block_time = wallet
        .get_block(block)
        .await?
        .map(|block| block.header.timestamp);
    println!(
        "included in block {block} (time {}) after {:.1} s: {}",
        block_time.map_or_else(|| "?".to_owned(), |time| time.to_string()),
        started.elapsed().as_secs_f64(),
        if receipt.success { "applied" } else { "REVERTED, fee charged" }
    );
    println!(
        "fee: gas_exec {} gas_stor {} fee_base {} tip {} refund {}",
        receipt.fee.gas_exec, receipt.fee.gas_stor, receipt.fee.fee_base, receipt.fee.tip, receipt.fee.refund
    );
    ensure!(receipt.success, "the transaction reverted");
    Ok(())
}

// ---- accounts ----

fn signer(account: AccountId, program: AccountId) -> AccountMention {
    AccountIdentity::Public(account).select_program_actor_state(program)
}

fn reader(account: AccountId, program: AccountId) -> AccountMention {
    AccountIdentity::PublicNoSign(account).select_program_actor_state(program)
}

/// A public PDA of `owner`, admitted by its seed, at `program`'s actor.
fn pda(owner: AccountId, seed: PdaSeed, program: AccountId) -> AccountMention {
    AccountIdentity::PublicPda {
        program: owner,
        seed,
    }
    .select_program_actor_state(program)
    .without_authorization()
}

fn account(wallet: &Wallet, text: &str) -> Result<AccountIdWithPrivacy> {
    if let Ok(id) = AccountId::from_str(text) {
        return Ok(AccountIdWithPrivacy::Public(id));
    }
    let Ok(mention) = CliAccountMention::from_str(text);
    mention.resolve(wallet.storage())
}

fn public(wallet: &Wallet, text: &str) -> Result<AccountId> {
    match account(wallet, text)? {
        AccountIdWithPrivacy::Public(id) => Ok(id),
        AccountIdWithPrivacy::Private(_) => bail!("{text} is a private account; a public one is needed"),
    }
}

async fn actor_state(wallet: &Wallet, account: AccountId, program: AccountId) -> Result<Vec<u8>> {
    Ok(wallet
        .get_account_public(account)
        .await?
        .map(|account| account.data.actor_state(program).to_vec())
        .unwrap_or_default())
}

async fn read_schedule(wallet: &Wallet, programs: &Programs, id: AccountId) -> Result<Schedule> {
    let state = actor_state(wallet, id, programs.vesting).await?;
    ensure!(!state.is_empty(), "no schedule at {id}");
    Ok(borsh::from_slice(&state)?)
}

async fn last_block_time(wallet: &Wallet) -> Result<Timestamp> {
    let id = wallet.get_last_block_id().await?;
    let block = wallet
        .get_block(id)
        .await?
        .ok_or_else(|| anyhow!("block {id} not found"))?;
    Ok(block.header.timestamp)
}

// ---- schedules ----

fn read_schedules(wallet: &Wallet, path: &PathBuf, now: Timestamp) -> Result<Vec<ScheduleSpec>> {
    let text = std::fs::read_to_string(path)?;
    text.lines()
        .map(str::trim)
        .filter(|line| !line.is_empty() && !line.starts_with('#'))
        .map(|line| {
            let fields: Vec<&str> = line.split(',').map(str::trim).collect();
            let [beneficiary, total, shape, cancelable, transferable] = fields[..] else {
                bail!("{line:?}: expected beneficiary,total,shape,cancelable,transferable");
            };
            let total: u128 = total.parse()?;
            Ok(ScheduleSpec {
                beneficiary: public(wallet, beneficiary)?,
                total,
                shape: parse_shape(shape, now)?,
                cancelable: cancelable.parse()?,
                transferable: transferable.parse()?,
                cancel_authority: None,
                milestone_authority: None,
            })
        })
        .collect()
}

fn parse_shape(text: &str, now: Timestamp) -> Result<Shape> {
    let parts: Vec<&str> = text.split(':').collect();
    Ok(match parts[..] {
        ["linear", start, end] => Shape::Linear {
            start: time(start, now)?,
            end: time(end, now)?,
        },
        ["cliff", start, cliff, end] => Shape::CliffLinear {
            start: time(start, now)?,
            cliff: time(cliff, now)?,
            end: time(end, now)?,
        },
        ["milestones", tranches] => Shape::Milestones {
            tranches: tranches
                .split('/')
                .map(str::parse)
                .collect::<Result<_, _>>()?,
            signalled: 0,
        },
        _ => bail!("{text:?} is not a shape"),
    })
}

/// Unix milliseconds, `now`, or `now+<n><s|m|h|d>`; `now` is the last block's time.
fn time(text: &str, now: Timestamp) -> Result<Timestamp> {
    if text == "now" {
        return Ok(now);
    }
    if let Some(offset) = text.strip_prefix("now+") {
        let (number, unit) = offset.split_at(offset.len() - 1);
        let unit: u64 = match unit {
            "s" => 1_000,
            "m" => 60_000,
            "h" => 3_600_000,
            "d" => 86_400_000,
            _ => bail!("{text:?}: the unit is s, m, h or d"),
        };
        return Ok(now + number.parse::<u64>()? * unit);
    }
    Ok(text.parse()?)
}
