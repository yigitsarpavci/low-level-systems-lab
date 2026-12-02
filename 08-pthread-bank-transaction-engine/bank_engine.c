/*
 * CMPE322 Operating Systems - Project 2: Bank (Threads & Synchronization)
 * Build: gcc bank_engine.c -o bank -pthread
 * Run:   ./bank <input_file> <thread_count>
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

#include "bank.h"

#include <errno.h>
#include <inttypes.h>
#include <pthread.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------------ */
/* Cache-line aligned synchronization & private state (ysa_ namespace)*/
/* ------------------------------------------------------------------ */
typedef union {
    pthread_mutex_t mtx;
    char pad[64];
} __attribute__((aligned(64))) ysa_aligned_mutex_t;

typedef struct {
    pthread_mutex_t m;
    pthread_cond_t c;
    int count;
    int n;
    unsigned long gen;
} ysa_barrier_t;

static ysa_aligned_mutex_t *ysa_acct_locks = NULL;
static ysa_aligned_mutex_t ysa_pending_lock = { .mtx = PTHREAD_MUTEX_INITIALIZER };

static int64_t ysa_next_index __attribute__((aligned(64))) = 0;
static int64_t ysa_chunk_size __attribute__((aligned(64))) = 1;

static int64_t *ysa_init_balances = NULL;
static uint8_t *ysa_entry_done = NULL;
static ssize_t ysa_alloc_nb = -1;
static ssize_t ysa_alloc_nt = -1;
static ssize_t ysa_alloc_tl = -1;

static int ysa_thread_count = 1;
static int ysa_spin_limit = 0;
static ssize_t ysa_cur_segment = 0;
static ysa_barrier_t ysa_bar;

/* Pending-check fixpoint helpers (O(P log P) worklist grouped by src) */
static ssize_t *ysa_grp_cur = NULL;
static ssize_t *ysa_grp_end = NULL;
static ssize_t *ysa_grp_stack = NULL;
static uint8_t *ysa_grp_stacked = NULL;
static struct transaction **ysa_grp_sorted = NULL;
static uint8_t *ysa_in_pending = NULL;
static ssize_t *ysa_pending_pos = NULL;

static double ysa_t_par = 0.0;
static double ysa_t_seq = 0.0;
static int ysa_serial_mismatch = 0;

/* ------------------------------------------------------------------ */
/* Memory & error helpers                                              */
/* ------------------------------------------------------------------ */
static void ysa_die(const char *msg) {
    fprintf(stderr, "error: %s\n", msg);
    exit(1);
}

static void *ysa_xcalloc(size_t n, size_t sz) {
    void *p = calloc(n ? n : 1, sz);
    if (!p) ysa_die("out of memory");
    return p;
}

static void *ysa_xmalloc(size_t bytes) {
    void *p = malloc(bytes ? bytes : 1);
    if (!p) ysa_die("out of memory");
    return p;
}

/* Lazily allocate helper arrays so direct calls to parallel_application() or
 * serial_application() from an external harness also work safely. */
