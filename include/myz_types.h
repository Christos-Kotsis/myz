#ifndef MYZ_TYPES_H
#define MYZ_TYPES_H

#include <stdlib.h>
#include <stdio.h>
#include <errno.h>
#include <sys/types.h>
#include <linux/limits.h>

#define MY_NAME_MAX         256
#define BLOCK_SIZE          1024
#define DIR_NODE_CAPACITY   2 // (BLOCK_SIZE / sizeof(struct dir_entry))

/*Useful macros for printing metadata*/
#define GET_USER_RIGHTS(mode)  (((mode) >> 0) & 07)
#define GET_GROUP_RIGHTS(mode) (((mode) >> 3) & 07)
#define GET_OTHER_RIGHTS(mode) (((mode) >> 6) & 07)

/*Error handling*/
#define handle_error(msg) \
    do {perror(msg); exit(EXIT_FAILURE);} while(0)

/*Calculates the number of dir_nodes required to store <num> entries*/
#define calc_dir_nodes(num) \
    ((num) / DIR_NODE_CAPACITY + ((num) % DIR_NODE_CAPACITY != 0))

/*File type*/
enum type {SLINK = 1, REG_FILE_COMPRESSED, REG_FILE};

/*Structs stored in the archive*/

/*Archive's header info*/
struct myz_header {
    size_t size;
    size_t metadata_offset;
    int num_root_entries;
    int num_myz_nodes;
    int num_dir_nodes;
};

/*Similar to the i-node of linux*/
struct myz_node {
    /*General i-node info from lstat syscall*/
    ino_t inode_num;
    uid_t inode_user_id;
    gid_t inode_group_id;
    off_t inode_size;
    mode_t inode_mode;
    nlink_t inode_links;
    time_t inode_mtime;

    /*Files/Symbolic links info*/
    enum type file_type;
    size_t file_compressed_size; /*Size after gzip for compressed files*/
    size_t file_data_offset;
    int file_links;             /*Number of hardlinks inside the archive*/

    /*Dirs info*/
    int num_dir_nodes; /*Number of dir_nodes required to store its entries*/
    int ind_dir_nodes; /*Index of its first dir_node*/
};

struct dir_entry {
    char ename[MY_NAME_MAX];
    int myz_node_ind;
}; 

/*Each dir_node has <DIR_NODE_CAPACITY> dir_entries*/
struct dir_node {
    struct dir_entry entries[DIR_NODE_CAPACITY];
};


/*Temporary structs used for insertion*/

struct hardlink_info {
    ino_t inode_num;            /*File's i-node number*/
    char full_path[PATH_MAX];   /*Location of the compressed file's data*/
    int myz_node_ind;           /*The index of its myz_node*/
    int links_counter;          /*The number of links inside the archive*/
};

struct insert_info {
    size_t next_data_byte; /*Next free data byte*/
    int next_myz_node;     /*Index of the next free myz_node*/
    int next_dir_node;     /*Index of the next free dir_node*/
    int num_myz_nodes;     /*Total number of myz_nodes in the archive*/
    size_t metadata_offset; 
};


/*Temporary struct used for deletion*/

/*Keeps track of the holes created in the archive*/
struct hole {
    size_t offset;
    size_t length;
};

#endif