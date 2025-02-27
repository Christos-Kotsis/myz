#ifndef MYZ_DIRS_H
#define MYZ_DIRS_H

#include <stdbool.h>
#include <sys/stat.h>

#include "myz_types.h"
#include "adt_vector.h"

/*Directory scanner. It computes: 
- The total data size in bytes. 
- The number of myz_nodes
- The number of dir_nodes 
needed to store the directory and whatever is nested to it, in the archive.
These values are added to the corresponding memory locations passed as arguments.
It also adds information for each regular file 
with nlink > 1 to the vec_hardlinks vector*/ 
void dir_scanner(char* dir_name, bool compress, size_t* num_data_bytes,
                int* num_myz_nodes, int* num_dir_nodes, 
                struct vector* vec_hardlinks);

/*Directory insertion. Recursively stores the directory with name <dir_name> 
at index <myz_node_ind> in the myz_nodes array of the archive. 
The directory's inode information is stored in the <stinfo> variable
and its parent directory myz_node is located at index <par_myz_node_ind>*/
void insert_dir(char* archive_ptr, char* dir_name, bool compress, 
                int myz_node_ind, int par_myz_node_ind, struct stat stinfo,
                struct insert_info* ins_inf, struct vector* vec_hardlinks);

/*Prints a directory recursively. Given the <metadata_offset> of the archive 
and the total number of myz_nodes, it prints the contents of directory 
with name <dir_name> and myz_node <node>*/
void print_dir_entries(char* archive_ptr, char* dir_name, struct myz_node node, 
                    size_t metadata_offset, int num_myz_nodes, bool print_mtdta);

/* Directory search. Given the archive header and the index of the directory's 
myz_node, this function searches for the entry passed via strtok. If <has_slash> 
is true, it only looks for directories with the specified name. If the target 
is found, it stores the parent's myz_node index in <par_myz_node_ind> and 
returns the myz_node index of the requested entity. If not found, it returns -1.*/
int dir_search(char* archive_ptr, int myz_node_ind, struct myz_header header, 
            bool has_slash, int* par_myz_node_ind);

/*Directory extraction. Recursively extracts the directory with name <dir_name>
and myz_node <node> to the current working directory.*/
void extract_dir(char* archive_ptr, char* dir_name, struct myz_node node, 
                struct myz_header header);

/* Deletes the entry with name <entry_name> and myz_node index <entry_myz_node_ind> 
from the directory whose myz_node is located at index <par_myz_node_ind> in the 
myz_nodes array of the archive. */
size_t delete_dir_entry(char* archive_ptr, char* entry_name, 
                        int entry_myz_node_ind, int par_myz_node_ind);

/*Deletes the directory with name <dir_name> and myz_node index <myz_node_ind>, 
whose parent's directory myz_node is located at index <par_myz_ind> in the 
myz_nodes array of the archive. */
size_t delete_dir(char* archive_ptr, char* dir_name, int myz_node_ind, 
                int par_myz_node_ind);

#endif