static void ysa_ensure_helpers(void) {
    ssize_t nb = balances_used_count > balances_size ? balances_used_count : balances_size;
    ssize_t nt = transactions_used_count > transactions_size ? transactions_used_count : transactions_size;
    if (nb < 0) nb = 0;
    if (nt < 0) nt = 0;

    if (ysa_alloc_nb < nb || !ysa_acct_locks) {
        if (ysa_acct_locks) {
            for (ssize_t i = 0; i < ysa_alloc_nb; i++)
                pthread_mutex_destroy(&ysa_acct_locks[i].mtx);
            free(ysa_acct_locks);
        }
        free(ysa_grp_cur);
        free(ysa_grp_end);
        free(ysa_grp_stack);
        free(ysa_grp_stacked);

        size_t snb = nb > 0 ? (size_t)nb : 1;
        void *mem = NULL;
        if (posix_memalign(&mem, 64, snb * sizeof(ysa_aligned_mutex_t)) != 0 || !mem)
            ysa_die("out of memory");
        ysa_acct_locks = (ysa_aligned_mutex_t *)mem;
        for (ssize_t i = 0; i < nb; i++)
            pthread_mutex_init(&ysa_acct_locks[i].mtx, NULL);

        ysa_grp_cur = ysa_xcalloc(snb, sizeof(ssize_t));
        ysa_grp_end = ysa_xcalloc(snb, sizeof(ssize_t));
        ysa_grp_stack = ysa_xcalloc(snb + 1, sizeof(ssize_t));
        ysa_grp_stacked = ysa_xcalloc(snb, sizeof(uint8_t));
        ysa_alloc_nb = nb;
    }

    if (ysa_alloc_nt < nt || !ysa_in_pending) {
        free(ysa_grp_sorted);
        free(ysa_in_pending);
        free(ysa_pending_pos);

        size_t snt = nt > 0 ? (size_t)nt : 1;
        ysa_grp_sorted = ysa_xcalloc(snt + 1, sizeof(struct transaction *));
        ysa_in_pending = ysa_xcalloc(snt, sizeof(uint8_t));
        ysa_pending_pos = ysa_xcalloc(snt, sizeof(ssize_t));
        ysa_alloc_nt = nt;
    }

    if (!pending_queue || pending_queue_size < nt + 1) {
        ssize_t new_sz = nt + 1;
        struct transaction **npq = realloc(pending_queue, (size_t)new_sz * sizeof(struct transaction *));
        if (!npq) ysa_die("out of memory");
        if (new_sz > pending_queue_size) {
            memset(npq + pending_queue_size, 0,
                   (size_t)(new_sz - pending_queue_size) * sizeof(struct transaction *));
        }
        pending_queue = npq;
        pending_queue_size = new_sz;
    }

    ssize_t min_tl = 2 * nt + checkpoints_used_count + 2;
    if (!timeline || timeline_size < min_tl) {
        struct timeline_entry *ntl = realloc(timeline, (size_t)min_tl * sizeof(struct timeline_entry));
        if (!ntl) ysa_die("out of memory");
        if (min_tl > timeline_size) {
            memset(ntl + timeline_size, 0,
                   (size_t)(min_tl - timeline_size) * sizeof(struct timeline_entry));
        }
        timeline = ntl;
        timeline_size = min_tl;
    }
    if (ysa_alloc_tl < timeline_size || !ysa_entry_done) {
        free(ysa_entry_done);
        ysa_entry_done = ysa_xcalloc((size_t)(timeline_size > 0 ? timeline_size : 1), sizeof(uint8_t));
        ysa_alloc_tl = timeline_size;
    }
}

/* ------------------------------------------------------------------ */
/* Task: Signature Calculation (Section 3.5)                           */
/* ------------------------------------------------------------------ */
static void ysa_put_be64(uint8_t *dst_high_end, int64_t val) {
    /* Writes 64-bit value from high byte (dst_high_end) down to low byte (dst_high_end - 7) */
    uint64_t u = (uint64_t)val;
    for (int j = 0; j < 8; j++)
        *(dst_high_end - j) = (uint8_t)(u >> (56 - 8 * j));
}

int signature_calculator(signature_calculator_output_t *hash_calculated,
                         signature_calculator_input_t *hashed) {
    if (!hash_calculated || !hashed) return -1;

    uint8_t x[40];
    for (int k = 0; k < 40; k++)
        x[k] = (uint8_t)(hashed->bytes[k] ^ signature_mask_input[k]);

    uint8_t out[32];
    memset(out, 0, sizeof(out));

    int outbit = 255;
    for (int i = 319; i >= 0; i--) {
        if (i % 5 == 3) continue;
        int bit = (x[i >> 3] >> (i & 7)) & 1;
        if (bit) out[outbit >> 3] |= (uint8_t)(1u << (outbit & 7));
        outbit--;
    }

    for (int k = 0; k < 32; k++)
        hash_calculated->bytes[k] = (uint8_t)(out[k] ^ signature_mask_output[k]);

    return 0;
}

