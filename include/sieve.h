#include <stdint.h>


#ifndef a_lia_prime_sieve
#define a_lia_prime_sieve

///
/// A struct to hold the arguments to run the prime sieve.
///
typedef struct {
    uint64_t minimum;
    uint64_t maximum;
    uint64_t segment_size;
    uint32_t num_threads;
} sieve_args;

///
/// See implementation in `sieve.c`.
///
void run_sieve(const sieve_args* args);

#endif