//! Both guests within the limits LEZ's program loader enforces when a program is deployed.

use program_loader_core::{
    loadable_memory, segment_count, MAX_LOADABLE_MEMORY, MAX_LOAD_SEGMENTS, MAX_PROGRAM_SEGMENTS,
};

fn fits(name: &str, binary: &[u8]) {
    let user_elf = risc0_binfmt::ProgramBinary::decode(binary)
        .expect("a RISC Zero program binary")
        .user_elf;
    let (load_segments, memory) = loadable_memory(user_elf).expect("its ELF32 headers parse");
    let chain = segment_count(user_elf);
    println!(
        "{name}: {} bytes, {chain} loader segments, {load_segments} PT_LOAD, {memory} bytes of memory",
        user_elf.len()
    );
    assert!(chain <= MAX_PROGRAM_SEGMENTS, "{name}: too many loader segments");
    assert!(load_segments <= MAX_LOAD_SEGMENTS, "{name}: too many PT_LOAD segments");
    assert!(memory <= MAX_LOADABLE_MEMORY, "{name}: too much loadable memory");
}

#[test]
fn the_vesting_guest_can_be_deployed() {
    fits("vesting", vesting_methods::VESTING_ELF);
}

#[test]
fn the_token_guest_can_be_deployed() {
    fits("token", token_methods::TOKEN_ELF);
}
