/*
 * amdxc implementation
 *
 * Copyright 2023 Etaash Mathamsetty
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */

#include <stdarg.h>

#include "ntstatus.h"
#include "winerror.h"
#define WIN32_NO_STATUS
#include "windef.h"
#include "winbase.h"
#include "winternl.h"
#include "wine/debug.h"

#define COBJMACROS
#include "initguid.h"
#include "d3d12.h"
#include "dxgi1_4.h"

#include "amdxc_interfaces.h"
#include "vkd3d_device_vkd3d_ext.h"

WINE_DEFAULT_DEBUG_CHANNEL(amdxc);

struct AMDFSR4FFX
{
    IAmdExtFfxApi IAmdExtFfxApi_iface;
    LONG ref;
    LUID luid;
};

static struct AMDFSR4FFX* impl_from_IAmdExtFfxApi(IAmdExtFfxApi* iface)
{
    return CONTAINING_RECORD(iface, struct AMDFSR4FFX, IAmdExtFfxApi_iface);
}

ULONG STDMETHODCALLTYPE AMDFSR4FFX_AddRef(IAmdExtFfxApi *iface)
{
    struct AMDFSR4FFX* data = impl_from_IAmdExtFfxApi(iface);
    return InterlockedIncrement(&data->ref);
}

ULONG STDMETHODCALLTYPE AMDFSR4FFX_Release(IAmdExtFfxApi *iface)
{
    struct AMDFSR4FFX* data = impl_from_IAmdExtFfxApi(iface);
    ULONG ret = InterlockedDecrement(&data->ref);
    if (!ret) free(data);
    return ret;
}

HRESULT STDMETHODCALLTYPE AMDFSR4FFX_QueryInterface(IAmdExtFfxApi *iface, REFIID iid, void **obj)
{
    FIXME("%p %s %p", iface, debugstr_guid(iid), obj);

    return E_NOINTERFACE;
}

static BOOL is_device_supported(LUID luid)
{
    IDXGIFactory4 *factory;
    IDXGIAdapter *adapter;
    DXGI_ADAPTER_DESC desc;
    BOOL ret = FALSE;
    HRESULT hr;

    hr = CreateDXGIFactory2(0, &IID_IDXGIFactory4, (void **)&factory);
    if (hr != S_OK)
    {
        ERR("Failed to create DXGI Factory: %#lx!\n", hr);
        return FALSE;
    }

    hr = IDXGIFactory4_EnumAdapterByLuid(factory, luid, &IID_IDXGIAdapter, (void**) &adapter);
    if (hr != S_OK)
    {
        ERR("Failed to create find adapter by LUID %08lx:%08lx: %#lx!\n", luid.HighPart, luid.LowPart, hr);
        IDXGIFactory4_Release(factory);
        return FALSE;
    }

    IDXGIAdapter_GetDesc(adapter, &desc);

    IDXGIAdapter_Release(adapter);
    IDXGIFactory4_Release(factory);

    TRACE("The device vid:pid is %#x:%#x.\n", desc.VendorId, desc.DeviceId);

    /* supported discrete NAVI3s */
    if (desc.VendorId == 0x1002 &&
            (desc.DeviceId == 0x73f0 || (desc.DeviceId >= 0x7440 && desc.DeviceId <= 0x749f))
        ) {
        TRACE("Device supported.\n");
        return TRUE;
    }

    TRACE("Device may be unsupported.\n");

    return ret;
}

typedef HRESULT (__stdcall *updateffxapi_pfn)(void*, unsigned int);

HRESULT STDMETHODCALLTYPE AMDFSR4FFX_UpdateFfxApiProvider(IAmdExtFfxApi *iface, void* data, unsigned int size)
{
    static int once;
    const char *env;
    struct AMDFSR4FFX* amdfs4ffx_data = impl_from_IAmdExtFfxApi(iface);
    updateffxapi_pfn pfn;
    HMODULE amdffx;

    TRACE("%p %p %u\n", iface, data, size);

    env = getenv("FSR4_UPGRADE");

    /* either FSR4_UPGRADE=1 or unset but on a supported device */
    if ((!env && is_device_supported(amdfs4ffx_data->luid)) ||
        (env && !strcmp(env, "1")))
    {
        amdffx = LoadLibraryA("amdxcffx64");
        if (!amdffx)
        {
            ERR("Failed to load FSR4 dll (amdxcffx)!\n");
            return E_NOINTERFACE;
        }

        pfn = (updateffxapi_pfn)GetProcAddress(amdffx, "UpdateFfxApiProvider");

        if (pfn)
        {
            if (!once++) WARN("Replaced FSR3 with FSR4!\n");
            return pfn(data, size);
        }
    }

    return E_NOINTERFACE;
}

