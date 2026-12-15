# Across Networks preview

OmniLink can use the same pinned, direct TLS connection for Aether chat and
the !Scale co-op lab on different networks. It neither discovers other players
nor forwards ports automatically.

* Default: private IPv4 on the same LAN, as before.
* Across networks: both people have working IPv6 and the host's firewall
  permits a TCP port to the host's global IPv6 address. Use a dedicated chosen
  port and close inbound access when finished. Or use an existing private mesh
  with a 100.64/10 IPv4 address or fd7a:115c:a1e0::/48 IPv6 address shared with
  the other player. OmniLink does not add anyone to a mesh. A mesh can relay
  its own encrypted packets; OmniLink cannot promise its underlying path is
  physically direct.
* Share the one-time invite privately. It includes the endpoint, token and
  certificate fingerprint. Do not post it publicly. It expires after three
  minutes if unused and is discarded after one successful connection.
* A routed invite uses omni2. Both players need the updated client. The host
  listener binds only the exact address selected and closes on connection
  or expiry. Chat is independent of whether !Scale is open.
* If neither the IPv6 nor the private-mesh path is already reachable, this
  build cannot connect those networks. No public matchmaking, TURN service,
  phone number, automatic renewal, or router changes are included.

CLI host (substitute your own reachable address and available port):

    python3 omnilink.py host --network routed --ip MESH_OR_GLOBAL_IPV6 --port 43800 --session-dir "$HOME/omni-host"

Same join command as LAN (`--invite-stdin`). For the game, use the same
session directory with !Scale's peer lab. It is not campaign multiplayer.
