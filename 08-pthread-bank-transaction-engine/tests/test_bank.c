/*
 * Automated Concurrency, Settlement, Signature & Replay Test Suite
 * for 08-pthread-bank-transaction-engine
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE
#endif
#ifndef _DARWIN_C_SOURCE
#define _DARWIN_C_SOURCE
#endif
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <inttypes.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* Custom bank.h substitute with live concurrent checker() and logger() */
#define BANK_H

struct transaction {
    int64_t ID;
    ssize_t src;
    ssize_t dst;
    int64_t amount;
    int64_t succeded;
};

typedef struct signature_calculator_input {
    uint8_t bytes[40];
} signature_calculator_input_t;

typedef struct signature_calculator_output {
    uint8_t bytes[32];
} signature_calculator_output_t;

static const uint8_t signature_mask_input[40] = {
    0x78, 0xAF, 0xD0, 0xE8, 0x0A, 0x5F, 0x3A, 0x2E,
    0xA1, 0x30, 0x41, 0x7F, 0xFC, 0x00, 0xA8, 0xB9,
    0x1D, 0x68, 0x9E, 0x29, 0xC4, 0xA2, 0xE9, 0x9B,
    0xFD, 0xE3, 0xCE, 0x10, 0x7D, 0xAF, 0xAF, 0x33,
    0x9B, 0x1B, 0x87, 0xFD, 0xFE, 0xF8, 0x99, 0x0B,
};

static const uint8_t signature_mask_output[32] = {
    0x61, 0xA8, 0x3A, 0xB6, 0xD9, 0x5C, 0x0B, 0xF9,
    0x35, 0x95, 0x0C, 0xE5, 0xB3, 0xB1, 0x65, 0xD3,
    0xE6, 0x2D, 0x90, 0x29, 0x6D, 0x40, 0x8A, 0xA1,
    0xE9, 0x55, 0xCE, 0x0B, 0x8E, 0xEF, 0x78, 0x74,
};

enum timeline_entry_types {
    TRANSACTIONS = 0,
    CHECKPOINTS,
    END
};

struct timeline_entry {
    struct transaction *done;
    int64_t is_successful;
    enum timeline_entry_types type;
    int64_t timestamp;
    signature_calculator_output_t signature;
};

int64_t time_tick = 0;
ssize_t balances_size;
ssize_t balances_used_count;
int64_t *balances;
ssize_t transactions_size;
ssize_t transactions_used_count;
struct transaction *transactions;
ssize_t pending_queue_size;
ssize_t pending_queue_used_count;
struct transaction **pending_queue;
ssize_t checkpoints_size;
ssize_t checkpoints_used_count;
int64_t *checkpoints;
int64_t rate;
ssize_t timeline_size;
ssize_t timeline_used_count;
struct timeline_entry *timeline;
double speedup_value;

int signature_calculator(signature_calculator_output_t *hash_calculated, signature_calculator_input_t *hashed);
int speedup(void);
int parallel_application(void);
int serial_application(void);

static pthread_mutex_t tst_hook_mtx = PTHREAD_MUTEX_INITIALIZER;
static int tst_live_violation = 0;
static long tst_checker_calls = 0;
static long tst_logger_calls = 0;

int checker(void) {
    pthread_mutex_lock(&tst_hook_mtx);
    tst_checker_calls++;
    for (ssize_t i = 0; i < balances_used_count; i++) {
        if (__atomic_load_n(&balances[i], __ATOMIC_RELAXED) < 0)
            tst_live_violation = 1;
    }
    ssize_t pq = __atomic_load_n(&pending_queue_used_count, __ATOMIC_ACQUIRE);
    if (pq < 0 || pq > pending_queue_size) tst_live_violation = 2;
    for (ssize_t i = 0; i < pq; i++) {
        if (!pending_queue[i]) tst_live_violation = 3;
    }
    ssize_t tl = __atomic_load_n(&timeline_used_count, __ATOMIC_SEQ_CST);
    if (tl < 0 || tl > timeline_size) tst_live_violation = 4;
    for (ssize_t i = 0; i < tl; i++) {
        if (timeline[i].type == TRANSACTIONS && timeline[i].done == NULL)
            tst_live_violation = 5;
    }
    pthread_mutex_unlock(&tst_hook_mtx);
    return 0;
}

