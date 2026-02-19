#include <inttypes.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>
#include <math.h>
#include <omp.h>

#include "../include/sieve.h"


#if (defined(PRINT) + defined(COUNT) + defined(PRINT_COUNT)) > 1
    #error Can only compile with one of PRINT, COUNT, or PRINT_COUNT
#endif

#if defined(COUNT) || defined(PRINT_COUNT)
    static uint64_t prime_count = 0; ///< Only used if `COUNT` or `PRINT_COUNT` is defined.
#endif

///
/// The purpose of this project is to find all primes within a certain range and `CONSUME_PRIME`
/// defines what to do when a prime is found. The reason this is defined in a macro (and not a
/// better design such as a pointer to a function which accepts a prime), is purely for the sake of
/// performance. Currently, if `NO_CONSUMPTION` is chosen, the compiler optimizes `(void)0` to not
/// do anything at all and does not add any additional run time. On the other hand, a pointer to a
/// function which accepts a prime and is completely empty went up to doubling the run time when
/// benchmarked.
///
/// This method of defining how a prime should be consumed is purely for speed and not design.
///
#if defined(PRINT)
    #define CONSUME_PRIME(minimum, prime) if (prime >= minimum) { printf("%" PRIu64 "\n", prime); }
#elif defined(COUNT)
    #define CONSUME_PRIME(minimum, prime) if (prime >= minimum) { prime_count++; }
#elif defined(PRINT_COUNT)
    #define CONSUME_PRIME(minimum, prime) if (prime >= minimum) { printf("%" PRIu64 ": %" PRIu64 "\n", ++prime_count, prime); }
#else
    /// NO_CONSUMPTION
    #define CONSUME_PRIME(minimum, prime) (void)0
#endif

#define SET_BIT(segment, composite) (segment[composite >> 6] |= (1ULL << (composite & 63)))
#define GET_BIT(segment, candidate) ((segment[candidate >> 6] >> (candidate & 63)) & 1)

///
/// The arrays below are used to facilitate Wheel Factorization
/// (https://en.wikipedia.org/wiki/Wheel_factorization).
///
/// In brief, all even numbers are not prime, so when searching for primes we can start at 3 and
/// increment by 2 (`3, 5, 7, ...`; skipping `4, 6, 8, ...`). Wheel Factorization abstracts from
/// this and allows to skip numbers that are not co-prime to the wheel. In this case, the employed
/// wheel is a `2 * 3 * 5 = 30` wheel, which skips all multiples of 2, 3, and 5
/// (73.33% of all numbers!).
///
static const uint8_t WHEEL_STEPS[8]= {6, 4, 2, 4, 2, 4, 6, 2};
static const uint8_t HALF_WHEEL_STEPS[8] = {3, 2, 1, 2, 1, 2, 3, 1};
static const int8_t WHEEL_LOOKUP[30] = {-1, 0, -1, -1, -1, -1, -1, 1, -1, -1, -1, 2, -1, 3, -1, -1, -1, 4, -1, 5, -1, -1, -1, 6, -1, -1, -1, -1, -1, 7};
static const uint8_t DISTANCE_TO_WHEEL[30] = {1, 0, 5, 4, 3, 2, 1, 0, 3, 2, 1, 0, 1, 0, 3, 2, 1, 0, 1, 0, 3, 2, 1, 0, 5, 4, 3, 2, 1, 0};

static uint64_t* root_primes; ///< All the primes in the range of `0 - sqrt(maximum)`.
static uint64_t num_root_primes = 0; ///< The number of all the primes in the range of
                                     ///< `0 - sqrt(maximum)`.
///
/// Finds (and records in `root_primes`) all primes in range of `0 - root` and returns the sieved
/// segment used to do so.
///
static uint64_t* sieve_root(const uint64_t root) {
    // According to the Prime Number Theorem (https://en.wikipedia.org/wiki/Prime_number_theorem),
    // this estimation of the number of primes never exceeds a 14.85% margin of error,
    // thus allowing for a 15% margin of error is guaranteed to be safe.
    root_primes = malloc(sizeof(uint64_t) * (uint64_t)(root / log(root) * 1.15));

    const uint64_t half_root = (root + 1) >> 1;
    uint64_t* const restrict segment = calloc((half_root + 63) >> 6, sizeof(uint64_t));

    uint8_t outer_wheel_index = 1;
    uint64_t steps[8];

    for (uint64_t candidate = 7; candidate < root; candidate += WHEEL_STEPS[outer_wheel_index++ & 7]) {
        const uint64_t half_candidate = candidate >> 1;
        if (!GET_BIT(segment, half_candidate)) {
            root_primes[num_root_primes++] = candidate;

            for (uint8_t j = 0; j < 8; j++) {
                steps[j] = candidate * HALF_WHEEL_STEPS[j];
            }

            // A very useful property is that `prime * prime` always aligns with `prime % 30`
            // on the wheel.
            uint8_t inner_wheel_index = WHEEL_LOOKUP[candidate % 30];
            uint64_t composite = (candidate * candidate) >> 1;

            while (composite < half_root) {
                SET_BIT(segment, composite);
                composite += steps[inner_wheel_index++ & 7];
            }
        }
    }

    // We can free memory that is unused due to the aforementioned margin of error.
    root_primes = realloc(root_primes, sizeof(uint64_t) * num_root_primes);

    return segment;
}