static const struct IAmdExtFfxApiVtbl AMDFSR4FFX_vtable = {
    AMDFSR4FFX_QueryInterface,
    AMDFSR4FFX_AddRef,
    AMDFSR4FFX_Release,
    AMDFSR4FFX_UpdateFfxApiProvider
};

struct amd_shader_intrinsics
{
    IAmdExtD3DShaderIntrinsics IAmdExtD3DShaderIntrinsics_iface;
    LONG ref;
    BOOL wave_matrix;
    BOOL native_fp8;
};

static struct amd_shader_intrinsics *impl_from_IAmdExtD3DShaderIntrinsics(IAmdExtD3DShaderIntrinsics *iface)
{
    return CONTAINING_RECORD(iface, struct amd_shader_intrinsics, IAmdExtD3DShaderIntrinsics_iface);
}

static HRESULT STDMETHODCALLTYPE shader_intrinsics_QueryInterface(IAmdExtD3DShaderIntrinsics *iface, REFIID iid, void **out)
{
    if (!out) return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IAmdExtD3DShaderIntrinsics))
    {
        *out = iface;
        IAmdExtD3DShaderIntrinsics_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE shader_intrinsics_AddRef(IAmdExtD3DShaderIntrinsics *iface)
{
    struct amd_shader_intrinsics *intrinsics = impl_from_IAmdExtD3DShaderIntrinsics(iface);
    return InterlockedIncrement(&intrinsics->ref);
}

static ULONG STDMETHODCALLTYPE shader_intrinsics_Release(IAmdExtD3DShaderIntrinsics *iface)
{
    struct amd_shader_intrinsics *intrinsics = impl_from_IAmdExtD3DShaderIntrinsics(iface);
    ULONG ref = InterlockedDecrement(&intrinsics->ref);

    if (!ref) free(intrinsics);
    return ref;
}

static HRESULT STDMETHODCALLTYPE shader_intrinsics_GetInfo(IAmdExtD3DShaderIntrinsics *iface,
        AmdExtD3DShaderIntrinsicsInfo *info)
{
    FIXME("%p %p stub!\n", iface, info);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE shader_intrinsics_CheckSupport(IAmdExtD3DShaderIntrinsics *iface,
        AmdExtD3DShaderIntrinsicsSupport opcode)
{
    struct amd_shader_intrinsics *intrinsics = impl_from_IAmdExtD3DShaderIntrinsics(iface);

    switch (opcode)
    {
    case AmdExtD3DShaderIntrinsicsSupport_WaveMatrix:
        return intrinsics->wave_matrix ? S_OK : E_NOTIMPL;
    case AmdExtD3DShaderIntrinsicsSupport_Float8Conversion:
        return intrinsics->native_fp8 ? S_OK : E_NOTIMPL;
    default:
        FIXME("Unhandled opcode %#x.\n", opcode);
        return E_NOTIMPL;
    }
}

static HRESULT STDMETHODCALLTYPE shader_intrinsics_Enable(IAmdExtD3DShaderIntrinsics *iface)
{
    /* vkd3d-proton recognizes the intrinsics during shader translation. */
    TRACE("%p\n", iface);
    return S_OK;
}

static const struct IAmdExtD3DShaderIntrinsicsVtbl shader_intrinsics_vtable =
{
    shader_intrinsics_QueryInterface,
    shader_intrinsics_AddRef,
    shader_intrinsics_Release,
    shader_intrinsics_GetInfo,
    shader_intrinsics_CheckSupport,
    shader_intrinsics_Enable,
};

struct amd_ext_device
{
    IAmdExtD3DDevice8 IAmdExtD3DDevice8_iface;
    LONG ref;
    BOOL fp8_supported;
};

static struct amd_ext_device *impl_from_IAmdExtD3DDevice8(IAmdExtD3DDevice8 *iface)
{
    return CONTAINING_RECORD(iface, struct amd_ext_device, IAmdExtD3DDevice8_iface);
}

static BOOL is_device_iid(REFIID iid)
{
    return IsEqualGUID(iid, &IID_IAmdExtD3DDevice)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice1)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice2)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice3)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice4)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice5)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice6)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice7)
            || IsEqualGUID(iid, &IID_IAmdExtD3DDevice8);
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_QueryInterface(IAmdExtD3DDevice8 *iface, REFIID iid, void **out)
{
    TRACE("%p %s %p\n", iface, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown) || is_device_iid(iid))
    {
        *out = iface;
        IAmdExtD3DDevice8_AddRef(iface);
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE amd_ext_device_AddRef(IAmdExtD3DDevice8 *iface)
{
    struct amd_ext_device *device = impl_from_IAmdExtD3DDevice8(iface);
    return InterlockedIncrement(&device->ref);
}

static ULONG STDMETHODCALLTYPE amd_ext_device_Release(IAmdExtD3DDevice8 *iface)
{
    struct amd_ext_device *device = impl_from_IAmdExtD3DDevice8(iface);
    ULONG ret = InterlockedDecrement(&device->ref);
    if (!ret) free(device);
    return ret;
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CreateGraphicsPipelineState(
        IAmdExtD3DDevice8 *iface, const AmdExtD3DCreateInfo *create_info,
        const D3D12_GRAPHICS_PIPELINE_STATE_DESC *desc, REFIID iid, void **pipeline_state)
{
    FIXME("%p %p %p %s %p stub!\n", iface, create_info, desc, debugstr_guid(iid), pipeline_state);
    return E_NOTIMPL;
}

static void STDMETHODCALLTYPE amd_ext_device_PushMarker(
        IAmdExtD3DDevice8 *iface, ID3D12GraphicsCommandList *command_list, const char *marker)
{
    FIXME("%p %p %s stub!\n", iface, command_list, debugstr_a(marker));
}

static void STDMETHODCALLTYPE amd_ext_device_PopMarker(IAmdExtD3DDevice8 *iface, ID3D12GraphicsCommandList *command_list)
{
    FIXME("%p %p stub!\n", iface, command_list);
}

static void STDMETHODCALLTYPE amd_ext_device_SetMarker(
        IAmdExtD3DDevice8 *iface, ID3D12GraphicsCommandList *command_list, const char *marker)
{
    FIXME("%p %p %s stub!\n", iface, command_list, debugstr_a(marker));
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CheckExtFeatureSupport(
        IAmdExtD3DDevice8 *iface, AmdExtD3DCheckFeatureSupportType type, void *data, SIZE_T size)
{
    FIXME("%p %u %p %Iu stub!\n", iface, type, data, size);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CreateComputePipelineState(
        IAmdExtD3DDevice8 *iface, const AmdExtD3DCreateInfo *create_info,
        const D3D12_COMPUTE_PIPELINE_STATE_DESC *desc, REFIID iid, void **pipeline_state)
{
    FIXME("%p %p %p %s %p stub!\n", iface, create_info, desc, debugstr_guid(iid), pipeline_state);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CreatePipelineState(
        IAmdExtD3DDevice8 *iface, const AmdExtD3DCreateInfo *create_info,
        const D3D12_PIPELINE_STATE_STREAM_DESC *desc, REFIID iid, void **pipeline_state)
{
    FIXME("%p %p %p %s %p stub!\n", iface, create_info, desc, debugstr_guid(iid), pipeline_state);
    return E_NOTIMPL;
}

static void STDMETHODCALLTYPE amd_ext_device_SetPrimitiveTopology(
        IAmdExtD3DDevice8 *iface, ID3D12GraphicsCommandList *command_list,
        AmdExtD3DPrimitiveTopology topology)
{
    FIXME("%p %p %u stub!\n", iface, command_list, topology);
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CreateComputePipelineFromElf(
        IAmdExtD3DDevice8 *iface, AmdExtD3DPipelineElfInfo *create_info, REFIID iid,
        void **pipeline_state)
{
    FIXME("%p %p %s %p stub!\n", iface, create_info, debugstr_guid(iid), pipeline_state);
    return E_NOTIMPL;
}

static void STDMETHODCALLTYPE amd_ext_device_SetKernelArguments(
        IAmdExtD3DDevice8 *iface, ID3D12GraphicsCommandList *command_list, ULONG first, ULONG count,
        const void *values)
{
    FIXME("%p %p %lu %lu %p stub!\n", iface, command_list, first, count, values);
}

static void STDMETHODCALLTYPE amd_ext_device_GetGpuRtVersion(IAmdExtD3DDevice8 *iface, AmdExtD3DGpuRtVersion *version)
{
    TRACE("%p %p\n", iface, version);
    if (version) *version = (AmdExtD3DGpuRtVersion){0};
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_CreateComputePipelineCrossCompile(
        IAmdExtD3DDevice8 *iface, const AmdExtD3DPipelineCrossCompileInfo *create_info, REFIID iid,
        void **pipeline_state)
{
    FIXME("%p %p %s %p stub!\n", iface, create_info, debugstr_guid(iid), pipeline_state);
    return E_NOTIMPL;
}

static HRESULT STDMETHODCALLTYPE amd_ext_device_GetWaveMatrixProperties(
        IAmdExtD3DDevice8 *iface, SIZE_T *count, AmdExtWaveMatrixProperties *properties)
{
    static const AmdExtWaveMatrixProperties fp8_properties =
    {
        16, 16, 16, AMD_EXT_WMMA_TYPE_FP8, AMD_EXT_WMMA_TYPE_FP8,
        AMD_EXT_WMMA_TYPE_FP32, AMD_EXT_WMMA_TYPE_FP32, FALSE
    };
    struct amd_ext_device *device = impl_from_IAmdExtD3DDevice8(iface);
    SIZE_T format_count = !!device->fp8_supported;

    TRACE("%p %p %p, native FP8 %d.\n", iface, count, properties, device->fp8_supported);

    if (!count) return E_INVALIDARG;
    if (properties && format_count)
    {
        if (!*count) return E_INVALIDARG;
        *properties = fp8_properties;
    }
    *count = format_count;
    return S_OK;
}

static const struct IAmdExtD3DDevice8Vtbl amd_ext_device_vtable =
{
    amd_ext_device_QueryInterface,
    amd_ext_device_AddRef,
    amd_ext_device_Release,
    amd_ext_device_CreateGraphicsPipelineState,
    amd_ext_device_PushMarker,
    amd_ext_device_PopMarker,
    amd_ext_device_SetMarker,
    amd_ext_device_CheckExtFeatureSupport,
    amd_ext_device_CreateComputePipelineState,
    amd_ext_device_CreatePipelineState,
    amd_ext_device_SetPrimitiveTopology,
    amd_ext_device_CreateComputePipelineFromElf,
    amd_ext_device_SetKernelArguments,
    amd_ext_device_GetGpuRtVersion,
    amd_ext_device_GetGpuRtVersion,
    amd_ext_device_CreateComputePipelineCrossCompile,
    amd_ext_device_GetWaveMatrixProperties,
};

static BOOL get_shader_caps(IUnknown *outer, BOOL *native_fp8, BOOL *wave_matrix)
{
    ID3D12DeviceExt3 *ext;

    if (!outer || FAILED(IUnknown_QueryInterface(outer, &IID_ID3D12DeviceExt3, (void **)&ext))) return FALSE;

    *native_fp8 = ID3D12DeviceExt3_SupportsAGSExtension(ext, D3D12_AGS_EXTENSION_WMMA_FP8_NATIVE);
    if (wave_matrix) *wave_matrix = ID3D12DeviceExt3_SupportsAGSExtension(ext, D3D12_AGS_EXTENSION_WMMA_FP8);
    ID3D12DeviceExt3_Release(ext);
    return TRUE;
}

static ULONG STDMETHODCALLTYPE amd_ext_factory_AddRef(IAmdExtD3DFactory *iface)
{
    return 2;
}

static ULONG STDMETHODCALLTYPE amd_ext_factory_Release(IAmdExtD3DFactory *iface)
{
    return 1;
}

static HRESULT STDMETHODCALLTYPE amd_ext_factory_CreateInterface(IAmdExtD3DFactory *iface, IUnknown *outer,
                                                                 REFIID iid, void **out)
{
    TRACE("%p %p %s %p\n", iface, outer, debugstr_guid(iid), out);

    if (!out) return E_POINTER;
    *out = NULL;

    if (IsEqualGUID(iid, &IID_IAmdExtD3DShaderIntrinsics))
    {
        struct amd_shader_intrinsics *intrinsics;

        if (!(intrinsics = calloc(1, sizeof(*intrinsics)))) return E_OUTOFMEMORY;
        intrinsics->IAmdExtD3DShaderIntrinsics_iface.lpVtbl = &shader_intrinsics_vtable;
        intrinsics->ref = 1;
        get_shader_caps(outer, &intrinsics->native_fp8, &intrinsics->wave_matrix);
        *out = &intrinsics->IAmdExtD3DShaderIntrinsics_iface;
        return S_OK;
    }

    if (is_device_iid(iid))
    {
        struct amd_ext_device *device;
        BOOL native_fp8;

        if (!get_shader_caps(outer, &native_fp8, NULL)) return E_NOINTERFACE;
        if (!(device = malloc(sizeof(*device)))) return E_OUTOFMEMORY;
        device->IAmdExtD3DDevice8_iface.lpVtbl = &amd_ext_device_vtable;
        device->ref = 1;
        device->fp8_supported = native_fp8;
        *out = &device->IAmdExtD3DDevice8_iface;
        return S_OK;
    }

    FIXME("Unknown interface %s.\n", debugstr_guid(iid));
    return E_NOINTERFACE;
}

static HRESULT STDMETHODCALLTYPE amd_ext_factory_QueryInterface(IAmdExtD3DFactory *iface, REFIID iid, void **out)
{
    if (!out) return E_POINTER;
    if (IsEqualGUID(iid, &IID_IUnknown) || IsEqualGUID(iid, &IID_IAmdExtD3DFactory))
    {
        *out = iface;
        IAmdExtD3DFactory_AddRef(iface);
        return S_OK;
    }

    /* Preserve the shader intrinsics interface exposed by the original factory stub. */
    if (IsEqualGUID(iid, &IID_IAmdExtD3DShaderIntrinsics))
        return amd_ext_factory_CreateInterface(iface, NULL, iid, out);

    *out = NULL;
    return E_NOINTERFACE;
}

static const struct IAmdExtD3DFactoryVtbl amd_ext_factory_vtable =
{
    amd_ext_factory_QueryInterface,
    amd_ext_factory_AddRef,
    amd_ext_factory_Release,
    amd_ext_factory_CreateInterface,
};

static IAmdExtD3DFactory amd_ext_factory = { &amd_ext_factory_vtable };

LUID get_luid(IUnknown *outer)
{
    LUID luid = {};
    ID3D12Device *device;
    HRESULT hr;

    /* XXX: can it be something else like d3d11? */
    hr = IUnknown_QueryInterface(outer, &IID_ID3D12Device, (void**)&device);
    if (hr != S_OK)
    {
        ERR("Failed to get ID3D12Device from outer: %#lx!\n", hr);
        return luid;
    }
    luid = ID3D12Device_GetAdapterLuid(device);
    TRACE("LUID = %08lx:%08lx\n", luid.HighPart, luid.LowPart);
    ID3D12Device_Release(device);

    return luid;
}

HRESULT CDECL AmdExtD3DCreateInterface(IUnknown *outer, REFIID iid, void **obj)
{
    TRACE("outer %p, iid %s, obj %p\n", outer, debugstr_guid(iid), obj);

    if (IsEqualGUID(iid, &IID_IAmdExtFfxApi))
    {
        struct AMDFSR4FFX* ffx = calloc(1, sizeof(struct AMDFSR4FFX));
        ffx->IAmdExtFfxApi_iface.lpVtbl = &AMDFSR4FFX_vtable;
        ffx->ref = 1;
        ffx->luid = get_luid(outer);
        *obj = &ffx->IAmdExtFfxApi_iface;
        return S_OK;
    } else if (IsEqualGUID(iid, &IID_IAmdExtAntiLagApi)) {
        return ID3D12Device_QueryInterface((ID3D12Device *)outer, &IID_IAmdExtAntiLagApi, obj);
    } else if (IsEqualGUID(iid, &IID_IAmdExtD3DFactory)) {
        *obj = &amd_ext_factory;
        return S_OK;
    } else {
        FIXME("unknown guid: %s\n", debugstr_guid(iid));
    }

    return E_NOINTERFACE;
}

HMODULE WINAPI AmdGetDxcModuleHandle(void)
{
    return GetModuleHandleA(NULL);
}
