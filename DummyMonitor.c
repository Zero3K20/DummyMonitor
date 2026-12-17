/*
 * DummyMonitor: a resource-free XPDM video miniport for Windows 7 x64.
 *
 * The framebuffer is backed by physically contiguous, noncached system RAM.
 * The adapter has no I/O ports, PCI configuration, or hardware resources.
 */

#include <miniport.h>
#include <ntddvdeo.h>
#include <video.h>
#include <devioctl.h>
#include <dderror.h>

#include "framebuffer.h"

#define DM_MODE_COUNT                 2
#define DM_MAX_WIDTH                  1920
#define DM_MAX_HEIGHT                 1080
#define DM_BYTES_PER_PIXEL            4
#define DM_FRAMEBUFFER_SIZE           (DM_MAX_WIDTH * DM_MAX_HEIGHT * DM_BYTES_PER_PIXEL)
#define DM_EDID_SIZE                  128

#define DM_NO_ERROR                   0
#define DM_ERROR_INVALID_FUNCTION     1
#define DM_ERROR_NOT_ENOUGH_MEMORY    8
#define DM_ERROR_INVALID_PARAMETER    87
#define DM_ERROR_INSUFFICIENT_BUFFER  122
#define DM_ERROR_DEVICE_REINITIALIZATION_NEEDED 1164

typedef struct _DM_MODE {
    ULONG Width;
    ULONG Height;
    ULONG Stride;
} DM_MODE, *PDM_MODE;

typedef struct _DM_DEVICE_EXTENSION {
    PVOID FrameBuffer;
    PHYSICAL_ADDRESS FrameBufferPhysicalAddress;
    ULONG CurrentMode;
} DM_DEVICE_EXTENSION, *PDM_DEVICE_EXTENSION;

static const DM_MODE g_Modes[DM_MODE_COUNT] = {
    { 1920, 1080, 1920 * DM_BYTES_PER_PIXEL },
    { 1280,  720, 1280 * DM_BYTES_PER_PIXEL }
};

static const UCHAR g_EdidBase[DM_EDID_SIZE] = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
    0xAD, 0x12, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x24, 0x01, 0x04, 0xD0, 0x33, 0x1D, 0x78,
    0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x02, 0x3A, 0x80, 0x18, 0x71, 0x38, 0x2D, 0x40,
    0x58, 0x2C, 0x45, 0x00, 0xFD, 0x1E, 0x11, 0x00,
    0x00, 0x1B,
    0x01, 0x1D, 0x00, 0x72, 0x51, 0xD0, 0x1E, 0x20,
    0x6E, 0x28, 0x55, 0x00, 0xFD, 0x1E, 0x11, 0x00,
    0x00, 0x1B,
    0x00, 0x00, 0x00, 0xFC, 0x00,
    'D', 'u', 'm', 'm', 'y', 'M', 'o', 'n', 'i', 't', 'o', 'r', 0x0A,
    0x00, 0x00, 0x00, 0xFF, 0x00,
    'D', 'U', 'M', 'M', 'Y', '0', '0', '0', '1', 0x0A,
    0x00, 0x00, 0x00,
    0x00, 0x00
};

static VP_STATUS
DmGetVideoChildDescriptor(
    PVOID HwDeviceExtension,
    PVIDEO_CHILD_ENUM_INFO ChildEnumInfo,
    PVIDEO_CHILD_TYPE ChildType,
    PUCHAR ChildDescriptor,
    PULONG UId,
    PULONG Unused
    );

static VP_STATUS
DmFindAdapter(
    PVOID HwDeviceExtension,
    PVOID HwContext,
    PWSTR ArgumentString,
    PVIDEO_PORT_CONFIG_INFO ConfigInfo,
    PBOOLEAN Again
    );

static BOOLEAN
DmInitialize(
    PVOID HwDeviceExtension
    );

static BOOLEAN
DmStartIo(
    PVOID HwDeviceExtension,
    PVIDEO_REQUEST_PACKET RequestPacket
    );

static VP_STATUS
DmSetPowerState(
    PVOID HwDeviceExtension,
    ULONG HwId,
    PVIDEO_POWER_MANAGEMENT VideoPowerControl
    );

static VP_STATUS
DmGetPowerState(
    PVOID HwDeviceExtension,
    ULONG HwId,
    PVIDEO_POWER_MANAGEMENT VideoPowerControl
    );

static VOID
DmFillModeInformation(
    ULONG ModeIndex,
    PVIDEO_MODE_INFORMATION ModeInformation
    );

