#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fcntl.h>
#include <string.h>

#include "myz_types.h"
#include "myz_dirs.h"
#include "myz_files.h"
#include "extra_funcs.h"
#include "input_funcs.h"
#include "myz.h"

/*Finds an unused name in the current working directory to use for the extracted 
entity when the one that is stored in the archive already exists. Appends numbers 
in an ascending order at the end of the name until the new name does not exist*/

static char* find_unused_name(char* name) {
    char* new_name = malloc(MY_NAME_MAX * sizeof(char));
    if (new_name == NULL)
        handle_error("malloc");
    strcpy(new_name, name);

    /*Check if the current name exists*/
    if (access(new_name, F_OK) == -1)
        return new_name; 

    /*For entities with a specific format append 
    the number before the last dot*/
    char* dot_pos = strrchr(new_name, '.');
    int num = 1;
    if (dot_pos == NULL) {
        dot_pos = new_name + strlen(new_name);
        while (access(new_name, F_OK) == 0) {
            sprintf(dot_pos, "(%d)", num);
            num++;
        }
    }
    else { /*For entities without a specific format or dirs append 
            the number at the end of the name*/
        char num_str[MY_NAME_MAX];
        while(access(new_name, F_OK) == 0) {
            strcpy(new_name, name);
            sprintf(num_str, "(%d)", num);
            memmove(dot_pos + strlen(num_str), dot_pos, strlen(dot_pos));
            memcpy(dot_pos, num_str, strlen(num_str));
            num++;
        }
    }

    return new_name;
}

/*Given an entity name and its myz_node index in the archive;
extracts it to the current working directory*/

static void extract(char* archive_ptr, struct myz_header header, 
                    char* entity_name, int myz_node_ind) 
{
    struct myz_node node = {0};
    char* myz_pos = archive_ptr + header.metadata_offset + 
                    myz_node_ind * sizeof(struct myz_node);
    memcpy(&node, myz_pos, sizeof(struct myz_node));

    char* cwd = malloc(PATH_MAX * sizeof(char));
    if (cwd == NULL)
        handle_error("malloc");

    if (getcwd(cwd, PATH_MAX) == NULL)
        handle_error("getcwd");

    char* my_name = strdup(entity_name);
    if (my_name == NULL)
        handle_error("malloc");

    /*Create the path of the extracted entity in the cwd*/
    char* prev_token = NULL;
    char* token = strtok(my_name, "/");
    while (token) {
        prev_token = token;
        token = strtok(NULL, "/");
        if (token != NULL) {
            /*Token is a dir and not the requested entity, 
            create it and set it as the cwd*/
            char* tmp = find_unused_name(prev_token);
            
            if (mkdir(tmp, 0700) == -1)
                handle_error("mkdir");

            if (chdir(tmp) == -1)
                handle_error("chdir");
            
            free(tmp);
        }
    }
    
    char* actual_name = find_unused_name(prev_token);

    /*Extract the entity into the final cwd*/
    if (node.num_dir_nodes > 0) 
        extract_dir(archive_ptr, actual_name, node, header);
    else if (node.file_type == SLINK) 
        extract_slink(archive_ptr, actual_name, node);
    else 
        extract_file(archive_ptr, actual_name, node);

    free(my_name);
    free(actual_name);

    /*Return to the original cwd*/
    if (chdir(cwd) == -1)
        handle_error("chdir");

    free(cwd);
}

/*Searches for <entity_name> in the archive and returns its myz_node index if found; 
otherwise, returns -1.
- If <par_myz_node_ind> is not NULL, stores the myz_node index of the directory 
  containing this entity (0 if it's in the root directory). 
- If <occurence> is not NULL, stores the version number of the directory where 
  this entity was found, as there can be multiple directories with the same name 
  but different content.
- If the entity is found but its myz_node index is less than <after_ind>, it is ignored.*/

