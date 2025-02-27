#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <fcntl.h>
#include <sys/wait.h>

#include "myz_files.h"
#include "myz_dirs.h"
#include "myz_types.h"
#include "extra_funcs.h"

void compress_file(char* file_name)
{
    pid_t retpid = fork();
    if (retpid < 0)
        handle_error("fork");

    if (retpid == 0) {
        execlp("gzip", "gzip", "-k", "-f", file_name, NULL);
        handle_error("execlp");
    }
    else {
        pid_t tmp = wait(NULL);
        if (tmp != retpid) {
            fprintf(stderr, "wait gzip error\n");
            exit(EXIT_FAILURE);
        }
        return;
    }
}

void decompress_file(char* file_name)
{
    pid_t retpid = fork();
    if (retpid < 0)
        handle_error("fork");

    if (retpid == 0) {
        execlp("gzip", "gzip", "-c", "-d", file_name, NULL);
        handle_error("execlp");
    }
    else {
        pid_t tmp = wait(NULL);
        if (tmp != retpid) {
            fprintf(stderr, "wait gzip error\n");
            exit(EXIT_FAILURE);
        }
        return;
    }
}

void file_scanner(char* file_name, struct stat stinfo, bool compress,
                int* num_myz_nodes, size_t* num_data_bytes, 
                struct vector* vec_hardlinks)
{
    struct hardlink_info* new_hl;
    if (stinfo.st_nlink > 1) {

        /*Check if this file has already been scanned*/
        struct hardlink_info* hl;
        for (size_t i = 0; i < vec_hardlinks->size; i++) {
            hl = vec_hardlinks->array[i];
            if (hl->inode_num != stinfo.st_ino)
                continue;
            
            /*File found, increase its links_counter. 
            If compress is true unlink the previously 
            compressed file*/
            if (hl->links_counter == 1 && compress && unlink(hl->full_path) == -1) 
                handle_error("unlink");
            hl->links_counter++;

            /*Do not scan again this file*/
            return;
        }
    
        /*If file not found, create a struct hardlink_info for this,
        and insert it into the vec_hardlinks vector so that the subsequent 
        scanner calls will know that the file has already been scanned*/
        new_hl = create_hardlink_info(stinfo.st_ino, "", 0, 1);
        vector_insert(vec_hardlinks, new_hl);
    }

    if (compress) {
        compress_file(file_name); 
        
        nlink_t nlink = stinfo.st_nlink;
        char* name_gz = malloc(strlen(file_name) + 4);
        if (name_gz == NULL)
            handle_error("malloc");

        strcpy(name_gz, file_name);
        strcat(name_gz, ".gz"); 

        if (lstat(name_gz, &stinfo) == -1)
            handle_error("lstat");
        
        if (nlink > 1) {
            if (realpath(name_gz, new_hl->full_path) == NULL)
                handle_error("realpath");
        }

        free(name_gz);
    }

    *num_myz_nodes += 1;
    *num_data_bytes += stinfo.st_size;
}

void insert_file(char* archive_ptr, char* file_name, bool compress,
                int myz_node_ind, int links_counter, struct stat stinfo, 
                struct insert_info* ins_inf)
{
    size_t byte_to_write = ins_inf->next_data_byte;
    size_t metadata_offset = ins_inf->metadata_offset;

    char* my_file_name = malloc((strlen(file_name) + 4) * sizeof(char));
    if (my_file_name == NULL)
        handle_error("malloc");
    strcpy(my_file_name, file_name);

    /*Create the myz_node of the new file*/
    struct myz_node new_myz_node = init_myz_node(stinfo);
    new_myz_node.file_data_offset = byte_to_write;
    new_myz_node.file_type = REG_FILE;
    new_myz_node.file_links = (links_counter != 0) ? links_counter : 1;

    if (compress) {
        strcat(my_file_name, ".gz");
        if (lstat(my_file_name, &stinfo) == -1)
            handle_error("lstat");
        new_myz_node.file_compressed_size = stinfo.st_size;
        new_myz_node.file_type = REG_FILE_COMPRESSED;       
    }

    char* dest = archive_ptr + metadata_offset + 
                myz_node_ind * sizeof(struct myz_node);
    memcpy(dest, &new_myz_node, sizeof(struct myz_node));

