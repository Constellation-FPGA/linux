/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Handle translation for user memory accesses (Alaska / Yukon).
 *
 * A user pointer with bits 63:62 = 10 is a handle: bits 61:32 are the handle
 * ID (HID) and bits 31:0 the offset. The Yukon HTLB translates handles only
 * in U-mode, so the kernel translates a handle that a process gives to a
 * system call before it accesses user memory. The process maps its handle
 * table at HANDLE_TABLE_BASE: the entry (HTE) of HID h is the 8 bytes at
 * HANDLE_TABLE_BASE + 8 * h. Bits 58:0 of the HTE are the object address.
 * Bits 63:59 are metadata (invalid, no-read, no-write, traced, pinned); the
 * kernel ignores them and uses the address.
 */
#ifndef _LINUX_ALASKA_H
#define _LINUX_ALASKA_H

#include <linux/types.h>

#define ALASKA_HANDLE_OFFSET_BITS 32
#define ALASKA_HANDLE_HID_MASK ((1UL << 30) - 1)
#define ALASKA_HANDLE_TABLE_BASE (1UL << 34)
#define ALASKA_HTE_POINTER_MASK ((1UL << 59) - 1)

static inline bool alaska_is_handle(unsigned long addr)
{
	return (addr >> 62) == 0x2;
}

typedef unsigned long (*alaska_copy_fn_t)(void *, const void __user *,
					  unsigned long);

/*
 * Return the user address that ADDR names. ADDR is returned unchanged if it
 * is not a handle, or if the HTE cannot be read. COPY reads the HTE.
 */
static inline void __user *__alaska_translate(const void __user *addr,
					      alaska_copy_fn_t copy)
{
	unsigned long a = (unsigned long)addr;
	unsigned long hid, hte;

	if (!alaska_is_handle(a))
		return (void __user *)addr;

	hid = (a >> ALASKA_HANDLE_OFFSET_BITS) & ALASKA_HANDLE_HID_MASK;
	if (copy(&hte, (const void __user *)(ALASKA_HANDLE_TABLE_BASE + 8 * hid),
		 sizeof(hte)))
		return (void __user *)addr;

	return (void __user *)((hte & ALASKA_HTE_POINTER_MASK) +
			       (a & ((1UL << ALASKA_HANDLE_OFFSET_BITS) - 1)));
}

/*
 * The HTE read uses the architecture copy routine, so the translation can be
 * used inside raw_copy_{from,to}_user. The architecture header declares it
 * before it includes this file.
 */
#define alaska_translate(x) \
	((__typeof__(x))__alaska_translate((const void __user *)(x), \
					   __asm_copy_from_user))

#endif /* _LINUX_ALASKA_H */