static void ysa_pack_and_sign(const struct transaction *t, int64_t ts,
                              signature_calculator_output_t *out) {
    signature_calculator_input_t in;
    ysa_put_be64(&in.bytes[39], (int64_t)t->src);
    ysa_put_be64(&in.bytes[31], (int64_t)t->dst);
    ysa_put_be64(&in.bytes[23], t->amount);
    ysa_put_be64(&in.bytes[15], ts);
    ysa_put_be64(&in.bytes[7], t->ID);
    signature_calculator(out, &in);
}

/* ------------------------------------------------------------------ */
/* Input Parsing (Section 3.2)                                         */
/* ------------------------------------------------------------------ */
static int64_t ysa_parse_i64(const char *s, const char *err) {
    char *end = NULL;
    errno = 0;
    long long v = strtoll(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0') ysa_die(err);
    return (int64_t)v;
}

static void ysa_read_input(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) ysa_die("cannot open input file");

    long long n = 0;
    if (fscanf(f, "%lld", &n) != 1 || n < 0) ysa_die("bad account count N");
    balances_size = (ssize_t)(n > 0 ? n : 1);
    balances_used_count = (ssize_t)n;
    free(balances);
    balances = ysa_xcalloc((size_t)balances_size, sizeof(int64_t));
    for (ssize_t i = 0; i < balances_used_count; i++) {
        long long b = 0;
        if (fscanf(f, "%lld", &b) != 1) ysa_die("bad initial balance");
        balances[i] = (int64_t)b;
    }

    long long t = 0;
    if (fscanf(f, "%lld", &t) != 1 || t < 0) ysa_die("bad transaction count T");
    transactions_size = (ssize_t)(t > 0 ? t : 1);
    transactions_used_count = 0;
    free(transactions);
    transactions = ysa_xcalloc((size_t)transactions_size, sizeof(struct transaction));

    checkpoints_size = (ssize_t)t + 4;
    checkpoints_used_count = 0;
    free(checkpoints);
    checkpoints = ysa_xcalloc((size_t)checkpoints_size, sizeof(int64_t));

    char tok[128];
    while (transactions_used_count < (ssize_t)t) {
        if (fscanf(f, "%127s", tok) != 1) ysa_die("unexpected end of input");
        if (strcmp(tok, "CHECKPOINT") == 0) {
            if (checkpoints_used_count + 2 > checkpoints_size) {
                checkpoints_size *= 2;
                checkpoints = realloc(checkpoints, (size_t)checkpoints_size * sizeof(int64_t));
                if (!checkpoints) ysa_die("out of memory");
            }
            checkpoints[checkpoints_used_count++] = transactions_used_count;
        } else {
            int64_t s = ysa_parse_i64(tok, "bad transaction src");
            long long d = 0, a = 0;
            if (fscanf(f, "%lld %lld", &d, &a) != 2) ysa_die("bad transaction");
            struct transaction *tr = &transactions[transactions_used_count];
            tr->ID = transactions_used_count;
            tr->src = (ssize_t)s;
            tr->dst = (ssize_t)d;
            tr->amount = (int64_t)a;
            tr->succeded = 0;
            transactions_used_count++;
        }
    }

    long long r = 0;
    if (fscanf(f, "%lld", &r) != 1) r = 0;
    rate = (int64_t)r;
    fclose(f);

    checkpoints[checkpoints_used_count++] = transactions_used_count; /* Last checkpoint: END = T */

    for (ssize_t i = 0; i < transactions_used_count; i++) {
        if (transactions[i].src < 0 || transactions[i].src >= balances_used_count ||
            transactions[i].dst < 0 || transactions[i].dst >= balances_used_count) {
            ysa_die("transaction account index out of range");
        }
    }

    pending_queue_size = (ssize_t)t + 1;
    pending_queue_used_count = 0;
    free(pending_queue);
    pending_queue = ysa_xcalloc((size_t)pending_queue_size, sizeof(struct transaction *));

    timeline_size = 2 * (ssize_t)t + checkpoints_used_count + 2;
    timeline_used_count = 0;
    free(timeline);
    timeline = ysa_xcalloc((size_t)timeline_size, sizeof(struct timeline_entry));

    free(ysa_init_balances);
    ysa_init_balances = ysa_xmalloc((size_t)balances_size * sizeof(int64_t));
    if (balances_used_count > 0)
        memcpy(ysa_init_balances, balances, (size_t)balances_used_count * sizeof(int64_t));

    ysa_ensure_helpers();
}

