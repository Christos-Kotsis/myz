#define _GNU_SOURCE

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <time.h>

#include "extra_funcs.h"
#include "myz_files.h"
#include "myz_dirs.h"

struct myz_node init_myz_node(struct stat stinfo)
{
    struct myz_node new = {0};
    new.inode_num = stinfo.st_ino;
    new.inode_size = stinfo.st_size;
    new.inode_group_id = stinfo.st_gid;
    new.inode_user_id = stinfo.st_uid;
    new.inode_links = stinfo.st_nlink;
    new.inode_mode = stinfo.st_mode;
    new.inode_mtime = stinfo.st_mtime;
    return new;
}

void print_mtdt(struct myz_node node) 
{
    char* modes[] = {"---", " --x ", "-w-", "-wx", 
                    "r--", "r-x", "rw-", "rwx"};

    char type, perms[10] = "";
    
    switch(node.inode_mode & S_IFMT) {
    case (S_IFREG):
        type = '-';
        break;
    case (S_IFDIR):
        type = 'd';
        break;
    case (S_IFLNK):
        type = 'l';
        break;
    }
    
    strcat(perms, modes[GET_USER_RIGHTS(node.inode_mode)]);
    strcat(perms, modes[GET_GROUP_RIGHTS(node.inode_mode)]);
    strcat(perms, modes[GET_OTHER_RIGHTS(node.inode_mode)]);

    printf("%c%s%3ld %5d/%-5d %7ld %.12s ", 
        type, perms, node.inode_links, 
        node.inode_user_id, node.inode_group_id, 
        node.inode_size, ctime(&node.inode_mtime) + 4);  
}


struct hardlink_info* create_hardlink_info(ino_t inode_num, char* full_path, 
                                        int myz_node_ind, int links_counter)
{
    struct hardlink_info* new = malloc(sizeof(struct hardlink_info));
    if (new == NULL)
        handle_error("malloc");
    new->inode_num = inode_num;
    strcpy(new->full_path, full_path);
    new->links_counter = links_counter;
    new->myz_node_ind = myz_node_ind;
    return new;
}

int* create_int(int value) 
{
    int* new = malloc(sizeof(int));
    if (new == NULL)
        handle_error("malloc");
    *new = value;
    return new;
}

int compare_int_ptrs(const void* x, const void* y)
{
    const int* p1 = *(int**)x;
    const int* p2 = *(int**)y;
    return *p1 - *p2;
}


struct hole* create_hole(size_t offset, size_t length)
{
    struct hole* new = malloc(sizeof(struct hole));
    if (new == NULL)
        handle_error("malloc");
    new->offset = offset;
    new->length = length;
    return new;
}

int compare_hole_ptrs(const void* x, const void* y)
{
    const struct hole* p1 = *(struct hole**)x;
    const struct hole* p2 = *(struct hole**)y;
    return p1->offset - p2->offset;
}

void call_scanner(char* name, bool compress, size_t* num_data_bytes,
                int* num_myz_nodes, int* num_dir_nodes, 
                struct vector* vec_hardlinks)
{   
    struct stat sa;
    if (lstat(name, &sa) == -1)
        handle_error("lstat");

    switch (sa.st_mode & S_IFMT) {
    case (S_IFLNK):
        slink_scanner(sa, num_myz_nodes, num_data_bytes);
        break;
    case (S_IFDIR):
        dir_scanner(name, compress, num_data_bytes, num_myz_nodes, 
                    num_dir_nodes, vec_hardlinks);
        break;
    case (S_IFREG):
        file_scanner(name, sa, compress, num_myz_nodes, num_data_bytes, 
                    vec_hardlinks);
        break;
    default:
        fprintf(stderr, "Unknown type: %s\n", name);
        exit(EXIT_FAILURE);
    }
}

void printf_debugger(char* archive_ptr) 
{
    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(header));

    printf("\nHEADER\n======\n\n");
    printf("size:               %ld\n", header.size);
    printf("metadata_offset:    %ld\n", header.metadata_offset);
    printf("num_dir_nodes:      %d\n", header.num_dir_nodes);
    printf("num_myz_nodes       %d\n", header.num_myz_nodes);
    printf("num_root_entries:   %d\n", header.num_root_entries);

    printf("\n\n=====DATA=====\n\n");

    char* pos = archive_ptr + header.metadata_offset;
    struct myz_node tmp1;
    printf("\n\nMYZ_NODES\n=========\n\n");
    
    for (int i = 0; i < header.num_myz_nodes; 
        i++, pos += sizeof(struct myz_node)) {
        
        printf("* MYZ_NODE %d:\n", i);
        memcpy(&tmp1, pos, sizeof(tmp1));

        printf("\tfile_compressed_size: %ld\n", tmp1.file_compressed_size);
        printf("\tfile_data_offset:     %ld\n", tmp1.file_data_offset);
        printf("\tfile_links:           %d\n", tmp1.file_links);
        printf("\tfile_type:            %d\n", tmp1.file_type);
        printf("\tnum_dir_nodes:        %d\n", tmp1.num_dir_nodes);
        printf("\tind_dir_nodes:        %d\n", tmp1.ind_dir_nodes);
        printf("\n");
    }

    struct dir_node tmp2;
    printf("\n\nDIR_NODES\n==========\n\n");
    
    for (int i = 0; i < header.num_dir_nodes; 
        i++, pos += sizeof(struct dir_node)) {
        
        memcpy(&tmp2, pos, sizeof(tmp2));
        printf("* DIR_NODE %d:\n", i);
        
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) 
            printf("\t%s --> %d\n", tmp2.entries[j].ename, 
                                    tmp2.entries[j].myz_node_ind);
        
        printf("\n");
    }

    printf("Final size: %ld\n", pos - archive_ptr);
}