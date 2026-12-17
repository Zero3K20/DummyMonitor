#include <ntddk.h>

#include "framebuffer.h"

void
DmLog(const char *Message, unsigned long Value)
{
    DbgPrintEx(DPFLTR_IHVVIDEO_ID, DPFLTR_ERROR_LEVEL,
               "DummyMonitor: %s 0x%08lX\n", Message, Value);
}

void *
DmAllocateFrameBuffer(unsigned long Size, unsigned __int64 *PhysicalAddress)
{
    PHYSICAL_ADDRESS LowestAddress;
    PHYSICAL_ADDRESS HighestAddress;
    PHYSICAL_ADDRESS BoundaryAddress;
    void *Buffer;

    LowestAddress.QuadPart = 0;
    HighestAddress.QuadPart = MAXLONGLONG;
    BoundaryAddress.QuadPart = 0;

    Buffer = MmAllocateContiguousMemorySpecifyCache(
        Size, LowestAddress, HighestAddress, BoundaryAddress, MmNonCached);
    if (Buffer != NULL) {
        *PhysicalAddress = MmGetPhysicalAddress(Buffer).QuadPart;
    }

    return Buffer;
}