static int search(char* archive_ptr, char* entity_name, int* occurence, 
                    int after_ind, int* par_myz_node_ind)
{   
    int entity_len = strlen(entity_name);
    char last_char = entity_name[entity_len-1];

    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(struct myz_header));

    int root_dir_nodes = calc_dir_nodes(header.num_root_entries);
    int occ = 1;
    
    /*The location of the dir nodes of root*/
    char* tmp = archive_ptr + header.size - 
                root_dir_nodes * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;
    int parent = -1;

    for (int i = 0; i < root_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* entry = dir_nodes_arr[i].entries[j].ename;
            int entry_myz_ind = dir_nodes_arr[i].entries[j].myz_node_ind;

            if (entry_myz_ind < after_ind)
                continue;

            if (strcmp(entry, "") == 0)
                break;
            
            if (strcmp(entry, ".") == 0 || strcmp(entry, "..") == 0)
                continue;
            
            /*Entity found in root*/
            if (strcmp(entity_name, entry) == 0) {
                if (occurence != NULL) 
                    *occurence = 1;
                if (par_myz_node_ind != 0)
                    *par_myz_node_ind = 0; 
                
                return entry_myz_ind;
            }

            /*Check if this entry is a substring of the requested entity*/
            char* prefix = strstr(entity_name, entry);
            if (prefix != entity_name)
                continue;
            
            /*This entry shares a common prefix with the requested entity*/
            int common_prefix_len = strlen(entry);
            if (entity_name[common_prefix_len] != '/')
                continue;
            
            /*Remove this common prefix from the name and call dir_search for the 
            remaining part*/
            char* substr = malloc((entity_len-common_prefix_len+2) * sizeof(char));
            if (substr == NULL)
                handle_error("malloc");

            /*The entry to be searched by this dir_search will be passed via strtok.*/
            sprintf(substr, ".%s", &entity_name[common_prefix_len]);
            strtok(substr, "/");
            int ret_val = dir_search(archive_ptr, entry_myz_ind, header,
                                            last_char == '/', &parent);
            free(substr);

            if (ret_val == -1) { 
                occ++; 
                continue;
            }
            else { 
                if (occurence != NULL)
                    *occurence = occ;
                if (par_myz_node_ind)
                    *par_myz_node_ind = parent;

                return ret_val;
            }
        }
    }

    if (occurence != NULL)
        *occurence = -1;

    return -1;
}

static size_t build_root_dir_nodes(char** list, int length, char* dir_pos,
                    struct vector* vec_hardlinks, struct vector* my_vec_hardlinks,
                    struct dir_node first_dnode, size_t first_dnode_ind, 
                    size_t next_myzn) 
{   
    int next_myz_node = next_myzn;
    struct dir_node dnode = first_dnode;
    int j = first_dnode_ind;
    char* curr_pos = dir_pos;
    struct stat satmp;

    for (int i = 0; i < length; i++, j++) {
        if (j == DIR_NODE_CAPACITY) {
            memcpy(curr_pos, &dnode, sizeof(struct dir_node));
            memset(&dnode, 0, sizeof(struct dir_node));
            curr_pos += sizeof(struct dir_node);
            j = 0;
        }

        char* my_name = safe_name(list[i]);
        if (strcmp(my_name, list[i]) != 0) {
            printf("%s saved as: %s\n", list[i], my_name);
            strcpy(dnode.entries[j].ename, my_name);
        }
        else {
            strcpy(dnode.entries[j].ename, list[i]);
        }
        free(my_name);

        if (lstat(list[i], &satmp) == -1)
            handle_error("lstat");
        
        /*Directories, symlinks, and files with nlink == 1 are 
        stored as new entries in the root. */
        int tmp = satmp.st_mode & S_IFMT;
        if (tmp == S_IFLNK || tmp == S_IFDIR || 
            (tmp == S_IFREG && satmp.st_nlink <= 1)) {

            dnode.entries[j].myz_node_ind = next_myz_node++;
            continue;
        }

        /*Regular files with nlink > 1*/
        
        /*Look for this file in vec_hardlinks vector. 
        This vector has all the regular files with 
        nlink > 1 AND links_counter (links inside the archive) > 1*/
        
        struct hardlink_info* tmphl = NULL;
        bool found = false;
        size_t k;

        for (k = 0; k < vec_hardlinks->size; k++) {
            tmphl = vec_hardlinks->array[k];
            if (tmphl->inode_num == satmp.st_ino && tmphl->myz_node_ind != 0) {
                /*This hardlink has already been assigned a myz_node index, 
                indicating that it was previously inserted into the archive. 
                The same myz_node index is reused. 
                Although this cannot happen for the root, this approach is used
                for consistency with insert_dir. */
                dnode.entries[j].myz_node_ind = tmphl->myz_node_ind; 
                found = true;
                break;
            } 
            else if (tmphl->inode_num == satmp.st_ino) { 
                /*The entry is found but not yet assigned a myz_node. 
                The root will now insert it. 
                Update the vector to inform others that the insertion 
                is complete.*/
                tmphl->myz_node_ind = next_myz_node;
                found = true;
                break;
            }
        }
        
        /*Found but has been inserted from another insertion, continue*/
        if (found && tmphl->myz_node_ind != next_myz_node)
            continue;

        /*Root will insert it*/
        struct hardlink_info new_hl = {0};
        new_hl.links_counter = 1;
        new_hl.inode_num = satmp.st_ino;
        new_hl.myz_node_ind = next_myz_node;

        /*if not found, this is the only existence of this hardlink 
        in the archive (it has links_counter == 1)*/
        if (found == false) 
            tmphl = &new_hl;

        struct hardlink_info* ptr = create_hardlink_info(tmphl->inode_num, 
                                    tmphl->full_path, tmphl->myz_node_ind, 
                                    tmphl->links_counter);

        /*In this vector, i store the files with nlink > 1 
        that i have to insert*/
        vector_insert(my_vec_hardlinks, ptr);    
        dnode.entries[j].myz_node_ind = next_myz_node++;
    }
    
    if (j != 0) {
        memcpy(curr_pos, &dnode, sizeof(struct dir_node));
        memset(&dnode, 0, sizeof(struct dir_node));
    }

    return next_myz_node;
}

