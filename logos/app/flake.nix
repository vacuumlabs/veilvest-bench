{
  description = "veilvest_ui: Logos UI app for the Veilvest vesting program on LEZ (preview)";

  inputs = {
    # The same official builder as veilvest_module.
    logos-module-builder.url = "github:logos-co/logos-module-builder?rev=5f74cdb3cecacde054c68d72fcc0d2cfe2195900";
    # The core module, resolved as the metadata.json `veilvest_module` dependency.
    veilvest_module.url = "path:../module";
  };

  outputs = inputs@{ logos-module-builder, ... }:
    logos-module-builder.lib.mkLogosQmlModule {
      src = ./.;
      configFile = ./metadata.json;
      flakeInputs = inputs;
    };
}
