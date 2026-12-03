#!/usr/bin/env bash
# Deploys the token program and the vesting program, both immutable, to the chain the wallet
# points at, and writes <out>/deployment.json for the `veilvest` client.
#
#   testnet/deploy.sh <payer> [<out dir>]
#
# <payer> is a funded public account of the wallet (label or id). The wallet is the one
# LEE_WALLET_HOME_DIR names; it reads its password from LEE_WALLET_PASSWORD or asks for it.
# Every run creates fresh header and segment accounts, so after a chain reset it simply runs again.
set -euo pipefail

payer=${1:?usage: deploy.sh <payer> [<out dir>]}
bench=$(cd "$(dirname "$0")/.." && pwd)
tag=$(date -u +%Y%m%d-%H%M%S)
out=${2:-$bench/testnet/deployments/$tag}
client=$bench/testnet/target/release/veilvest
guests=$bench/target/riscv-guest
mkdir -p "$out"

: "${LEE_WALLET_HOME_DIR:?set LEE_WALLET_HOME_DIR to the wallet directory}"
sequencer=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sequencer"]["sequencer_addr"])' \
  "$LEE_WALLET_HOME_DIR/wallet_config.json")
echo "deploying to $sequencer as run $tag; records in $out"

rpc() {
  curl -s -m 30 -X POST "$sequencer" -H 'content-type: application/json' \
    -d "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"$1\",\"params\":${2:-[]}}" |
    python3 -c 'import json,sys; print(json.load(sys.stdin)["result"])'
}

hex_of() {
  python3 -c '
import sys
alphabet = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz"
n = 0
for c in sys.argv[1]:
    n = n * 58 + alphabet.index(c)
print(n.to_bytes(32, "big").hex())' "$1"
}

new_account() {
  wallet account new public --label "$1" >/dev/null
  wallet account id --account-id "$1"
}

# deploy <name> <bin>: prints the header's account id
deploy() {
  local name=$1 bin=$2 count segments=() header
  count=$("$client" segments "$bin")
  header=$(new_account "vv-$tag-$name")
  for i in $(seq 1 "$count"); do
    new_account "vv-$tag-$name-seg$i" >/dev/null
    segments+=("vv-$tag-$name-seg$i")
  done
  echo "$name: $(stat -c %s "$bin") bytes, $count segments, header $header" >&2
  # The wallet prints each transaction in full; the log keeps it, the terminal gets the hashes.
  wallet program-loader deploy --elf "$bin" --header "vv-$tag-$name" --segments "${segments[@]}" \
    --immutable --payer "$payer" >"$out/$name-deploy.log" 2>&1 ||
    { tail -c 2000 "$out/$name-deploy.log" >&2; exit 1; }
  grep -E 'Transaction hash|included in block' "$out/$name-deploy.log" >&2
  echo "$header"
}

cd "$bench"
echo "building the token guest" >&2
cargo build -q --release -p token-methods
cp "$guests/token-methods/token-guest/riscv32im-risc0-zkvm-elf/release/token.bin" "$out/token.bin"
token=$(deploy token "$out/token.bin")
[ -n "$token" ] || { echo "no token program address" >&2; exit 1; }

echo "building the vesting guest for token program $token" >&2
VEILVEST_TOKEN_PROGRAM=$(hex_of "$token") cargo build -q --release -p vesting-methods
cp "$guests/vesting-methods/vesting-guest/riscv32im-risc0-zkvm-elf/release/vesting.bin" "$out/vesting.bin"
vesting=$(deploy vesting "$out/vesting.bin")

source=$(git rev-parse HEAD)
git diff --quiet HEAD -- . ':!testnet' || source="$source+changes"
DEPLOYMENT_FIELDS=$(printf '%s\n' \
  "sequencer=$sequencer" "zone=$(rpc getZoneId)" "deployed_at=$tag" \
  "last_block=$(rpc getLastBlockId)" "source=$source" \
  "token=$token" "token_image_id=$("$client" image-id "$out/token.bin")" "token_bin=token.bin" \
  "vesting=$vesting" "vesting_image_id=$("$client" image-id "$out/vesting.bin")" \
  "vesting_bin=vesting.bin") \
  python3 -c '
import json, os, sys
fields = dict(line.split("=", 1) for line in os.environ["DEPLOYMENT_FIELDS"].splitlines())
json.dump(fields, open(sys.argv[1], "w"), indent=2)' "$out/deployment.json"
cat "$out/deployment.json"
