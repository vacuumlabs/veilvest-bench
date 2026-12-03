//! Writes the token program's address. `VEILVEST_TOKEN_PROGRAM` (64 hex digits) sets it for a
//! deployment; without it, it is the address the tests deploy the token program at.

use std::{env, fs, path::Path};

const VAR: &str = "VEILVEST_TOKEN_PROGRAM";

fn main() {
    println!("cargo:rerun-if-env-changed={VAR}");
    let bytes: [u8; 32] = match env::var(VAR) {
        Ok(hex) => {
            let hex = hex.trim().trim_start_matches("0x");
            assert!(hex.len() == 64, "{VAR} must be 64 hex digits");
            std::array::from_fn(|i| {
                u8::from_str_radix(&hex[2 * i..2 * i + 2], 16)
                    .unwrap_or_else(|_| panic!("{VAR} must be 64 hex digits"))
            })
        }
        Err(_) => [0xa2; 32],
    };
    let out = Path::new(&env::var("OUT_DIR").expect("cargo sets OUT_DIR")).join("token_program.rs");
    fs::write(out, format!("{bytes:?}")).expect("OUT_DIR is writable");
}
