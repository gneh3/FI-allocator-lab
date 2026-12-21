#define _CRT_SECURE_NO_WARNINGS
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "record_array.h"

static exit_code read_arguments(char** argv, size_t* size, allocator_fit_mode* mode)
{
	char* end;
	errno = 0;
	unsigned long long value = strtoull(argv[1], &end, 10);
	if (argv[1][0] < '0' || argv[1][0] > '9' || *end != '\0'
		|| errno == ERANGE || value == 0 || value > SIZE_MAX)
		return STATUS_WRONG_DATA;
	*size = (size_t)value;

	if (strcmp(argv[2], "first") == 0)
		*mode = ALLOCATOR_FIT_MODE_FIRST;
	else if (strcmp(argv[2], "best") == 0)
		*mode = ALLOCATOR_FIT_MODE_BEST;
	else if (strcmp(argv[2], "worst") == 0)
		*mode = ALLOCATOR_FIT_MODE_WORST;
	else
		return STATUS_WRONG_DATA;
	return STATUS_SUCCESS;
}

static bool is_prime(int number)
{
	if (number < 2)
		return false;
	for (int i = 2; i <= number / i; i++)
	{
		if (number % i == 0)
			return false;
	}
	return true;
}

static void fill_primes(int* numbers, size_t size)
{
	size_t count = 0;
	for (int i = 2; count < size; i++)
	{
		if (is_prime(i))
			numbers[count++] = i;
	}
}

static long day_number(int day, int month, int year)
{
	static const int before_month[] = { 0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334 };
	long years = year - 1L;
	long days = years * 365 + years / 4 - years / 100 + years / 400;
	bool leap = year % 400 == 0 || (year % 4 == 0 && year % 100 != 0);
	if (month > 2 && leap)
		days++;
	return days + before_month[month - 1] + day;
}

static exit_code read_commands(FILE* file, record_array* array)
{
	time_t now = time(NULL);
	struct tm* date = localtime(&now);
	if (date == NULL)
		return STATUS_WRONG_DATA;
	long today = day_number(date->tm_mday, date->tm_mon + 1, date->tm_year + 1900);

	char command[7];
	while (fscanf(file, "%6s", command) == 1)
	{
		if (strcmp(command, "add") == 0)
		{
			record item = { 0 };
			if (fscanf(file, "%llu %10s %15s %2d.%2d.%4d", &item.id, item.name,
				item.surname, &item.day, &item.month, &item.year) != 6
				|| item.month < 1 || item.month > 12)
				return STATUS_WRONG_DATA;

			item.age_days = today - day_number(item.day, item.month, item.year);
			exit_code status = array_add(array, item);
			if (status != STATUS_SUCCESS)
				return status;
		}
		else if (strcmp(command, "remove") == 0)
		{
			unsigned long long id;
			if (fscanf(file, "%llu", &id) != 1)
				return STATUS_WRONG_DATA;
			array_remove(array, id);
		}
		else
			return STATUS_WRONG_DATA;
	}
	if (ferror(file))
		return STATUS_FILE_ERROR;
	return STATUS_SUCCESS;
}

static void print_block(allocator_context const manager, void const* offset,
	size_t size, allocator_block_state state)
{
	(void)manager;
	(void)state;
	printf("[0x%zx|%zu]\n", (size_t)(uintptr_t)offset, size);
}

static exit_code demo(allocator_context manager, const char* path)
{
	FILE* file = fopen(path, "r");
	if (file == NULL)
		return STATUS_FILE_ERROR;

	const char message[] = "It works!";
	const size_t prime_count = 25;
	allocator_block string = NULL;
	allocator_block primes = NULL;
	record_array array = { .manager = manager };

	exit_code status = allocator_malloc(manager, sizeof(message), &string);
	if (status == STATUS_SUCCESS)
	{
		memcpy(string, message, sizeof(message));
		status = allocator_malloc(manager, prime_count * sizeof(int), &primes);
	}
	if (status == STATUS_SUCCESS)
	{
		fill_primes(primes, prime_count);
		status = read_commands(file, &array);
	}
	fclose(file);

	if (status == STATUS_SUCCESS)
	{
		puts(string);
		int* numbers = primes;
		for (size_t i = 0; i < prime_count; i++)
			printf("%d%c", numbers[i], i + 1 == prime_count ? '\n' : ' ');
		puts("Records:");
		array_print(&array);
		puts("Memory:");
		status = allocator_dump(manager, print_block);
	}

	array_destroy(&array);
	if (primes != NULL)
		allocator_free(manager, &primes);
	if (string != NULL)
		allocator_free(manager, &string);
	return status;
}

int main(int argc, char** argv)
{
	size_t size;
	allocator_fit_mode mode;
	if (argc != 4 || read_arguments(argv, &size, &mode) != STATUS_SUCCESS)
	{
		fputs("Usage: c-memory-manager <bytes> <first|best|worst> <commands.txt>\n", stderr);
		return STATUS_WRONG_DATA;
	}

	allocator_context manager = NULL;
	exit_code status = allocator_init(NULL, &manager, NULL, NULL, size, mode);
	if (status == STATUS_SUCCESS)
	{
		status = demo(manager, argv[3]);
		allocator_deinit(&manager);
	}
	if (status == STATUS_ALLOCATION_ERROR)
		fputs("Allocation error\n", stderr);
	else if (status == STATUS_FILE_ERROR)
		fputs("Could not read the commands file\n", stderr);
	else if (status != STATUS_SUCCESS)
		fputs("Wrong data\n", stderr);
	return status;
}
