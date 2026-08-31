#include "gfx.h"

#define COBJMACROS
#include "third_party/d3d12/d3d12.h"
#include <dxgi1_4.h>


CONST UINT D3D12_MAX_RENDER_TARGET_DESCRIPTOR = GFX_FRAME_BUFFER_COUNT;

typedef struct gfx_texture_request_t GFX_TextureRequest;
struct gfx_texture_request_t
{
	GFX_TextureRequest *next;
	GFX_TextureRequest *prev;

	GFX_Handle texture_handle;
	const void *texture_data;
};

typedef struct gfx_texture_request_list_t GFX_TextureRequestList;
struct gfx_texture_request_list_t
{
	Arena *arena;

	GFX_TextureRequest *first;
	GFX_TextureRequest *last;

	U32 count;
};

typedef struct gfx_state_t GFX_State;
struct gfx_state_t
{
	Arena *arena;

	struct
	{
		ID3D12Device10  *handle;
		IDXGISwapChain1 *swapchain;
		ID3D12Resource  *swapchain_surfaces[GFX_FRAME_BUFFER_COUNT];
		IDXGIFactory4   *factory;

		ID3D12CommandQueue         *command_queue;
		ID3D12GraphicsCommandList7 *gfx_command_list;
		ID3D12GraphicsCommandList7 *copy_command_list;
		ID3D12CommandAllocator     *copy_command_allocator;
		ID3D12CommandAllocator     *command_allocators[GFX_FRAME_BUFFER_COUNT];
	} Device;

	struct
	{
		ID3D12Heap *buffer_heap;
		U64 buffer_heap_ptr;
		U64 buffer_heap_size;

		ID3D12Resource2* upload_buffer;

		GFX_TextureRequestList texture_requests;
		ID3D12Heap *texture_heap;
		U64 texture_heap_ptr;
		U64 texture_heap_size;
	} ResourceHeap;
};

global GFX_State *D3D12 = NULL;

inline internal DXGI_FORMAT D3D12_GetDefaultFormat(void)
{
	return DXGI_FORMAT_R8G8B8A8_UNORM;
}


inline internal DWORD D3D12_GetDefaultFormatBytes(void)
{
	return Bytes(4);
}

inline internal U32 D3D12_AlignTo(U32 value, U32 alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}

internal GFX_Handle D3D12_HandleFromResource(ID3D12Resource2 *pResource)
{
	GFX_Handle handle = { 0 };
	handle.v[0] = (U64)pResource;
	return handle;
}

internal ID3D12Resource2* D3D12_ResourceFromHandle(GFX_Handle pHandle)
{
	ID3D12Resource2* resource = NULL;
	resource = (void*)pHandle.v[0];
	return resource;
}

root_function GFX_TextureRequestList* GFX_MakeTextureRequestList(Arena *pArena)
{
	GFX_TextureRequestList *list = ArenaPush(pArena, sizeof(GFX_TextureRequestList));
	if (list)
		list->arena = pArena;

	return list;
}

root_function B32 GFX_PushTextureRequest(GFX_TextureRequestList *pList, GFX_Handle pTexture, const void* pData)
{
	GFX_TextureRequest *req = PushStructNoZero(pList->arena, GFX_TextureRequest);
	if (req == NULL)
		return FALSE;

	req->next = pList->first;
	req->prev = NULL;
	
	if (pList->first)
		pList->first->prev = req;
	
	pList->first = req;

	req->texture_handle = pTexture;
	req->texture_data = pData;

	++pList->count;

	return TRUE;
}

internal void D3D12_CopyTextureData(D3D12_RESOURCE_DESC1 *pDesc, void *src_data, void* dst_data, U32 *pRowPitch)
{
	DWORD row_size = pDesc->Width * 4;
	DWORD row_aligned_size = (row_size + (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1)) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);

	void* current_row = dst_data;
	void* current_image_row = src_data;

	for (DWORD y = 0; y < pDesc->Height; y++)
	{
		memcpy(current_row, current_image_row, row_size);
		current_row = (void*)((UINT64)current_row + row_aligned_size);
		current_image_row = (void*)((UINT64)current_image_row + row_size);
	}

	if (pRowPitch)
		*pRowPitch = row_aligned_size;
}