static void insert_root_entries(char** list, int length, char* archive_ptr, 
                    struct vector* vec_hardlinks, struct vector* my_vec_hardlinks,
                    bool compress, size_t next_myzn, struct insert_info* ins_inf) 
{
    int next_myz_node = next_myzn;
    struct stat satmp;

    /*Keep the index in my_vec_hardlinks of the next file with 
    nlink > 1 that i have to insert in the archive*/
    size_t next_my_hardlink_ind = 0; 

    for (int i = 0; i < length; i++) {
        if (lstat(list[i], &satmp) == -1)
            handle_error("lstat");
        
        int tmp = satmp.st_mode & S_IFMT;
        if (tmp == S_IFDIR) {
            insert_dir(archive_ptr, list[i], compress, next_myz_node, 0, 
                        satmp, ins_inf, vec_hardlinks);
        }
        else if (tmp == S_IFLNK) {
            insert_slink(archive_ptr, list[i], next_myz_node, satmp, ins_inf);
        }
        else if (tmp == S_IFREG && satmp.st_nlink <= 1) {
            insert_file(archive_ptr, list[i], compress, next_myz_node, 1, 
                        satmp, ins_inf);
        }
        else { /*Regular files with nlink > 1*/
            struct hardlink_info* tmp = NULL;
            if (next_my_hardlink_ind != my_vec_hardlinks->size)
                tmp = my_vec_hardlinks->array[next_my_hardlink_ind];

            if (tmp == NULL || tmp->inode_num != satmp.st_ino) 
                continue; 

            /*When a file has link counter > 1, compression is done
            during insertion (not during scanning)*/
            if (tmp->links_counter > 1 && compress)
                compress_file(list[i]);
            
            insert_file(archive_ptr, list[i], compress, next_myz_node, 
                        tmp->links_counter, satmp, ins_inf);

            next_my_hardlink_ind++;
        }
        next_myz_node++;
    }        
}

