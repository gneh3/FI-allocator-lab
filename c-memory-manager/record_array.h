#pragma once

#include "allocator.h"
#include "exit_codes.h"

typedef struct {
	unsigned long long id;
	char name[11];
	char surname[16];
	int day, month, year;
	long age_days;
} record;

typedef struct {
	record* buffer;
	size_t capacity;
	size_t size;
	allocator_context manager;
} record_array;

exit_code array_add(record_array* array, record item);
void array_remove(record_array* array, unsigned long long id);
void array_print(const record_array* array);
void array_destroy(record_array* array);
