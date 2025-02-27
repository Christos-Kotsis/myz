#ifndef MYZ_H
#define MYZ_H

#include <stdbool.h>

void myz_create(char* archive_name, char** list, int length, bool compress);

void myz_append(char* archive_name, char** list, int length, bool compress);

void myz_query(char* archive_name, char** list, int length);

void myz_print(char* archive_name, bool print_metadata);

void myz_extract(char* archive_name, char** list, int length);

void myz_delete(char* archive_name, char** list, int length);

void myz_test(char* archive_name);

#endif