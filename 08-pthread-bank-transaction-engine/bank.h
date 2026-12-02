#ifndef BANK_H
#define BANK_H

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <sys/types.h>
#include <unistd.h>


// The input file gives a static set of transactions to the program.
// Parallel execution may change the application order.
// The serial case tests whether the path applied by the parallel case is correct.

// Signature calculation: 40 bytes, one linear block
// 39----------------------------------------------------0
// H--------L-H---------L-H-------------L-H---------L-H--L
// src index | dst index | amount        | timestamp | ID
// Signature output: 32 bytes, same layout as the input.
// Remaining 256 bits keep their order: highest -> bit 255 (byte 31), lowest -> bit 0 (byte 0).
// 31------------------------------------------------0

struct transaction {
    int64_t ID; // Order in the input file, given to the parallel side.
    ssize_t src;
    ssize_t dst;
    int64_t amount;
    int64_t succeded;
};

typedef struct signature_calculator_input {
    uint8_t bytes[40]; // Layout above; byte order is handled by the student.
} signature_calculator_input_t;

typedef struct signature_calculator_output {
    uint8_t bytes[32]; // Layout above, same as the input.
} signature_calculator_output_t;

// Signature masks: byte k is mask[k], same layout as the blocks above.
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
    struct transaction *done; // NULL for CHECKPOINTS and END.
    int64_t is_successful;
    enum timeline_entry_types type;
    int64_t timestamp;
    signature_calculator_output_t signature; // Executed transactions only.
};

int64_t time_tick = 0; // Simulation time. Ticks 1 per timeline entry.

ssize_t balances_size; // Allocated size.
ssize_t balances_used_count; // Used entries.
int64_t *balances; // All balances. The bank.

ssize_t transactions_size; // Allocated size.
ssize_t transactions_used_count; // Used entries.
struct transaction *transactions; // All transactions.

ssize_t pending_queue_size; // Allocated size.
ssize_t pending_queue_used_count; // Used entries.
struct transaction **pending_queue; // Pending transactions, points into transactions.

ssize_t checkpoints_size; // Allocated size.
ssize_t checkpoints_used_count; // Used entries.
int64_t *checkpoints; // Index of the transaction right after each checkpoint. Last entry is the end: T.

int64_t rate; // Fixed throughout the run.

ssize_t timeline_size; // Allocated size.
ssize_t timeline_used_count; // Used entries.
struct timeline_entry *timeline;

double speedup_value;

int signature_calculator(signature_calculator_output_t *hash_calculated, signature_calculator_input_t *hashed);

// Main Program
int speedup(void);
int parallel_application(void);
int serial_application(void);

// Evaluation
int checker(void) {
    return 0;
}
int logger(struct timeline_entry *timeline_value) {
    (void)timeline_value;
    return 0;
}

#endif // BANK_H
