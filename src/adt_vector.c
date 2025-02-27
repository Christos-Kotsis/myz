#define _GNU_SOURCE

#include <stdio.h>
#include <errno.h>
#include <stdlib.h>

#include "adt_vector.h"

#define handle_error(msg) \
    do {perror(msg); exit(EXIT_FAILURE);} while(0)

struct vector* vector_init(void (*destroy_func) (void*)) 
{
    struct vector* vec = malloc(sizeof(struct vector));
    if (vec == NULL) 
        handle_error("malloc");

    vec->size = 0;
    vec->capacity = INITIAL_CAPACITY;
    vec->destroy_func = destroy_func;
    vec->array = calloc(INITIAL_CAPACITY , sizeof(void*));
    if (vec->array == NULL) 
        handle_error("malloc");
    
    return vec;
}

void vector_insert(struct vector* vec, void* value) 
{
    if (vec->size == vec->capacity) {
        vec->capacity *= 2;
        vec->array = realloc(vec->array, vec->capacity * sizeof(void*));
        if (vec->array == NULL)
            handle_error("realloc");
    }
    vec->array[vec->size] = value;
    vec->size++;
}

void vector_delete(struct vector* vec) 
{
    if (vec->size == 0) 
        return;

    if (vec->destroy_func != NULL) 
        vec->destroy_func(vec->array[vec->size - 1]);
    vec->array[vec->size-1] = NULL;

    vec->size--;
    if (vec->size <= vec->capacity / 4 && 
        vec->capacity / 2 > INITIAL_CAPACITY) {
        
        vec->capacity /= 2;
        vec->array = realloc(vec->array, vec->capacity * sizeof(void*));
        if (vec->array == NULL)
            handle_error("realloc");
    }
}

void vector_destroy(struct vector* vec) 
{
    if (vec->destroy_func != NULL) 
        for (size_t i = 0; i < vec->size; i++) 
            vec->destroy_func(vec->array[i]);
    free(vec->array);
    free(vec);
}