struct file {
  enum { FD_NONE, FD_PIPE, FD_INODE, FD_DEVICE, FD_MUTEX } type;
  int ref; // reference count
  char readable;
  char writable;
  struct sleeplock *lock; // FD_MUTEX
  struct pipe *pipe;      // FD_PIPE
  struct inode *ip;       // FD_INODE and FD_DEVICE
  uint off;               // FD_INODE
  short major;            // FD_DEVICE
};

#define major(dev)  ((dev) >> 16 & 0xFFFF)
#define minor(dev)  ((dev) & 0xFFFF)
#define mkdev(m, n) ((uint)((m) << 16 | (n)))

// in-memory copy of an inode
struct inode {
  uint dev;              // Device number
  uint inum;             // Inode number
  int ref;               // Reference count
  struct sleeplock lock; // protects everything below here
  int valid;             // inode has been read from disk?

  short type; // copy of disk inode
  short major;
  short minor;
  short nlink;
  uint size;
  // One more for indirect addressing,
  // and one more for double indirect addressing.
  uint addrs[NDIRECT + 2];
};

// map major device number to device functions.
struct devsw {
  int (*read)(int, int, uint64, int);
  int (*write)(int, int, uint64, int);
};

extern struct devsw devsw[];

#define MAJOR_PSEUDO_DEV 0
#define MAJOR_CONSOLE    1
#define MAJOR_RTC        2

#define MINOR_PSEUDO_NULL     0
#define MINOR_PSEUDO_ZERO     1
#define MINOR_PSEUDO_NULLSTAT 2