/* ------------------------------------------------------------------ */
/* Pending Queue & Timeline Helpers                                    */
/* ------------------------------------------------------------------ */
static void ysa_pending_push(struct transaction *t) {
    ssize_t idx = pending_queue_used_count;
    if (idx >= pending_queue_size) {
        ssize_t nsz = pending_queue_size > 0 ? pending_queue_size * 2 : 16;
        struct transaction **npq = realloc(pending_queue, (size_t)nsz * sizeof(struct transaction *));
        if (!npq) ysa_die("out of memory");
        pending_queue = npq;
        pending_queue_size = nsz;
    }
    ysa_pending_pos[t->ID] = idx;
    ysa_in_pending[t->ID] = 1;
    __atomic_store_n(&pending_queue[idx], t, __ATOMIC_RELEASE);
    __atomic_store_n(&pending_queue_used_count, idx + 1, __ATOMIC_RELEASE);
}

static void ysa_pending_remove_at(ssize_t pos) {
    struct transaction *t = pending_queue[pos];
    ssize_t last = pending_queue_used_count - 1;
    if (pos != last) {
        pending_queue[pos] = pending_queue[last];
        ysa_pending_pos[pending_queue[pos]->ID] = pos;
    }
    pending_queue[last] = NULL;
    pending_queue_used_count = last;
    ysa_in_pending[t->ID] = 0;
}

static inline void ysa_fast_lock(pthread_mutex_t *m) {
    int lim = ysa_spin_limit;
    for (int k = 0; k < lim; k++) {
        if (pthread_mutex_trylock(m) == 0) return;
#if defined(__x86_64__) || defined(__i386__)
        __builtin_ia32_pause();
#elif defined(__aarch64__)
        __asm__ __volatile__("yield");
#endif
    }
    pthread_mutex_lock(m);
}

/* Writes the completed entry at timeline[ts] and lock-free advances
 * timeline_used_count over the longest contiguous completed prefix, so
 * [0 .. timeline_used_count - 1] never contains half-built entries and
 * threads never contend on a global timeline mutex. */
