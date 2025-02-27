#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>
#include <string.h>
#include <dirent.h>

#include "myz_dirs.h"
#include "myz_files.h"
#include "myz_types.h"
#include "extra_funcs.h"

void dir_scanner(char* dir_name, bool compress, size_t* num_data_bytes,
                int* num_myz_nodes, int* num_dir_nodes, 
                struct vector* vec_hardlinks)
{
    char* cwd_buf = malloc(PATH_MAX * sizeof(char));
    if (cwd_buf == NULL)
        handle_error("malloc");

    getcwd(cwd_buf, PATH_MAX);

    DIR* dirptr = opendir(dir_name);
    if (dirptr == NULL)
        handle_error("opendir");
                
    if (chdir(dir_name) == -1)
        handle_error("chdir");

    char* child_name = malloc(MY_NAME_MAX * sizeof(char));
    if (child_name == NULL)
        handle_error("malloc");

    int counter = 0;
    if (compress == false) { /*No new entries will be created, just call 
                the appropriate scanner for each entry of the directory*/
        for (struct dirent* de = readdir(dirptr); de; de = readdir(dirptr)) {
            counter++;

            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
        
            strcpy(child_name, de->d_name);
            call_scanner(child_name, compress, num_data_bytes, num_myz_nodes, 
                        num_dir_nodes, vec_hardlinks);
        }
    }
    else { 
        /*Files are compressed during the scanning phase, which means the directory 
        may contain temporary gzipped files. To avoid traversing the directory while 
        creating new files, I first store its entries in a vector and then traverse 
        this vector.*/
        struct vector* my_entries = vector_init(free);
        for (struct dirent* de = readdir(dirptr); de; de = readdir(dirptr)) {
            counter++;

            if (strcmp(de->d_name, ".") == 0 || strcmp(de->d_name, "..") == 0)
                continue;
                
            char* new = strdup(de->d_name);
            if (new == NULL)
                handle_error("strdup");
            vector_insert(my_entries, new);
        }

        for (size_t i = 0; i < my_entries->size; i++) 
            call_scanner(my_entries->array[i], compress, num_data_bytes, 
                        num_myz_nodes, num_dir_nodes, vec_hardlinks);
        vector_destroy(my_entries);
    }

    if (chdir(cwd_buf) == -1)
        handle_error("chdir");

    closedir(dirptr);
    
    free(cwd_buf);
    free(child_name);

    /*For the directory itself one myz_node and some dir_nodes are needed*/
    *num_myz_nodes += 1;
    *num_dir_nodes += calc_dir_nodes(counter);
}

void insert_dir(char* archive_ptr, char* dir_name, bool compress, 
                int myz_node_ind, int par_myz_node_ind, struct stat stinfo,
                struct insert_info* ins_inf, struct vector* vec_hardlinks)
{   
    /*Similar logic to what is explained in the create/append functions.*/
    int next_myz_node = ins_inf->next_myz_node;
    int next_dir_node = ins_inf->next_dir_node;
    int num_myz_nodes = ins_inf->num_myz_nodes;
    size_t metadata_offset = ins_inf->metadata_offset;

    char* dir_nodes_dest = archive_ptr + metadata_offset +
                        num_myz_nodes * sizeof(struct myz_node) +
                        next_dir_node * sizeof(struct dir_node);
    char* curr_pos = dir_nodes_dest;  

    char* cwd_buf = malloc(PATH_MAX * sizeof(char));
    if (cwd_buf == NULL)
        handle_error("malloc");

    getcwd(cwd_buf, PATH_MAX);

    DIR* dptr = opendir(dir_name);
    if (dptr == NULL)
        handle_error("opendir");

    if (chdir(dir_name) == -1)
        handle_error("chdir");

    char* child_name = malloc(MY_NAME_MAX * sizeof(char));
    if (child_name == NULL)
        handle_error("malloc");

    struct vector* my_vec_hardlinks = vector_init(free);
    struct dir_node dnode = {0};
    int j = 0;
    int counter = 0;