static VP_STATUS
DmGetVideoChildDescriptor(
    PVOID HwDeviceExtension,
    PVIDEO_CHILD_ENUM_INFO ChildEnumInfo,
    PVIDEO_CHILD_TYPE ChildType,
    PUCHAR ChildDescriptor,
    PULONG UId,
    PULONG Unused
    )
{
    ULONG Index;
    PUCHAR Edid;
    UCHAR Checksum;

    UNREFERENCED_PARAMETER(HwDeviceExtension);

    if (ChildEnumInfo == NULL || ChildType == NULL ||
        ChildDescriptor == NULL || UId == NULL || Unused == NULL ||
        ChildEnumInfo->ChildDescriptorSize < DM_EDID_SIZE) {
        return VIDEO_ENUM_NO_MORE_DEVICES;
    }

    /* Index zero is reserved for an ACPI-enumerated child. */
    if (ChildEnumInfo->ChildIndex == 0) {
        return VIDEO_ENUM_INVALID_DEVICE;
    }

    if (ChildEnumInfo->ChildIndex > 1) {
        return VIDEO_ENUM_NO_MORE_DEVICES;
    }

    Edid = ChildDescriptor;
    VideoPortMoveMemory(Edid, (PVOID)g_EdidBase, DM_EDID_SIZE);
    Checksum = 0;
    for (Index = 0; Index < DM_EDID_SIZE - 1; ++Index) {
        Checksum = (UCHAR)(Checksum + Edid[Index]);
    }
    Edid[DM_EDID_SIZE - 1] = (UCHAR)(0 - Checksum);

    *ChildType = Monitor;
    *UId = ChildEnumInfo->ChildIndex;
    *Unused = 0;
    return VIDEO_ENUM_MORE_DEVICES;
}

static VP_STATUS
DmFindAdapter(
    PVOID HwDeviceExtension,
    PVOID HwContext,
    PWSTR ArgumentString,
    PVIDEO_PORT_CONFIG_INFO ConfigInfo,
    PBOOLEAN Again
    )
{
    PDM_DEVICE_EXTENSION DeviceExtension;
    unsigned __int64 PhysicalAddress;

    UNREFERENCED_PARAMETER(HwContext);
    UNREFERENCED_PARAMETER(ArgumentString);

    DmLog("FindAdapter entered", 0);
    if (HwDeviceExtension == NULL || ConfigInfo == NULL || Again == NULL) {
        DmLog("FindAdapter invalid parameters", DM_ERROR_INVALID_PARAMETER);
        return DM_ERROR_INVALID_PARAMETER;
    }

    *Again = FALSE;
    DeviceExtension = (PDM_DEVICE_EXTENSION)HwDeviceExtension;

    if (DeviceExtension->FrameBuffer != NULL) {
        DmLog("FindAdapter framebuffer already allocated", 0);
        return DM_NO_ERROR;
    }

    DeviceExtension->FrameBuffer =
        DmAllocateFrameBuffer(DM_FRAMEBUFFER_SIZE, &PhysicalAddress);

    if (DeviceExtension->FrameBuffer == NULL) {
        DmLog("Framebuffer allocation failed, bytes", DM_FRAMEBUFFER_SIZE);
        return DM_ERROR_NOT_ENOUGH_MEMORY;
    }

    VideoPortZeroMemory(DeviceExtension->FrameBuffer, DM_FRAMEBUFFER_SIZE);
    DeviceExtension->FrameBufferPhysicalAddress.QuadPart = PhysicalAddress;

    DmLog("FindAdapter succeeded", 0);
    return DM_NO_ERROR;
}

static BOOLEAN
DmInitialize(
    PVOID HwDeviceExtension
    )
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);
    DmLog("Initialize entered", 0);
    return TRUE;
}

static VP_STATUS
DmSetPowerState(
    PVOID HwDeviceExtension,
    ULONG HwId,
    PVIDEO_POWER_MANAGEMENT VideoPowerControl
    )
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);
    UNREFERENCED_PARAMETER(HwId);
    UNREFERENCED_PARAMETER(VideoPowerControl);

    return DM_NO_ERROR;
}

static VP_STATUS
DmGetPowerState(
    PVOID HwDeviceExtension,
    ULONG HwId,
    PVIDEO_POWER_MANAGEMENT VideoPowerControl
    )
{
    UNREFERENCED_PARAMETER(HwDeviceExtension);

    if ((HwId != DISPLAY_ADAPTER_HW_ID && HwId != 1) ||
        VideoPowerControl == NULL ||
        VideoPowerControl->PowerState < VideoPowerOn ||
        VideoPowerControl->PowerState > VideoPowerHibernate) {
        return DM_ERROR_DEVICE_REINITIALIZATION_NEEDED;
    }

    return DM_NO_ERROR;
}

