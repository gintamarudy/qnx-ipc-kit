# Your first QNX message-passing service

*A 30-minute codelab for the QNX Global Hackathon. You will build a tiny
add-service with QNX native message passing, boot it in QEMU, and measure
its round-trip latency — with nothing but a free QNX Everywhere licence,
the QNX SDP 8.0 toolchain, and this repository's `qnx-ipc-kit` CLI.*

**What you will learn:** `ChannelCreate` / `MsgReceive` / `MsgReply` on
the server side, `ConnectAttach` / `MsgSend` on the client side, how the
QNX name service (`name_attach` / `name_open`) connects them, and how to
read latency numbers honestly on an emulated target.

**What you need:** a Linux host, a free non-commercial QNX SDP 8.0
licence (QNX Everywhere), QNX SDP 8.0 installed in `~/qnx800`,
`qemu-system-x86_64`, and a clone of this repository. No target hardware.

---

## 0. How QNX message passing works (2 minutes)

QNX is a microkernel: drivers, filesystems and your services are ordinary
processes. They talk through **message passing**, the kernel primitive
everything else is built on:

```
client process                  server process
     |                                |
     |  MsgSend(coid, req, rep)       |  name_attach("ipc-kit")
     | -----------------------------> |  MsgReceive(chid, &req)
     |                                |  ... compute ...
     |  rep = { a + b }               |  MsgReply(rcvid, EOK, &rep)
     | <----------------------------- |
```

- A server creates a **channel** (`ChannelCreate`, or `name_attach`,
  which creates a channel and publishes it under a name).
- A client **connects** to it (`ConnectAttach` to a pid+channel, or
  `name_open` to look the name up) and gets a connection id.
- `MsgSend` blocks the client until the server replies; the server is
  unblocked by `MsgReceive` and answers with `MsgReply`. The kernel
  copies the message — no shared memory, no sockets, no broker.

That is the whole API surface for this codelab: six calls.

## 1. Check your tools (2 minutes)

```bash
./qnx-ipc-kit doctor
```

You should see `PASS` for the SDP install, `qcc`, `mkqnximage`, QEMU,
and the licence. If anything says `FAIL`, fix that line before going
on — every later step assumes the toolchain works.

```bash
source ~/qnx800/qnxsdp-env.sh
qcc -V          # lists the targets; look for gcc_ntox86_64
```

## 2. Build the demo (3 minutes)

The demo is two small C programs in `ipc/`:

- `ipc/server.c` — `name_attach("ipc-kit", 0)`, then a loop of
  `MsgReceive` / `MsgReply`. It answers `{a, b}` with `{a + b}`.
  A request of `{-1, -1}` makes it reply once and exit.
- `ipc/client.c` — `name_open("ipc-kit", 0)`, then `MsgSend`.
  With `-n N` it runs N round-trips and reports latency statistics.

```bash
make -C ipc
ls ipc/build/x86_64/    # ipc-server, ipc-client
```

The compile line is the standard QNX cross-compile:

```bash
qcc -Vgcc_ntox86_64 -O2 -Wall -Wextra -std=gnu11 -o ipc-server server.c
```

## 3. Build the QEMU image (5 minutes)

```bash
./qnx-ipc-kit build
```

This runs `mkqnximage --type=qemu --arch=x86_64` in a fresh directory
(`~/.qnx-ipc-kit/vm` by default), bakes your SSH key into the image,
and rebuilds it with the `sshd-auth` fix the stock image needs
(otherwise the guest `sshd` refuses to start). The output is
`output/ifs.bin` (the boot image, ~170 MB) and `output/disk-qemu.vmdk`.

> **Why two builds?** The first build creates the image layout
> (`local/snippets/`, `local/options`). The second applies the
> snippets. Rebuilding later erases `/data`, so treat the image as
> disposable and the snippets as the source of truth.

## 4. Boot and open an SSH session (5 minutes)

```bash
./qnx-ipc-kit run
```

What happens under the hood:

1. QEMU starts with user-mode networking; host port `2222` forwards to
   the guest's SSH port. No bridge, no root network setup, no KVM.
2. The CLI watches the guest's serial console for the `#` prompt.
3. It writes a small `sshd` config (`UsePAM no` — the stock `sshd`
   crashes with PAM on under QEMU) and starts `sshd`.
4. It probes `ssh -p 2222 root@localhost uname -a` until it answers.

You should see something like:

```
QNX qnx-ipc-kit 8.0.0 2026/06/05-16:26:03EDT x86pc x86_64
```

Try it yourself:

```bash
ssh -p 2222 root@localhost 'echo $PATH; ls /system/bin | head'
```

> **The `sshd` you just started does not survive a reboot.** After
> every boot, run `./qnx-ipc-kit run` again (it re-applies the fix).
> The config files in `/data` survive a reboot, but a rebuild erases
> them.

## 5. Send your first message (3 minutes)

