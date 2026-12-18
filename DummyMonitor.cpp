#define NOMINMAX
#include <windows.h>
#include <wdf.h>
#include <iddcx.h>
#include <d3d11_2.h>
#include <dxgi1_5.h>
#include <wrl.h>

#include <cstring>
#include <new>

namespace {

constexpr DWORD kModeCount = 2;
constexpr DWORD kMonitorCount = 1;

struct DisplayMode {
    DWORD Width;
    DWORD Height;
    DWORD RefreshRate;
};

constexpr DisplayMode kModes[kModeCount] = {
    { 1920, 1080, 60 },
    { 1280, 720, 60 }
};

const BYTE kEdid[128] = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00,
    0xAD, 0x12, 0x01, 0x00, 0x01, 0x00, 0x00, 0x00,
    0x01, 0x24, 0x01, 0x04, 0xD0, 0x33, 0x1D, 0x78,
    0x06, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
    0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x02, 0x3A,
    0x80, 0x18, 0x71, 0x38, 0x2D, 0x40, 0x58, 0x2C,
    0x45, 0x00, 0xFD, 0x1E, 0x11, 0x00, 0x00, 0x1B,
    0x01, 0x1D, 0x00, 0x72, 0x51, 0xD0, 0x1E, 0x20,
    0x6E, 0x28, 0x55, 0x00, 0xFD, 0x1E, 0x11, 0x00,
    0x00, 0x1B, 0x00, 0x00, 0x00, 0xFC, 0x00,
    'D', 'u', 'm', 'm', 'y', 'M', 'o', 'n',
    'i', 't', 'o', 'r', 0x0A, 0x00, 0x00, 0x00,
    0xFF, 0x00, 'D', 'U', 'M', 'M', 'Y', '0',
    '0', '0', '1', 0x0A, 0x00, 0x00, 0x00, 0x00, 0x04
};

struct DeviceContext {
    WDFDEVICE Device;
    IDDCX_ADAPTER Adapter;
};

class SwapChainProcessor {
public:
    SwapChainProcessor(IDDCX_SWAPCHAIN swapChain, LUID adapterLuid, HANDLE frameEvent)
        : m_swapChain(swapChain), m_adapterLuid(adapterLuid), m_frameEvent(frameEvent)
    {
        m_terminateEvent.Attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        if (m_terminateEvent.Get() != nullptr) {
            m_thread.Attach(CreateThread(nullptr, 0, RunThread, this, 0, nullptr));
        }
    }

    ~SwapChainProcessor()
    {
        if (m_terminateEvent.Get() != nullptr) {
            SetEvent(m_terminateEvent.Get());
        }
        if (m_thread.Get() != nullptr) {
            WaitForSingleObject(m_thread.Get(), INFINITE);
        }
        if (m_swapChain != nullptr) {
            WdfObjectDelete(m_swapChain);
        }
    }

    bool IsValid() const
    {
        return m_terminateEvent.Get() != nullptr && m_thread.Get() != nullptr;
    }

private:
    static DWORD CALLBACK RunThread(void* argument)
    {
        static_cast<SwapChainProcessor*>(argument)->Run();
        return 0;
    }

    void Run()
    {
        RunCore();
        WdfObjectDelete(m_swapChain);
        m_swapChain = nullptr;
    }