static ssize_t ysa_commit_timeline_at(int64_t ts, const struct timeline_entry *src) {
    if (ts < 0 || ts >= timeline_size) ysa_die("timeline capacity exceeded");
    timeline[ts] = *src;
    __atomic_store_n(&ysa_entry_done[ts], 1, __ATOMIC_SEQ_CST);

    for (;;) {
        ssize_t c = __atomic_load_n(&timeline_used_count, __ATOMIC_SEQ_CST);
        if (c >= timeline_size || !__atomic_load_n(&ysa_entry_done[c], __ATOMIC_SEQ_CST))
            break;
        __atomic_compare_exchange_n(&timeline_used_count, &c, c + 1, 0,
                                    __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
    }
    return (ssize_t)ts;
}

static ssize_t ysa_publish_seq_entry(enum timeline_entry_types type,
                                     struct transaction *t, int64_t ok) {
    int64_t ts = __atomic_fetch_add(&time_tick, 1, __ATOMIC_RELAXED);
    struct timeline_entry e;
    memset(&e, 0, sizeof(e));
    e.done = t;
    e.is_successful = ok;
    e.type = type;
    e.timestamp = ts;
    if (type == TRANSACTIONS && ok)
        ysa_pack_and_sign(t, ts, &e.signature);

    return ysa_commit_timeline_at(ts, &e);
}

static inline void ysa_check_and_log(ssize_t slot) {
    checker();
    logger(&timeline[slot]);
}

/* ------------------------------------------------------------------ */
/* Barrier & Parallel Execution (Tasks 1, 2, 3)                        */
/* ------------------------------------------------------------------ */
static void ysa_barrier_init(ysa_barrier_t *b, int n) {
    pthread_mutex_init(&b->m, NULL);
    pthread_cond_init(&b->c, NULL);
    b->count = 0;
    b->n = n;
    b->gen = 0;
}

static void ysa_barrier_destroy(ysa_barrier_t *b) {
    pthread_mutex_destroy(&b->m);
    pthread_cond_destroy(&b->c);
}

static void ysa_barrier_wait(ysa_barrier_t *b, void (*action)(void)) {
    pthread_mutex_lock(&b->m);
    if (++b->count == b->n) {
        if (action) action();
        b->count = 0;
        b->gen++;
        pthread_cond_broadcast(&b->c);
    } else {
        unsigned long g = b->gen;
        while (g == b->gen)
            pthread_cond_wait(&b->c, &b->m);
    }
    pthread_mutex_unlock(&b->m);
}

/* Rule 8 inside critical section:
 * (a) perform operation (update balances or push to pending_queue)
 * (b) compute signature (executed transactions only)
 * (c) checker(), then logger()
 * (d) exit critical section (release account locks)
 */
static void ysa_attempt_transaction(struct transaction *t) {
    ssize_t lo = t->src < t->dst ? t->src : t->dst;
    ssize_t hi = t->src < t->dst ? t->dst : t->src;

    ysa_fast_lock(&ysa_acct_locks[lo].mtx);
    if (hi != lo) ysa_fast_lock(&ysa_acct_locks[hi].mtx);

    int64_t src_bal = balances[t->src];
    int ok = (src_bal >= t->amount);

    if (ok) { /* (a) execute transfer */
        if (t->src != t->dst) {
            __atomic_store_n(&balances[t->src], src_bal - t->amount, __ATOMIC_RELAXED);
            __atomic_store_n(&balances[t->dst], balances[t->dst] + t->amount, __ATOMIC_RELAXED);
        }
        __atomic_store_n(&t->succeded, 1, __ATOMIC_RELAXED);
    } else {  /* (a) failed attempt -> move to pending queue */
        ysa_fast_lock(&ysa_pending_lock.mtx);
        ysa_pending_push(t);
        pthread_mutex_unlock(&ysa_pending_lock.mtx);
    }

    int64_t ts = __atomic_fetch_add(&time_tick, 1, __ATOMIC_RELAXED);

    struct timeline_entry e;
    memset(&e, 0, sizeof(e));
    e.done = t;
    e.is_successful = ok ? 1 : 0;
    e.type = TRANSACTIONS;
    e.timestamp = ts;
    if (ok) { /* (b) signature for executed transaction */
        ysa_pack_and_sign(t, ts, &e.signature);
    }

    ssize_t slot = ysa_commit_timeline_at(ts, &e);
    ysa_check_and_log(slot); /* (c) checker(), then logger() */

    if (hi != lo) pthread_mutex_unlock(&ysa_acct_locks[hi].mtx); /* (d) */
    pthread_mutex_unlock(&ysa_acct_locks[lo].mtx);
}

static int ysa_cmp_pending(const void *pa, const void *pb) {
    const struct transaction *a = *(struct transaction *const *)pa;
    const struct transaction *b = *(struct transaction *const *)pb;
    if (a->src != b->src) return a->src < b->src ? -1 : 1;
    if (a->amount != b->amount) return a->amount < b->amount ? -1 : 1;
    return (a->ID > b->ID) - (a->ID < b->ID);
}

/* Rule 5(b): Runs at barrier with all worker threads blocked (settled state).
 * Groups pending transactions by src sorted by amount ascending and propagates
 * credits via a worklist until no remaining pending entry can execute. */
static void ysa_run_pending_checks(void) {
    ssize_t n = pending_queue_used_count;
    if (n == 0) return;

    memcpy(ysa_grp_sorted, pending_queue, (size_t)n * sizeof(struct transaction *));
    qsort(ysa_grp_sorted, (size_t)n, sizeof(struct transaction *), ysa_cmp_pending);

    ssize_t sp = 0;
    for (ssize_t i = 0; i < n;) {
        ssize_t src = ysa_grp_sorted[i]->src;
        ssize_t j = i;
        while (j < n && ysa_grp_sorted[j]->src == src) j++;
        ysa_grp_cur[src] = i;
        ysa_grp_end[src] = j;
        ysa_grp_stacked[src] = 1;
        ysa_grp_stack[sp++] = src;
        i = j;
    }

    while (sp > 0) {
        ssize_t a = ysa_grp_stack[--sp];
        ysa_grp_stacked[a] = 0;
        while (ysa_grp_cur[a] < ysa_grp_end[a]) {
            struct transaction *t = ysa_grp_sorted[ysa_grp_cur[a]];
            if (balances[a] < t->amount) break;

            if (t->src != t->dst) {
                balances[t->src] -= t->amount;
                balances[t->dst] += t->amount;
            }
            t->succeded = 1;
            ysa_pending_remove_at(ysa_pending_pos[t->ID]);

            ssize_t slot = ysa_publish_seq_entry(TRANSACTIONS, t, 1);
            ysa_check_and_log(slot);

            ysa_grp_cur[a]++;
            ssize_t d = t->dst;
            if (ysa_grp_cur[d] < ysa_grp_end[d] && !ysa_grp_stacked[d]) {
                ysa_grp_stacked[d] = 1;
                ysa_grp_stack[sp++] = d;
            }
        }
    }

    for (ssize_t i = 0; i < n; i++) {
        ssize_t src = ysa_grp_sorted[i]->src;
        ysa_grp_cur[src] = 0;
        ysa_grp_end[src] = 0;
    }
}

static void ysa_apply_rate(void) {
    for (ssize_t i = 0; i < balances_used_count; i++)
        balances[i] += rate;
    ssize_t slot = ysa_publish_seq_entry(CHECKPOINTS, NULL, 1);
    ysa_check_and_log(slot);
}

static void ysa_finish_end(void) {
    for (ssize_t i = 0; i < pending_queue_used_count; i++) {
        pending_queue[i]->succeded = -1;
        ysa_in_pending[pending_queue[i]->ID] = 0;
        pending_queue[i] = NULL;
    }
    pending_queue_used_count = 0;
    ssize_t slot = ysa_publish_seq_entry(END, NULL, 1);
    ysa_check_and_log(slot);
}

static void ysa_set_chunk(int64_t seg_len) {
    int64_t c = seg_len / ((int64_t)ysa_thread_count * 8);
    ysa_chunk_size = c < 1 ? 1 : (c > 128 ? 128 : c);
}

static void ysa_checkpoint_action(void) {
    ysa_run_pending_checks();
    if (ysa_cur_segment < checkpoints_used_count - 1)
        ysa_apply_rate();
    else
        ysa_finish_end();

    ysa_next_index = checkpoints[ysa_cur_segment];
    ysa_cur_segment++;
    if (ysa_cur_segment < checkpoints_used_count)
        ysa_set_chunk(checkpoints[ysa_cur_segment] - checkpoints[ysa_cur_segment - 1]);
}

static void *ysa_worker(void *arg) {
    (void)arg;
    for (ssize_t seg = 0; seg < checkpoints_used_count; seg++) {
        int64_t end = checkpoints[seg];
        for (;;) {
            int64_t idx = __atomic_fetch_add(&ysa_next_index, ysa_chunk_size, __ATOMIC_RELAXED);
            if (idx >= end) break;
            int64_t stop = idx + ysa_chunk_size < end ? idx + ysa_chunk_size : end;
            for (int64_t k = idx; k < stop; k++)
                ysa_attempt_transaction(&transactions[k]);
        }
        ysa_barrier_wait(&ysa_bar, ysa_checkpoint_action);
    }
    return NULL;
}

int parallel_application(void) {
    ysa_ensure_helpers();

    int n = ysa_thread_count < 1 ? 1 : ysa_thread_count;
    ysa_thread_count = n;

    long ncpus = 4;
#ifdef _SC_NPROCESSORS_ONLN
    ncpus = sysconf(_SC_NPROCESSORS_ONLN);
#endif
    if (ncpus < 1) ncpus = 1;
    ysa_spin_limit = (n > 1 && n <= (int)ncpus) ? 400 : 0;

    ysa_cur_segment = 0;
    ysa_next_index = 0;
    time_tick = 0;
    timeline_used_count = 0;
    pending_queue_used_count = 0;
    if (ysa_alloc_nt > 0)
        memset(ysa_in_pending, 0, (size_t)ysa_alloc_nt * sizeof(uint8_t));
    if (ysa_alloc_tl > 0)
        memset(ysa_entry_done, 0, (size_t)ysa_alloc_tl * sizeof(uint8_t));

    ysa_set_chunk(checkpoints_used_count > 0 ? checkpoints[0] : 0);
    ysa_barrier_init(&ysa_bar, n);

    pthread_t *th = ysa_xmalloc((size_t)n * sizeof(pthread_t));
    for (int i = 0; i < n; i++) {
        if (pthread_create(&th[i], NULL, ysa_worker, NULL) != 0)
            ysa_die("pthread_create failed");
    }
    for (int i = 0; i < n; i++)
        pthread_join(th[i], NULL);

    ysa_barrier_destroy(&ysa_bar);
    free(th);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Task 4: Serial Replay & Validation                                  */
/* ------------------------------------------------------------------ */
static int ysa_cmp_timeline(const void *a, const void *b) {
    int64_t x = ((const struct timeline_entry *)a)->timestamp;
    int64_t y = ((const struct timeline_entry *)b)->timestamp;
    return (x > y) - (x < y);
}

int serial_application(void) {
    ysa_ensure_helpers();

    ssize_t total = timeline_used_count;
    if (total > 1)
        qsort(timeline, (size_t)total, sizeof(struct timeline_entry), ysa_cmp_timeline);

    time_tick = 0;
    timeline_used_count = 0;
    pending_queue_used_count = 0;
    if (ysa_alloc_nt > 0)
        memset(ysa_in_pending, 0, (size_t)ysa_alloc_nt * sizeof(uint8_t));

    for (ssize_t i = 0; i < total; i++) {
        struct timeline_entry *e = &timeline[i];
        time_tick = e->timestamp;

        switch (e->type) {
        case TRANSACTIONS: {
            struct transaction *t = e->done;
            int ok = (balances[t->src] >= t->amount);
            if (ok != (e->is_successful != 0))
                ysa_serial_mismatch = 1;

            if (ok) { /* (a) */
                if (t->src != t->dst) {
                    balances[t->src] -= t->amount;
                    balances[t->dst] += t->amount;
                }
                t->succeded = 1;
                if (ysa_in_pending[t->ID])
                    ysa_pending_remove_at(ysa_pending_pos[t->ID]);

                signature_calculator_output_t sig; /* (b) */
                ysa_pack_and_sign(t, e->timestamp, &sig);
                if (memcmp(sig.bytes, e->signature.bytes, 32) != 0)
                    ysa_serial_mismatch = 1;
                e->signature = sig;
            } else if (!ysa_in_pending[t->ID]) {
                ysa_pending_push(t);
            }
            break;
        }
        case CHECKPOINTS:
            for (ssize_t k = 0; k < balances_used_count; k++)
                balances[k] += rate;
            break;
        case END:
            for (ssize_t k = 0; k < pending_queue_used_count; k++) {
                pending_queue[k]->succeded = -1;
                ysa_in_pending[pending_queue[k]->ID] = 0;
                pending_queue[k] = NULL;
            }
            pending_queue_used_count = 0;
            break;
        }

        time_tick = e->timestamp + 1;
        __atomic_store_n(&timeline_used_count, i + 1, __ATOMIC_RELEASE);
        checker(); /* (c) */
        logger(e);
    }

    timeline_used_count = total;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Task 5: Speedup, Output & Main                                      */
/* ------------------------------------------------------------------ */
int speedup(void) {
    speedup_value = ysa_t_par > 0.0 ? (ysa_t_seq / ysa_t_par) : 0.0;
    return 0;
}

#ifndef BANK_NO_MAIN
static double ysa_elapsed_sec(struct timespec a, struct timespec b) {
    return (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
}

static void ysa_print_balances(const char *label, const int64_t *b) {
    printf("%s", label);
    for (ssize_t i = 0; i < balances_used_count; i++)
        printf(" %" PRId64, b[i]);
    printf("\n");
}

static void ysa_print_aborted(const char *label, const int8_t *aborted_flags) {
    printf("%s", label);
    for (ssize_t i = 0; i < transactions_used_count; i++) {
        if (aborted_flags[i])
            printf(" %" PRId64, transactions[i].ID);
    }
    printf("\n");
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <input_file> <thread_count>\n", argv[0]);
        return 1;
    }

    char *endp = NULL;
    errno = 0;
    long tc = strtol(argv[2], &endp, 10);
    if (errno != 0 || endp == argv[2] || *endp != '\0' || tc < 1)
        tc = 1;
    ysa_thread_count = (int)tc;

    ysa_read_input(argv[1]);

    struct timespec ts_start, ts_end;
    clock_gettime(CLOCK_MONOTONIC, &ts_start);
    parallel_application();
    clock_gettime(CLOCK_MONOTONIC, &ts_end);
    ysa_t_par = ysa_elapsed_sec(ts_start, ts_end);

    /* Save parallel run final state */
    size_t nb_alloc = balances_used_count > 0 ? (size_t)balances_used_count : 1;
    size_t nt_alloc = transactions_used_count > 0 ? (size_t)transactions_used_count : 1;

    int64_t *par_bal = ysa_xmalloc(nb_alloc * sizeof(int64_t));
    if (balances_used_count > 0)
        memcpy(par_bal, balances, (size_t)balances_used_count * sizeof(int64_t));

    int8_t *par_ab = ysa_xcalloc(nt_alloc, sizeof(int8_t));
    for (ssize_t i = 0; i < transactions_used_count; i++)
        par_ab[i] = (transactions[i].succeded == -1) ? 1 : 0;

    /* Step 3: Restore initial conditions while keeping timeline intact */
    if (balances_used_count > 0)
        memcpy(balances, ysa_init_balances, (size_t)balances_used_count * sizeof(int64_t));
    for (ssize_t i = 0; i < transactions_used_count; i++)
        transactions[i].succeded = 0;
    if (ysa_alloc_nt > 0)
        memset(ysa_in_pending, 0, (size_t)ysa_alloc_nt * sizeof(uint8_t));
    pending_queue_used_count = 0;

    clock_gettime(CLOCK_MONOTONIC, &ts_start);
    serial_application();
    clock_gettime(CLOCK_MONOTONIC, &ts_end);
    ysa_t_seq = ysa_elapsed_sec(ts_start, ts_end);

    int8_t *seq_ab = ysa_xcalloc(nt_alloc, sizeof(int8_t));
    for (ssize_t i = 0; i < transactions_used_count; i++)
        seq_ab[i] = (transactions[i].succeded == -1) ? 1 : 0;

    if (ysa_serial_mismatch ||
        (balances_used_count > 0 &&
         memcmp(par_bal, balances, (size_t)balances_used_count * sizeof(int64_t)) != 0) ||
        (transactions_used_count > 0 &&
         memcmp(par_ab, seq_ab, (size_t)transactions_used_count) != 0)) {
        fprintf(stderr, "WARNING: serial replay does not match the parallel run\n");
    }

    speedup();

    ysa_print_balances("PAR_BALANCES", par_bal);
    ysa_print_aborted("PAR_ABORTED", par_ab);
    ysa_print_balances("SEQ_BALANCES", balances);
    ysa_print_aborted("SEQ_ABORTED", seq_ab);
    printf("T_par %.6f\n", ysa_t_par);
    printf("T_seq %.6f\n", ysa_t_seq);
    printf("S %.6f\n", speedup_value);

    free(par_bal);
    free(par_ab);
    free(seq_ab);
    return 0;
}
#endif