    /*Copy the file into the archive*/
    int fd = open(my_file_name, O_RDONLY);
    if (fd == -1)
        handle_error("open");

    if (stinfo.st_size > 0) {
        char* fptr = mmap(NULL, stinfo.st_size, PROT_READ, MAP_SHARED, fd, 0);
        if (fptr == MAP_FAILED)
            handle_error("mmap");

        dest = archive_ptr + byte_to_write;
        memcpy(dest, fptr, stinfo.st_size);
        munmap(fptr, stinfo.st_size);
    }

    close(fd);

    /*After insertion, remove the compressed file from the 
    current working directory*/
    if (compress && unlink(my_file_name) == -1)
        handle_error("unlink");

    /*Update insert info*/
    ins_inf->next_data_byte += stinfo.st_size;
    free(my_file_name);             
}

void extract_file(char* archive_ptr, char* file_name, struct myz_node node)
{
    if (node.file_type == REG_FILE) {
        /*If file is not stored in compressed format, create the file 
        in the current working directory and copy its data into it*/
        
        size_t size = node.inode_size;

        int file_fd = open(file_name , O_RDWR | O_CREAT, 0600);  
        if (file_fd == -1) 
            handle_error("open");
        
        if (ftruncate(file_fd, size) == -1)
            handle_error("ftruncate");

        if (size > 0) {
            char* fptr = mmap(NULL, size, PROT_WRITE, MAP_SHARED, file_fd, 0);
            if (fptr == MAP_FAILED)
                handle_error("mmap");

            char* data_pos = archive_ptr + node.file_data_offset;
            memcpy(fptr, data_pos, size);
            munmap(fptr, size);
        }

        close(file_fd);
    }
    else {
        /*File is compressed.*/

        /*Create a temporary file in order to store there its compressed data*/
        char tmp[PATH_MAX] = "/tmp/tmpfileXXXXXX.txt.gz";

        int tmp_fd = mkstemps(tmp, 7);
        if (tmp_fd == -1) 
            handle_error("mkstemp");

        if (ftruncate(tmp_fd, node.file_compressed_size) == -1)
            handle_error("ftruncate");

        char* fptr = mmap(NULL, node.file_compressed_size, PROT_WRITE, 
                        MAP_SHARED, tmp_fd, 0);
        if (fptr == MAP_FAILED)
            handle_error("mmap");
        close(tmp_fd);

        /*Copy the compressed data into the temporary file*/
        char* data_pos = archive_ptr + node.file_data_offset;
        memcpy(fptr, data_pos, node.file_compressed_size);
        munmap(fptr, node.file_compressed_size);
        
        /*Create the new original file in the current working directory*/
        int file_fd = open(file_name , O_RDWR | O_CREAT | O_EXCL, 0600);  
        if (file_fd == -1) 
            handle_error("open");

        int stdout_fd = dup(STDOUT_FILENO);
        if (stdout_fd == -1)
            handle_error("dup");

        if (dup2(file_fd, STDOUT_FILENO) == -1)
            handle_error("dup2");

        close(file_fd);

        /*Decompress the temporary file writing its
        data in stdout, which is the original file*/
        decompress_file(tmp);

        if (dup2(stdout_fd, STDOUT_FILENO) == -1)
            handle_error("dup2");

        close(stdout_fd);

        /*Unlink the temporary file*/
        if (unlink(tmp) == -1)
            handle_error("unlink");
    }
}

void slink_scanner(struct stat stinfo, int* num_myz_nodes, size_t* num_data_bytes)
{
    *num_myz_nodes += 1;
    *num_data_bytes += stinfo.st_size;
}

void insert_slink(char* archive_ptr, char* slink_name, 
                int myz_node_ind, struct stat stinfo, 
                struct insert_info* ins_inf)
{
    size_t byte_to_write = ins_inf->next_data_byte;
    size_t metadata_offset = ins_inf->metadata_offset;

    /*Create the myz_node of the new symlink*/
    struct myz_node new_myz_node = init_myz_node(stinfo);
    new_myz_node.file_compressed_size = 0;
    new_myz_node.file_data_offset = byte_to_write;
    new_myz_node.file_links = 1; 
    new_myz_node.file_type = SLINK;