int logger(struct timeline_entry *e) {
    pthread_mutex_lock(&tst_hook_mtx);
    tst_logger_calls++;
    if (!e || e < timeline || e >= timeline + timeline_size)
        tst_live_violation = 6;
    pthread_mutex_unlock(&tst_hook_mtx);
    return 0;
}

#define BANK_NO_MAIN
#include "../bank_engine.c"

/* Appends formatted text at buf[pos]; clamps on truncation so pos never passes cap - 1. */
static int appendf(char *buf, size_t cap, int pos, const char *fmt, ...) {
    if (pos < 0 || (size_t)pos >= cap) return pos;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf + pos, cap - (size_t)pos, fmt, ap);
    va_end(ap);
    if (n < 0) return pos;
    if ((size_t)n >= cap - (size_t)pos) return (int)(cap - 1);
    return pos + n;
}

static int total_checks = 0;
static int failed_checks = 0;

#define CHECK(cond, msg) do { \
    total_checks++; \
    if (!(cond)) { \
        failed_checks++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

/* Independent reference signature verifier */
static void ref_signature(ssize_t src, ssize_t dst, int64_t amount, int64_t ts,
                          int64_t id, uint8_t out_bytes[32]) {
    uint8_t in[40];
    int64_t vals[5] = { (int64_t)src, (int64_t)dst, amount, ts, id };
    int highs[5] = { 39, 31, 23, 15, 7 };
    for (int f = 0; f < 5; f++) {
        uint64_t u = (uint64_t)vals[f];
        for (int b = 0; b < 8; b++)
            in[highs[f] - b] = (uint8_t)((u >> (56 - 8 * b)) & 0xFFu);
    }
    uint8_t x[40];
    for (int k = 0; k < 40; k++) x[k] = (uint8_t)(in[k] ^ signature_mask_input[k]);
    memset(out_bytes, 0, 32);
    int wp = 255;
    for (int bit = 319; bit >= 0; bit--) {
        if (bit % 5 == 3) continue;
        if ((x[bit / 8] >> (bit % 8)) & 1)
            out_bytes[wp / 8] |= (uint8_t)(1u << (wp % 8));
        wp--;
    }
    for (int k = 0; k < 32; k++)
        out_bytes[k] = (uint8_t)(out_bytes[k] ^ signature_mask_output[k]);
}

static void run_and_verify_case(const char *input_str, int threads) {
    char path[] = "/tmp/test_bank_XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0, "mkstemp temp input");
    if (fd < 0) return;
    size_t len = strlen(input_str);
    CHECK(write(fd, input_str, len) == (ssize_t)len, "write temp input");
    close(fd);

    tst_live_violation = 0;
    tst_checker_calls = 0;
    tst_logger_calls = 0;
    ysa_serial_mismatch = 0;
    ysa_thread_count = threads;

    ysa_read_input(path);
    unlink(path);

    int64_t init_sum = 0;
    for (ssize_t i = 0; i < balances_used_count; i++) init_sum += ysa_init_balances[i];

    struct timespec t0, t1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK(parallel_application() == 0, "parallel_application() returns 0");
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ysa_t_par = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    CHECK(tst_live_violation == 0, "zero live checker/logger violations during parallel run");
    ssize_t par_tl_count = timeline_used_count;
    CHECK(tst_checker_calls == par_tl_count, "checker() called once per parallel timeline entry");
    CHECK(tst_logger_calls == par_tl_count, "logger() called once per parallel timeline entry");

    int64_t par_sum = 0;
    size_t nb_alloc = balances_used_count > 0 ? (size_t)balances_used_count : 1;
    size_t nt_alloc = transactions_used_count > 0 ? (size_t)transactions_used_count : 1;
    int64_t *par_bal = malloc(nb_alloc * sizeof(int64_t));
    int64_t *par_suc = malloc(nt_alloc * sizeof(int64_t));
    for (ssize_t i = 0; i < balances_used_count; i++) {
        par_bal[i] = balances[i];
        par_sum += balances[i];
    }
    int64_t expected_sum = init_sum + (int64_t)balances_used_count * rate * (int64_t)(checkpoints_used_count - 1);
    CHECK(par_sum == expected_sum, "money conservation across rates and transfers");

    int all_settled = 1, no_early_stop = 1;
    for (ssize_t i = 0; i < transactions_used_count; i++) {
        par_suc[i] = transactions[i].succeded;
        if (par_suc[i] != 1 && par_suc[i] != -1) all_settled = 0;
        if (par_suc[i] == -1 && balances[transactions[i].src] >= transactions[i].amount)
            no_early_stop = 0;
    }
    CHECK(all_settled, "every transaction settled to 1 or -1 at END");
    CHECK(no_early_stop, "no-early-stop: aborted transaction cannot execute in final state");

    /* Restore initial state for serial replay */
    if (balances_used_count > 0)
        memcpy(balances, ysa_init_balances, (size_t)balances_used_count * sizeof(int64_t));
    for (ssize_t i = 0; i < transactions_used_count; i++) transactions[i].succeded = 0;
    if (ysa_alloc_nt > 0) memset(ysa_in_pending, 0, (size_t)ysa_alloc_nt);
    pending_queue_used_count = 0;

    clock_gettime(CLOCK_MONOTONIC, &t0);
    CHECK(serial_application() == 0, "serial_application() returns 0");
    clock_gettime(CLOCK_MONOTONIC, &t1);
    ysa_t_seq = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) / 1e9;

    CHECK(tst_live_violation == 0, "zero live checker/logger violations during serial replay");
    CHECK(ysa_serial_mismatch == 0, "serial outcomes and signatures match parallel timeline");
    CHECK(tst_checker_calls == 2 * par_tl_count, "checker() called across both runs");
    CHECK(tst_logger_calls == 2 * par_tl_count, "logger() called across both runs");

    int bal_eq = (balances_used_count == 0) ||
                 (memcmp(par_bal, balances, (size_t)balances_used_count * sizeof(int64_t)) == 0);
    CHECK(bal_eq, "SEQ_BALANCES == PAR_BALANCES");

    int ab_eq = 1;
    for (ssize_t i = 0; i < transactions_used_count; i++) {
        if (transactions[i].succeded != par_suc[i]) ab_eq = 0;
    }
    CHECK(ab_eq, "SEQ_ABORTED == PAR_ABORTED");

    /* Verify timestamps form 0..par_tl_count-1 and verify all executed signatures */
    int ts_dense = 1, sig_ok = 1;
    for (ssize_t i = 0; i < timeline_used_count; i++) {
        if (timeline[i].timestamp != i) ts_dense = 0;
        if (timeline[i].type == TRANSACTIONS && timeline[i].is_successful) {
            uint8_t exp[32];
            struct transaction *t = timeline[i].done;
            ref_signature(t->src, t->dst, t->amount, timeline[i].timestamp, t->ID, exp);
            if (memcmp(exp, timeline[i].signature.bytes, 32) != 0) sig_ok = 0;
        }
    }
    CHECK(ts_dense, "sorted timeline timestamps form contiguous 0..M-1");
    CHECK(sig_ok, "all 32-byte signatures match independent reference implementation");

    CHECK(speedup() == 0 && speedup_value >= 0.0, "speedup() computes valid ratio");

    free(par_bal);
    free(par_suc);
}