    void RunCore()
    {
        Microsoft::WRL::ComPtr<IDXGIFactory5> factory;
        HRESULT hr = CreateDXGIFactory2(0, IID_PPV_ARGS(&factory));
        if (FAILED(hr)) {
            return;
        }

        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        hr = factory->EnumAdapterByLuid(m_adapterLuid, IID_PPV_ARGS(&adapter));
        if (FAILED(hr)) {
            return;
        }

        Microsoft::WRL::ComPtr<ID3D11Device> device;
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> deviceContext;
        hr = D3D11CreateDevice(
            adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            nullptr,
            0,
            D3D11_SDK_VERSION,
            &device,
            nullptr,
            &deviceContext);
        if (FAILED(hr)) {
            return;
        }

        Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice;
        hr = device.As(&dxgiDevice);
        if (FAILED(hr)) {
            return;
        }

        IDARG_IN_SWAPCHAINSETDEVICE setDevice = {};
        setDevice.pDevice = dxgiDevice.Get();
        hr = IddCxSwapChainSetDevice(m_swapChain, &setDevice);
        if (FAILED(hr)) {
            return;
        }

        for (;;) {
            IDARG_OUT_RELEASEANDACQUIREBUFFER buffer = {};
            hr = IddCxSwapChainReleaseAndAcquireBuffer(m_swapChain, &buffer);
            if (hr == E_PENDING) {
                HANDLE handles[] = { m_frameEvent, m_terminateEvent.Get() };
                DWORD waitResult = WaitForMultipleObjects(
                    ARRAYSIZE(handles), handles, FALSE, 100);
                if (waitResult == WAIT_OBJECT_0 || waitResult == WAIT_TIMEOUT) {
                    continue;
                }
                break;
            }
            if (FAILED(hr)) {
                break;
            }

            Microsoft::WRL::ComPtr<IDXGIResource> surface;
            surface.Attach(buffer.MetaData.pSurface);
            surface.Reset();

            if (FAILED(IddCxSwapChainFinishedProcessingFrame(m_swapChain))) {
                break;
            }
        }
    }

    IDDCX_SWAPCHAIN m_swapChain;
    LUID m_adapterLuid;
    HANDLE m_frameEvent;
    Microsoft::WRL::Wrappers::HandleT<
        Microsoft::WRL::Wrappers::HandleTraits::HANDLENullTraits> m_thread;
    Microsoft::WRL::Wrappers::HandleT<
        Microsoft::WRL::Wrappers::HandleTraits::HANDLENullTraits> m_terminateEvent;
};

struct MonitorContext {
    SwapChainProcessor* Processor;
};

WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(DeviceContext, GetDeviceContext);
WDF_DECLARE_CONTEXT_TYPE_WITH_NAME(MonitorContext, GetMonitorContext);

void FillSignalInfo(
    DISPLAYCONFIG_VIDEO_SIGNAL_INFO& signal,
    DWORD width,
    DWORD height,
    DWORD refreshRate,
    bool monitorMode)
{
    signal.totalSize.cx = signal.activeSize.cx = width;
    signal.totalSize.cy = signal.activeSize.cy = height;
    signal.AdditionalSignalInfo.vSyncFreqDivider = monitorMode ? 0 : 1;
    signal.AdditionalSignalInfo.videoStandard = 255;
    signal.vSyncFreq.Numerator = refreshRate;
    signal.vSyncFreq.Denominator = 1;
    signal.hSyncFreq.Numerator = refreshRate * height;
    signal.hSyncFreq.Denominator = 1;
    signal.scanLineOrdering = DISPLAYCONFIG_SCANLINE_ORDERING_PROGRESSIVE;
    signal.pixelRate =
        static_cast<UINT64>(width) * height * refreshRate;
}

IDDCX_MONITOR_MODE CreateMonitorMode(
    const DisplayMode& mode,
    IDDCX_MONITOR_MODE_ORIGIN origin)
{
    IDDCX_MONITOR_MODE result = {};
    result.Size = sizeof(result);
    result.Origin = origin;
    FillSignalInfo(
        result.MonitorVideoSignalInfo,
        mode.Width,
        mode.Height,
        mode.RefreshRate,
        true);
    return result;
}

IDDCX_TARGET_MODE CreateTargetMode(const DisplayMode& mode)
{
    IDDCX_TARGET_MODE result = {};
    result.Size = sizeof(result);
    FillSignalInfo(
        result.TargetVideoSignalInfo.targetVideoSignalInfo,
        mode.Width,
        mode.Height,
        mode.RefreshRate,
        false);
    return result;
}

} // namespace

