# Empires Server Node

A standalone TLS lobby and authoritative game server, optionally attached to a
seed that routes requests and game snapshots between nodes. The same process can
host its own rooms and route traffic for rooms on another node. Gameplay, lobby
and federation share encrypted TLS streams; no UDP or plaintext listener is used.

## Standalone

From the repository root:

```sh
examples/Empires-Server-Node/tests/generate-dev-certs.sh
./build/linux-release/demi serve --project examples/Empires-Server-Node
```

The default listener is TCP 39430. The default certificate/key paths resolve below
this project at `certs/server.crt` and `certs/server.key`. Existing identities are
not overwritten by the certificate script. The generated self-signed identity is
for localhost development and expires after 30 days.

Clients use the public certificate through `EMPIRE_TRUST`; the server key is never
copied to the client or committed. Missing/invalid security configuration closes
startup rather than opening an unencrypted transport.

## Seed and leaf nodes

Set `EMPIRE_MESH_TOKEN` to the same operator-provided secret of at least 16 characters
in each node's environment. Keep it out of source and command output.

```sh
# Seed terminal, with EMPIRE_MESH_TOKEN already exported:
EMPIRE_NODE_ID=seed EMPIRE_NODE_NAME="Seed node" EMPIRE_LOBBY_PORT=39430 \
  ./build/linux-release/demi serve --project examples/Empires-Server-Node

# Leaf terminal, with the same EMPIRE_MESH_TOKEN exported:
EMPIRE_NODE_ID=leaf EMPIRE_NODE_NAME="Leaf node" EMPIRE_LOBBY_PORT=39432 \
EMPIRE_SEED_HOST=127.0.0.1 EMPIRE_SEED_PORT=39430 \
  ./build/linux-release/demi serve --project examples/Empires-Server-Node
```

A client can connect to either address, browse the directory and select the node
that owns its room. A client on another leaf can join that same room through the
seed. Connections remain on their chosen gateway; the hub proxies requests and
snapshots over TLS. Leaf disconnection removes its directory entries. Dropped
human seats in a continuing match become AI; empty rooms are removed.

This is a bounded seed/leaf topology, with up to seven leaves per seed. It is not
a general peer mesh, persistent account service, or automatic process scheduler.
A node permits 16 rooms and 64 TLS connections, including federation connections.
Rooms support six humans and reject a seventh. Starting fills unoccupied seats
with AI so every selected map can run a six-empire match.

| Environment | Default | Purpose |
| --- | --- | --- |
| `EMPIRE_NODE_ID` | `standalone` | Unique letters/digits/underscore/hyphen ID |
| `EMPIRE_NODE_NAME` | `Frontier node` | Directory display name |
| `EMPIRE_LOBBY_PORT` | `39430` | TLS listener |
| `EMPIRE_CERT` | `certs/server.crt` | Server certificate chain |
| `EMPIRE_KEY` | `certs/server.key` | Server private key |
| `EMPIRE_TRUST` | certificate path | Trusted CA/certificate for the leaf's upstream connection |
| `EMPIRE_SERVER_NAME` | `localhost` | Verified upstream certificate name |
| `EMPIRE_MESH_TOKEN` | empty | Required shared secret for federation |
| `EMPIRE_SEED_HOST` | unset | Omitting this selects standalone/seed operation |
| `EMPIRE_SEED_PORT` | `39430` | Upstream TLS port |

Use operator-issued identities and matching certificate names for deployment.
Private rooms use salted PBKDF2 hashes. Client identities are assigned by the
connected gateway; commands cannot claim another seat. The room host alone starts
a match. Server rules validate costs, ownership, terrain, routes, production,
population and combat before mutating state. Connections have bounded message
sizes/rates, and TLS send backpressure disconnects stalled recipients.

## Qualification

```sh
python examples/Empires-Server-Node/tests/run_cluster_test.py
# Or choose an engine build and persistent artifact directory:
python examples/Empires-Server-Node/tests/run_cluster_test.py \
  --binary build/linux-debug/demi --artifacts "$HOME/.local/state/demi-engine/benchmarks/empires/custom-run"
```

The runner creates its own short-lived development identity, starts standalone,
seed and two leaves, and uses real verified TLS clients. It tests certificate-name
rejection, private-room passwords, start authority, shared snapshots, ownership
rejection, Builder construction, disconnect-to-AI, cross-node routing and removal
of a failed node. It also runs the native client lobby E2E. Child processes are
cleaned up even when a check fails. Logs and certificates remain in the persistent
artifact directory; they are not release package inputs.

Shared source modules `hex.lua`, `maps.lua`, `catalog.lua`, `simulation.lua`, `construction.lua`, `snapshots.lua` and `ai.lua` are
mirrored verbatim from the client project so either example is self-contained.
Keep those seven copies identical. Room creation accepts map IDs 1001–1005;
an unknown map is rejected. Snapshots include authoritative continuous actor
height as well as map identity, so routed clients render the same terrain and climbs.
The cluster matrix exercises all five maps with six real TLS clients and rejects
invalid maps and a seventh player. Large snapshots are sent as `snapshot_page`
messages, each with at most 64 actors and the same map/tick identity. Clients publish
only complete ticks. The enlarged maps give a conservative finite-map transport
bound of 5,689 actors across at most 359 pages including AI route spillover; this is a wire bound, not a population allowance.
Directory entries carry a player count instead of repeated member lists, keeping
the seed/leaf directory bounded when rooms have six members.
Gameplay remains in Lua; the engine owns TLS,
certificate verification, framing, rendering, model import and native services.