root_function void GFX_UploadTextureRequestList(GFX_TextureRequestList *pList)
{
	GFX_TextureRequest *req = NULL;

	ID3D12CommandAllocator_Reset(D3D12->Device.copy_command_allocator);
	ID3D12GraphicsCommandList_Reset(D3D12->Device.copy_command_list, D3D12->Device.copy_command_allocator, NULL);
	
	for (req = pList->first; req != NULL; req = req->next)
	{

		ID3D12Resource2 *tex = D3D12_ResourceFromHandle(req->texture_handle);
		D3D12_RESOURCE_DESC1 resource_desc;
		ID3D12Resource2_GetDesc1(tex, &resource_desc);
		
		D3D12_TEXTURE_COPY_LOCATION destination =
		{
			.pResource = tex,
			.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
			.SubresourceIndex = 0
		};

		D3D12_TEXTURE_COPY_LOCATION source =
		{
			.pResource = D3D12->ResourceHeap.upload_buffer,
			.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,
			.PlacedFootprint.Offset = 0,
			.PlacedFootprint.Footprint.Width = resource_desc.Width,
			.PlacedFootprint.Footprint.Height = resource_desc.Height,
			.PlacedFootprint.Footprint.Format = resource_desc.Format,
			.PlacedFootprint.Footprint.Depth = 1,
		};
		
		void* destination_data;
		ID3D12Resource2_Map(D3D12->ResourceHeap.upload_buffer, 0, NULL, &destination_data);

		D3D12_CopyTextureData(&resource_desc, req->texture_data, destination_data, &source.PlacedFootprint.Footprint.RowPitch);

		ID3D12GraphicsCommandList_CopyTextureRegion(D3D12->Device.copy_command_list, &destination, 0, 0, 0, &source, NULL);

	}
	
	ID3D12GraphicsCommandList_Close(D3D12->Device.copy_command_list);
	ID3D12CommandQueue_ExecuteCommandLists(D3D12->Device.command_queue, 1, (ID3D12CommandList *const *)&D3D12->Device.copy_command_list);
}


root_function GFX_Handle GFX_CreateTexture2D(Vec2S32 pSize, GFX_TextureFlags pFlag)
{
	SIZE_T texture_size = pSize.x * pSize.y * D3D12_GetDefaultFormatBytes();

	UINT64 alignment = D3D12_SMALL_RESOURCE_PLACEMENT_ALIGNMENT;
	if (texture_size > D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT)
		alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;

	texture_size = D3D12_AlignTo(texture_size, alignment);

	if (D3D12->ResourceHeap.texture_heap_ptr + texture_size > D3D12->ResourceHeap.texture_heap_size)
		return GFX_EMPTY_HANDLE;

	D3D12_RESOURCE_DESC1 texture_desc =
	{
		.Alignment = alignment,
		.DepthOrArraySize = 1,
		.Width = pSize.x,
		.Height = pSize.y,
		.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
		.Flags = pFlag & GFX_TEXTURE_FLAG_DEPTH_STENCIL ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : 0,
		.Format = D3D12_GetDefaultFormat(),
		.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
		.MipLevels = 1,
		.SampleDesc.Count = 1
	};

	ID3D12Resource2 *resource = NULL;
	if (SUCCEEDED(ID3D12Device10_CreatePlacedResource2(D3D12->Device.handle, D3D12->ResourceHeap.texture_heap, D3D12->ResourceHeap.texture_heap_ptr, &texture_desc, D3D12_BARRIER_LAYOUT_COMMON, NULL, 0, NULL, &IID_ID3D12Resource2, (void**)&resource)))
		D3D12->ResourceHeap.texture_heap_ptr += texture_size;

	return D3D12_HandleFromResource(resource);
}

root_function GFX_Init_Receipt GFX_Init(B32 pIsDebug, W32_App_InitReceipt pAppReceipt)
{
	Arena *arena = ArenaAlloc(Megabytes(1));
	D3D12 = ArenaPush(arena, sizeof(GFX_State));
}