EVT_WDF_DRIVER_DEVICE_ADD EvtDeviceAdd;
EVT_WDF_DEVICE_D0_ENTRY EvtDeviceD0Entry;
EVT_IDD_CX_ADAPTER_INIT_FINISHED EvtAdapterInitFinished;
EVT_IDD_CX_ADAPTER_COMMIT_MODES EvtAdapterCommitModes;
EVT_IDD_CX_PARSE_MONITOR_DESCRIPTION EvtParseMonitorDescription;
EVT_IDD_CX_MONITOR_GET_DEFAULT_DESCRIPTION_MODES EvtGetDefaultModes;
EVT_IDD_CX_MONITOR_QUERY_TARGET_MODES EvtQueryTargetModes;
EVT_IDD_CX_MONITOR_ASSIGN_SWAPCHAIN EvtAssignSwapChain;
EVT_IDD_CX_MONITOR_UNASSIGN_SWAPCHAIN EvtUnassignSwapChain;

extern "C" NTSTATUS DriverEntry(
    PDRIVER_OBJECT driverObject,
    PUNICODE_STRING registryPath)
{
    WDF_DRIVER_CONFIG config;
    WDF_DRIVER_CONFIG_INIT(&config, EvtDeviceAdd);

    WDF_OBJECT_ATTRIBUTES attributes;
    WDF_OBJECT_ATTRIBUTES_INIT(&attributes);
    return WdfDriverCreate(
        driverObject,
        registryPath,
        &attributes,
        &config,
        WDF_NO_HANDLE);
}

extern "C" BOOL WINAPI DllMain(HINSTANCE, DWORD, void*)
{
    return TRUE;
}

NTSTATUS EvtDeviceAdd(WDFDRIVER driver, PWDFDEVICE_INIT deviceInit)
{
    UNREFERENCED_PARAMETER(driver);

    WDF_PNPPOWER_EVENT_CALLBACKS powerCallbacks;
    WDF_PNPPOWER_EVENT_CALLBACKS_INIT(&powerCallbacks);
    powerCallbacks.EvtDeviceD0Entry = EvtDeviceD0Entry;
    WdfDeviceInitSetPnpPowerEventCallbacks(deviceInit, &powerCallbacks);

    IDD_CX_CLIENT_CONFIG config;
    IDD_CX_CLIENT_CONFIG_INIT(&config);
    config.EvtIddCxAdapterInitFinished = EvtAdapterInitFinished;
    config.EvtIddCxAdapterCommitModes = EvtAdapterCommitModes;
    config.EvtIddCxParseMonitorDescription = EvtParseMonitorDescription;
    config.EvtIddCxMonitorGetDefaultDescriptionModes = EvtGetDefaultModes;
    config.EvtIddCxMonitorQueryTargetModes = EvtQueryTargetModes;
    config.EvtIddCxMonitorAssignSwapChain = EvtAssignSwapChain;
    config.EvtIddCxMonitorUnassignSwapChain = EvtUnassignSwapChain;

    NTSTATUS status = IddCxDeviceInitConfig(deviceInit, &config);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    WDF_OBJECT_ATTRIBUTES attributes;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(&attributes, DeviceContext);
    WDFDEVICE device;
    status = WdfDeviceCreate(&deviceInit, &attributes, &device);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    DeviceContext* context = GetDeviceContext(device);
    RtlZeroMemory(context, sizeof(*context));
    context->Device = device;
    return IddCxDeviceInitialize(device);
}

