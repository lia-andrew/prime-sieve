#include <inttypes.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <limits.h>
#include <stdio.h>
#include <math.h>
#include <omp.h>

#include "../include/sieve.h"


/// 
/// Parses the cli arguments passed in when the executable was run and creates a struct to hold the
/// arguments. If a malformed or unknown option is passed in, it is discarded and user is notified
/// of such.
/// If a well-formed, known option is passed in with a non-integral value, the result will be the
/// initial integer prefix to the non-integral string if there is one, or else `0`. For example
/// `--min=123a456` will result in `123`; `-t=x` will result in `0`.
///
/// Tools such as `getopt` were intentionally unused to achieve maximum platform independence.
///
static sieve_args parse_args(uint8_t num_arguments, char* arguments[]) {
    uint64_t minimum = 0;
    uint64_t maximum = INT_MAX;
    uint64_t segment_size = 5000000;
    uint16_t num_threads = 0;

    // `i` starts at 1 because arguments[0] is the executable's filename.
    for (uint8_t i = 1; i < num_arguments; i++) {
        char* equal_sign = strchr(arguments[i], '=');

        // Is there a `=` in the argument, attempt to parse it.
        if (equal_sign) {
            uint64_t value = strtoull(equal_sign + 1, NULL, 10);

            if (!strncmp("--min", arguments[i], 5)) {
                minimum = value;
            } else if (!strncmp("--max", arguments[i], 5)) {
                maximum = value;
            } else if (!(strncmp("--segment", arguments[i], 9) && strncmp("-s", arguments[i], 2))) {
                segment_size = value;
            } else if (!(strncmp("--thread", arguments[i], 8) && strncmp("-t", arguments[i], 2))) {
                num_threads = value;
            } else {
                printf("Unknown option: %s\n", arguments[i]);
                printf("Type \"--help\" (or \"-h\" for short) too see a list of the available options\n");
                exit(0);
            }
        } else if (!(strncmp("--help", arguments[i], 6) && strncmp("-h", arguments[i], 2))) {
                printf("Enter all options in the format of --option=value, where \"value\" is a positive integer\n");
                printf("--min: define the start point for the consumption of primes; default is 0\n");
                printf("--max: define the end point for the consumption of primes; default is 2^31 - 1\n");
                printf("--segment OR -s: define the size of the segments used for sieving; default is 5000000\n");
                printf("--thread OR -t: define how many threads to use for sieving; default is your system's maximum\n");
                printf("--help or -h: print this message");
                exit(0);
        } else {
            printf("Incorrect formatting of option \"%s\"; must include a \"=\"\n", arguments[i]);
            exit(0);
        } 
    }

    sieve_args args = {minimum, maximum, segment_size, num_threads};

    return args;
}

///
/// Validates the parsed arguments.
/// If an argument is outside the expected range, the offender is restored to its default value and
/// the user is notified.
///
static sieve_args* validate_args(sieve_args* args) {
    if (args->minimum > args->maximum) {
        printf("Cannot define the minimum to be larger than the maximum; defaulted to minimum=0 and maximum=2^31 - 1\n");
        args->minimum = 0;
        args->maximum = INT_MAX;
    }

    if (args->num_threads == 0) {
        uint32_t default_threads = omp_get_max_threads();
        printf("Defaulted to your system's maximum number of threads: %" PRIu32 "\n", default_threads);
        args->num_threads = default_threads;
    }

    // `8000` is an estimate for what should be a _very_ safe minimum l1 cache size.
    if (args->segment_size < 8000) {
        printf("Segment size too low (<8000); defaulted to 5000000\n");
        args->segment_size = 5000000;
    }

    return args;
}

///
/// Entry point for the program.
/// Receives cli arguments, parses them, validates them, then sends them to be used for the prime
/// sieve.
///
int main(int argc, char* argv[]) {
    sieve_args args = parse_args(argc, argv);
    const sieve_args* validated_args = validate_args(&args);
    run_sieve(validated_args);

    return 0;
}