static void test_cli_binary(const char *bin_path) {
    char in_path[] = "/tmp/test_bank_cli_XXXXXX";
    int fd = mkstemp(in_path);
    CHECK(fd >= 0, "mkstemp CLI input");
    if (fd < 0) return;
    const char *spec = "3\n100 50 0\n4\n0 2 50\n1 2 60\n2 1 20\nCHECKPOINT\n2 0 40\n10\n";
    CHECK(write(fd, spec, strlen(spec)) == (ssize_t)strlen(spec), "write CLI input");
    close(fd);

    char cmd[512];
    snprintf(cmd, sizeof(cmd), "\"%s\" \"%s\" 4", bin_path, in_path);
    FILE *fp = popen(cmd, "r");
    CHECK(fp != NULL, "popen CLI binary");
    if (fp) {
        char out[1024];
        size_t n = fread(out, 1, sizeof(out) - 1, fp);
        out[n] = '\0';
        int status = pclose(fp);
        CHECK(status == 0, "CLI binary exits 0");
        CHECK(strstr(out, "PAR_BALANCES 100 20 60\n") != NULL, "CLI PAR_BALANCES matches spec");
        CHECK(strstr(out, "PAR_ABORTED\n") != NULL, "CLI PAR_ABORTED blank when none aborted");
        CHECK(strstr(out, "SEQ_BALANCES 100 20 60\n") != NULL, "CLI SEQ_BALANCES matches spec");
        CHECK(strstr(out, "SEQ_ABORTED\n") != NULL, "CLI SEQ_ABORTED matches spec");
        CHECK(strstr(out, "T_par ") != NULL && strstr(out, "T_seq ") != NULL && strstr(out, "S ") != NULL,
              "CLI prints T_par, T_seq, and S");
    }
    unlink(in_path);
}

