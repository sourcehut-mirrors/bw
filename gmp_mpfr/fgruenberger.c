
/*
 * fg.c    An implementation of the Fred Gruenberger
 *         loop as presented in 1984 :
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
#define DEFAULT_LOOP_COUNT 24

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

/* a custom hack way to compare strings */
static int
ascii_strcasecmp(const char *s1, const char *s2);

int
main ( int argc, char **argv )
{

    int j, loop_limit, err_clock;

    /* these are flags to determine if the user selects
     * either BLAKE2s256 or SHA256. Nothing else is
     * tracked for hash algorithms.
     *
     * Note that some hardware has an implementation of
     * the SHA256 hash algorithm and thus it may be very
     * fast.
     */
    int blake2s256 = 0;
    int sha256 = 0;

    /* The user may want ALL those digits */
    int verbose_debug = 0;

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
     *
     * be careful of name collision with mpz_export
     */
    double fg[29], mgst[29], mpz_export_t[29];
    double hash_t[29], mpz_export_hash_t[29];

    double mpz_mul_time = 0.0;
    double mpz_get_str_time = 0.0;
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

    /* If the user provides the blake2s256 hash algorithm choice then
     * we can verify easily. The idea here is that we may use a trivial
     * implementation of the BLAKE2 algorithm and avoid the need to
     * link with OpenSSL.
     */
    char *blake2s256_list[] =
    {
        "d721f975054ef5b2b66564fe11a793d994959a90d001996285d447f73593d723",
        "121d37b2a386c3c0674d9f71077c3d4e2d7535aa1c2eb70d68f2779ba3ecf748",
        "80f6cd9a88eef7fcdaadb4d77260d8ea695261352c53c7117d73339bd5a36d93",
        "0d6cc1c570ec02d1499382f89487bad668c5ee34715600a44c3715e40128ae99",
        "9129fcd1cbd4b898946e01ac07798e4a73f39b214138addf8a590a7bbe47e17a",
        "7fa8df5a708f9ce1838888e83801dd6e8efd1b40a14d4287cbb6f20358310095",
        "c993954d0e2daa01a55db1d4fcf107f0148d7dce497e8ffba2860b0ae683374a",
        "ffe6d900cd5137ed8cd5a6bb4243cfa60c15600064c6ffff9507eafa9e357286",
        "46f9b79b8d0a484ca66761534db77467396ee65340a548e27e0f2a772ebeb3de",
        "027ff7a7df128bbcb7db859604f03e5c940892c80eb891c32926211671493921",
        "252809f4647c53c31376f08c9ddcae714462190cdb30c32f5bfeaaca58b7b9ff",
        "0ae71c8de846ebb839613bbd291ae80a5336d6139c5a28035a4393a9e83cea62",
        "44c75f565b89ec6d5508d924f159f2e1d0ce7dcb9ea66337e49b81f0665a49e4",
        "6d7cec2262726aef7232c0b94e523a02f5e3f0f9cabf7935f6427d9a1e5e2a83",
        "5db553268a1ff8f17e3d4a0af4be24157c96eb3d8825bd22a298b1a186908953",
        "9216ef27881d347506ab2941062c6f834038dd91b88d51c798b34bfd93d23265",
        "fd3e6ff00435515c26b4d6cf3c13dc5d37aaf00fb6a4718df4cbfb8b15434ebe",
        "a7a176fea36e7c37d401ba00d330fe8b9e637433684751032e4a30e2752615c6",
        "2425c1fc57dd8cdceea0420664ab0afcae926ef64a880f142b31a73e86781cc2",
        "aec7c3a6086c6c932efefdf4a5bc51d8eb0dbbe880db5391320a0eda0a4c701a",
        "7563d31226f02371bc769c4aa82cf87d51fedf3bef7495676733a8b0ffd673df",
        "53d20601eb1c1d2f578b6b39d6f90f0d1b585f7bb3d1c0d5d269ca9a90a66d1d",
        "99c511224abbdcac4f136d936768a00521b667d194797988a7e1f89334872753",
        "00e5685656d296b2a1403086c3c03f8ef75b3e49f5dacc4853dfcf91f44ad879",
        "85c0feaf3a2b14bbe96e23fadea3c85e0d6c9e9d63c0ba672bd9bab05bda4d86",
        "6f8d38f9609c60405216ecc5e805a6b6b4f3447b08c4acda5b013ff42bf17e32",
        "fd839dcbf568db0ab2087b4a9e2127d23475f318b5d996753609634abd49075f",
        "e6a75c2942ab8d301141ad45041a67799d1ff0ebe88d56482618f07af3825758",
        NULL
    };

    /* same idea for the SHA256 hash data */
    char *sha256_list[] =
    {
        "dfa73f9264a72c077893423f8b32c476cc359b753af2e8934decfd7d135ec2e1",
        "fece3184f7bc208a250c75bd9f62b512f6175168bf566985d15b68483abbb238",
        "65dfd14bef342a1942c57f8e82c4bd394c68fb92e93120feb75032844892094d",
        "7b436771873ee2d172c48f81aed285d703426b88f0098bb962a0a5f438b8add0",
        "8ceb545c53d8d412b8d623a72202c8a55fb814d58ae6a1bc7764e318a204daa1",
        "d43b5682777ef008c8f40546f2bceeeeac7968203eaf8a1ee3d1e9ddcb136420",
        "f733ceb5f51dec42db5c9d7b3acde44d0f6bf60c884070607eb28cdfb57837a1",
        "d1b196cae7b318fb02b3f8c488313bef97c7d90b98a0d082d4a11caefe2687bd",
        "f126641c88ae266a1ceaaa1bba2939823a96bd4c5da1e4389a379e5be8d61e9a",
        "cd7e5ccca373890de5d3c205747d9f64c7e64bd2928146d906de0c4734827979",
        "a1a150808b0362075366b4aa7f07867826743be106274564404c73e58b8c1973",
        "8f8bd6496d89d066f720f9e450cceac2a60e4bb88a8a9eccffbe92d315481cbd",
        "11f1d60cee4529709c6b3d92330a10ed76ce8650561deddda4bb9a30e4073d9b",
        "9a1565e5591e9e99ba2715fcceaf6088cb4cef7f35976125c80a38e1211d67d4",
        "778eca0f48c89be2db470340e87e198cb2da04fb47b52deba0bd9ad09fb593e2",
        "db81829b71259b883abb3fc43c77369bd6541310bb49a1661b5036ee1ea545f9",
        "335add106d6b5962db1fcb7868e556f0999749fcfd8ff661e92a7a87c931eef1",
        "d5865b7c5859b3d0f71031a8ec7a7f71eda805719cc81a0840fbc4762174d03a",
        "9a6e1a2eebf575ce1da5c0f7ab08f7e11e544fa669275d721c2f5a64157d1c8f",
        "117cc7150c455a51554cf92dcd38e9e324f8fa09e9fc67bc0954092e38edc378",
        "c2120efad1dcb445ee33b0913ef6b2777707416932b04fceda270b1cd5b846c6",
        "6d294238faa66e6660294a9f07e68e7c519ec18b572a72f74a559d402ccb53bf",
        "31a59ee88738893ff1828f7c9eb3c2cd5acca3c46cce6b19843dd876fc0696dc",
        "4b64d101254611786e28ca7bad53b432d2f493456d589c648c3d70b77d7a95af",
        "7aa94bd36e5e61d46ac3964723a1e28312b263aaad1c2ec99701dea1bdde20c8",
        "0f0bb3a860c3de8a5ffdf3dc400a00464fb199896211bef2c36effd70b1f4f44",
        "3192698990a444418acadca3c3f1e2cf66bed7dc940c431a49e9e9fe0911689c",
        "97ebf74b3dfccaa31753d347cd64a8561ca90c98d82eda55e7a577fe00744ac1",
        NULL
    };

    /* same idea for the SHA256 binary export (mpz_export) hash data */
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
     */

    /* We need a pile of stuff for the OpenSSL message digest calls */
    EVP_MD_CTX *mdctx;
    const EVP_MD *md;
    unsigned char md_value[EVP_MAX_MD_SIZE];
    unsigned int k, md_len;

    /* slightly out of order but may as well process OpenSSL
     * situation now.
     *
     * 26 Nov 2026 : may as well check if the user did provide
     *               the blake2s256 algorithm choice
     */
    if ( argc > 2 ) {
        /* the user supplied hash algorithm either works or
         * blows up with an error message 
         */
        md = EVP_get_digestbyname(argv[2]);
        if (md == NULL) {
            fprintf(stderr,"FAIL : unknown message digest %s\n", argv[2]);
            return EXIT_FAILURE;
        }
        if (ascii_strcasecmp(argv[2], "blake2s256") == 0) {
            blake2s256 = 1;
        }
        if (ascii_strcasecmp(argv[2], "sha256") == 0) {
            sha256 = 1;
        }
    } else {
        /* may be more efficient to enforce BLAKE2s256 */
        md = EVP_get_digestbyname("BLAKE2s256");
        if (md == NULL) {
            fprintf(stderr,"FAIL : EVP_get_digestbyname(\"BLAKE2s256\")\n");
            return EXIT_FAILURE;
        }
        blake2s256 = 1;
    }

    mdctx = EVP_MD_CTX_new();
    if (mdctx == NULL) {
        fprintf(stderr,"FAIL : EVP_MD_CTX_new()\n");
        fprintf(stderr,"     : see line %i\n", __LINE__);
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

    /* display the version information for libGMP */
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

    if ( argc > 3 ) {
        /********************************************************
         *                 W A R N I N G                        *
         *                                                      *
         *        the user wants to see all the digits?         *
         ********************************************************/
        verbose_debug = 1;
    }

    mpz_inits(g0, g1, NULL);
    mpz_set_ui(g0, 10000001);
    /* we know that initially the compute time is zero */
    fg[0] = 0.0;

    prn_buf = calloc(80,sizeof(unsigned char));
    if ( prn_buf == NULL ) {
        fprintf(stderr,"FAIL : calloc? really?\n");
        return EXIT_FAILURE;
    }

    /* we tested for a valid clock above */
    err_clock = clock_gettime(clock_flag, &tn_0);

    /* Take note that this is g0 and not g1 */
    gmp_out_buf = mpz_get_str(null_ptr, 10, g0);

    err_clock = clock_gettime(clock_flag, &tn_1);
    err_clock = tdiff( &delta_time, tn_0, tn_1);
    /* no need to sum in the time as this is the
     * first value processed and thus we just
     * ignore mpz_get_str_time here.
     *
     *
     *     T H I S    I S    S T U P I D    S L O W
     *
     *           need to embrace mpz_export()
     *
     */
    mpz_get_str_time = delta_time.delta;
    mgst[0] = delta_time.delta;

    /* may as well test the validity of the string returned
     * by mpz_get_str() at least once. */
    if ( gmp_out_buf == NULL ) {
        fprintf(stderr,"FAIL : mpz_get_str()\n");
        return EXIT_FAILURE;
    } else {
        num_bytes = strlen(gmp_out_buf);
        /* At some point in the past I was curious about how
         * many bytes were processed. 
         *
         *  printf("INFO : mpz_get_str() returns %li bytes\n",
         *                    (int)num_bytes);
         */

        /* This is where OpenSSL can be used to get
         * a hash of the number string.
         *
         * only output up to 72 chars of the data. */
        strncpy(prn_buf, gmp_out_buf, 72);
        printf("  1      : %s\n", prn_buf);

        /* slide in a dirty nul char at byte 0 such
         * that we may use it for the next number */
        prn_buf[0]='\0';

        err_clock = clock_gettime(clock_flag, &tn_0);

        if (!EVP_DigestInit_ex2(mdctx, md, NULL)) {
            fprintf(stderr,"FAIL : EVP_DigestInit_ex2()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        if (!EVP_DigestUpdate(mdctx, gmp_out_buf, num_bytes)) {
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
        /* no need to sum in the time as this is the
         * first value processed and here we just
         * ignore openssl_hash_time */
        openssl_hash_time = delta_time.delta;
        hash_t[0] = delta_time.delta;

        /* convert the md_value hash bytes into a trivial hex string */
        for (k = 0; k < md_len; k++) {
            sprintf(&hex_digest[k * 2], "%02x", md_value[k]);
        }
        hex_digest[md_len * 2] = '\0';

        printf("  HASH   : %s\n", hex_digest);

        if ( blake2s256 ) {
            /* special case where the index is hard coded to zero */
            if ( strcmp(hex_digest, blake2s256_list[0]) == 0 ) {
                printf("  VERIFY : GOOD BLAKE2s256 HASH\n");
            } else {
                fprintf(stderr, "  FAIL   : BLAKE2s256 HASH MISMATCH\n");

                fprintf(stderr, "         : (expected %s)\n",
                                             blake2s256_list[0]);

                EVP_MD_CTX_free(mdctx);
                return EXIT_FAILURE;
            }
        } else if ( sha256 ) {
            if ( strcmp(hex_digest, sha256_list[0]) == 0 ) {
                printf("  VERIFY : GOOD SHA256 HASH\n");
            } else {
                fprintf(stderr, "  FAIL   : SHA256 HASH MISMATCH\n");

                fprintf(stderr, "         : (expected %s)\n",
                                             sha256_list[0]);

                EVP_MD_CTX_free(mdctx);
                return EXIT_FAILURE;
            }
        }

        /* this is insane but possible if we really want
         * to see ALL the digits */
        if ( verbose_debug ) {
            printf("  debug  : %s\n",gmp_out_buf);
        }
        printf("    %14i digits\n\n", (int)num_bytes);

        free(gmp_out_buf);
        gmp_out_buf = NULL;


        /* Export canonical cross-platform big-endian
         * byte stream (1-byte words)
         *
         * https://gmplib.org/manual/Integer-Import-and-Export.html 
         *
         * Function: void * mpz_export (void *rop,
         *                              size_t *countp,
         *                              int order, size_t size,
         *                              int endian, size_t nails,
         *                              const mpz_t op)
         *
         *   Fill rop with word data from op.
         *
         *   The parameters specify the format of the data produced.
         *   Each word will be size bytes and order can be 1 for most
         *   significant word first or -1 for least significant first.
         *    
         *   Within each word endian can be 1 for most significant byte
         *   first, -1 for least significant first, or 0 for the native
         *   endianness of the host CPU.
         *   
         *   The most significant nails bits of each word are unused and
         *   set to zero, this can be 0 to produce full words.
         *
         *   The number of words produced is written to *countp, or countp
         *   can be NULL to discard the count.
         *  
         *   rop must have enough space for the data, or if rop is NULL then
         *   a result array of the necessary size is allocated using the
         *   current GMP allocation function (see Custom Allocation).
         *   In either case the return value is the destination used, either
         *   rop or the allocated block.
         *
         *   If op is non-zero then the most significant word produced
         *   will be non-zero. If op is zero then the count returned
         *   will be zero and nothing written to rop. If rop is NULL
         *   in this case, no block is allocated, just NULL is returned.
         *
         *   The sign of op is ignored, just the absolute value is
         *   exported. An application can use mpz_sgn to get the sign
         *   and handle it as desired. (see Comparison Functions)
         *
         *   There are no data alignment restrictions on rop, any
         *   address is allowed.
         *
         *   When an application is allocating space itself the
         *   required size can be determined with a calculation
         *   like the following.
         *
         *
         *          numb = 8*size - nail;
         *          count = (mpz_sizeinbase (z, 2) + numb-1) / numb;
         *          p = malloc (count * size);
         *
         *    Since mpz_sizeinbase always returns at least 1, count
         *    here will be at least one, which avoids any portability
         *    problems with malloc(0), though if z is zero no space
         *    at all is actually needed (or written).
         */
        bin_bytes = 0;

        mpz_export_t[0] = 0.0;

        err_clock = clock_gettime(clock_flag, &tn_0);

        /* why would I cast the void * ?? 
         * */
        gmp_bin_buf = (unsigned char *)mpz_export(NULL,
                                                  &bin_bytes,
                                                  1, 1, 1, 0, g0);

        err_clock = clock_gettime(clock_flag, &tn_1);

        if (gmp_bin_buf == NULL) {
            fprintf(stderr, "FAIL : mpz_export()\n");
            free(gmp_out_buf);
            return EXIT_FAILURE;
        }

        err_clock = tdiff( &delta_time, tn_0, tn_1);
        /* no need to sum in the export time as this
         * is the first value processed and here we
         * just ignore the delta time. Mostly. */
        mpz_export_time = delta_time.delta;
        mpz_export_t[0] = delta_time.delta;

        printf("    INFO : mpz_export %14zu binary bytes\n", bin_bytes);

        /* gmp_bin_buf[0 .. bin_bytes - 1] holds the exact same
         * big-endian byte sequence on x86_64, SPARC, POWER, ARM
         * and RISC-V or any other damn thing.
         *
         * We can hash it directly with 
         *      EVP_DigestUpdate(mdctx, gmp_bin_buf, bin_bytes)
         *
         * TODO : yeah ... I will get to that.
         *
         * k track with mpz_export_hash_t[j] and mpz_export_hash_time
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
        if ( sha256 ) {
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
        } else {
            printf("\n");
        }

        /* we are not tracking the free() call time here */
        free(gmp_bin_buf);
        gmp_bin_buf = NULL;

    }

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

        /*************************************************************
         * Once upon a time we would output the whole nasty long
         * string of digits thus :
         *
         *      num_bytes = mpz_out_str(stdout, 10, g1);
         *
         * We do not do that anymore for reasons of sanity.
         *************************************************************/

        err_clock = clock_gettime(clock_flag, &tn_0);
        gmp_out_buf = mpz_get_str(null_ptr, 10, g1);
        err_clock = clock_gettime(clock_flag, &tn_1);
        /* we now have a string of digits in gmp_out_buf
         * and that string may be MILLIONS of digits */

        err_clock = tdiff( &delta_time, tn_0, tn_1);
        /* keep track of the string conversion time */
        mgst[j+1] = delta_time.delta;
        /* sum that time into mpz_get_str_time */
        mpz_get_str_time += delta_time.delta;

        /* get no more than 72 chars of that string */
        strncpy(prn_buf, gmp_out_buf, 72);
        printf("  %3i    : %s", j+2, prn_buf);
        num_bytes = strlen(gmp_out_buf);
        if (num_bytes>72) printf("...");
        printf("\n");

        /* again we slap in a dirty NUL char into
         * prn_buf[0] so we can use it in the loop */
        prn_buf[0]='\0';

        /* Now we try to get the full numerical data
         * hash signature for whatever hash algorithm
         * the user selected. We have the ability to
         * verify BLAKE2s256 and SHA256.
         */
        err_clock = clock_gettime(clock_flag, &tn_0);

        if (!EVP_DigestInit_ex2(mdctx, md, NULL)) {
            fprintf(stderr,"FAIL : EVP_DigestInit_ex2()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        /* here we compute the hash for all the digits that
         * are in gmp_out_buf and again there may be many
         * millions of digits
         */
        if (!EVP_DigestUpdate(mdctx, gmp_out_buf, num_bytes)) {
            fprintf(stderr,"FAIL : EVP_DigestUpdate()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        /* we need the message digest value to process as
         * a string of bytes later
         */
        if (!EVP_DigestFinal_ex(mdctx, md_value, &md_len)) {
            fprintf(stderr,"FAIL : EVP_DigestFinal_ex()\n");
            fprintf(stderr,"     : see line %i\n", __LINE__);
            EVP_MD_CTX_free(mdctx);
            return EXIT_FAILURE;
        }

        /* how long did it take to process the hash ? */
        err_clock = clock_gettime(clock_flag, &tn_1);
        err_clock = tdiff( &delta_time, tn_0, tn_1);
        /* sum that time into our total openssl_hash_time */
        openssl_hash_time += delta_time.delta;
        /* keep a record of that time in an array */
        hash_t[j+1] = delta_time.delta;

        /* convert the md_value hash bytes into a trivial hex string */
        for (k = 0; k < md_len; k++) {
            sprintf(&hex_digest[k * 2], "%02x", md_value[k]);
        }
        hex_digest[md_len * 2] = '\0';

        printf("  HASH   : %s\n", hex_digest);

        if ( blake2s256 ) {
            if ( strcmp(hex_digest, blake2s256_list[j+1]) == 0 ) {
                printf("  VERIFY : GOOD BLAKE2s256 HASH\n");
            } else {
                fprintf(stderr, "  FAIL   : BLAKE2s256 HASH MISMATCH\n");

                fprintf(stderr, "         : (expected %s)\n",
                                             blake2s256_list[j+1]);

                EVP_MD_CTX_free(mdctx);
                return EXIT_FAILURE;
            }
        } else if ( sha256 ) {
            if ( strcmp(hex_digest, sha256_list[j+1]) == 0 ) {
                printf("  VERIFY : GOOD SHA256 HASH\n");
            } else {
                fprintf(stderr, "  FAIL   : SHA256 HASH MISMATCH\n");

                fprintf(stderr, "         : (expected %s)\n",
                                             sha256_list[j+1]);

                EVP_MD_CTX_free(mdctx);
                return EXIT_FAILURE;
            }
        }

        /* this is insane but possible if we really want
         * to see ALL the digits */
        if ( verbose_debug ) {
            printf("  debug  : %s\n",gmp_out_buf);
        }
        printf("    %14i digits\n\n", (int)num_bytes);

        free(gmp_out_buf);
        gmp_out_buf = NULL;

        /* try to use the mpz_export() */
        bin_bytes = 0;

        err_clock = clock_gettime(clock_flag, &tn_0);

        /* why would I cast the void * ?? 
         * */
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

        printf("    INFO : mpz_export %14zu binary bytes\n", bin_bytes);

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
        if ( sha256 ) {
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
        } else {
            printf("\n");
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

    printf ("              total mpz_get_str time   %15.9f secs\n",
                                       mpz_get_str_time);

    printf ("              total openssl hash time  %15.9f secs\n",
                                       openssl_hash_time);

    printf ("              total binary export time %15.9f secs\n",
                                       mpz_export_time);

    printf ("              total binary hash time   %15.9f secs\n",
                                       mpz_export_hash_time);

    printf ("              total execute time       %15.9f secs\n",
                                       delta_time.delta);

    /* report all the events per loop and now we have exports */
    printf("\n-------- compute and processing times --------\n");
    printf("  #         compute           string            openssl           export           binhash\n");
    for (j = 0; j < loop_limit; j++ ) {

        /* sort out the format stuff later */
        printf ("%3i   %15.9f   %15.9f   %15.9f   %15.9f   %15.9f\n",
                                    j+1,fg[j],mgst[j],
                                    hash_t[j],mpz_export_t[j],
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