void myz_create(char* archive_name, char** list, int length, bool compress) 
{  
    input_list_filter(&list, &length);

    int fd = open(archive_name, O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd == -1) 
        handle_error("open");

    size_t data_bytes = 0;
    int num_myz_nodes = 1;
    int num_dir_nodes = calc_dir_nodes(length);
    
    /*This vector stores information about files with nlink > 1, 
    which will be inserted into the archive.*/
    struct vector* vec_hardlinks = vector_init(free);
    
    for (int i = 0; i < length; i++)    
        call_scanner(list[i], compress, &data_bytes, &num_myz_nodes, 
                    &num_dir_nodes, vec_hardlinks); 

    /*Remove from the vec_hardlinks vector all hardlinks that have
    links_counter <= 1. They are just files with nlink > 1, but no other 
    hardlink to the same file is inserted in the archive*/
    struct vector* new_vec_hardlinks = vector_init(free);
    for (size_t i = 0; i < vec_hardlinks->size; i++) {
        struct hardlink_info* tmp = vec_hardlinks->array[i];
        if (tmp->links_counter <= 1)
            continue;
        tmp = create_hardlink_info(tmp->inode_num, tmp->full_path, 
                                tmp->myz_node_ind, tmp->links_counter);
        vector_insert(new_vec_hardlinks, tmp);
    }
    vector_destroy(vec_hardlinks);
    vec_hardlinks = new_vec_hardlinks;

    /*mmap the archive*/
    size_t archive_size = sizeof(struct myz_header) + data_bytes + 
                        num_myz_nodes * sizeof(struct myz_node) +
                        num_dir_nodes * sizeof(struct dir_node);

    if (ftruncate(fd, archive_size) == -1)
        handle_error("ftruncate");

    char* archive_ptr = mmap(NULL, archive_size, PROT_READ | PROT_WRITE, 
                            MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    /*Create the header*/
    struct myz_header header = {0};
    header.size = archive_size;
    header.metadata_offset = sizeof(struct myz_header) + data_bytes;
    header.num_myz_nodes = num_myz_nodes;
    header.num_dir_nodes = num_dir_nodes;
    header.num_root_entries = length;
    memcpy(archive_ptr, &header, sizeof(struct myz_header));

    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");
    
    /*Create root's myz_node*/
    struct myz_node root_myz_node = init_myz_node(sa);
    root_myz_node.num_dir_nodes = calc_dir_nodes(length);
    root_myz_node.ind_dir_nodes = -1;
    char* root_myz_dest = archive_ptr + header.metadata_offset; 
    memcpy(root_myz_dest, &root_myz_node, sizeof(struct myz_node));
    
    /*Write the new entries in the root's dir_nodes*/
    struct vector* my_vec_hardlinks = vector_init(free);
    int next_myz_node = 1;
    char* dir_pos = archive_ptr + archive_size -
                    root_myz_node.num_dir_nodes * sizeof(struct dir_node);
    struct dir_node dnode = {0};
    int j = 0;
    next_myz_node = build_root_dir_nodes(list, length, dir_pos, vec_hardlinks, 
                                        my_vec_hardlinks, dnode, j, next_myz_node);
  
    struct insert_info ins_inf = {0};
    ins_inf.next_dir_node = 0;
    ins_inf.next_data_byte = sizeof(struct myz_header);
    ins_inf.next_myz_node = next_myz_node;
    ins_inf.metadata_offset = header.metadata_offset;
    ins_inf.num_myz_nodes = header.num_myz_nodes;

    /*Insertion of the new entities*/
    insert_root_entries(list, length, archive_ptr, vec_hardlinks, 
                        my_vec_hardlinks, compress, 1, &ins_inf);

    for (int i = 0; i < length; i++)
        free(list[i]);
    free(list);

    vector_destroy(vec_hardlinks);
    vector_destroy(my_vec_hardlinks);

    munmap(archive_ptr, archive_size);
}

void myz_append(char* archive_name, char** list, int length, bool compress) 
{
    if (access(archive_name, F_OK) == -1)
        return myz_create(archive_name, list, length, compress);
    
    input_list_filter(&list, &length);
    int fd = open(archive_name, O_RDWR);
    if (fd == -1)
        handle_error("open");

    struct myz_header prev_header = {0};
    if (read(fd, &prev_header, sizeof(struct myz_header)) == -1)
        handle_error("read");

    close(fd);

    int root_dir_nodes = calc_dir_nodes(prev_header.num_root_entries);

    /*If the last dir_node of the root is not full, continue writing the new 
    entries there*/
    printf("here\n");
    int avail_entries = root_dir_nodes * DIR_NODE_CAPACITY - 
                               prev_header.num_root_entries;
    int extra_root_dir_nodes = calc_dir_nodes(length - avail_entries);
    
    size_t extra_data_bytes = 0;
    int extra_myz_nodes = 0;
    int extra_dir_nodes = extra_root_dir_nodes;
    struct vector* vec_hardlinks = vector_init(free);
    for (int i = 0; i < length; i++)    
        call_scanner(list[i], compress, &extra_data_bytes, &extra_myz_nodes, 
                    &extra_dir_nodes, vec_hardlinks); 

    /*Same logic as the create*/
    struct vector* new_vec_hardlinks = vector_init(free);
    for (size_t i = 0; i < vec_hardlinks->size; i++) {
        struct hardlink_info* tmp = vec_hardlinks->array[i];
        if (tmp->links_counter <= 1)
            continue;
        tmp = create_hardlink_info(tmp->inode_num, tmp->full_path, 
                                tmp->myz_node_ind, tmp->links_counter);
        vector_insert(new_vec_hardlinks, tmp);
    }
    vector_destroy(vec_hardlinks);
    vec_hardlinks = new_vec_hardlinks;

    /*Knowing the final size of the archive we can ftruncate it and 
    then mmap it*/
    int new_size = prev_header.size + extra_data_bytes + 
                    extra_myz_nodes * sizeof(struct myz_node) +
                    extra_dir_nodes * sizeof(struct dir_node);

    fd = open(archive_name, O_RDWR);
    if (fd == -1)
        handle_error("open");
    
    if (ftruncate(fd, new_size) == -1)
        handle_error("ftruncate");

    char* archive_ptr = mmap(NULL, new_size, PROT_READ | PROT_WRITE, 
                            MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    /*Update the header*/
    struct myz_header new_header = prev_header;
    new_header.num_root_entries += length;
    new_header.size = new_size;
    new_header.num_myz_nodes += extra_myz_nodes;
    new_header.num_dir_nodes += extra_dir_nodes;
    new_header.metadata_offset += extra_data_bytes;
    memcpy(archive_ptr, &new_header, sizeof(struct myz_header));

    /*Perform the necessary shifts to create space (holes) for inserting 
    the new entities. */
    char* myz_prev_pos = archive_ptr + prev_header.metadata_offset;
    char* myz_new_pos = archive_ptr + new_header.metadata_offset;
    size_t myz_len = prev_header.num_myz_nodes * sizeof(struct myz_node);

    char* dir_prev_pos = archive_ptr + prev_header.metadata_offset + 
                        prev_header.num_myz_nodes * sizeof(struct myz_node);
    char* dir_new_pos = archive_ptr + new_header.metadata_offset +
                        new_header.num_myz_nodes * sizeof(struct myz_node);
    size_t dir_len = (prev_header.num_dir_nodes - root_dir_nodes) * 
                    sizeof(struct dir_node);

    char* dir_root_prev_pos = archive_ptr + prev_header.size - 
                            root_dir_nodes * sizeof(struct dir_node);
    char* dir_root_new_pos = archive_ptr + new_header.size - 
                            (root_dir_nodes + extra_root_dir_nodes) * 
                            sizeof(struct dir_node);
    size_t dir_root_len = root_dir_nodes * sizeof(struct dir_node);
    
    memmove(dir_root_new_pos,  dir_root_prev_pos, dir_root_len);
    memmove(dir_new_pos, dir_prev_pos, dir_len);
    memmove(myz_new_pos, myz_prev_pos, myz_len);

    /*Update root's myz_node*/
    char* root_myz_node_pos = archive_ptr + new_header.metadata_offset;
    struct myz_node new_root_myz = {0};
    memcpy(&new_root_myz, root_myz_node_pos, sizeof(struct myz_node));
    new_root_myz.num_dir_nodes += extra_root_dir_nodes;
    memcpy(root_myz_node_pos, &new_root_myz, sizeof(struct myz_node));

    /*Write the new entries in the root's dir_nodes*/
    char* dir_pos = archive_ptr + new_header.size - 
                    (extra_root_dir_nodes + 1) * sizeof(struct dir_node);
    struct dir_node dnode = {0};
    memcpy(&dnode, dir_pos, sizeof(dnode));
    int j = DIR_NODE_CAPACITY - avail_entries;
    struct vector* my_vec_hardlinks = vector_init(free);
    int next_myz_node = prev_header.num_myz_nodes;

    next_myz_node = build_root_dir_nodes(list, length, dir_pos, vec_hardlinks, 
                                        my_vec_hardlinks, dnode, j, next_myz_node);
    
    struct insert_info ins_inf = {0};
    ins_inf.next_dir_node = prev_header.num_dir_nodes - root_dir_nodes;
    ins_inf.next_data_byte = prev_header.metadata_offset;
    ins_inf.next_myz_node = next_myz_node;
    ins_inf.metadata_offset = new_header.metadata_offset;
    ins_inf.num_myz_nodes = new_header.num_myz_nodes;    
    next_myz_node = prev_header.num_myz_nodes;

    /*Insertion of the new entities*/
    insert_root_entries(list, length, archive_ptr, vec_hardlinks, 
                    my_vec_hardlinks, compress, prev_header.num_myz_nodes,
                    &ins_inf);

    for (int i = 0; i < length; i++)
        free(list[i]);
    free(list);

    vector_destroy(vec_hardlinks);
    vector_destroy(my_vec_hardlinks);

    munmap(archive_ptr, new_size);
}

void myz_print(char* archive_name, bool print_metadata)
{
    int fd = open(archive_name, O_RDWR);
    if (fd == -1)
        handle_error("open");

    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");

    char* archive_ptr = mmap(NULL, sa.st_size, PROT_READ, MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(struct myz_header));

    struct myz_node root_myz_node = {0};
    char* root_myz_pos = archive_ptr + header.metadata_offset;
    memcpy(&root_myz_node, root_myz_pos, sizeof(struct myz_node));

    int num_root_dir_nodes = root_myz_node.num_dir_nodes;
    char* tmp = archive_ptr + sa.st_size - 
                num_root_dir_nodes * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;
    struct myz_node tmp_myz_node = {0};

    for (int i = 0; i < num_root_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            if (strcmp(dir_nodes_arr[i].entries[j].ename, "") == 0) 
                break;
            
            int entry_myz_ind = dir_nodes_arr[i].entries[j].myz_node_ind;
            char* entry_myz_pos = archive_ptr + header.metadata_offset +
                                entry_myz_ind * sizeof(struct myz_node);

            memcpy(&tmp_myz_node, entry_myz_pos, sizeof(struct myz_node));

            if (print_metadata) 
                print_mtdt(tmp_myz_node);

            if (tmp_myz_node.num_dir_nodes > 0) { 
                /*Its a dir, print its name and call the 
                print_dir_entries in order to be printed recursively*/
                printf("%s/\n", dir_nodes_arr[i].entries[j].ename);
                print_dir_entries(archive_ptr, dir_nodes_arr[i].entries[j].ename,
                                tmp_myz_node, header.metadata_offset, 
                                header.num_myz_nodes, print_metadata);
            }
            else { /*Its a file*/
                printf("%s", dir_nodes_arr[i].entries[j].ename);
                if (tmp_myz_node.file_type == SLINK && print_metadata) {
                    char* buf = malloc(tmp_myz_node.inode_size * sizeof(char));
                    char* data_pos = archive_ptr + tmp_myz_node.file_data_offset;
                    memcpy(buf, data_pos, tmp_myz_node.inode_size);
                    printf(" -> %.*s", (int)tmp_myz_node.inode_size, buf);
                    free(buf);
                }
                printf("\n");
            }
        }
    }
}

void myz_query(char* archive_name, char** list, int length) 
{
    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");

    int fd = open(archive_name, O_RDWR);
    if (fd == -1)  
        handle_error("open");
    
    char* archive_ptr = mmap(NULL, sa.st_size, PROT_READ, MAP_SHARED, fd, 0);    
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    /*For aligned output*/
    int max_length = 0;
    for (int i = 0; i < length; i++) {
        int length = strlen(list[i]);
        if (length > max_length)
            max_length = length;
    } 

    for (int i = 0; i < length; i++) {
        int occurence;
        char* tmp = remove_multiple_slashes(list[i], true);
        int found = search(archive_ptr, tmp, &occurence, 1, NULL);
        printf("%-*s: %sfound\n", max_length + 1, list[i], 
                (found == -1) ? "not " : "    ");
        free(tmp);
    }

    munmap(archive_ptr, sa.st_size);
}

void myz_extract(char* archive_name, char** list, int length)
{
    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");

    int fd = open(archive_name, O_RDWR);
    if (fd == -1)  
        handle_error("open");
    
    char* archive_ptr = mmap(NULL, sa.st_size, PROT_READ, MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(struct myz_header));

    if (length == 0) { /*Extract all*/
        int root_dir_nodes = calc_dir_nodes(header.num_root_entries);
        char* tmp = archive_ptr + header.size - 
                    root_dir_nodes * sizeof(struct dir_node);
        struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;

        for (int i = 0; i < root_dir_nodes; i++) {
            for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
                char* entry = dir_nodes_arr[i].entries[j].ename;
                int myz_ind = dir_nodes_arr[i].entries[j].myz_node_ind;

                if (strcmp(entry, "") == 0)
                    break;

                if (strcmp(entry, ".") == 0 || strcmp(entry, "..") == 0)
                    continue; 

                extract(archive_ptr, header, entry, myz_ind);
            }
        }
    }
    else {
        for (int i = 0; i < length; i++) {
            char* tmp = remove_multiple_slashes(list[i], true);
            int ret_myz_ind = 0;
            bool found = false;

            /*Extract all versions of the given entity.
            We can have multiple entities with the same name*/
            for (int j = 1; ;j++) {
                ret_myz_ind = search(archive_ptr, tmp, NULL, ret_myz_ind+1, NULL);
                
                if (ret_myz_ind == -1) 
                    break;

                found = true;
                extract(archive_ptr, header, tmp, ret_myz_ind);
            }
            
            if (!found)
                printf("%s not found\n", list[i]);;
        }
    }
}

