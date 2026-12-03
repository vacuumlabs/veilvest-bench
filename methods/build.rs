fn main() {
    // The guest embeds the token program's address (core/build.rs).
    println!("cargo:rerun-if-env-changed=VEILVEST_TOKEN_PROGRAM");
    risc0_build::embed_methods();
}