    for (struct dirent* de = readdir(dptr); de; de = readdir(dptr), j++) {
        if (j ==  DIR_NODE_CAPACITY) {
            memcpy(curr_pos, &dnode, sizeof(struct dir_node));
            memset(&dnode, 0, sizeof(struct dir_node));
            curr_pos += sizeof(struct dir_node); 
            counter++;
            j = 0; 
        }
        
        if (compress) { /*Ignore the gzipped files*/
            int entity_length = strlen(de->d_name);
            if (entity_length > 3 && 
                strcmp(&de->d_name[entity_length-3], ".gz") == 0) {
                j--;
                continue;
            }
        }

        if (strcmp(de->d_name, ".") == 0) {
            strcpy(dnode.entries[j].ename, ".");
            dnode.entries[j].myz_node_ind = myz_node_ind;
            continue;
        }
        else if (strcmp(de->d_name, "..") == 0) {
            strcpy(dnode.entries[j].ename, "..");
            dnode.entries[j].myz_node_ind = par_myz_node_ind;
            continue;
        }

        strcpy(dnode.entries[j].ename, strcpy(child_name, de->d_name));
        
        struct stat satmp;
        if (lstat(dnode.entries[j].ename, &satmp) == -1)
            handle_error("lstat");
        
        int tmp = satmp.st_mode & S_IFMT;
        if (tmp == S_IFLNK || tmp == S_IFDIR || 
            (tmp == S_IFREG && satmp.st_nlink <= 1)) {
            dnode.entries[j].myz_node_ind = next_myz_node++;
            continue;
        }
        
        /*Regular files with nlink > 1*/
        struct hardlink_info* tmphl = NULL;
        bool found = false;
        size_t k;

        for (k = 0; k < vec_hardlinks->size; k++) {
            tmphl = vec_hardlinks->array[k];
            if (tmphl->inode_num == satmp.st_ino && tmphl->myz_node_ind != 0) {
                /*File already stored by someone else, 
                just store its myz_node index*/
                dnode.entries[j].myz_node_ind = tmphl->myz_node_ind; 
                found = true;
                break;
            } 
            else if (tmphl->inode_num == satmp.st_ino) { 
                /*Not yet inserted, i will insert it */
                tmphl->myz_node_ind = next_myz_node; 
                found = true;
                break;
            }
        }

        /*Already inserted*/
        if (found && tmphl->myz_node_ind != next_myz_node)
            continue;

        struct hardlink_info new_hl = {0};
        new_hl.links_counter = 1;
        new_hl.inode_num = satmp.st_ino;
        new_hl.myz_node_ind = next_myz_node;

        /*If not found, this file has links_count == 1 but nlink > 1*/
        if (found == false)
            tmphl = &new_hl;
        
        struct hardlink_info* ptr = create_hardlink_info(tmphl->inode_num, 
                                    tmphl->full_path, tmphl->myz_node_ind, 
                                    tmphl->links_counter);
        vector_insert(my_vec_hardlinks, ptr);    
        dnode.entries[j].myz_node_ind = next_myz_node++;
    }
    free(child_name);

    if (j != 0) {
        counter++;
        memcpy(curr_pos, &dnode, sizeof(struct dir_node));
        memset(&dnode, 0, sizeof(struct dir_node));
    }

    /*Update the insert information so that nested entities, 
    which are about to be inserted, know where to store themselves*/
    ins_inf->next_myz_node = next_myz_node;
    ins_inf->next_dir_node += counter;

    /*Create the myz_node of the directory and store it in the 
    provided index of myz_nodes array of the archive*/
    struct myz_node new_myz_node = init_myz_node(stinfo);
    new_myz_node.num_dir_nodes = counter;
    new_myz_node.ind_dir_nodes = next_dir_node;
    char* dest = archive_ptr + metadata_offset + 
                myz_node_ind * sizeof(struct myz_node);
    memcpy(dest, &new_myz_node, sizeof(struct myz_node));

    struct dir_node* dir_nodes_arr = (struct dir_node*) dir_nodes_dest;
    size_t next_my_hardlink_ind = 0; 

