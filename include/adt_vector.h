#ifndef ADT_VECTOR_H
#define ADT_VECTOR_H

#define INITIAL_CAPACITY 20

struct vector {
    size_t size;     /*Number of elements in the vector*/
    size_t capacity; /*Capacity of the array*/
    void (*destroy_func) (void*);
    void** array;
};

/*Provide a function to be called for each element of the
vector during its destruction. If no function is needed pass NULL*/
struct vector* vector_init(void (*destroy_func) (void*));

void vector_insert(struct vector* vec, void* value);

void vector_delete(struct vector* vec);

void vector_destroy(struct vector* vec);

#endif