NTSTATUS EvtDeviceD0Entry(
    WDFDEVICE device,
    WDF_POWER_DEVICE_STATE previousState)
{
    UNREFERENCED_PARAMETER(previousState);
    DeviceContext* context = GetDeviceContext(device);

    IDDCX_ADAPTER_CAPS caps = {};
    caps.Size = sizeof(caps);
    caps.MaxMonitorsSupported = kMonitorCount;
    caps.EndPointDiagnostics.Size = sizeof(caps.EndPointDiagnostics);
    caps.EndPointDiagnostics.GammaSupport = IDDCX_FEATURE_IMPLEMENTATION_NONE;
    caps.EndPointDiagnostics.TransmissionType =
        IDDCX_TRANSMISSION_TYPE_WIRED_OTHER;
    caps.EndPointDiagnostics.pEndPointFriendlyName = L"DummyMonitor";
    caps.EndPointDiagnostics.pEndPointManufacturerName = L"DummyMonitor project";
    caps.EndPointDiagnostics.pEndPointModelName = L"Dummy Headless Display";

    IDDCX_ENDPOINT_VERSION version = {};
    version.Size = sizeof(version);
    version.MajorVer = 1;
    caps.EndPointDiagnostics.pFirmwareVersion = &version;
    caps.EndPointDiagnostics.pHardwareVersion = &version;

    IDARG_IN_ADAPTER_INIT input = {};
    input.WdfDevice = device;
    input.pCaps = &caps;

    IDARG_OUT_ADAPTER_INIT output = {};
    NTSTATUS status = IddCxAdapterInitAsync(&input, &output);
    if (NT_SUCCESS(status)) {
        context->Adapter = output.AdapterObject;
    }
    return status;
}

NTSTATUS EvtAdapterInitFinished(
    IDDCX_ADAPTER adapter,
    const IDARG_IN_ADAPTER_INIT_FINISHED* input)
{
    if (!NT_SUCCESS(input->AdapterInitStatus)) {
        return STATUS_SUCCESS;
    }

    WDF_OBJECT_ATTRIBUTES monitorAttributes;
    WDF_OBJECT_ATTRIBUTES_INIT_CONTEXT_TYPE(
        &monitorAttributes,
        MonitorContext);
    monitorAttributes.EvtCleanupCallback = [](WDFOBJECT object) {
        MonitorContext* context = GetMonitorContext(object);
        delete context->Processor;
        context->Processor = nullptr;
    };

    IDDCX_MONITOR_INFO monitorInfo = {};
    monitorInfo.Size = sizeof(monitorInfo);
    monitorInfo.MonitorType = DISPLAYCONFIG_OUTPUT_TECHNOLOGY_HDMI;
    monitorInfo.ConnectorIndex = 0;
    monitorInfo.MonitorDescription.Size = sizeof(monitorInfo.MonitorDescription);
    monitorInfo.MonitorDescription.Type = IDDCX_MONITOR_DESCRIPTION_TYPE_EDID;
    monitorInfo.MonitorDescription.DataSize = sizeof(kEdid);
    monitorInfo.MonitorDescription.pData = const_cast<BYTE*>(kEdid);
    const GUID containerId = {
        0x5dbf3a08,
        0x6c77,
        0x49ab,
        { 0x9e, 0x4b, 0x5c, 0x49, 0xa3, 0x0c, 0x6f, 0x11 }
    };
    monitorInfo.MonitorContainerId = containerId;

    IDARG_IN_MONITORCREATE createInput = {};
    createInput.ObjectAttributes = &monitorAttributes;
    createInput.pMonitorInfo = &monitorInfo;
    IDARG_OUT_MONITORCREATE createOutput = {};

    NTSTATUS status = IddCxMonitorCreate(adapter, &createInput, &createOutput);
    if (!NT_SUCCESS(status)) {
        return status;
    }

    MonitorContext* monitorContext =
        GetMonitorContext(createOutput.MonitorObject);
    monitorContext->Processor = nullptr;

    IDARG_OUT_MONITORARRIVAL arrivalOutput = {};
    return IddCxMonitorArrival(createOutput.MonitorObject, &arrivalOutput);
}

NTSTATUS EvtAdapterCommitModes(
    IDDCX_ADAPTER adapter,
    const IDARG_IN_COMMITMODES* input)
{
    UNREFERENCED_PARAMETER(adapter);
    UNREFERENCED_PARAMETER(input);
    return STATUS_SUCCESS;
}

