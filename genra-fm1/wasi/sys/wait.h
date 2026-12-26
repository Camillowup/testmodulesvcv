/* The JIANT host sources include <sys/wait.h> for their test program only (never called here); WASI has none. */
#pragma once
typedef int pid_t_unused;
#define WIFEXITED(x) 1
#define WEXITSTATUS(x) 0
static inline int fork(void) { return -1; }
static inline int waitpid(int a, int *b, int c) { (void)a; (void)b; (void)c; return -1; }
static inline int pipe(int *a) { (void)a; return -1; }
