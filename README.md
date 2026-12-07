# qnx-ipc-kit

**Scaffold, build, boot and bench a QNX native message-passing service in
QEMU — from one host CLI.**

`qnx-ipc-kit` is a host-side tool (Python standard library only, no
dependencies) for QNX SDP 8.0. It cross-compiles a small
`ChannelCreate`/`MsgReceive`/`MsgReply` server and a `ConnectAttach`/
`MsgSend` client with the SDP's `qcc`, builds a bootable QEMU image with
`mkqnximage`, boots it under `qemu-system-x86_64` with user-mode
networking, and measures the IPC round-trip latency of the service
(min / p50 / p99 / max / mean + histogram, as text and JSON).

It ships with a codelab, **Your first QNX message-passing service**
(`codelab/index.md`), that walks through the same loop step by step.

Built for the QNX Global Hackathon (Devpost), category **Developer
Tooling & Host Tools**. It also targets the **Best Use of QNX-specific
Technologies** bonus (native Neutrino message passing: `name_attach`,
`name_open`, `MsgSend`, `MsgReceive`, `MsgReply`) and the **Best
Codelab/Tutorial** bonus.

## Quickstart

```bash
# 1. Prerequisites: QNX SDP 8.0 installed in ~/qnx800 (free
#    non-commercial licence via QNX Everywhere), QEMU on the host.
./qnx-ipc-kit doctor

# 2. Build the demo and the QEMU image (first run only)
./qnx-ipc-kit build

# 3. Boot the image and wait for SSH (fixes up sshd automatically)
./qnx-ipc-kit run

# 4. Measure IPC round-trip latency (1000 rounds by default)
./qnx-ipc-kit bench -n 1000

# No SDP? The host-side simulator exercises the same report format:
./qnx-ipc-kit sim -n 1000
```

## Commands

| Command | What it does |
| --- | --- |
| `doctor` | Checks SDP, `qcc`, `mkqnximage`, QEMU, ssh/scp, licence, disk, RAM |
| `new <name>` | Scaffolds a message-passing project (server.c, client.c, Makefile) |
| `build [--image-dir DIR]` | Cross-compiles the demo, builds the QEMU image (+ sshd-auth fix) |
| `run [--image-dir DIR]` | Boots QEMU (user networking, host port 2222 -> guest sshd), waits for SSH |
| `bench [-n N] [--json FILE]` | Runs the server + bench client in the guest, prints latency stats |
| `sim [-n N] [--json FILE]` | Host-only socketpair latency sim, same JSON schema (no SDP needed) |
| `stop`, `status` | Manage the QEMU guest |

Environment overrides: `QNX_IPC_KIT_SDP` (default `~/qnx800`),
`QNX_IPC_KIT_VM_DIR` (default `~/.qnx-ipc-kit/vm`),
`QNX_IPC_KIT_PORT` (default `2222`), `QNX_IPC_KIT_RAM` (default `384M`).

## What the demo does

- **ipc-server** registers the name `ipc-kit` with the QNX name service
  (`name_attach`) and answers `{a, b}` with `{a + b}` via `MsgReply`.
  A request of `{-1, -1}` makes it reply once and exit.
- **ipc-client** attaches with `name_open`, sends one request, or (with
  `-n N`) runs N round-trips, timing each with
  `clock_gettime(CLOCK_MONOTONIC)` around `MsgSend`, and prints latency
  statistics. Both processes run at fixed FIFO priority 10 (`SchedSet`,
  `SCHED_FIFO`) so numbers are stable within a setup.

## Measured results (7 Dec 2026, real QEMU runs)

Setup: QNX SDP 8.0.0, QEMU 8.2.2 (TCG, no KVM), guest 256 MB,
`./qnx-ipc-kit bench -n 1000` (1000 round-trips, microseconds).

| Run | min | p50 | p99 | max | mean | <100 us |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | 54.99 | 58.50 | 103.36 | 512.88 | 61.60 | 988/1000 |
| 2 (busy host) | 50.51 | 72.73 | 2883.77 | 7989.83 | 171.07 | 829/1000 |

The median is stable (~59–73 us); the tail moves with host load —
that is the emulation talking, not the IPC path. Full JSON reports:
`bench-20261207-1000.json`, `bench-20261207-1000-run2.json`.

## Reading the numbers honestly

QEMU without KVM is software emulation (TCG). The bench numbers are
**only comparable within the same setup** — use them to compare two
builds or two servers on the same host, never as absolute real-time
figures. The tool prints this caveat with every bench run, and the
codelab explains why.

## QNX technologies used

| Technology | Where |
| --- | --- |
| QNX SDP 8.0, `qcc -Vgcc_ntox86_64` | `ipc/Makefile`, `qnx-ipc-kit build` |
| `mkqnximage --type=qemu --arch=x86_64` | `qnx-ipc-kit build` |
| Neutrino message passing (`name_attach`, `name_open`, `MsgSend`, `MsgReceive`, `MsgReply`, `MsgError`) | `ipc/server.c`, `ipc/client.c` |
| `SchedSet` (`SCHED_FIFO` priorities) | `ipc/server.c`, `ipc/client.c` |
| QEMU user networking + serial console | `qnx-ipc-kit run` (host port 2222 -> guest sshd) |

## Repository layout

```
qnx-ipc-kit
  qnx-ipc-kit        the CLI (Python stdlib, executable)
  ipc/               server.c, client.c, Makefile (qcc)
  scripts/           install-sdp.sh (unattended SDP install helper)
  codelab/           Your first QNX message-passing service (GitHub Pages)
  tests/             host-side tests (no SDP needed)
```

## Licence

MIT — see `LICENSE`.
