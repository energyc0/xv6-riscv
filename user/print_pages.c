#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/riscv.h"
#include "user/user.h"

#define PAGE_SIZE        4096
#define HEAP_PAGES       ((4))
#define HEAP_SIZE        (HEAP_PAGES * PAGE_SIZE)
#define STACK_ARRAY_SIZE 8

volatile int global_scalar = 17;

const char *global_str = "123";

static int
read_test_values(volatile int *heap_array, volatile int *stack_array,
                 volatile int *stack_scalar)
{
  int total = global_scalar + *stack_scalar;

  for (int i = 0; i < STACK_ARRAY_SIZE; i++)
    total += stack_array[i];
  for (int i = 0; i < HEAP_PAGES; i++)
    total += heap_array[i * (PAGE_SIZE / sizeof(*heap_array))];

  return total;
}

int
main(int argc, char *argv[])
{
  volatile int stack_scalar = 23;
  volatile int stack_array[STACK_ARRAY_SIZE];

  for (int i = 0; i < STACK_ARRAY_SIZE; i++)
    stack_array[i] = i + 1;

  printf("\n--- page table at program start ---\n");
  memory_pages();

  printf("\n--- page table after allocating %d heap pages ---\n", HEAP_PAGES);
  volatile int *heap_array = (volatile int *)sbrklazy(HEAP_SIZE);
  if ((char *)heap_array == SBRK_ERROR) {
    printf("heap allocation failed\n");
    exit(1);
  }

  memory_pages();

  printf(
    "\n--- Addressed ---\nGlobal scalar: %p\nGlobal string: %p\nStack scalar: %p\nStack array: %p\nHeap array: %p\n--- ---\n",
    &global_scalar, global_str, &stack_scalar, stack_array, heap_array);

  printf("\n--- modifying %d heap pages ---\n", HEAP_PAGES);
  for (int i = 0; i < HEAP_PAGES; i++)
    heap_array[i * (PAGE_SIZE / sizeof(*heap_array))] = i + 10;

  memory_pages();

  printf("\n--- page table after clearing A/D on test-data pages ---\n");
  if (page_flags_down((char *)&global_scalar, sizeof(global_scalar),
                      PTE_A | PTE_D) < 0 ||
      page_flags_down((char *)&stack_array[0], sizeof(stack_array),
                      PTE_A | PTE_D) < 0 ||
      page_flags_down((char *)heap_array, HEAP_SIZE, PTE_A | PTE_D) < 0 ||
      page_flags_down((char *)&stack_scalar, sizeof(stack_scalar),
                      PTE_A | PTE_D) < 0 ||
      page_flags_down((char *)global_str, strlen(global_str), PTE_A | PTE_D) <
        0) {
    printf("failed to clear A/D flags\n");
    exit(1);
  }
  memory_pages();

  printf("\n--- page table after reading test data ---\n");
  int checksum = read_test_values(heap_array, stack_array, &stack_scalar);
  if (page_check_flags((char *)&global_scalar, sizeof(global_scalar), PTE_A) ==
        0 ||
      page_check_flags((char *)&stack_array[0], sizeof(stack_array), PTE_A) ==
        0 ||
      page_check_flags((char *)heap_array, HEAP_SIZE, PTE_A) == 0 ||
      page_check_flags((char *)&stack_scalar, sizeof(stack_scalar), PTE_A) ==
        0 ||
      page_check_flags((char *)global_str, strlen(global_str), PTE_A) == 0) {
    printf("\n--- failed to check A flags ---\n");
  } else {
    printf("\n--- successfully checked A flags ---\n");
  }
  memory_pages();
  printf("read checksum: %d\n", checksum);

  printf("\n--- page table after modifying test data ---\n");
  global_scalar++;
  stack_scalar++;
  stack_array[0]++;
  for (int i = 0; i < HEAP_PAGES; i++)
    heap_array[i * (PAGE_SIZE / sizeof(*heap_array))]++;
  memory_pages();

  if (page_check_flags((char *)&global_scalar, sizeof(global_scalar),
                       PTE_A | PTE_D) == 0 ||
      page_check_flags((char *)&stack_array[0], sizeof(stack_array),
                       PTE_A | PTE_D) == 0 ||
      page_check_flags((char *)heap_array, HEAP_SIZE, PTE_A | PTE_D) == 0 ||
      page_check_flags((char *)&stack_scalar, sizeof(stack_scalar),
                       PTE_A | PTE_D) == 0 ||
      page_check_flags((char *)global_str, strlen(global_str), PTE_A | PTE_D) ==
        0) {
    printf("\n--- failed to check A/D flags ---\n");
  } else {
    printf("\n--- successfully checked A/D flags ---\n");
  }

  printf("\n--- page table after freeing the heap allocation ---\n");
  if (sbrk(-HEAP_SIZE) == SBRK_ERROR) {
    printf("heap release failed\n");
    exit(1);
  }
  memory_pages();

  return 0;
}