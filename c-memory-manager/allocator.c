#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "allocator.h"
#include "exit_codes.h"

#ifdef _MSC_VER
#define BLOCK_ALIGNMENT (2 * sizeof(void*))
#else
#define BLOCK_ALIGNMENT _Alignof(max_align_t)
#endif

typedef struct block_header {
	_Alignas(BLOCK_ALIGNMENT) size_t size;
	union {
		struct block_header* next;
		allocator_context owner;
	};
} block_header;

typedef struct {
	_Alignas(BLOCK_ALIGNMENT) block_header* first_free;
	unsigned char* end;
	allocator_fit_mode mode;
	allocator_context parent;
	deallocate_implementation deallocate;
} allocator;

static unsigned char* block_end(block_header* block)
{
	return (unsigned char*)(block + 1) + block->size;
}

static bool valid_mode(allocator_fit_mode mode)
{
	return mode == ALLOCATOR_FIT_MODE_FIRST || mode == ALLOCATOR_FIT_MODE_BEST
		|| mode == ALLOCATOR_FIT_MODE_WORST;
}

int allocator_init(allocator_context init_context, allocator_context* to_init,
	allocate_implementation allocate, deallocate_implementation deallocate,
	size_t available_space_size, allocator_fit_mode initial_fit_mode)
{
	if (to_init == NULL || available_space_size == 0 || !valid_mode(initial_fit_mode))
		return STATUS_WRONG_DATA;
	if (init_context != NULL && (allocate == NULL || deallocate == NULL))
		return STATUS_WRONG_DATA;

	size_t overhead = sizeof(allocator) + sizeof(block_header);
	if (available_space_size > SIZE_MAX - overhead)
		return STATUS_ALLOCATION_ERROR;

	size_t total = overhead + available_space_size;
	allocator* manager;
	if (init_context == NULL)
		manager = malloc(total);
	else
		manager = allocate(init_context, total);
	if (manager == NULL)
		return STATUS_ALLOCATION_ERROR;

	block_header* first = (block_header*)(manager + 1);
	first->size = available_space_size;
	first->next = NULL;

	manager->first_free = first;
	manager->end = block_end(first);
	manager->mode = initial_fit_mode;
	manager->parent = init_context;
	manager->deallocate = deallocate;
	*to_init = manager;
	return STATUS_SUCCESS;
}

int allocator_deinit(allocator_context* to_deinit)
{
	if (to_deinit == NULL || *to_deinit == NULL)
		return STATUS_WRONG_DATA;

	allocator* manager = *to_deinit;
	if (manager->parent == NULL)
		free(manager);
	else
		manager->deallocate(manager->parent, manager);
	*to_deinit = NULL;
	return STATUS_SUCCESS;
}

static bool better_fit(allocator_fit_mode mode, block_header* current, block_header* chosen)
{
	if (chosen == NULL || mode == ALLOCATOR_FIT_MODE_FIRST)
		return true;
	if (mode == ALLOCATOR_FIT_MODE_BEST)
		return current->size < chosen->size;
	return current->size > chosen->size;
}

int allocator_malloc(allocator_context context, size_t block_size, allocator_block* result_target)
{
	if (context == NULL || result_target == NULL || block_size == 0)
		return STATUS_WRONG_DATA;

	allocator* manager = context;
	block_header* current = manager->first_free;
	block_header* previous = NULL;
	block_header* chosen = NULL;
	block_header* chosen_prev = NULL;
	while (current != NULL)
	{
		if (current->size >= block_size && better_fit(manager->mode, current, chosen))
		{
			chosen = current;
			chosen_prev = previous;
			if (manager->mode == ALLOCATOR_FIT_MODE_FIRST)
				break;
		}
		previous = current;
		current = current->next;
	}
	if (chosen == NULL)
		return STATUS_ALLOCATION_ERROR;

	size_t used = block_size;
	if (used % BLOCK_ALIGNMENT != 0)
		used += BLOCK_ALIGNMENT - used % BLOCK_ALIGNMENT;

	block_header* next = chosen->next;
	if (chosen->size > used + sizeof(block_header))
	{
		size_t remaining = chosen->size - used;
		chosen->size = used;
		block_header* rest = (block_header*)block_end(chosen);
		rest->size = remaining - sizeof(block_header);
		rest->next = next;
		next = rest;
	}
	if (chosen_prev == NULL)
		manager->first_free = next;
	else
		chosen_prev->next = next;

	chosen->owner = manager;
	*result_target = chosen + 1;
	return STATUS_SUCCESS;
}

static void merge_right(block_header* block)
{
	block_header* right = block->next;
	if (right != NULL && block_end(block) == (unsigned char*)right)
	{
		block->size += sizeof(block_header) + right->size;
		block->next = right->next;
	}
}

int allocator_free(allocator_context context, allocator_block* to_deallocate)
{
	if (context == NULL || to_deallocate == NULL || *to_deallocate == NULL)
		return STATUS_WRONG_DATA;

	allocator* manager = context;
	block_header* previous = NULL;
	block_header* current = manager->first_free;
	block_header* block = NULL;
	unsigned char* pos = (unsigned char*)(manager + 1);
	while (pos != manager->end)
	{
		block = (block_header*)pos;
		if (block + 1 == *to_deallocate)
			break;
		if (block == current)
		{
			previous = current;
			current = current->next;
		}
		pos = block_end(block);
	}
	if (pos == manager->end || block == current || block->owner != manager)
		return STATUS_WRONG_DATA;

	block->next = current;
	merge_right(block);
	if (previous == NULL)
		manager->first_free = block;
	else
	{
		previous->next = block;
		merge_right(previous);
	}

	*to_deallocate = NULL;
	return STATUS_SUCCESS;
}

int allocator_dump(allocator_context const custom_manager,
	void (*block_dump_callback)(allocator_context const custom_manager,
		void const* block_local_address_shift, size_t block_size,
		allocator_block_state block_state))
{
	if (custom_manager == NULL || block_dump_callback == NULL)
		return STATUS_WRONG_DATA;

	allocator* manager = custom_manager;
	block_header* free_block = manager->first_free;
	unsigned char* start = (unsigned char*)(manager + 1);
	unsigned char* pos = start;
	while (pos != manager->end)
	{
		block_header* block = (block_header*)pos;
		allocator_block_state state = ALLOCATOR_BLOCK_STATE_OCCUPIED;
		if (block == free_block)
		{
			state = ALLOCATOR_BLOCK_STATE_ANCILLARY;
			free_block = free_block->next;
		}
		uintptr_t offset = (uintptr_t)pos - (uintptr_t)start;
		block_dump_callback(manager, (const void*)offset, block->size, state);
		pos = block_end(block);
	}
	return STATUS_SUCCESS;
}

int allocator_set_fit_mode(allocator_context target, allocator_fit_mode to_set)
{
	if (target == NULL || !valid_mode(to_set))
		return STATUS_WRONG_DATA;

	allocator* manager = target;
	manager->mode = to_set;
	return STATUS_SUCCESS;
}
