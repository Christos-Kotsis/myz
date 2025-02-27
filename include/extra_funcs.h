#ifndef EXTRA_FUNCS_H
#define EXTRA_FUNCS_H

#include <stdbool.h>

#include "myz_types.h"
#include "adt_vector.h"

/*Creates and returns a <struct myz_node> variable 
initializing its inode_* members with the corresponding 
members of the provided <struct stat> argument*/
struct myz_node init_myz_node(struct stat stinfo);

/*Prints the inode_* members of the provided myz_node*/
void print_mtdt(struct myz_node node);

/*Allocates a new <struct hardlink_info> on the heap, 
initializing its members with the provided arguments*/
struct hardlink_info* create_hardlink_info(ino_t inode_num, char* full_path, 
                                        int myz_node_ind, int links_counter);

/*Allocates a new <int> on the heap, 
initializing it with the given value*/
int* create_int(int value);

/*Useful for qsort*/
int compare_int_ptrs(const void* x, const void* y);

/*Similar to the create_int*/
struct hole* create_hole(size_t offset, size_t length);

/*Useful for qsort*/
int compare_hole_ptrs(const void* x, const void* y);

/*Using the lstat syscall, it calls the appropriate 
scanner function for dirs, files or symbolic links*/
void call_scanner(char* name, bool compress, size_t* num_data_bytes,
                int* num_myz_nodes, int* num_dir_nodes, 
                struct vector* vec_hardlinks);

/*Useful for debugging.
Provide the address of the mmap'ed archive.
Prints the archive's header and metadata in 
a human-readable format.*/
void printf_debugger(char* archive_ptr);

#endif