///
/// Finds the first multiple that is aligned on the wheel and occurs after the given `segment_start`
/// for the given `prime`. Returns this multiple, which is a `composite` number, and the
/// corresponding `wheel_index`.
///
static inline void get_start(const uint64_t prime, const uint64_t segment_start, uint64_t* const composite, uint8_t* const wheel_index) {
    const uint64_t multiple = (segment_start + prime - 1) / prime;
    const uint64_t first_in_range = multiple * prime;
    const uint64_t square = prime * prime;

    if (first_in_range < square) {
        *composite = square;
        *wheel_index = WHEEL_LOOKUP[prime % 30];
    } else {
        const uint8_t remainder = multiple % 30;
        const uint8_t distance = DISTANCE_TO_WHEEL[remainder];

        // If the multiple does not lie on the wheel, realign it.
        if (distance) {
            *wheel_index = WHEEL_LOOKUP[remainder + distance];
            *composite = first_in_range + distance * prime;
        } else {
            *wheel_index = WHEEL_LOOKUP[remainder];
            *composite = first_in_range;
        }
    }
}

///
/// Sieves a new segment starting at `segment_start`.
/// This is done without modifying any global state and thus can be embarrassingly parallelized.
///
static uint64_t* sieve_segment(const uint64_t segment_start, const uint64_t segment_size) {
    const uint64_t half_segment = (segment_size + 1) >> 1;
    const uint64_t bitset_size = (half_segment + 63) >> 6;

    uint64_t* const restrict segment = calloc(bitset_size, sizeof(uint64_t));
    uint64_t steps[8];

    for (uint64_t i = 0; i < num_root_primes;) {
        const uint64_t prime = root_primes[i++];

        uint64_t composite;
        uint8_t wheel_index;
        get_start(prime, segment_start, &composite, &wheel_index);

        // If the starting point of this prime exceeds this segment, skip to the next prime.
        if (composite >= segment_start + segment_size) {
            continue;
        }

        for (uint8_t j = 0; j < 8; j++) {
            steps[j] = prime * HALF_WHEEL_STEPS[j];
        }

        composite = (composite - segment_start) >> 1;
        while (composite < half_segment) {
            SET_BIT(segment, composite);
            composite += steps[wheel_index++ & 7];
        }
    }

    return segment;
}

///
/// Commences the process of finding all primes in range of `0 - args->maximum` and consuming all
/// primes in range of `minimum - args->maximum`. This is done via an implementation of the
/// Segmented Sieve of Eratosthenes, where the size of the segment is defined by
/// `args->segment_size`. This implementation also allows for parallelization via OpenMP, where the
/// degree of parallelization is defined by `args->num_threads`.
///
void run_sieve(const sieve_args* args) {
    #pragma omp parallel num_threads(args->num_threads)
    {
        #pragma omp single
        {
            uint64_t segment_start = 0;
            uint64_t segment_end = (uint64_t)sqrt(args->maximum) + 1;

            // We can reuse the sieve that populated `root_primes` as the first segment to consume
            // primes.
            uint64_t* restrict current_segment = sieve_root(segment_end);

            // Pointers to the segments being sieved in parallel; used as a queue.
            uint64_t** const restrict future_segments = malloc(args->num_threads * sizeof(uint64_t));

            for (uint8_t i = 0; i < args->num_threads; i++) {
                #pragma omp task depend(out:future_segments[i])
                {
                    future_segments[i] = sieve_segment(segment_end + i * args->segment_size, args->segment_size);
                }
            }

            // We start at `7` and hardcode `2`, `3`, and `5` since they are part of the wheel.
            CONSUME_PRIME(args->minimum, (uint64_t)2);
            CONSUME_PRIME(args->minimum, (uint64_t)3);
            CONSUME_PRIME(args->minimum, (uint64_t)5);

            uint64_t candidate = 7;
            uint8_t wheel_index = 1;
            uint64_t segment_count = 0;

            do {
                  // If we have exceeded the current segment, get the next segment (waiting until it
                  // is done being sieved) and add a new segment to be sieved to the back of the
                  // queue.
                  if (candidate >= segment_end) {
                      free(current_segment);

                      segment_start = segment_end;
                      segment_end += args->segment_size;

                      const uint64_t future_start = segment_start + args->num_threads * args->segment_size;
                      const uint8_t slot = segment_count++ % args->num_threads;

                      #pragma omp taskwait depend(in:future_segments[slot])
                      {   
                          current_segment = future_segments[slot];
                      }

                      // There is no need to sieve another segment if its start exceeds the maximum.
                      if (future_start < args->maximum) {
                          #pragma omp task depend(out:future_segments[slot])
                          {
                              future_segments[slot] = sieve_segment(future_start, args->segment_size);
                          }
                      }
                  }

                  const uint64_t candidate_position = (candidate - segment_start) >> 1;
                  if (!GET_BIT(current_segment, candidate_position)) {
                      CONSUME_PRIME(args->minimum, candidate);
                  }

                  candidate += WHEEL_STEPS[wheel_index++ & 7];
            } while (candidate < args->maximum);

            free(root_primes);
            free(current_segment);
            free(future_segments);
        }
    }

    #ifdef COUNT
        printf("Number of primes in the range of %" PRIu64 " - %" PRIu64 ": %" PRIu64 "\n", args->minimum, args->maximum, prime_count);
    #endif
}