    /*Traverse the dir_nodes i just created and insert their entries. 
    I could also use a map or smt but its okey*/
    for (int i = 0; i < counter; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            if (strcmp(dir_nodes_arr[i].entries[j].ename, "") == 0) 
                break;
            
            if (strcmp(dir_nodes_arr[i].entries[j].ename, ".") == 0 ||
                strcmp(dir_nodes_arr[i].entries[j].ename, "..") == 0) 
                continue;
            
            if (lstat(dir_nodes_arr[i].entries[j].ename, &stinfo) == -1)
                handle_error("lstat");

            int type = stinfo.st_mode & S_IFMT;    
            if (type == S_IFDIR) { 
                insert_dir(archive_ptr, dir_nodes_arr[i].entries[j].ename, 
                            compress, dir_nodes_arr[i].entries[j].myz_node_ind, 
                            myz_node_ind, stinfo, ins_inf, vec_hardlinks);
            }   
            else if (type == S_IFLNK) {
                insert_slink(archive_ptr, dir_nodes_arr[i].entries[j].ename,
                            dir_nodes_arr[i].entries[j].myz_node_ind, stinfo,
                            ins_inf);
            }
            else if (type == S_IFREG && stinfo.st_nlink <= 1) {
                insert_file(archive_ptr, dir_nodes_arr[i].entries[j].ename, 
                            compress, dir_nodes_arr[i].entries[j].myz_node_ind, 
                            1, stinfo, ins_inf);
            }
            else {     
                struct hardlink_info* tmp = NULL;
                if (next_my_hardlink_ind != my_vec_hardlinks->size)
                    tmp = my_vec_hardlinks->array[next_my_hardlink_ind];

                if (tmp == NULL || tmp->inode_num != stinfo.st_ino) 
                    continue;

                if (tmp->links_counter > 1 && compress)
                    compress_file(dir_nodes_arr[i].entries[j].ename);
                
                insert_file(archive_ptr, dir_nodes_arr[i].entries[j].ename, 
                            compress, dir_nodes_arr[i].entries[j].myz_node_ind, 
                            tmp->links_counter, stinfo, ins_inf);

                next_my_hardlink_ind++;
            }
        }
    }
    vector_destroy(my_vec_hardlinks);

    chdir(cwd_buf);
    closedir(dptr);
    free(cwd_buf);
}

