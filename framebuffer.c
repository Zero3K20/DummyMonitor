#include <ntddk.h>

#include "framebuffer.h"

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
        Size, LowestAddress, HighestAddress, BoundaryAddress, MmCached);
    if (Buffer != NULL) {
        *PhysicalAddress = MmGetPhysicalAddress(Buffer).QuadPart;
    }

    return Buffer;
}

void
DmFreeFrameBuffer(void *Buffer)
{
    if (Buffer != NULL) {
        MmFreeContiguousMemory(Buffer);
    }
}

void *
DmCreateFrameBufferMdl(void *Buffer, unsigned long Size)
{
    PMDL Mdl;

    Mdl = IoAllocateMdl(Buffer, Size, FALSE, FALSE, NULL);
    if (Mdl != NULL) {
        MmBuildMdlForNonPagedPool(Mdl);
    }

    return Mdl;
}

void *
DmMapFrameBuffer(void *Mdl, void *RequestedAddress)
{
    PVOID MappedAddress;

    MappedAddress = NULL;
    __try {
        MappedAddress = MmMapLockedPagesSpecifyCache(
            (PMDL)Mdl,
            UserMode,
            MmCached,
            RequestedAddress,
            FALSE,
            NormalPagePriority);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        MappedAddress = NULL;
    }

    return MappedAddress;
}

void
DmUnmapFrameBuffer(void *Mdl, void *MappedAddress)
{
    MmUnmapLockedPages(MappedAddress, (PMDL)Mdl);
}
