
/*
 * fgruenberger.c    An implementation of the Fred Gruenberger
 *                   loop as presented in 1984 :
 *
 *            JOURNAL ARTICLE : COMPUTER RECREATIONS
 *
 *            "How to handle numbers with thousands of
 *            digits, and why one might want to."
 *
 *            Fred Gruenberger
 *
 *            Scientific American
 *            Vol. 250, No. 4 (April 1984), pp. 19-27 (13 pages)
 *
 * Here I use the GMP math library to get precise integer values
 * on each loop. We know that the final result should be in the
 * vicinity of 674530.470741084559 and as near as I can compute
 * we need a LOT of digits to correctly represent the final loop
 * value. Roughly 939524102 digits and you need room for all the
 * intermediate values also. A very big problem in 1984. Good luck
 * with floating point. One would need more than 3,121,031,510 bits.
 *
 * The number of digits in each iteration is 2^(n+2) - 2^(n-1) + 1
 * and thus for iteration 18 we have :
 *
 *          hydra$ echo ' 2 18 2+^ 2 18 1-^ - 1 + pq' | dc
 *          917505
 *
 * ------------------------------------------------------------------
 * Copyright (c) 2019 Dennis Clarke
 *
 *    Permission is hereby granted, free of charge, to any person
 *    obtaining a copy of this software and associated documentation
 *    files (the "Software"), to deal in the Software without
 *    restriction, including without limitation the rights to use,
 *    copy, modify, merge, publish, distribute, sublicense, and/or
 *    sell copies of the Software, and to permit persons to whom the
 *    Software is furnished to do so, subject to the following
 *    conditions:
 *
 *    The above copyright notice and this permission notice shall be
 *    included in all copies or substantial portions of the Software.
 *
 *        THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
 *        KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
 *        WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR
 *        PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS
 *        OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR
 *        OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
 *        OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
 *        SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
 * ------------------------------------------------------------------
 */

/* this may be a big problem with some BSD flavours */
#define _XOPEN_SOURCE 600

#define VERBOSE 1
#define SYSINFO_FAIL 127
#define DEFAULT_LOOP_COUNT 20

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <ctype.h>

#include <openssl/evp.h>

#include "gmp.h"
#include "tdiff.h"
#include "sysinfo.h"

/* a hack way to compare strings */
static int
ascii_strcasecmp(const char *s1, const char *s2);