void print_dir_entries(char* archive_ptr, char* dir_name, struct myz_node node, 
                    size_t metadata_offset, int num_myz_nodes, bool print_mtdta)
{
    int num_dir_nodes = node.num_dir_nodes;
    char* tmp = archive_ptr + metadata_offset +  
                num_myz_nodes * sizeof(struct myz_node) +
                node.ind_dir_nodes * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;
    struct myz_node tmp_myz_node = {0};

    for (int i = 0; i < num_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* entry_name = dir_nodes_arr[i].entries[j].ename;
            if (strcmp(entry_name, "") == 0)
               break;

            if (strcmp(entry_name, ".") == 0 ||
                strcmp(entry_name, "..") == 0)
                continue;

            int myz_node_ind = dir_nodes_arr[i].entries[j].myz_node_ind;
            char* myz_node_pos = archive_ptr + metadata_offset +
                                myz_node_ind * sizeof(struct myz_node);

            memcpy(&tmp_myz_node, myz_node_pos, sizeof(struct myz_node));

            if (print_mtdta) 
                print_mtdt(tmp_myz_node);

            if (tmp_myz_node.num_dir_nodes > 0) {
                printf("%s/%s/\n", dir_name, entry_name);
                char* name = malloc(strlen(entry_name) + strlen(dir_name) + 2);
                sprintf(name, "%s/%s", dir_name, entry_name);
                print_dir_entries(archive_ptr, name, tmp_myz_node, 
                                metadata_offset, num_myz_nodes, print_mtdta);
                
                free(name);
            }
            else {
                printf("%s/%s", dir_name, entry_name);
                if (tmp_myz_node.file_type == SLINK && print_mtdta) {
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

int dir_search(char* archive_ptr, int myz_node_ind, struct myz_header header, 
            bool has_slash, int* par_myz_node_ind)
{
    struct myz_node node = {0};
    char* myz_pos = archive_ptr + header.metadata_offset +
                    myz_node_ind * sizeof(struct myz_node);
    memcpy(&node, myz_pos, sizeof(struct myz_node));

    /*This is the entry that we will look for*/
    char* token = strtok(NULL, "/");

    /*If the requested entry is NULL means that we reach at the end of the path;
    the target! if the has_slash is set to true, we look for a directory*/
    if (token == NULL)
        return (has_slash && node.num_dir_nodes == 0) ? -1 : myz_node_ind;

    /*We have reached a file*/
    if (node.num_dir_nodes == 0)
        return -1;

    int num_dir_nodes = node.num_dir_nodes;
    int ind_dir_nodes = node.ind_dir_nodes;

    char* tmp = archive_ptr + header.metadata_offset + 
                header.num_myz_nodes * sizeof(struct myz_node) +
                ind_dir_nodes * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*) tmp;

    for (int i = 0; i < num_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* entry = dir_nodes_arr[i].entries[j].ename;
            int entry_myz = dir_nodes_arr[i].entries[j].myz_node_ind;
        
            if (strcmp(entry, "") == 0)
                break;
            
            if (strcmp(entry, token) == 0) {
                int ret_val;
                ret_val = dir_search(archive_ptr, entry_myz, header, 
                                    has_slash, par_myz_node_ind);
                /*Only the actual parent will see the value -1 in the parent 
                variable*/
                if (ret_val != -1 && *par_myz_node_ind == -1 && 
                    ret_val != myz_node_ind)
                    
                    *par_myz_node_ind = myz_node_ind;
                
                return ret_val;
            }
        }
    }
    return -1;
}

void extract_dir(char* archive_ptr, char* dir_name, 
                struct myz_node node, struct myz_header header)
{
    char* tmp = archive_ptr + header.metadata_offset + 
                header.num_myz_nodes * sizeof(struct myz_node) +
                node.ind_dir_nodes * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;

    if (mkdir(dir_name, 0700) == -1)
        handle_error("mkdir");

    char* cwd_buf = malloc(PATH_MAX * sizeof(char));
    if (cwd_buf == NULL)
        handle_error("cwd_buf");

    getcwd(cwd_buf, PATH_MAX);
    
    if (chdir(dir_name) == -1)
        handle_error("chdir");

    for (int i = 0; i < node.num_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* entry = dir_nodes_arr[i].entries[j].ename;
            int entry_myz = dir_nodes_arr[i].entries[j].myz_node_ind;

            if (strcmp(entry, "") == 0)
                break;

            if (strcmp(entry, ".") == 0 || strcmp(entry, "..") == 0)
                continue;
            
            char* tmp = archive_ptr + header.metadata_offset + 
                        entry_myz * sizeof(struct myz_node);
            struct myz_node* ptr = (struct myz_node*)tmp;
            if (ptr->num_dir_nodes > 0) 
                extract_dir(archive_ptr, entry, *ptr, header);
            else if (ptr->file_type == SLINK) 
                extract_slink(archive_ptr, entry, *ptr);
            else 
                extract_file(archive_ptr, entry, *ptr);
        }
    }

    if (chdir(cwd_buf) == -1)
        handle_error("chdir");

    free(cwd_buf);
}

size_t delete_dir_entry(char* archive_ptr, char* entry_name, 
                        int entry_myz_node_ind, int par_myz_node_ind)
{
    size_t freed_space = 0; 
    
    bool change_header = false;
    char* my_entry_name = entry_name; 

    /*If the parent's myz_node_ind is not 0, it means the directory from which 
    we will delete the entry is not the root. So take only the final name 
    of the path*/
    if (par_myz_node_ind != 0) {
        entry_name = NULL;
        char* token = strtok(my_entry_name, "/");
        while (token) {
            entry_name = token;
            token = strtok(NULL, "/");
        }
    }

    struct myz_header new_header = {0};
    struct myz_header prev_header = {0};
    memcpy(&prev_header, archive_ptr, sizeof(struct myz_header));
    new_header = prev_header;

    struct myz_node new_parent_myz = {0};
    struct myz_node prev_parent_myz = {0};
    char* parent_myz_pos = archive_ptr + prev_header.metadata_offset + 
                        par_myz_node_ind * sizeof(struct myz_node);
    memcpy(&prev_parent_myz, parent_myz_pos, sizeof(struct myz_node));
    new_parent_myz = prev_parent_myz;

    int dir_nodes_ind = prev_parent_myz.ind_dir_nodes;
    int num_dir_nodes = prev_parent_myz.num_dir_nodes;
    if (dir_nodes_ind == -1) /*The directory is the root*/
        dir_nodes_ind = prev_header.num_dir_nodes - num_dir_nodes;

    char* tmp = archive_ptr + prev_header.metadata_offset + 
                prev_header.num_myz_nodes * sizeof(struct myz_node) +
                dir_nodes_ind * sizeof(struct dir_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*) tmp;
    struct dir_entry* del_entry_pos = NULL;    

    /*Find the memory location where the entry to be deleted is stored*/
    bool found = false;
    for (int i = 0; i < num_dir_nodes && !found; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* current = dir_nodes_arr[i].entries[j].ename;
            int current_myz_ind = dir_nodes_arr[i].entries[j].myz_node_ind;
            if (strcmp(current, entry_name) == 0 && 
                current_myz_ind == entry_myz_node_ind) {
                found = true;
                del_entry_pos = &(dir_nodes_arr[i].entries[j]);
                break;
            }
        }
    }

    bool delete_last_dir_node = false;
    struct dir_entry* last_entry_pos = NULL;
    struct dir_node* last_dir_node_pos = &dir_nodes_arr[num_dir_nodes-1];

    /*If the last dir node has only one entry, we will delete this node*/
    if (strcmp(last_dir_node_pos->entries[1].ename, "") == 0) {
        delete_last_dir_node = true;
        last_entry_pos = &last_dir_node_pos->entries[0];
    }
    else {
        for (int i = 2; i < DIR_NODE_CAPACITY; i++) {
            if (strcmp(last_dir_node_pos->entries[i].ename, "") == 0) {
                last_entry_pos = &last_dir_node_pos->entries[i-1];
                break;
            }
        }
        if (last_entry_pos == NULL)
            last_entry_pos = &last_dir_node_pos->entries[DIR_NODE_CAPACITY-1];
    }

    /*Shift the ENTRIES of the dir nodes of this directory in order to 
    overwrite and delete the requested one*/
    void* shift_dest = del_entry_pos;
    void* shift_src = del_entry_pos + 1;
    int shift_len = (char*)(&dir_nodes_arr[num_dir_nodes]) - (char*)shift_src;
    memmove(shift_dest, shift_src, shift_len);
    memset(last_entry_pos, 0, sizeof(struct dir_entry));

    if (delete_last_dir_node) { /*A dir node will be deleted*/

        /*Shift all dir nodes after the last dir node of the directory by 
        sizeof(struct dir_node) bytes left in order to overwrite and remove 
        the last dir_node of this directory*/
        shift_dest = &dir_nodes_arr[num_dir_nodes-1];
        shift_src = &dir_nodes_arr[num_dir_nodes];
        shift_len = archive_ptr + prev_header.size - (char*)shift_src;
        memmove(shift_dest, shift_src, shift_len);
        memset(archive_ptr + prev_header.size - sizeof(struct dir_node), 
                0, sizeof(struct dir_node));
        
        /*Traverse the myz_nodes array in order to update each dir's
        myz_node whose dir_nodes_ind is greater than the index of 
        the deleted node*/ 
        tmp = archive_ptr + prev_header.metadata_offset;
        struct myz_node* myz_nodes_arr = (struct myz_node*)tmp;
        for (int i = 0; i < prev_header.num_myz_nodes; i++)
            if (myz_nodes_arr[i].ind_dir_nodes > dir_nodes_ind)
                myz_nodes_arr[i].ind_dir_nodes--;

        /*Update the header*/
        new_header.num_dir_nodes -= 1;
        new_header.size -= sizeof(struct dir_node); 
        change_header = true;
        freed_space += sizeof(struct dir_node);

        new_parent_myz.num_dir_nodes -= 1;
        memcpy(parent_myz_pos, &new_parent_myz, sizeof(struct myz_node));
    }

    if (prev_parent_myz.ind_dir_nodes == -1) { 
        new_header.num_root_entries -= 1; /*Entry removed from the root*/
        change_header = true;
    } 
    if (change_header)
        memcpy(archive_ptr, &new_header, sizeof(struct myz_header));

    return freed_space;
}