int main(int argc, char **argv) {
    /* 1. Null-safety check on signature_calculator */
    signature_calculator_output_t dummy_out;
    signature_calculator_input_t dummy_in;
    memset(&dummy_in, 0xA5, sizeof(dummy_in));
    CHECK(signature_calculator(NULL, &dummy_in) == -1, "signature_calculator rejects NULL output");
    CHECK(signature_calculator(&dummy_out, NULL) == -1, "signature_calculator rejects NULL input");
    CHECK(signature_calculator(&dummy_out, &dummy_in) == 0, "signature_calculator succeeds on valid buffers");

    /* 2. Spec walkthrough case across 1, 2, 4, 8 threads */
    const char *spec_case = "3\n100 50 0\n4\n0 2 50\n1 2 60\n2 1 20\nCHECKPOINT\n2 0 40\n10\n";
    int thread_grid[4] = { 1, 2, 4, 8 };
    for (int i = 0; i < 4; i++)
        run_and_verify_case(spec_case, thread_grid[i]);

    /* 3. Boundary cases: T=0, N=1 self-transfers, consecutive checkpoints, dependency chain, aborts */
    run_and_verify_case("3\n100 50 0\n0\n10\n", 4);
    run_and_verify_case("1\n50\n4\n0 0 60\n0 0 50\nCHECKPOINT\n0 0 60\n0 0 100\n20\n", 4);
    run_and_verify_case("2\n0 0\n3\nCHECKPOINT\nCHECKPOINT\n0 1 20\nCHECKPOINT\n1 0 30\n0 1 100\n10\n", 8);
    run_and_verify_case("5\n0 0 0 0 100\n4\n0 1 100\n1 2 100\n2 3 100\n4 0 100\n0\n", 4);

    /* 4. Randomized multi-checkpoint concurrency stress runs */
    uint32_t seed = 0xC0FFEE42u;
    for (int r = 0; r < 6; r++) {
        int N = 12 + r * 8;
        int T = 150 + r * 100;
        char *buf = malloc(65536);
        if (!buf) { perror("malloc"); return 1; }
        int pos = appendf(buf, 65536, 0, "%d\n", N);
        for (int i = 0; i < N; i++) {
            seed = seed * 1664525u + 1013904223u;
            pos = appendf(buf, 65536, pos, "%u%s", seed % 200u, i + 1 == N ? "\n" : " ");
        }
        pos = appendf(buf, 65536, pos, "%d\n", T);
        for (int i = 0; i < T; i++) {
            seed = seed * 1664525u + 1013904223u;
            if ((seed % 17u) == 0u)
                pos = appendf(buf, 65536, pos, "CHECKPOINT\n");
            seed = seed * 1664525u + 1013904223u;
            int s = (int)(seed % (uint32_t)N);
            seed = seed * 1664525u + 1013904223u;
            int d = (int)(seed % (uint32_t)N);
            seed = seed * 1664525u + 1013904223u;
            int a = (int)((seed % 250u) + 1u);
            pos = appendf(buf, 65536, pos, "%d %d %d\n", s, d, a);
        }
        pos = appendf(buf, 65536, pos, "15\n");
        run_and_verify_case(buf, (r % 2 == 0) ? 8 : 16);
        free(buf);
    }

    /* 5. End-to-end CLI output formatting test */
    if (argc >= 2)
        test_cli_binary(argv[1]);

    printf("[test_bank] %d/%d checks passed\n", total_checks - failed_checks, total_checks);
    return failed_checks == 0 ? 0 : 1;
}
