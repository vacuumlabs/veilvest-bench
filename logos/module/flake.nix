{
  description = "veilvest_module: Logos core module for the Veilvest vesting program on LEZ";

  inputs = {
    # The same official builder and LEZ release as the official lez_core 0.8.0 module.
    logos-module-builder.url = "github:logos-co/logos-module-builder?rev=5f74cdb3cecacde054c68d72fcc0d2cfe2195900";
    lez-rust-overlay.url = "github:oxalica/rust-overlay/b2ccad3b67335d368eef49ec48b9c8166858e73d";
    logos-execution-zone = {
      url = "github:logos-blockchain/logos-execution-zone?ref=v0.4.1";
      inputs.rust-overlay.follows = "lez-rust-overlay";
    };
    # The repository root supplies veilvest_ffi (it path-depends on the bench's vesting_core).
    veilvest_bench.url = "path:../..";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
      externalLibInputs = {
        core_ffi = {
          input = inputs.logos-execution-zone;
          packages.default = "core";
        };
        veilvest_ffi = {
          input = inputs.veilvest_bench;
          packages.default = "veilvest_ffi";
        };
      };
      tests = {
        dir = ./tests;
        mockCLibs = [ "core_ffi" "veilvest_ffi" ];
      };
    };
}