static VOID
DmFillModeInformation(
    ULONG ModeIndex,
    PVIDEO_MODE_INFORMATION ModeInformation
    )
{
    VideoPortZeroMemory(ModeInformation, sizeof(VIDEO_MODE_INFORMATION));
    ModeInformation->Length = sizeof(VIDEO_MODE_INFORMATION);
    ModeInformation->ModeIndex = ModeIndex;
    ModeInformation->VisScreenWidth = g_Modes[ModeIndex].Width;
    ModeInformation->VisScreenHeight = g_Modes[ModeIndex].Height;
    ModeInformation->ScreenStride = g_Modes[ModeIndex].Stride;
    ModeInformation->NumberOfPlanes = 1;
    ModeInformation->BitsPerPlane = 32;
    ModeInformation->Frequency = 60;
    ModeInformation->XMillimeter = 509;
    ModeInformation->YMillimeter = 286;
    ModeInformation->NumberRedBits = 8;
    ModeInformation->NumberGreenBits = 8;
    ModeInformation->NumberBlueBits = 8;
    ModeInformation->RedMask = 0x00FF0000;
    ModeInformation->GreenMask = 0x0000FF00;
    ModeInformation->BlueMask = 0x000000FF;
    ModeInformation->AttributeFlags = VIDEO_MODE_COLOR | VIDEO_MODE_GRAPHICS;
    ModeInformation->VideoMemoryBitmapWidth = g_Modes[ModeIndex].Width;
    ModeInformation->VideoMemoryBitmapHeight = g_Modes[ModeIndex].Height;
}