```bash
./qnx-ipc-kit bench -n 1
```

That copies both binaries into the guest, starts the server, sends one
`MsgSend`, and prints the answer. Or do it by hand over SSH:

```bash
scp -P 2222 ipc/build/x86_64/ipc-server ipc/build/x86_64/ipc-client root@localhost:/tmp/
ssh -p 2222 root@localhost '/tmp/ipc-server > /tmp/ipc-server.log 2>&1 &'
sleep 2
ssh -p 2222 root@localhost 'cat /tmp/ipc-server.log; /tmp/ipc-client 7 35'
```

Expected output:

```
ipc-server: ready name=ipc-kit chid=1 pid=123456
ipc-client: 7 + 35 = 42
```

The server found the client by name — no IP addresses, no ports, no
configuration files. Stop it with:

```bash
ssh -p 2222 root@localhost '/tmp/ipc-client -q'
```

## 6. Measure the round-trip (5 minutes)

```bash
./qnx-ipc-kit bench -n 1000
```

Measured output — real run, 7 Dec 2026 (QEMU 8.2.2, no KVM/TCG,
guest 256 MB, host VM, QNX SDP 8.0.0, `bench-20261207-1000.json`):

```
bench service=ipc-kit rounds=1000 unit=us
  min=54.99 p50=58.50 p99=103.36 max=512.88 mean=61.60
  histogram (us): <10:0 <25:0 <50:0 <100:988 <250:10 <500:1 <1000:1 <2500:0 <5000:0 <10000:0 >=10000:0
wrote bench.json
```

A repeat run on the same setup shows the spread you should expect
under emulation — the median barely moves, the tail does
(`bench-20261207-1000-run2.json`, host was busy during this run):

```
bench service=ipc-kit rounds=1000 unit=us
  min=50.51 p50=72.73 p99=2883.77 max=7989.83 mean=171.07
  histogram (us): <10:0 <25:0 <50:0 <100:829 <250:120 <500:10 <1000:6 <2500:16 <5000:18 <10000:1 >=10000:0
```

Your numbers will differ — see the warning below. Quote the
distribution (p50/p99), never a single run.

Each sample is one full round-trip, timed with
`clock_gettime(CLOCK_MONOTONIC)` around `MsgSend`: client → kernel →
server → kernel → client. The JSON report (`bench.json`) has the same
numbers plus the histogram, for comparing runs.

> **Read the numbers honestly.** QEMU without KVM emulates the CPU in
> software, so the guest clock and the host clock do not agree the way
> they would on hardware. Treat these figures as **relative**: use them
> to compare two builds or two servers on the same host, never as
> absolute real-time measurements. Re-run the bench to see the spread
> before quoting any number.

## 7. Exercises (try one)

1. **Change the payload.** Add a third field to the request (e.g. an
   opcode) and handle it in the server. Rebuild with `make -C ipc`,
   copy the binaries over, re-run the bench. Did p99 move?
2. **Two servers.** Start a second server under a different name
   (`-s` is not wired into the server yet — add an `argv[1]` name
   argument) and race two clients against it.
3. **Priorities.** The demo pins both processes at FIFO priority 10
   with `SchedSet` (`SCHED_FIFO`). Change the client to priority 5 and the server to
   20, re-run, and watch what happens to p99 when a background
   `while` loop burns CPU in the guest.
4. **Break it, then read the error.** Kill the server mid-bench and
   see what `MsgSend` returns. (Answer: the client unblocks with an
   error once the server's channel is gone — message passing fails
   loudly instead of hanging.)

## Troubleshooting

| Symptom | Likely cause |
| --- | --- |
| `doctor` fails on `qcc` | `source ~/qnx800/qnxsdp-env.sh` was not run in this shell, or SDP is elsewhere (`QNX_IPC_KIT_SDP`) |
| `mkqnximage` refuses the directory | It only builds in an empty directory — use a fresh `--image-dir` |
| `ssh: Connection reset` | The guest `sshd` is not running — re-run `./qnx-ipc-kit run` (it re-applies the sshd fix) |
| `/usr/libexec/sshd-auth does not exist` | The image was built without the snippets — re-run `./qnx-ipc-kit build` |
| `Connection refused` on port 2222 | QEMU is not running — `./qnx-ipc-kit run` |
| Bench numbers jump between runs | Normal on TCG emulation; compare distributions (p50/p99), not single runs |

## Where to go next

- The CLI source is one Python file (`qnx-ipc-kit`); `sim` shows how
  the same JSON report is produced without QNX at all.
- The QNX 8.0 documentation for every call used here:
  `name_attach`, `name_open`, `ChannelCreate`, `MsgSend`,
  `MsgReceive`, `MsgReply`, `MsgError`, `ConnectAttach`, `SchedSet`.
- Try the same service on a second CPU: give the server and client
  different runmasks and watch the latency distribution change.
