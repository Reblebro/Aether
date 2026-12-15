#!/usr/bin/env bash
# Run only on a disposable Linux test host with sudo, OpenSSL and iproute2.
set -euo pipefail
host="omnih-$$"; router="omnir-$$"; guest="omnig-$$"
cleanup() { for ns in "$host" "$router" "$guest"; do sudo ip netns del "$ns" 2>/dev/null || :; done; }
trap cleanup EXIT
for ns in "$host" "$router" "$guest"; do
  sudo ip netns add "$ns"
  sudo ip -n "$ns" link set lo up
done
sudo ip link add oh0 netns "$host" type veth peer name or0 netns "$router"
sudo ip link add og0 netns "$guest" type veth peer name or1 netns "$router"
for spec in "$host oh0 2600:1000:1::2" "$router or0 2600:1000:1::1" \
  "$guest og0 2600:1000:2::2" "$router or1 2600:1000:2::1"; do
  read -r ns dev addr <<< "$spec"
  sudo ip -n "$ns" link set "$dev" up
  sudo ip -n "$ns" addr add "$addr/64" dev "$dev" nodad
done
sudo ip netns exec "$router" sysctl -qw net.ipv6.conf.all.forwarding=1
sudo ip -n "$host" -6 route add 2600:1000:2::/64 via 2600:1000:1::1 dev oh0
sudo ip -n "$guest" -6 route add 2600:1000:1::/64 via 2600:1000:2::1 dev og0
cd "$(dirname "$0")"
OMNI_TEST_HOST_NS="$host" OMNI_TEST_GUEST_NS="$guest" python3 -m unittest -v test_omnilink