    char* dest = archive_ptr + metadata_offset + 
                myz_node_ind * sizeof(struct myz_node);
    memcpy(dest, &new_myz_node, sizeof(struct myz_node));

    char* buf = malloc(stinfo.st_size * sizeof(char));
    if (buf == NULL)
        handle_error("malloc");

    ssize_t size;
    if ((size = readlink(slink_name, buf, stinfo.st_size)) == -1)
        handle_error("readlink");

    /*Copy the target of the symlink into the archive*/
    dest = archive_ptr + byte_to_write;
    memcpy(dest, buf, size);
    free(buf);

    ins_inf->next_data_byte += size;
    return;
}

void extract_slink(char* archive_ptr, char* slink_name, struct myz_node node)
{
    char* buf = malloc((node.inode_size + 1) * sizeof(char));
    if (buf == NULL)
        handle_error("malloc");

    char* data_pos = archive_ptr + node.file_data_offset;
    memcpy(buf, data_pos, node.inode_size);
    buf[node.inode_size] = '\0';

    if (symlink(buf, slink_name) == -1) 
        handle_error("symlink");

    free(buf);
}

size_t delete_file(char* archive_ptr, char* name, int myz_node_ind, 
                    int par_myz_node_ind)
{    
    /*Delete the file entry from its parent directory*/
    size_t freed_space = delete_dir_entry(archive_ptr, name, myz_node_ind,
                                        par_myz_node_ind);
    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(struct myz_header));

    struct myz_node file_myz_node = {0};
    char* myz_node_pos = archive_ptr + header.metadata_offset + 
                        myz_node_ind * sizeof(struct myz_node);
    memcpy(&file_myz_node, myz_node_pos, sizeof(struct myz_node));

    /*If links counter is greater than one, the data of the file will not 
    be removed, only its links counter will be decremented*/
    if (file_myz_node.file_links > 1) {
        file_myz_node.file_links--;
        memcpy(myz_node_pos, &file_myz_node, sizeof(struct myz_node));
        return freed_space;
    }

    size_t file_size = (file_myz_node.file_type == REG_FILE_COMPRESSED)
                        ? file_myz_node.file_compressed_size
                        : file_myz_node.inode_size;
    size_t data_offset = file_myz_node.file_data_offset;

    /*Update the header of the archive*/
    struct myz_header new_header = header;
    new_header.metadata_offset -= file_size;
    new_header.num_myz_nodes -= 1;
    new_header.size -= (file_size + sizeof(struct myz_node));
    memcpy(archive_ptr, &new_header, sizeof(struct myz_header));

    /*Perform the necessary shifts to remove the file's data and myz_node*/
    void* shift_dest = archive_ptr + data_offset;
    void* shift_src = shift_dest + file_size;
    size_t shift_len = myz_node_pos - (char*)shift_src;
    memmove(shift_dest, shift_src, shift_len);

    shift_dest = myz_node_pos - file_size;
    shift_src = myz_node_pos + sizeof(struct myz_node);
    shift_len = archive_ptr + header.size - (char*)shift_src;
    memmove(shift_dest, shift_src, shift_len);

    /*Update the myz_nodes array of the archive*/
    char* tmp = archive_ptr + new_header.metadata_offset;
    struct myz_node* myz_nodes_arr = (struct myz_node*)tmp;

    /*Files that were placed after the removed file will have 
    their data shifted by the size of the removed file.*/
    for (int i = 0; i < new_header.num_myz_nodes; i++)
        if (myz_nodes_arr[i].file_type != 0 && 
            myz_nodes_arr[i].file_data_offset > data_offset)
            myz_nodes_arr[i].file_data_offset -= file_size;

    /*Update the dir_nodes array of the archive*/
    tmp += new_header.num_myz_nodes * sizeof(struct myz_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;

    /*Files whose myz_node was placed after the myz_node of the removed 
    file in myz_nodes array, will have their myz_node left by one position*/
    for (int i = 0; i < new_header.num_dir_nodes; i++) 
        for (int j = 0; j < DIR_NODE_CAPACITY; j++)
            if (dir_nodes_arr[i].entries[j].myz_node_ind > myz_node_ind)
                dir_nodes_arr[i].entries[j].myz_node_ind--;

    freed_space += file_size + sizeof(struct myz_node);
    return freed_space;
}