NTSTATUS EvtParseMonitorDescription(
    const IDARG_IN_PARSEMONITORDESCRIPTION* input,
    IDARG_OUT_PARSEMONITORDESCRIPTION* output)
{
    output->MonitorModeBufferOutputCount = kModeCount;
    if (input->MonitorModeBufferInputCount == 0) {
        output->PreferredMonitorModeIdx = 0;
        return STATUS_SUCCESS;
    }
    if (input->MonitorModeBufferInputCount < kModeCount ||
        input->MonitorDescription.DataSize != sizeof(kEdid) ||
        input->MonitorDescription.pData == nullptr) {
        return STATUS_BUFFER_TOO_SMALL;
    }
    if (memcmp(
            input->MonitorDescription.pData,
            kEdid,
            sizeof(kEdid)) != 0) {
        return STATUS_INVALID_PARAMETER;
    }

    for (DWORD i = 0; i < kModeCount; ++i) {
        input->pMonitorModes[i] = CreateMonitorMode(
            kModes[i],
            IDDCX_MONITOR_MODE_ORIGIN_MONITORDESCRIPTOR);
    }
    output->PreferredMonitorModeIdx = 0;
    return STATUS_SUCCESS;
}

NTSTATUS EvtGetDefaultModes(
    IDDCX_MONITOR monitor,
    const IDARG_IN_GETDEFAULTDESCRIPTIONMODES* input,
    IDARG_OUT_GETDEFAULTDESCRIPTIONMODES* output)
{
    UNREFERENCED_PARAMETER(monitor);
    output->DefaultMonitorModeBufferOutputCount = kModeCount;
    output->PreferredMonitorModeIdx = 0;

    if (input->DefaultMonitorModeBufferInputCount == 0) {
        return STATUS_SUCCESS;
    }
    if (input->DefaultMonitorModeBufferInputCount < kModeCount) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    for (DWORD i = 0; i < kModeCount; ++i) {
        input->pDefaultMonitorModes[i] =
            CreateMonitorMode(kModes[i], IDDCX_MONITOR_MODE_ORIGIN_DRIVER);
    }
    return STATUS_SUCCESS;
}

NTSTATUS EvtQueryTargetModes(
    IDDCX_MONITOR monitor,
    const IDARG_IN_QUERYTARGETMODES* input,
    IDARG_OUT_QUERYTARGETMODES* output)
{
    UNREFERENCED_PARAMETER(monitor);
    output->TargetModeBufferOutputCount = kModeCount;
    if (input->TargetModeBufferInputCount == 0) {
        return STATUS_SUCCESS;
    }
    if (input->TargetModeBufferInputCount < kModeCount) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    for (DWORD i = 0; i < kModeCount; ++i) {
        input->pTargetModes[i] = CreateTargetMode(kModes[i]);
    }
    return STATUS_SUCCESS;
}

NTSTATUS EvtAssignSwapChain(
    IDDCX_MONITOR monitor,
    const IDARG_IN_SETSWAPCHAIN* input)
{
    MonitorContext* context = GetMonitorContext(monitor);
    delete context->Processor;
    context->Processor = new (std::nothrow) SwapChainProcessor(
        input->hSwapChain,
        input->RenderAdapterLuid,
        input->hNextSurfaceAvailable);
    if (context->Processor == nullptr) {
        WdfObjectDelete(input->hSwapChain);
        return STATUS_NO_MEMORY;
    }
    if (!context->Processor->IsValid()) {
        delete context->Processor;
        context->Processor = nullptr;
        return STATUS_UNSUCCESSFUL;
    }
    return STATUS_SUCCESS;
}

NTSTATUS EvtUnassignSwapChain(IDDCX_MONITOR monitor)
{
    MonitorContext* context = GetMonitorContext(monitor);
    delete context->Processor;
    context->Processor = nullptr;
    return STATUS_SUCCESS;
}