/*Adds the index of the myz_node of this file to the vector vec_myz and records in
vec_holes the holes that will be created in the archive upon deletion of this file.*/
static void del_collect_file_info(size_t metadata_offset, int myz_node_ind,
                                struct myz_node node, struct vector* vec_holes, 
                                struct vector* vec_myz) 
{   /*Add the index of the myz_node of this file*/
    vector_insert(vec_myz, create_int(myz_node_ind));

    size_t tmp = metadata_offset + myz_node_ind * sizeof(struct myz_node);
    
    /*One hole will be created because of its myz_node*/
    vector_insert(vec_holes, create_hole(tmp, sizeof(struct myz_node)));

    size_t length = (node.file_type == REG_FILE_COMPRESSED) 
                    ? node.file_compressed_size 
                    : node.inode_size;

    /*Another hole will be created because of its data*/
    vector_insert(vec_holes, create_hole(node.file_data_offset, length));
}


/*Adds the index of the myz_node of this directory to the vector vec_myz, also 
adds the indexes of its dir_nodes to the vector vec_dir and records in vec_holes 
the holes that will be created in the archive upon deletion of this directory.
Finally it calls recursively the approprate del_collect_* function for each entry*/
static void del_collect_dir_info(char* archive_ptr, size_t myz_offset,  
                        size_t dir_offset, int myz_node_ind, struct myz_node node, 
                        struct vector* vec_holes, struct vector* vec_myz, 
                        struct vector* vec_dir) 
{   
    /*Add the indexes of its dir_nodes*/
    for (int i = 0; i < node.num_dir_nodes; i++) 
        vector_insert(vec_dir, create_int(node.ind_dir_nodes + i));
    
