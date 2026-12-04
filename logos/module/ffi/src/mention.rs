//! How a transaction mentions an account, in the JSON the C++ module turns into `FfiAccountMention`.

use lee_core::{account::AccountId, program::PdaSeed};
use serde::Serialize;

/// The native token program's address: the actor state holding an account's own balance.
pub const NATIVE_PROGRAM: AccountId = AccountId::new([0; 32]);

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum Kind {
    /// A public account of the wallet, which signs when `authorizes`.
    Public,
    /// A public account mentioned without signing.
    PublicNoSign,
    /// A public account derived from `pda_authority` and `pda_seed_hex`.
    PublicPda,
    /// One of the wallet's private accounts.
    PrivateOwned,
}

#[derive(Debug, Clone, Serialize)]
pub struct Mention {
    pub kind: Kind,
    pub account_id: String,
    /// The program whose actor state on the account the transaction uses.
    pub program: String,
    pub authorizes: bool,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pda_authority: Option<String>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub pda_seed_hex: Option<String>,
    #[serde(skip_serializing_if = "Vec::is_empty")]
    pub openings_hex: Vec<String>,
}

impl Mention {
    fn new(kind: Kind, account: AccountId, program: AccountId, authorizes: bool) -> Self {
        Self {
            kind,
            account_id: account.to_string(),
            program: program.to_string(),
            authorizes,
            pda_authority: None,
            pda_seed_hex: None,
            openings_hex: Vec::new(),
        }
    }

    pub fn signer(account: AccountId, program: AccountId) -> Self {
        Self::new(Kind::Public, account, program, true)
    }

    pub fn reader(account: AccountId, program: AccountId) -> Self {
        Self::new(Kind::PublicNoSign, account, program, false)
    }

    /// A public PDA of `owner`, admitted by its seed, at `program`'s actor; never authorizing.
    pub fn pda(owner: AccountId, seed: PdaSeed, program: AccountId) -> Self {
        let mut mention = Self::new(Kind::PublicPda, AccountId::for_public_pda(&owner, &seed), program, false);
        mention.pda_authority = Some(owner.to_string());
        mention.pda_seed_hex = Some(hex::encode(seed.as_bytes()));
        mention
    }

    /// A public account's own balance, declared without authorization.
    pub fn balance(account: AccountId) -> Self {
        Self::new(Kind::Public, account, NATIVE_PROGRAM, false)
    }

    /// One of the wallet's private accounts, paid at the one-time address `opening` yields.
    pub fn private(account: AccountId, program: AccountId, authorizes: bool, opening: [u8; 32]) -> Self {
        let mut mention = Self::new(Kind::PrivateOwned, account, program, authorizes);
        mention.openings_hex = vec![hex::encode(opening)];
        mention
    }
}
