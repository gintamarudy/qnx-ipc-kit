/* ipc-client: QNX native message-passing client + bench tool (qnx-ipc-kit).
 *
 * Attaches to the "ipc-kit" service with name_open() and sends MsgSend
 * requests. Modes:
 *   ipc-client                 one request: 7 + 35, prints the sum
 *   ipc-client A B             one request: A + B
 *   ipc-client -n N [-o FILE]  bench: N round-trips, prints min/p50/p99/
 *                              max/mean latency (microseconds) as text and
 *                              as JSON (to stdout, or to FILE with -o)
 *   ipc-client -q              send the quit sentinel; the server exits
 *   ipc-client -s NAME         attach to a different service name
 *
 * Timing uses clock_gettime(CLOCK_MONOTONIC) around each MsgSend, so each
 * sample is one full round-trip: client -> kernel -> server -> kernel ->
 * client. Built with: qcc -Vgcc_ntox86_64 -O2 -o ipc-client client.c
 */
#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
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

/* Histogram bucket upper edges, microseconds. Last bucket is open-ended. */
static const double kEdges[] = {10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000};
#define NEDGES (sizeof(kEdges) / sizeof(kEdges[0]))
#define NBUCKETS (NEDGES + 1)

static double ts_us(const struct timespec *ts)
{
    return (double)ts->tv_sec * 1e6 + (double)ts->tv_nsec / 1e3;
}

static double elapsed_us(const struct timespec *t0, const struct timespec *t1)
{
    return ts_us(t1) - ts_us(t0);
}

static int cmp_double(const void *a, const void *b)
{
    double da = *(const double *)a, db = *(const double *)b;
    return (da > db) - (da < db);
}

