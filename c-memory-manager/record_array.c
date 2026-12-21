#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "record_array.h"

static exit_code array_grow(record_array* array)
{
	if (array->capacity > SIZE_MAX / sizeof(record) / 2)
		return STATUS_ALLOCATION_ERROR;

	size_t capacity = array->capacity == 0 ? 1 : array->capacity * 2;
	allocator_block buffer;
	exit_code status = allocator_malloc(array->manager, capacity * sizeof(record), &buffer);
	if (status != STATUS_SUCCESS)
		return status;

	if (array->buffer != NULL)
	{
		memcpy(buffer, array->buffer, array->size * sizeof(record));
		allocator_block old_buffer = array->buffer;
		status = allocator_free(array->manager, &old_buffer);
		if (status != STATUS_SUCCESS)
		{
			allocator_free(array->manager, &buffer);
			return status;
		}
	}
	array->buffer = buffer;
	array->capacity = capacity;
	return STATUS_SUCCESS;
}

exit_code array_add(record_array* array, record item)
{
	if (array == NULL || array->manager == NULL)
		return STATUS_WRONG_DATA;

	if (array->size == array->capacity)
	{
		exit_code status = array_grow(array);
		if (status != STATUS_SUCCESS)
			return status;
	}

	size_t pos = array->size;
	while (pos != 0 && array->buffer[pos - 1].age_days < item.age_days)
	{
		array->buffer[pos] = array->buffer[pos - 1];
		pos--;
	}
	array->buffer[pos] = item;
	array->size++;
	return STATUS_SUCCESS;
}

void array_remove(record_array* array, unsigned long long id)
{
	size_t kept = 0;
	for (size_t i = 0; i < array->size; i++)
	{
		if (array->buffer[i].id != id)
			array->buffer[kept++] = array->buffer[i];
	}
	array->size = kept;
}

void array_print(const record_array* array)
{
	if (array->size == 0)
		puts("(empty)");
	for (size_t i = 0; i < array->size; i++)
	{
		const record* item = &array->buffer[i];
		printf("%llu %s %s %02d.%02d.%04d\n", item->id, item->name, item->surname,
			item->day, item->month, item->year);
	}
}

void array_destroy(record_array* array)
{
	if (array->buffer != NULL)
	{
		allocator_block buffer = array->buffer;
		allocator_free(array->manager, &buffer);
	}
	array->buffer = NULL;
	array->size = 0;
	array->capacity = 0;
}
