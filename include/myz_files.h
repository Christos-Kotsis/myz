#ifndef MYZ_FILES_H
#define MYZ_FILES_H

#include <stdbool.h>
#include <sys/stat.h>

#include "myz_types.h"
#include "adt_vector.h"

/*Compresses the provided file and creates a <file_name.gz> file 
in the current working directory. The <file_name.gz> must not 
already exist in the working directory.*/
void compress_file(char* file_name);

/*Decompresses the given file writing its decompressed data in stdout*/
void decompress_file(char* file_name);

/*File scanner. It computes: 
- The total data size in bytes. 
- The number of myz_nodes (always 1)
needed to store the file in the archive.
These values are added to the corresponding memory locations passed as arguments.

- If <compress> is true, the function compresses the file. 
- If the file is a regular file with nlinks > 1, its information is added to the
  vec_hardlinks vector.
- When <compress> is true and the file has nlinks > 1, the full path of the  
  compressed file is stored in the corresponding <struct hardlink_info> in 
  vec_hardlinks vector. 
- If the file already exists in the vec_hardlinks vector (indicating nlinks > 1), 
  the compressed file is unlinked and will need to be recompressed during the file 
  insertion.*/
void file_scanner(char* file_name, struct stat stinfo, bool compress,
                int* num_myz_nodes, size_t* num_data_bytes, 
                struct vector* vec_hardlinks);

/*File insertion. Given the inode info from lstat in the argument <stinfo>
and the links counter (the number of hardlinks stored in the archive, 
not the nlinks from the inode) in <links_counter>, this function stores 
the file with name <file_name> at index <myz_node_ind> in the myz_nodes array
of the archive. The location where the data will be placed is determined 
by the <ins_inf> argument*/
void insert_file(char* archive_ptr, char* file_name, bool compress,
                int myz_node_ind, int links_counter, struct stat stinfo, 
                struct insert_info* ins_inf);

/*File extraction. Extracts the file with name <file_name> and myz_node <node> 
to the current working directory.*/
void extract_file(char* archive_ptr, char* file_name, struct myz_node node);

/*Symlink scanner. It computes: 
- The total data size in bytes. 
- The number of myz_nodes (always 1)
needed to store the symlink in the archive.
These values are added to the corresponding memory locations passed as arguments.
Number of data bytes is equal to the number of characters of the path that this 
symlink points to*/
void slink_scanner(struct stat stinfo, int* num_myz_nodes, size_t* num_data_bytes);

/*Symlink insertion. Similar to the file insertion, 
but instead of actual data; only the target path is stored.*/
void insert_slink(char* archive_ptr, char* slink_name, int myz_node_ind, 
                struct stat stinfo, struct insert_info* ins_inf);

/*Symlink extraction. If the target path is invalid at the working directory, 
it results in a dangling pointer.*/
void extract_slink(char* archive_ptr, char* slink_name, struct myz_node node);

/*File/Symlink deletion. Removes the file or symlink with name <name> 
and myz_node index <myz_node_ind>, whose parent's directory myz_node 
is located at index <par_myz_ind> in the myz_nodes array of the archive.*/
size_t delete_file(char* archive_ptr, char* name, int myz_node_ind, 
                    int par_myz_node_ind);

#endif