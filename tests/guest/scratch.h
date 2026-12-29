#ifndef F15_GUEST_SCRATCH_H
#define F15_GUEST_SCRATCH_H

#include <stddef.h>

/* Disposable single-writer fixture. One thread, private cwd, no concurrent
   mutation. Violations exit 1 without diagnostics. Call lab_begin once.

   root/trial/case-[01]-[01]-[123] contains marker (112 bytes), prior (32)
   and draft-[123]-[0-3] (56 or 112). root/pilot contains spent-[12]-[1-6]
   (48 or 96). Directories must be 0700 and regular files 0600, all owned
   by the caller. lab_count validates immediate children, excluding . and ..
   lab_present returns 0 only for a missing, permitted file name. */
void lab_begin(void);
void lab_enter(const char *leaf, int create);
void lab_leave(void);
unsigned lab_count(void);
/* Check all twelve issued records before and after each selector phase. */
void lab_verify_pilot(const unsigned char candidate[32], int has_trial);
int lab_present(const char *leaf);

/* Exclusive writable create. Only an intact or half-written draft from
   revision 2 or 3 may return -1 with EEXIST. The caller closes the fd after
   the last flush. Read and flush require exact lengths. Flush also verifies intended bytes. */
int lab_create(const char *leaf);
void lab_flush(int fd, const char *leaf, const void *intended, size_t size);
void lab_read(const char *leaf, void *out, size_t size);

/* Replace an existing marker with this process's latest newly created,
   fully flushed draft. Neither an orphan nor a partial draft can publish. */
void lab_publish(const char *draft, const char *marker, size_t size);

#endif
