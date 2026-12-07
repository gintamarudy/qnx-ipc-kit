/* ipc-server: QNX native message-passing server (qnx-ipc-kit demo).
 *
 * Registers the name "ipc-kit" with the QNX name service (name_attach) and
 * answers add-requests: a client sends {a, b}, the server replies {a + b}.
 * A request of {-1, -1} is the quit sentinel: the server replies once and
 * then exits. Built with: qcc -Vgcc_ntox86_64 -O2 -o ipc-server server.c
 *
 * QNX APIs used: name_attach / name_detach, MsgReceive, MsgReply, MsgError,
 * SchedSet (sys/neutrino.h, sys/dispatch.h, sched.h). Runs on QNX 8.0.0 x86_64.
 * NOTE (validated 7 Dec 2026 against real SDP 8.0 headers): the old
 * setprio() API no longer exists in QNX 8.0 -- use SchedSet() instead.
 */
#include <errno.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/neutrino.h>
#include <sys/dispatch.h>

typedef struct {
    int32_t a;
    int32_t b;
} req_t;

typedef struct {
    int32_t sum;
} rep_t;

/* Best effort: run at fixed FIFO priority 10 so bench numbers are
 * stable. Failure is non-fatal (e.g. non-root). */
static void set_fifo_prio(void)
{
    struct sched_param sp;
    sp.sched_priority = 10;
    if (SchedSet(0, 0, SCHED_FIFO, &sp) == -1) {
        fprintf(stderr, "ipc-server: SchedSet failed (%s), continuing\n",
                strerror(errno));
    }
}

int main(void)
{
    name_attach_t *attach = name_attach(NULL, "ipc-kit", 0);
    if (attach == NULL) {
        perror("name_attach");
        return 1;
    }

    set_fifo_prio();

    printf("ipc-server: ready name=ipc-kit chid=%d pid=%d\n",
           attach->chid, (int)getpid());
    fflush(stdout);

    for (;;) {
        req_t req;
        rep_t rep;
        struct _msg_info info;

        int rcvid = MsgReceive(attach->chid, &req, sizeof(req), &info);
        if (rcvid == -1) {
            perror("MsgReceive");
            continue;
        }
        if (info.srcmsglen != sizeof(req)) {
            MsgError(rcvid, EINVAL);
            continue;
        }
        if (req.a == -1 && req.b == -1) {
            rep.sum = 0;
            MsgReply(rcvid, EOK, &rep, sizeof(rep));
            break;
        }
        rep.sum = req.a + req.b;
        if (MsgReply(rcvid, EOK, &rep, sizeof(rep)) == -1) {
            perror("MsgReply");
        }
    }

    name_detach(attach, 0);
    printf("ipc-server: quit\n");
    return 0;
}