int
main ( int argc, char **argv )
{

    int j, loop_limit, err_clock;

    /* Note that some hardware has an implementation of
     * the SHA256 hash algorithm and thus it may be very
     * fast.
     */

    /* we need to deal with hash algorithm output */
    char hex_digest[EVP_MAX_MD_SIZE * 2 + 1];
    char *endptr = NULL;

    size_t num_bytes;
    long candidate_input;

    /* clock stuff */
    struct timespec tn_begin, tn_0, tn_1, tn_end;
    tdiff_type delta_time;

    /* for the sake of plotting a graph we shall track
     * various delta times per iteration
     */
    double fg[29], mgst[29], mpz_export_t[29];
    double hash_t[29], mpz_export_hash_t[29];

    double mpz_mul_time = 0.0;
    double mpz_export_time = 0.0;
    double mpz_export_hash_time = 0.0;
    double openssl_hash_time = 0.0;

    /* We really just square a number over and over. However we
     * do need to keep that data somewhere. */
    mpz_t g0, g1;
    char *gmp_out_buf = NULL;
    unsigned char *gmp_bin_buf = NULL;
    size_t bin_bytes = 0;

    /* The libGMP call to create the char string output requires
     * a NULL *char ptr as a parameter. Otherwise weird things
     * happen. At least for me I saw a sigSEGV nasty stuff. */
    char *null_ptr = NULL;

    /* This next little buffer wwill be for the actual char string
     * to be dumped onto stdout. Not the whole damn result as that
     * would be out of control massive. Thing is a GB of digits. */
    char *prn_buf = NULL;

    /* We may or may not have CLOCK_MONOTONIC implemented and thus
     * we test for what does exist and set a clockid_t type. */
    clockid_t clock_flag;

    /* SHA256 hash of the binary export (mpz_export) data */
    char *bin_sha256_list[] =
    {
        "064985b5c45c34331e8acd15d5d1266437e6a4f6ea614e6b11e76421bd147424",
        "61d021067d8676d477979b4f3679f4e56d42fc3158cc6c20a4ef455a99f7bb70",
        "b3dab7437db67a6ac65ebae017d0bfe3bf42ed40b58a2e6be4c356cddba06cab",
        "3288f6fcd3e47e65f3d5119e87b7810c10a4635ebcb5fca4490ee4761f141f37",
        "2eca1968364811904b21f553c74906187929c8f14f6e9b5caf89e17a13a609d0",
        "f4a2e58504ee2e4c4dd28f6f23ea49450472b2a625b467d383acae81303690a4",
        "622750d0bcb25783e57c36bb8a3cfef6dff000fe8f645f258662edee2d017c3b",
        "ef9050d8b4d868916d55deebcf54a24849c3982a5accd53af0a26d55763341fe",
        "d5623b4725745f70b825760d888513724f040c004887bf29d5ffff1ce0fc5e4f",
        "8e59e25ac5c8b01f22109f97593779a5cde4a4d7c7b5b31e0d1348bb637b12c1",
        "cfbc2cd55ac77e6fb5e9a80f768c0352df6af3a482db8d975a82cec27fd50cc4",
        "508a821e01cb89b8145bf5d4002f53ed02aa65a97a8a9f4fbfdeefb138ca6b6a",
        "661595e02a20d63712836d764f41b88f18b885c378fa8e5967cdd9b93df4aab0",
        "5301f4f516387c608b91cddebec46de70512a50893c48970602a2b6f3f8613ed",
        "29681127b245278e2d8a0e137b7d45a3452f6904b60befe58e6216140a355533",
        "a2b231f56d07e928081b5497423dc4bd0c487c63083a2c04a5656f909da50ec1",
        "8a13403b8650e9e208ac7bce2ce584f8846a8303fef1d63391c70e2c43200dfb",
        "6f69f897a60532da09f597d2c3b3eeffb49e67c9f0441f2b605c18a1397ce5b0",
        "f2920050d15665901c3f398ff57a6d72a59506ddcc75b973aa9729ce9bf2fc1b",
        "0aababc989b42edc1ee45023b1aa2fd3b9e331dfa0f46b364b5234511b516f64",
        "278d000c01bbd4aff7535585fe615fed6631910d2af533c4802ca112df04f2b1",
        "586d878a40bbfdd4f3f0123e0baf030184c3f25f9e494b12f9b9e9c1999c061e",
        "2cc28b4d2ee715727e10d38a13bf64aada3722c0d6f72947b43924f68099bcea",
        "1a9c8c5f4ee5f4d373e1728535ce04edeb5ccef0e413889618f153d22c09c003",
        "7ddc4e60b10741c63758f6770ba16c2b99b7439a2698d0bc29b46ce3ba1bd6b9",
        "2f057d1d35ac1d2f2a8735932b0b2af78f30d8244986f8e599b64d6cd7443aee",
        "b65ce9421688f2b8a2af31627cbf6ad78d8f49410b8aa838c70a856ad1aa78a3",
        "a6a1f922e3fd882cfe07a51867f15307428cc250c58aab53b3f045dc0e9c5edc",
        NULL
    };

    /* the above data can be verified with a small Python script which
     * will just thrash for hours and hours and hours ...
     *
     * admsys@neptune:~$ /usr/bin/time -p python3 -c '
     * > import hashlib
     * > x = 10000001
     * > for i in range(1, 28):
     * >     b = x.to_bytes((x.bit_length() + 7) // 8, "big")
     * >     print(f"{i:2d}: {hashlib.sha256(b).hexdigest()} ({len(b)} bytes)")
     * >     x *= x
     * > '
     *  1: 064985b5c45c34331e8acd15d5d1266437e6a4f6ea614e6b11e76421bd147424 (3 bytes)
     *  2: 61d021067d8676d477979b4f3679f4e56d42fc3158cc6c20a4ef455a99f7bb70 (6 bytes)
     * .
     * .
     * . etc etc etc
     *
     *     W A R N I N G  that will not output the result of the last loop
     */

    /* We need a pile of stuff for the OpenSSL message digest calls */
    EVP_MD_CTX *mdctx;
    const EVP_MD *md;
    unsigned char md_value[EVP_MAX_MD_SIZE];
    unsigned int k, md_len;

    md = EVP_get_digestbyname("SHA256");
    if (md == NULL) {
        fprintf(stderr,"FAIL : EVP_get_digestbyname(\"SHA256\")\n");
        fprintf(stderr,"     : need OpenSSL that is not borked\n");
        return EXIT_FAILURE;
    }

    mdctx = EVP_MD_CTX_new();
    if (mdctx == NULL) {
        fprintf(stderr,"FAIL : EVP_MD_CTX_new()\n");
        fprintf(stderr,"     : need OpenSSL that is not borked\n");
        return EXIT_FAILURE;
    }

    /* The LLVM/Clang compiler can be a real whiner about
     * things declared and not defined. Thus this is a way
     * to tell the compiler to shut up. */
    tn_0.tv_sec = 0;     tn_0.tv_nsec = 0;
    tn_1.tv_sec = 0;     tn_1.tv_nsec = 0;
    tn_begin.tv_sec = 0; tn_begin.tv_nsec = 0;
    tn_end.tv_sec = 0;   tn_end.tv_nsec = 0;

    /* B E W A R E  :  Linux has a sysinfo() call
     *
     *  TODO :     How to deal with that crap ?
     *
     *  We likely need an ifdef of some sort.
     */
    if ( sysinfo(VERBOSE) == SYSINFO_FAIL ) {
        fprintf(stderr,"WARN : we may not have valid system info.\n");
    }

    /* GMP version information */
    printf("GMP  library: %d.%d.%d\n",
            __GNU_MP_VERSION,
            __GNU_MP_VERSION_MINOR,
            __GNU_MP_VERSION_PATCHLEVEL );
    printf("-------------------------------------------------------------------\n");

    /* carefully select a clock */
    errno = 0;
    clock_flag = CLOCK_MONOTONIC;
    err_clock = clock_gettime(clock_flag, &tn_begin);

    if ( err_clock != 0 ) {
        fprintf(stderr,"FAIL : clock_gettime() returns error\n");
        if ( errno == ENOSYS ) {
            perror("    ");
            fprintf(stderr,"     : clock_gettime() returns ENOSYS\n");
            fprintf(stderr,"     : clock_gettime() not supported\n");
            return EXIT_FAILURE;
        }

        if ( errno == EINVAL ) {
            fprintf(stderr,"WARN : CLOCK_MONOTONIC not known\n");
            perror("    ");

            errno = 0;
            clock_flag = CLOCK_REALTIME;
            err_clock = clock_gettime(clock_flag, &tn_begin);

            if ( err_clock != 0 ) {
                if ( errno == EINVAL ) {
                    /* Not very likely to ever happen as CLOCK_REALTIME
                     * shall always be implemented if the clock_gettime()
                     * function exists. */
                    fprintf(stderr,"FAIL : CLOCK_REALTIME not supported\n");
                    fprintf(stderr,"     : your system is bork bork bork\n");
                    return EXIT_FAILURE;
                }
                fprintf(stderr,"FAIL : bizarre error. good luck.\n");
                return EXIT_FAILURE;
            }
        }
    }

    if ( argc > 1 ) {
        /* figure out if the user gave us a loop limit number */
        errno = 0;
        candidate_input = strtol(argv[1], &endptr, 10);

        if ( ( errno == ERANGE )
                || ( errno == EINVAL )
                || ( endptr == argv[1] )
                || ( *endptr != '\0' ) ) {

            fprintf(stderr,"WARN : loop limit not understood\n");

            if ( errno != 0 ) {
                perror("    ");
            };

            fprintf(stderr,"     : shall assume %i loops.\n",
                                    DEFAULT_LOOP_COUNT );

            loop_limit = DEFAULT_LOOP_COUNT;

        } else if (    ( candidate_input < 2 ) 
                    || ( candidate_input > 28 ) ) {

            fprintf(stderr,"WARN : strange number input?\n");
            fprintf(stderr,"     : need 2 <= loops <= 28\n");
            fprintf(stderr,"     : shall assume %i loops.\n",
                                    DEFAULT_LOOP_COUNT );

            loop_limit = DEFAULT_LOOP_COUNT;

        } else {

            loop_limit = (int)candidate_input;

        }

    } else {

        fprintf(stderr,"WARN : no loop limit entered\n");


        fprintf(stderr,"     : shall assume %i loops\n",
                                   DEFAULT_LOOP_COUNT );

        loop_limit = DEFAULT_LOOP_COUNT;

    }
    fprintf(stderr,"\n");


    mpz_inits(g0, g1, NULL);
    mpz_set_ui(g0, 10000001);
    /* we know that initially the compute time is zero */
    fg[0] = 0.0;

    prn_buf = calloc(80,sizeof(unsigned char));
    if ( prn_buf == NULL ) {
        fprintf(stderr,"FAIL : calloc? really?\n");
        return EXIT_FAILURE;
    }


    /* Export canonical cross-platform big-endian
     * byte stream (1-byte words)
     *
     * https://gmplib.org/manual/Integer-Import-and-Export.html 
     */
    bin_bytes = 0;

    mpz_export_t[0] = 0.0;

    err_clock = clock_gettime(clock_flag, &tn_0);

    /* why would I cast the void * ?? */
    gmp_bin_buf = (unsigned char *)mpz_export(NULL,
                                              &bin_bytes,
                                              1, 1, 1, 0, g0);

    err_clock = clock_gettime(clock_flag, &tn_1);

    if (gmp_bin_buf == NULL) {
        fprintf(stderr, "FAIL : mpz_export()\n");
        return EXIT_FAILURE;
    }

    err_clock = tdiff( &delta_time, tn_0, tn_1);
    /* no need to sum in the export time as this
     * is the first value processed and here we
     * just ignore the delta time. Mostly. */
    mpz_export_time = delta_time.delta;
    mpz_export_t[0] = delta_time.delta;

    printf("  1 INFO : mpz_export %14zu binary bytes\n", bin_bytes);

    /* gmp_bin_buf[0 .. bin_bytes - 1] holds the exact same
     * big-endian byte sequence on x86_64, SPARC, POWER, ARM
     * and RISC-V or any other damn thing.
     *
     * We can hash it directly with 
     *      EVP_DigestUpdate(mdctx, gmp_bin_buf, bin_bytes)
     *
     * track with mpz_export_hash_t[j] and mpz_export_hash_time
     *
     */

    err_clock = clock_gettime(clock_flag, &tn_0);

    if (!EVP_DigestInit_ex2(mdctx, md, NULL)) {
        fprintf(stderr,"FAIL : EVP_DigestInit_ex2()\n");
        fprintf(stderr,"     : see line %i\n", __LINE__);
        EVP_MD_CTX_free(mdctx);
        return EXIT_FAILURE;
    }

    if (!EVP_DigestUpdate(mdctx, gmp_bin_buf, bin_bytes)) {
        fprintf(stderr,"FAIL : EVP_DigestUpdate()\n");
        fprintf(stderr,"     : see line %i\n", __LINE__);
        EVP_MD_CTX_free(mdctx);
        return EXIT_FAILURE;
    }

    if (!EVP_DigestFinal_ex(mdctx, md_value, &md_len)) {
        fprintf(stderr,"FAIL : EVP_DigestFinal_ex()\n");
        fprintf(stderr,"     : see line %i\n", __LINE__);
        EVP_MD_CTX_free(mdctx);
        return EXIT_FAILURE;
    }

    err_clock = clock_gettime(clock_flag, &tn_1);
    err_clock = tdiff( &delta_time, tn_0, tn_1);
    mpz_export_hash_time = delta_time.delta;
    mpz_export_hash_t[0] = delta_time.delta;

    /* convert the md_value hash bytes into a trivial hex string */
    for (k = 0; k < md_len; k++) {
        sprintf(&hex_digest[k * 2], "%02x", md_value[k]);
    }
    hex_digest[md_len * 2] = '\0';

    printf("BINHASH  : %s\n", hex_digest);
    if ( strcmp(hex_digest, bin_sha256_list[0]) == 0 ) {
        printf("  VERIFY : GOOD BIN SHA256 HASH\n\n");
    } else {
        fprintf(stderr, "  FAIL   : BIN SHA256 HASH MISMATCH\n");

        fprintf(stderr, "         : (expected %s)\n",
                                     bin_sha256_list[0]);

        free(gmp_bin_buf);
        EVP_MD_CTX_free(mdctx);
        return EXIT_FAILURE;
    }

    /* we are not tracking the free() call time here */
    free(gmp_bin_buf);
    gmp_bin_buf = NULL;


    for ( j = 0; j < (loop_limit-1); j++ ) {
        /* every loop will track time for multiple
         * events. Not the least of which is the actual
         * multiplication by libGMP
         */
        err_clock = clock_gettime(clock_flag, &tn_0);
        mpz_mul(g1, g0, g0);
        err_clock = clock_gettime(clock_flag, &tn_1);

        err_clock = tdiff( &delta_time, tn_0, tn_1);

        /* keep a record of the multiplication time */
        fg[j+1] = delta_time.delta;
        /* sum in the multiplication time */
        mpz_mul_time += delta_time.delta;


        /* try to use the mpz_export() */
        bin_bytes = 0;

        err_clock = clock_gettime(clock_flag, &tn_0);

        /* why would I cast the void * ?? */
        gmp_bin_buf = (unsigned char *)mpz_export(NULL,
                                                  &bin_bytes,
                                                  1, 1, 1, 0, g1);

        err_clock = clock_gettime(clock_flag, &tn_1);

        if (gmp_bin_buf == NULL) {
            fprintf(stderr, "FAIL : mpz_export()\n");
            free(gmp_out_buf);
            return EXIT_FAILURE;
        }

        err_clock = tdiff( &delta_time, tn_0, tn_1);
        mpz_export_time+= delta_time.delta;
        mpz_export_t[j+1] = delta_time.delta;

        printf(" %2i INFO : mpz_export %14zu binary bytes\n",
                                                 j+2, bin_bytes);

        err_clock = clock_gettime(clock_flag, &tn_0);

        if (!EVP_DigestInit_ex2(mdctx, md, NULL)) {
            fprintf(stderr,"FAIL : EVP_DigestInit_ex2()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        if (!EVP_DigestUpdate(mdctx, gmp_bin_buf, bin_bytes)) {
            fprintf(stderr,"FAIL : EVP_DigestUpdate()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        if (!EVP_DigestFinal_ex(mdctx, md_value, &md_len)) {
            fprintf(stderr,"FAIL : EVP_DigestFinal_ex()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        err_clock = clock_gettime(clock_flag, &tn_1);
        err_clock = tdiff( &delta_time, tn_0, tn_1);
        mpz_export_hash_time += delta_time.delta;
        mpz_export_hash_t[j+1] = delta_time.delta;

        /* convert the md_value hash bytes into a trivial hex string */
        for (k = 0; k < md_len; k++) {
            sprintf(&hex_digest[k * 2], "%02x", md_value[k]);
        }
        hex_digest[md_len * 2] = '\0';

        printf("BINHASH  : %s\n", hex_digest);
        if ( strcmp(hex_digest, bin_sha256_list[j+1]) == 0 ) {
            printf("  VERIFY : GOOD BIN SHA256 HASH\n\n");
        } else {

            fprintf(stderr, "  FAIL   : BIN SHA256 HASH MISMATCH\n");

            fprintf(stderr, "         : (expected %s)\n",
                                             bin_sha256_list[j+1]);

            free(gmp_bin_buf);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        free(gmp_bin_buf);
        gmp_bin_buf = NULL;

        /* get ready for the next square operation */
        mpz_set(g0, g1);

    }

    mpz_clears( g0, g1, NULL);
    free(prn_buf);
    prn_buf = NULL;

    /* get the total time */
    err_clock = clock_gettime(clock_flag, &tn_end);
    err_clock = tdiff( &delta_time, tn_begin, tn_end);

    /* report all the accumulated time events tracked */
    printf ("\n              total mpz_mul time       %15.9f secs\n",
                                       mpz_mul_time);

    printf ("              total binary export time %15.9f secs\n",
                                       mpz_export_time);

    printf ("              total binary hash time   %15.9f secs\n",
                                       mpz_export_hash_time);

    printf ("              total execute time       %15.9f secs\n",
                                       delta_time.delta);

    /* report all the events per loop and now we have exports */
    printf("\n-------- compute and processing times --------\n");
    printf("  #         compute           export            binhash\n");

    for (j = 0; j < loop_limit; j++ ) {

        printf ("%3i   %15.9f   %15.9f   %15.9f\n",
                                    j+1,fg[j],
                                    mpz_export_t[j],
                                    mpz_export_hash_t[j]);

    }
    printf("------------------------------------------------\n");

    EVP_MD_CTX_free(mdctx);

    return EXIT_SUCCESS;

}

/* sort of a hacky way to get around strings.h altogether
 * where strcasecmp() actually may not work outside the
 * POSIX/C locale. 
 */
static int
ascii_strcasecmp(const char *s1, const char *s2)
{
    unsigned char c1, c2;

    do {
        c1 = (unsigned char)tolower((unsigned char)*s1++);
        c2 = (unsigned char)tolower((unsigned char)*s2++);
    } while ( ( c1 != '\0' ) && ( c1 == c2 ) );

    /* hacky pointer math which should work ? */
    return (int)c1 - (int)c2;
}

