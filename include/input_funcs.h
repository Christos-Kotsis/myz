#ifndef INPUT_FUNCS_H
#define INPUT_FUNCS_H

#include <stdbool.h>

/*Returns a new string similar to the given one, 
removing consecutive slashes. Trailing slash is removed
unless the second argument is true */
char* remove_multiple_slashes(char* input, bool add_last_slash);

/*Valid inputs must contain a symbolic name 
(not just dots and slashes) and must not end 
with '/..' as it is unsafe for extraction*/
bool valid_input(char* input);

/*Returns a new string similar to the given one, 
removing any substring containing '/..' for safety, 
and ignoring leading dots and slashes. 
Examples: 
"./foo/../bar/../lala" -> "lala"
"./foo/../bar/lala" -> "bar/lala" 
"./foo" -> "foo" */
char* safe_name(char* input);

/*Takes a pointer to the input list (array of strings), replaces 
each string with the result of <remove_multiple_slashes>, validates 
all entities using <valid_input>, and removes duplicates. The input 
list is modified, and its size is updated. Both the list and its 
elements must be freed.*/
void input_list_filter(char*** list_ptr, int* length_ptr); 

#endif