#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <getopt.h>
#include <string.h>
#include <stdbool.h>

#include "myz.h"

#define input_error(msg) \
    do { \
	    fprintf(stderr, "%sUsage: myz {-c|-a|-x|-m|-d|-p|-j}", msg); \
        fprintf(stderr, " <archive-file> <list-of-files/dirs>\n"); \
        exit(EXIT_FAILURE); \
    } while (0)

int main(int argc, char* argv[]) 
{
    int opt;
    char c = 0, a = 0, x = 0, j = 0, d = 0, m = 0, q = 0, p = 0, t = 0;
    
    while ((opt = getopt(argc, argv, "caxjdmqpt")) != -1) {
        switch (opt) {
            case 'c': c = 1; break;
            case 'a': a = 1; break;
            case 'x': x = 1; break;
            case 'j': j = 1; break;
            case 'd': d = 1; break;
            case 'm': m = 1; break;
            case 'q': q = 1; break;
            case 'p': p = 1; break;
            case 't': t = 1; break;
            default: exit(EXIT_FAILURE); 
        }
    }

    char sum = c + a + x + j + d + m + q + p + t;
    
    /*Check flags*/
    if (sum == 0) 
        input_error("No flags provided\n");
    
    if (sum != 1 && j == 0) 
        input_error("Too many flags provided\n");

    if (j == 1 && (sum > 2 || !(a || c))) 
        input_error("Use the flag <-j> only with <-a> or <-c>\n");

    /*Check <archive name>*/
    if (optind == argc) 
        input_error("No <archive-name> provided\n");

    char* archive_name = argv[optind++];
    int length = strlen(archive_name);

    if (length < 4 || strcmp(&archive_name[length-4], ".myz") != 0) 
        input_error("Archive name has postfix: <.myz>\n");
    
    /*Check <list-of-files/dirs>*/
    if ((p || m || t) && optind != argc) 
        input_error("Flags {-p|-m|-t} do not use the <list-of-files/dirs>\n");
    else if (!(p || m || x || t) && optind == argc) 
        input_error("No <list-of-files/dirs> provided\n");

    char** list = &argv[optind];
    length = argc - optind;

    if      (c) myz_create(archive_name, list, length, j);
    else if (a) myz_append(archive_name, list, length, j);
    else if (x) myz_extract(archive_name, list, length);
    else if (d) myz_delete(archive_name, list, length);
    else if (q) myz_query(archive_name, list, length);
    else if (m) myz_print(archive_name, true);
    else if (p) myz_print(archive_name, false);
    else if (t) myz_test(archive_name);

    exit(EXIT_SUCCESS);
}