#define _GNU_SOURCE

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input_funcs.h"
#include "myz_types.h"

char* remove_multiple_slashes(char* input, bool add_last_slash) 
{
    char* input_copy = strdup(input);
    if (input_copy == NULL)
        handle_error("strdup");

    int input_len = strlen(input);
    if (input_len == 0) {
        fprintf(stderr, "Not valid name: \"\"\n");
        exit(EXIT_FAILURE);
    }

    /*+2 because a new temporay slash is added 
    at the end of the string in the while loop*/
    char* output = calloc(input_len + 2, sizeof(char));
    if (output == NULL)
        handle_error("calloc");

    bool last_is_slash = (add_last_slash && input[input_len-1] == '/');
    if (input[0] == '/')
        strcat(output, "/");

    char* token = strtok(input_copy, "/");
    while (token != NULL) {
        strcat(output, token);
        strcat(output, "/");
        token = strtok(NULL, "/");
    }

    /*Remove the last slash here*/
    if (!last_is_slash)
        output[strlen(output)-1] = '\0'; 

    free(input_copy);
    return output;
}

bool valid_input(char* input) 
{
    bool dot1 = false;
    bool dot2 = false;

    int i;
    for (i = strlen(input) - 1; i >= 0; i--) {
        if (input[i] != '/' && input[i] != '.')
            return true;

        if (input[i] == '/' && dot1 && dot2)
            return false;

        if (input[i] == '.') {
            dot2 = (dot1 && dot2) ? false : dot1;
            dot1 = true;
        }
        else {
            dot1 = false;
        }
    }

    return i != -1;
}

char* safe_name(char* input) 
{
    char* my_name = strdup(input);
    char* my_name_cp = my_name;
    if (my_name == NULL)
        handle_error("strdup");

    /*Ignore the leading slashes and dots*/
    while (*my_name == '/' || *my_name == '.') my_name++;

    char* prev_tmp = my_name;
    char* tmp = strstr(my_name, "/..");
    while (tmp != NULL) {
        tmp += 3; /*Ignore the substring "/.."*/
        prev_tmp = tmp;
        tmp = strstr(tmp, "/..");
    }
    
    /*If the path is absolute, ignore the 
    first slash to treat it as "relative"*/
    if (prev_tmp[0] == '/') 
        prev_tmp++; 

    char* output = strdup(prev_tmp);  
    if (output == NULL)
        handle_error("strdup");

    free(my_name_cp);  
    return output;
}

void input_list_filter(char*** list_ptr, int* length_ptr) 
{
    
    int length = *length_ptr;
    char** list = *list_ptr;
    int new_length = length;

    for (int i = 0; i < length; i++) 
        list[i] = remove_multiple_slashes(list[i], false);

    /*This array stores the absolute path of each entity 
    to detect duplicates*/
    char** tmp_array = malloc(length * sizeof(char*));
    if (tmp_array == NULL)
        handle_error("malloc");
    
    /*Validates the given entity and stores its 
    absolute path in tmp_array*/
    for (int i = 0; i < length; i++) {
        if (valid_input(list[i]) == false) {
            fprintf(stderr, "Not valid name %s\n", list[i]);
            exit(EXIT_FAILURE);
        }
        
        tmp_array[i] = realpath(list[i], NULL);
        if (tmp_array[i] == NULL)
            handle_error("realpath");
    }

    /*Detect and remove duplicates*/
    for (int i = 0; i < length; i++) {
        if (tmp_array[i] == NULL)
            continue;
            
        /*If the i-th string is a substring of the j-th string, 
        it means the i-th string is a directory containing the 
        j-th entity. Remove the j-th string and keep only the
        "parent". */
        for (int j = 0; j < length; j++) { 
            if (i != j && tmp_array[j] != NULL && 
                strstr(tmp_array[j], tmp_array[i])) { 
                free(tmp_array[j]);
                tmp_array[j] = NULL;
                new_length--;
            }
        }
    }
    
    /*Build and return the final results through pointers*/
    char** new_list = malloc(new_length * sizeof(char*));
    if (new_list == NULL)
        handle_error("malloc");

    int j = 0;
    for (int i = 0; i < length; i++) {
        if (tmp_array[i] != NULL) {
            new_list[j++] = list[i];
            free(tmp_array[i]);
        } 
    }
    free(tmp_array);
    
    *list_ptr = new_list;
    *length_ptr = new_length;
}