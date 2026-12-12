#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "user/user.h"
#include "kernel/fs.h"

#define CHUNK (BSIZE * 4)

#define MAX_BLOCKS      MAXFILE
#define MAX_PREV_BLOCKS (NINDIRECT + NDIRECT)
#define MAX_BYTES       (MAX_BLOCKS * BSIZE)
#define MAX_PREV_BYTES  (MAX_PREV_BLOCKS * BSIZE)

static char buf[CHUNK];

static uint64 state;

void
set_seed(int seed)
{
  state = seed;
}

uchar
next_byte(void)
{
  state = state * 6364136223846793005ULL + 1442695040888963407ULL;
  return state >> 56;
}

int
skip(int fd, int n)
{
  while (n > 0) {
    int k = n;
    if (k > CHUNK)
      k = CHUNK;
    int r = read(fd, buf, k);
    if (r <= 0)
      return -1;
    n -= r;
  }
  return 0;
}

void
generate_data(char *buf, int size)
{
  for (int i = 0; i < size; i++)
    buf[i] = next_byte();
}

int
check_data(char *buf, int size)
{
  for (int i = 0; i < size; i++)
    if (buf[i] != next_byte())
      return 0;
  return 1;
}

int
create_file(const char *name, int size, int seed)
{
  int fd = open(name, O_CREATE | O_WRONLY | O_TRUNC);
  if (fd < 0) {
    printf("Error: can't open %s\n", name);
    return -1;
  }

  int done = 0;
  while (done < size) {
    int n = size - done;
    if (n > CHUNK)
      n = CHUNK;

    generate_data(buf, n);

    if (write(fd, buf, n) != n) {
      printf("write: error on %d offset\n", done);
      close(fd);
      return -1;
    }
    done += n;
  }

  close(fd);
  return 0;
}

int
check_file(const char *name, int size, int seed)
{
  int fd = open(name, O_RDONLY);
  if (fd < 0) {
    printf("Error: can't open %s\n", name);
    return -1;
  }

  int done = 0;
  while (done < size) {
    int n = size - done;
    if (n > CHUNK)
      n = CHUNK;

    if (read(fd, buf, n) != n) {
      printf("read: error on %d offset\n", done);
      close(fd);
      return -1;
    }

    if (!check_data(buf, n)) {
      close(fd);
      return -1;
    }
    done += n;
  }

  close(fd);
  return 0;
}

int
corrupt_file(const char *name, int offset)
{
  char b;

  int fd = open(name, O_RDONLY);
  if (fd < 0) {
    printf("Error: can't open %s\n", name);
    return -1;
  }
  if (skip(fd, offset) < 0 || read(fd, &b, 1) != 1) {
    printf("Error: offset %d is beyond the end of file\n", offset);
    close(fd);
    return -1;
  }
  close(fd);

  fd = open(name, O_RDWR);
  if (fd < 0) {
    printf("Error: can't open %s\n", name);
    return -1;
  }
  skip(fd, offset);
  b = b ^ 0xFF;
  if (write(fd, &b, 1) != 1) {
    printf("write: error while corrupting file\n");
    close(fd);
    return -1;
  }
  close(fd);
  return 0;
}

static void
print_usage(const char *progname)
{
  printf(
    "Usage: %s [filename] [size - integer] [seed - integer] [mode: (-c)create/(-v)verify/(-x)corrupt]\n",
    progname);
}

int
main(int argc, char **argv)
{
  if (argc != 5) {
    print_usage(argv[1]);
    return -1;
  }

  const char *filename = argv[1];
  int seed = atoi(argv[3]);
  int size = atoi(argv[2]);
  set_seed(seed);

  if (strcmp(argv[4], "-c") == 0) {
    if (create_file(filename, size, seed) == -1) {
      printf("Failed: create_file()\n");
      return -1;
    }
    printf("Created successfully.\n");
  } else if (strcmp(argv[4], "-v") == 0) {
    if (check_file(filename, size, seed) == -1) {
      printf("Failed: check_file()\n");
      return -1;
    }
    printf("Checked successfully.\n");
  } else if (strcmp(argv[4], "-x") == 0) {
    if (corrupt_file(filename, size) == -1) {
      printf("Failed: corrupt_file()\n");
      return -1;
    }
    printf("Corrupted successfully.\n");
  } else {
    printf("Invalid mode.\n");
    print_usage(argv[1]);
    return -1;
  }
  return 0;
}
