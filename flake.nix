{
  description = "veilvest-bench: the Veilvest vesting bench and its Logos client preview";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-unstable";
    flake-utils.url = "github:numtide/flake-utils";
    crane.url = "github:ipetkov/crane";
    rust-overlay = {
      url = "github:oxalica/rust-overlay";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };

  outputs =
    { nixpkgs, flake-utils, crane, rust-overlay, ... }:
    flake-utils.lib.eachDefaultSystem (
      system:
      let
        pkgs = import nixpkgs {
          inherit system;
          overlays = [ rust-overlay.overlays.default ];
        };
        rustToolchain = pkgs.rust-bin.fromRustupToolchainFile ./rust-toolchain.toml;
        craneLib = (crane.mkLib pkgs).overrideToolchain rustToolchain;
        src = craneLib.cleanCargoSource ./.;
        commonArgs = {
          inherit src;
          strictDeps = true;
          pname = "veilvest_ffi";
          version = "0.1.0";
          cargoExtraArgs = "-p veilvest_ffi";
          # The tests read the deployed binaries; they run with `cargo test -p veilvest_ffi`.
          doCheck = false;
        };
        veilvestFfi = craneLib.buildPackage (
          commonArgs
          // {
            cargoArtifacts = craneLib.buildDepsOnly commonArgs;
            # cbindgen writes the header from build.rs.
            postInstall = ''
              mkdir -p $out/include
              cp logos/module/ffi/include/veilvest_ffi.h $out/include/
            '';
          }
        );
      in
      {
        packages.default = veilvestFfi;
        packages.veilvest_ffi = veilvestFfi;
      }
    );
}