    /*Dir nodes are stored sequantially, forming a large contiguous hole*/
    size_t offset_dir = dir_offset + node.ind_dir_nodes * sizeof(struct dir_node);
    size_t length_dir = node.num_dir_nodes * sizeof(struct dir_node);
    vector_insert(vec_holes, create_hole(offset_dir, length_dir));

    /*Add the index of the myz_node of this directory*/
    size_t offset_myz = myz_offset + myz_node_ind * sizeof(struct myz_node);
    size_t length_myz = sizeof(struct myz_node);
    vector_insert(vec_myz, create_int(myz_node_ind));

    /*Add the hole that will be created because of its myz_node*/
    vector_insert(vec_holes, create_hole(offset_myz, length_myz));

    char* tmp = archive_ptr + offset_dir;
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp;

    /*Collect info from its entries*/
    for (int i = 0; i < node.num_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            char* ename = dir_nodes_arr[i].entries[j].ename;
            int myz_ind = dir_nodes_arr[i].entries[j].myz_node_ind;

            if (strcmp(ename, "") == 0)
                break;
            
            if (strcmp(ename, ".") == 0 || strcmp(ename, "..") == 0)
                continue;

            tmp = archive_ptr + myz_offset + myz_ind * sizeof(struct myz_node);
            struct myz_node* myz_ptr = (struct myz_node*)tmp;

            if (myz_ptr->file_links > 1)
                myz_ptr->file_links--;
            else if (myz_ptr->file_type != 0)
                del_collect_file_info(myz_offset, myz_ind, *myz_ptr, vec_holes,
                                    vec_myz); 
            else 
                del_collect_dir_info(archive_ptr, myz_offset, dir_offset, 
                                    myz_ind, *myz_ptr, vec_holes, vec_myz, 
                                    vec_dir);
        }
    }
}        

