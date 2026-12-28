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
 *
 * A runtime can use the no-write bit (61) to find the objects that changed:
 * the first write by the process faults, and the runtime clears the bit. A
 * write by the kernel does not fault, so the kernel clears the bit itself:
 * alaska_translate_write() is the translation of the write paths.
 */
#ifndef _LINUX_ALASKA_H
#define _LINUX_ALASKA_H

#include <linux/types.h>

#define ALASKA_HANDLE_OFFSET_BITS 32
#define ALASKA_HANDLE_HID_MASK ((1UL << 30) - 1)
#define ALASKA_HANDLE_TABLE_BASE (1UL << 34)
#define ALASKA_HTE_POINTER_MASK ((1UL << 59) - 1)
#define ALASKA_HTE_NO_WRITE (1UL << 61)

static inline bool alaska_is_handle(unsigned long addr)
{
	return (addr >> 62) == 0x2;
}

typedef unsigned long (*alaska_copy_fn_t)(void *, const void __user *,
					  unsigned long);

/*
 * Clear the no-write bit of the HTE at HTE_ADDR with an atomic AND on the
 * upper word, as the runtime changes the HTE with atomics too. The caller
 * read the HTE just before, so its page is present.
 */
static inline void __alaska_clear_no_write(unsigned long hte_addr)
{
	u32 __user *upper = (u32 __user *)(hte_addr + 4);
	u32 mask = ~(u32)(ALASKA_HTE_NO_WRITE >> 32);

	__enable_user_access();
	__asm__ __volatile__("amoand.w zero, %1, %0"
			     : "+A"(*(u32 __force *)upper)
			     : "r"(mask)
			     : "memory");
	__disable_user_access();
}

/*
 * Return the user address that ADDR names. ADDR is returned unchanged if it
 * is not a handle, or if the HTE cannot be read. COPY reads the HTE. With
 * WRITE, the access writes the object, and the no-write bit is cleared.
 */
static inline void __user *__alaska_translate(const void __user *addr,
					      alaska_copy_fn_t copy, bool write)
{
	unsigned long a = (unsigned long)addr;
	unsigned long hid, hte, hte_addr;

	if (!alaska_is_handle(a))
		return (void __user *)addr;

	hid = (a >> ALASKA_HANDLE_OFFSET_BITS) & ALASKA_HANDLE_HID_MASK;
	hte_addr = ALASKA_HANDLE_TABLE_BASE + 8 * hid;
	if (copy(&hte, (const void __user *)hte_addr, sizeof(hte)))
		return (void __user *)addr;
	if (write && (hte & ALASKA_HTE_NO_WRITE))
		__alaska_clear_no_write(hte_addr);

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
					   __asm_copy_from_user, false))
#define alaska_translate_write(x) \
	((__typeof__(x))__alaska_translate((const void __user *)(x), \
					   __asm_copy_from_user, true))

#endif /* _LINUX_ALASKA_H */