static BOOLEAN
DmStartIo(
    PVOID HwDeviceExtension,
    PVIDEO_REQUEST_PACKET RequestPacket
    )
{
    PDM_DEVICE_EXTENSION DeviceExtension;
    PVIDEO_NUM_MODES NumModes;
    PVIDEO_MODE_INFORMATION ModeInformation;
    PVIDEO_MODE Mode;
    PVIDEO_MEMORY VideoMemory;
    PVIDEO_MEMORY_INFORMATION VideoMemoryInformation;
    ULONG Information;
    ULONG Index;
    ULONG Length;
    ULONG InIoSpace;
    VP_STATUS Status;

    if (RequestPacket == NULL || RequestPacket->StatusBlock == NULL) {
        return FALSE;
    }

    DeviceExtension = (PDM_DEVICE_EXTENSION)HwDeviceExtension;
    Information = 0;
    Status = DM_ERROR_INVALID_FUNCTION;

    switch (RequestPacket->IoControlCode) {
    case IOCTL_VIDEO_QUERY_NUM_AVAIL_MODES:
        if (RequestPacket->OutputBufferLength < sizeof(VIDEO_NUM_MODES) ||
            RequestPacket->OutputBuffer == NULL) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        NumModes = (PVIDEO_NUM_MODES)RequestPacket->OutputBuffer;
        NumModes->NumModes = DM_MODE_COUNT;
        NumModes->ModeInformationLength = sizeof(VIDEO_MODE_INFORMATION);
        Information = sizeof(VIDEO_NUM_MODES);
        Status = DM_NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_AVAIL_MODES:
        if (RequestPacket->OutputBuffer == NULL ||
            RequestPacket->OutputBufferLength <
                DM_MODE_COUNT * sizeof(VIDEO_MODE_INFORMATION)) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        ModeInformation =
            (PVIDEO_MODE_INFORMATION)RequestPacket->OutputBuffer;
        for (Index = 0; Index < DM_MODE_COUNT; ++Index) {
            DmFillModeInformation(Index, &ModeInformation[Index]);
        }
        Information = DM_MODE_COUNT * sizeof(VIDEO_MODE_INFORMATION);
        Status = DM_NO_ERROR;
        break;

    case IOCTL_VIDEO_QUERY_CURRENT_MODE:
        if (RequestPacket->OutputBuffer == NULL ||
            RequestPacket->OutputBufferLength <
                sizeof(VIDEO_MODE_INFORMATION)) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        ModeInformation =
            (PVIDEO_MODE_INFORMATION)RequestPacket->OutputBuffer;
        DmFillModeInformation(
            DeviceExtension->CurrentMode,
            ModeInformation);
        Information = sizeof(VIDEO_MODE_INFORMATION);
        Status = DM_NO_ERROR;
        break;

    case IOCTL_VIDEO_SET_CURRENT_MODE:
        if (RequestPacket->InputBuffer == NULL ||
            RequestPacket->InputBufferLength < sizeof(VIDEO_MODE)) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        Mode = (PVIDEO_MODE)RequestPacket->InputBuffer;
        if (Mode->RequestedMode >= DM_MODE_COUNT) {
            Status = DM_ERROR_INVALID_PARAMETER;
            break;
        }

        DeviceExtension->CurrentMode = Mode->RequestedMode;
        Status = DM_NO_ERROR;
        break;

    case IOCTL_VIDEO_MAP_VIDEO_MEMORY:
        if (RequestPacket->InputBuffer == NULL ||
            RequestPacket->InputBufferLength < sizeof(VIDEO_MEMORY) ||
            RequestPacket->OutputBuffer == NULL ||
            RequestPacket->OutputBufferLength <
                sizeof(VIDEO_MEMORY_INFORMATION)) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        if (DeviceExtension->FrameBuffer == NULL) {
            Status = DM_ERROR_INVALID_FUNCTION;
            break;
        }

        VideoMemory = (PVIDEO_MEMORY)RequestPacket->InputBuffer;
        VideoMemoryInformation =
            (PVIDEO_MEMORY_INFORMATION)RequestPacket->OutputBuffer;
        Length = DM_FRAMEBUFFER_SIZE;
        InIoSpace = 0;
        VideoMemoryInformation->VideoRamBase =
            VideoMemory->RequestedVirtualAddress;

        Status = VideoPortMapMemory(
            HwDeviceExtension,
            DeviceExtension->FrameBufferPhysicalAddress,
            &Length,
            &InIoSpace,
            &VideoMemoryInformation->VideoRamBase);
        if (Status != DM_NO_ERROR) {
            DmLog("MapVideoMemory failed", Status);
            break;
        }

        if (VideoMemoryInformation->VideoRamBase == NULL ||
            Length < g_Modes[DeviceExtension->CurrentMode].Stride *
                g_Modes[DeviceExtension->CurrentMode].Height ||
            Length > DM_FRAMEBUFFER_SIZE) {
            if (VideoMemoryInformation->VideoRamBase != NULL) {
                VideoPortUnmapMemory(
                    HwDeviceExtension,
                    VideoMemoryInformation->VideoRamBase,
                    0);
            }
            Status = DM_ERROR_INVALID_PARAMETER;
            break;
        }

        VideoMemoryInformation->VideoRamLength = Length;
        VideoMemoryInformation->FrameBufferBase =
            VideoMemoryInformation->VideoRamBase;
        VideoMemoryInformation->FrameBufferLength =
            g_Modes[DeviceExtension->CurrentMode].Stride *
            g_Modes[DeviceExtension->CurrentMode].Height;
        Information = sizeof(VIDEO_MEMORY_INFORMATION);
        break;

    case IOCTL_VIDEO_UNMAP_VIDEO_MEMORY:
        if (RequestPacket->InputBuffer == NULL ||
            RequestPacket->InputBufferLength < sizeof(VIDEO_MEMORY)) {
            Status = DM_ERROR_INSUFFICIENT_BUFFER;
            break;
        }

        VideoMemory = (PVIDEO_MEMORY)RequestPacket->InputBuffer;
        Status = VideoPortUnmapMemory(
            HwDeviceExtension,
            VideoMemory->RequestedVirtualAddress,
            0);
        break;

    case IOCTL_VIDEO_RESET_DEVICE:
        Status = DM_NO_ERROR;
        break;

    default:
        Status = DM_ERROR_INVALID_FUNCTION;
        break;
    }

    RequestPacket->StatusBlock->Status = Status;
    RequestPacket->StatusBlock->Information = Information;
    return TRUE;
}

ULONG
DriverEntry(
    PVOID Context1,
    PVOID Context2
    )
{
    VIDEO_HW_INITIALIZATION_DATA HwInitializationData;
    ULONG Status;

    DmLog("DriverEntry entered", 0);
    VideoPortZeroMemory(&HwInitializationData, sizeof(HwInitializationData));
    HwInitializationData.HwInitDataSize = sizeof(HwInitializationData);
    HwInitializationData.HwDeviceExtensionSize =
        sizeof(DM_DEVICE_EXTENSION);
    HwInitializationData.HwFindAdapter = DmFindAdapter;
    HwInitializationData.HwInitialize = DmInitialize;
    HwInitializationData.HwStartIO = DmStartIo;
    HwInitializationData.HwSetPowerState = DmSetPowerState;
    HwInitializationData.HwGetPowerState = DmGetPowerState;
    HwInitializationData.HwGetVideoChildDescriptor =
        DmGetVideoChildDescriptor;
    HwInitializationData.AllowEarlyEnumeration = TRUE;

    Status = VideoPortInitialize(
        Context1,
        Context2,
        &HwInitializationData,
        NULL);
    DmLog("VideoPortInitialize returned", Status);
    return Status;
}