size_t delete_dir(char* archive_ptr, char* dir_name, int myz_node_ind, 
                int par_myz_node_ind)
{
    size_t freed_space = delete_dir_entry(archive_ptr, dir_name, myz_node_ind, 
                                        par_myz_node_ind);
    
    size_t my_freed_space = 0;
    struct vector* vec_holes = vector_init(free);
    struct vector* vec_myz = vector_init(free);
    struct vector* vec_dir = vector_init(free);

    struct myz_header header = {0};
    memcpy(&header, archive_ptr, sizeof(struct myz_header));
    
    struct myz_node dir_myz_node = {0};
    char* myz_node_pos = archive_ptr + header.metadata_offset + 
                        myz_node_ind * sizeof(struct myz_node);
    memcpy(&dir_myz_node, myz_node_pos, sizeof(struct myz_node));

    size_t myz_offset = header.metadata_offset;
    size_t dir_offset = myz_offset + header.num_myz_nodes * sizeof(struct myz_node);
    del_collect_dir_info(archive_ptr, myz_offset, dir_offset, myz_node_ind, 
                        dir_myz_node, vec_holes, vec_myz, vec_dir);
    
    /*Sort the vec_myz based on the indexes 
    of myz_nodes that will be deleted*/
    qsort(vec_myz->array, vec_myz->size, sizeof(int*), compare_int_ptrs);

    /*Sort the vec_dir based on the indexes 
    of dir_nodes that will be deleted*/
    qsort(vec_dir->array, vec_dir->size, sizeof(int*), compare_int_ptrs);    

    /*Sort the vec_holes based on the offset of each hole
    relative to the start of the file.*/
    qsort(vec_holes->array, vec_holes->size, sizeof(struct hole_info*), 
        compare_hole_ptrs);

    struct myz_header prev_header = header;
    size_t file_size = prev_header.size;

    struct vector* new_vec_holes = vector_init(free);
    struct vector* vec_data_holes = vector_init(free);
    vector_insert(new_vec_holes, create_hole(0, 0));

    /* Merge adjacent holes in the archive to form larger contiguous holes*/
    size_t freed_data_bytes = 0;
    for (int i = 0; i < vec_holes->size; i++) {
        struct hole* value = vec_holes->array[i];
        if (value->offset < prev_header.metadata_offset) {
            freed_data_bytes += value->length;
            struct hole* data_hole = create_hole(value->offset, value->length);
            vector_insert(vec_data_holes, data_hole);
        }

        struct hole* new_last = new_vec_holes->array[new_vec_holes->size - 1];
        if (new_last->offset + new_last->length == value->offset) {
            new_last->length += value->length;
        }
        else {
            struct hole* new_hole = create_hole(value->offset, value->length); 
            vector_insert(new_vec_holes, new_hole);
        }
    }

    vector_destroy(vec_holes);
    vector_insert(new_vec_holes, create_hole(file_size, 0));
    vec_holes = new_vec_holes;

    /*Perform appropriate shifting to eliminate the holes recorded 
    in the vec_holes vector. Deletion phase*/
    void* shift_dest = NULL;
    void* shift_src = NULL;
    size_t shift_len = 0;
    size_t sum_lengths = 0;
    for (int i = 1; i < vec_holes->size - 1; i++) {
        struct hole* curr_hole_ptr = vec_holes->array[i];
        struct hole* next_hole_ptr = vec_holes->array[i+1];

        sum_lengths += curr_hole_ptr->length;
        
        shift_src = archive_ptr + curr_hole_ptr->offset + 
                    curr_hole_ptr->length; 
        shift_dest = shift_src - sum_lengths;
        shift_len = next_hole_ptr->offset - curr_hole_ptr->offset - 
                    curr_hole_ptr->length; 
        memmove(shift_dest, shift_src, shift_len);

        my_freed_space += curr_hole_ptr->length;
    }

    /*Update the header*/
    header.num_myz_nodes -= vec_myz->size;
    header.size -= my_freed_space;
    header.metadata_offset -= freed_data_bytes;
    header.num_dir_nodes -= vec_dir->size;
    memcpy(archive_ptr, &header, sizeof(struct myz_header));    

    /*Update the ramaining dir_nodes of the archive*/                                                                                                                         
    int k = 0;
    char* tmp = archive_ptr + header.metadata_offset + 
                header.num_myz_nodes * sizeof(struct myz_node);
    struct dir_node* dir_nodes_arr = (struct dir_node*)tmp; 
    for (int i = 0; i < header.num_dir_nodes; i++) {
        for (int j = 0; j < DIR_NODE_CAPACITY; j++) {
            int tmp = dir_nodes_arr[i].entries[j].myz_node_ind;
            for (k = 0; k < vec_myz->size && *(int*)vec_myz->array[k] < tmp; k++);
            dir_nodes_arr[i].entries[j].myz_node_ind -= k;
        }
    } 

    tmp = archive_ptr + header.metadata_offset;
    struct myz_node* myz_nodes_arr = (struct myz_node*)tmp;

    /*Update the remaining myz_nodes of the archive*/
    for (int i = 0; i < header.num_myz_nodes; i++) {
        if (myz_nodes_arr[i].file_type == 0) {
            /*For dirs update the dir_node_index member*/
            int tmp = myz_nodes_arr[i].ind_dir_nodes;
            for (k = 0; k < vec_dir->size && *(int*)vec_dir->array[k] < tmp; k++);
            myz_nodes_arr[i].ind_dir_nodes -= k;
        }
        else {
            /*For files update the data_offset member*/
            int tmp = myz_nodes_arr[i].file_data_offset;
            size_t shift_sum = 0;
            for (k = 0; k < vec_data_holes->size; k++) {
                struct hole* hole_ptr = vec_data_holes->array[k];
                if (hole_ptr->offset < tmp)
                    shift_sum += hole_ptr->length;
            }
            myz_nodes_arr[i].file_data_offset -= shift_sum;
        }
    }

    vector_destroy(vec_myz);
    vector_destroy(vec_dir);
    vector_destroy(vec_data_holes);
    vector_destroy(vec_holes);

    return freed_space + my_freed_space;
}