static double percentile(const double *sorted, size_t n, double p)
{
    if (n == 0)
        return 0.0;
    double idx = p * (double)(n - 1);
    size_t lo = (size_t)idx;
    size_t hi = lo + 1 < n ? lo + 1 : lo;
    double frac = idx - (double)lo;
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

static void usage(const char *prog)
{
    fprintf(stderr,
        "usage: %s [-s NAME] [-n ROUNDS] [-o FILE] [-q] [A B]\n"
        "  -s NAME   service name to attach to (default: ipc-kit)\n"
        "  -n N      bench mode: N round-trips, report latency stats\n"
        "  -o FILE   write the bench JSON report to FILE (default: stdout)\n"
        "  -q        send the quit sentinel and exit\n"
        "  A B       single request: compute A + B (default: 7 35)\n",
        prog);
}

/* Best effort: run at fixed FIFO priority 10 so bench numbers are
 * stable. Returns 0 on success, -1 on failure (non-fatal).
 * NOTE (validated 7 Dec 2026 against real SDP 8.0 headers): the old
 * setprio() API no longer exists in QNX 8.0 -- use SchedSet(). */
static int set_fifo_prio(void)
{
    struct sched_param sp;
    sp.sched_priority = 10;
    return SchedSet(0, 0, SCHED_FIFO, &sp);
}

int main(int argc, char **argv)
{
    const char *service = "ipc-kit";
    const char *outfile = NULL;
    long rounds = 0;
    int quit = 0;
    int a = 7, b = 35;
    int opt;

    while ((opt = getopt(argc, argv, "s:n:o:qh")) != -1) {
        switch (opt) {
        case 's': service = optarg; break;
        case 'n': rounds = strtol(optarg, NULL, 10); break;
        case 'o': outfile = optarg; break;
        case 'q': quit = 1; break;
        case 'h': usage(argv[0]); return 0;
        default: usage(argv[0]); return 2;
        }
    }
    if (optind + 2 == argc) {
        a = atoi(argv[optind]);
        b = atoi(argv[optind + 1]);
    } else if (optind != argc) {
        usage(argv[0]);
        return 2;
    }
    if (rounds < 0) {
        fprintf(stderr, "ipc-client: -n needs a non-negative round count\n");
        return 2;
    }
    if (quit) {
        a = -1;
        b = -1;
    }

    int coid = name_open(service, 0);
    if (coid == -1) {
        fprintf(stderr, "ipc-client: name_open(%s) failed: %s\n",
                service, strerror(errno));
        return 1;
    }

    if (set_fifo_prio() == -1) {
        fprintf(stderr, "ipc-client: SchedSet failed (%s), continuing\n",
                strerror(errno));
    }

    if (rounds == 0) {
        req_t req = { .a = a, .b = b };
        rep_t rep;
        memset(&rep, 0, sizeof(rep));
        if (MsgSend(coid, &req, sizeof(req), &rep, sizeof(rep)) == -1) {
            perror("MsgSend");
            ConnectDetach(coid);
            return 1;
        }
        if (quit) {
            printf("ipc-client: quit sent\n");
        } else {
            printf("ipc-client: %d + %d = %d\n", req.a, req.b, rep.sum);
        }
        ConnectDetach(coid);
        return 0;
    }

    /* Bench mode. */
    double *samples = malloc(sizeof(double) * (size_t)rounds);
    if (samples == NULL) {
        perror("malloc");
        ConnectDetach(coid);
        return 1;
    }
    for (long i = 0; i < rounds; i++) {
        req_t req = { .a = (int32_t)i, .b = 1 };
        rep_t rep;
        struct timespec t0, t1;
        clock_gettime(CLOCK_MONOTONIC, &t0);
        if (MsgSend(coid, &req, sizeof(req), &rep, sizeof(rep)) == -1) {
            fprintf(stderr, "ipc-client: MsgSend failed at round %ld: %s\n",
                    i, strerror(errno));
            free(samples);
            ConnectDetach(coid);
            return 1;
        }
        clock_gettime(CLOCK_MONOTONIC, &t1);
        if (rep.sum != req.a + req.b) {
            fprintf(stderr,
                    "ipc-client: wrong reply at round %ld: %d + %d = %d\n",
                    i, req.a, req.b, rep.sum);
            free(samples);
            ConnectDetach(coid);
            return 1;
        }
        samples[i] = elapsed_us(&t0, &t1);
    }
    ConnectDetach(coid);

    qsort(samples, (size_t)rounds, sizeof(double), cmp_double);
    double min = samples[0];
    double max = samples[rounds - 1];
    double sum = 0.0;
    for (long i = 0; i < rounds; i++)
        sum += samples[i];
    double mean = sum / (double)rounds;
    double p50 = percentile(samples, (size_t)rounds, 0.50);
    double p99 = percentile(samples, (size_t)rounds, 0.99);

    long buckets[NBUCKETS];
    memset(buckets, 0, sizeof(buckets));
    for (long i = 0; i < rounds; i++) {
        size_t j = 0;
        while (j < NEDGES && samples[i] >= kEdges[j])
            j++;
        buckets[j]++;
    }

    printf("ipc-client: bench service=%s rounds=%ld unit=us\n", service, rounds);
    printf("  min=%.2f p50=%.2f p99=%.2f max=%.2f mean=%.2f\n",
           min, p50, p99, max, mean);
    printf("  histogram (us):");
    for (size_t j = 0; j < NBUCKETS; j++) {
        if (j < NEDGES)
            printf(" <%g:%ld", kEdges[j], buckets[j]);
        else
            printf(" >=%g:%ld", kEdges[NEDGES - 1], buckets[j]);
    }
    printf("\n");

    FILE *out = stdout;
    if (outfile != NULL) {
        out = fopen(outfile, "w");
        if (out == NULL) {
            fprintf(stderr, "ipc-client: cannot open %s: %s\n",
                    outfile, strerror(errno));
            free(samples);
            return 1;
        }
    }
    fprintf(out,
        "{\"tool\":\"qnx-ipc-kit\",\"target\":\"qemu\",\"qnx_version\":\"8.0.0\","
        "\"service\":\"%s\",\"rounds\":%ld,\"unit\":\"us\","
        "\"min\":%.3f,\"p50\":%.3f,\"p99\":%.3f,\"max\":%.3f,\"mean\":%.3f,"
        "\"histogram_us\":{",
        service, rounds, min, p50, p99, max, mean);
    for (size_t j = 0; j < NBUCKETS; j++) {
        if (j < NEDGES)
            fprintf(out, "\"<%g\":%ld", kEdges[j], buckets[j]);
        else
            fprintf(out, "\">=%g\":%ld", kEdges[NEDGES - 1], buckets[j]);
        fprintf(out, j + 1 < NBUCKETS ? "," : "");
    }
    fprintf(out, "}}\n");
    if (outfile != NULL)
        fclose(out);

    free(samples);
    return 0;
}