void myz_delete(char* archive_name, char** list, int length)
{
    int fd = open(archive_name, O_RDWR);
    if (fd == -1)
        handle_error("open");

    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");

    char* archive_ptr = mmap(NULL, sa.st_size, PROT_READ | PROT_WRITE, 
                            MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("aptr");

    struct myz_header header = {0};
    struct myz_node node = {0};
    size_t freed_space = 0;

    for (int i = 0; i < length; i++) {
        char* tmp_name = remove_multiple_slashes(list[i], false);
        int parent_myz_ind = -1;
        int myz_node_ind = search(archive_ptr, tmp_name, NULL, 1, &parent_myz_ind); 

        if (myz_node_ind == -1) {
            free(tmp_name);
            fprintf(stderr, "%s Not Found\n", list[i]);
            continue;
        }
        
        /*After each deletion, the header will be modified*/
        memcpy(&header, archive_ptr, sizeof(struct myz_header));
        
        char* node_pos = archive_ptr + header.metadata_offset + 
                        myz_node_ind * sizeof(struct myz_node);
        memcpy(&node, node_pos, sizeof(struct myz_node));

        if (node.num_dir_nodes > 0) 
            freed_space += delete_dir(archive_ptr, tmp_name, myz_node_ind,
                                        parent_myz_ind);
        else 
            freed_space += delete_file(archive_ptr, tmp_name, myz_node_ind, 
                                        parent_myz_ind);

        free(tmp_name);
    }

    munmap(archive_ptr, sa.st_size);
    if (ftruncate(fd, sa.st_size - freed_space) == -1)
        handle_error("ftruncate");

    close(fd);
}

void myz_test(char* archive_name) {
    struct stat sa;
    if (lstat(archive_name, &sa) == -1)
        handle_error("lstat");

    int fd = open(archive_name, O_RDWR);
    if (fd == -1)  
        handle_error("open");
    
    char* archive_ptr = mmap(NULL, sa.st_size, PROT_READ, MAP_SHARED, fd, 0);
    if (archive_ptr == MAP_FAILED)
        handle_error("mmap");
    close(fd);

    printf_debugger(archive_ptr);
    munmap(archive_ptr, sa.st_size);
}