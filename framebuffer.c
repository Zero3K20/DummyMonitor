#include <ntddk.h>

#include "framebuffer.h"

void *
DmAllocateFrameBuffer(unsigned long Size)
{
    PHYSICAL_ADDRESS LowestAddress;
    PHYSICAL_ADDRESS HighestAddress;
    PHYSICAL_ADDRESS BoundaryAddress;
    void *Buffer;

    LowestAddress.QuadPart = 0;
    HighestAddress.QuadPart = MAXLONGLONG;
    BoundaryAddress.QuadPart = 0;

    Buffer = MmAllocateContiguousMemorySpecifyCache(
        Size, LowestAddress, HighestAddress, BoundaryAddress, MmCached);
    return Buffer;
}
