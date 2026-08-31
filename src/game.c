#include "main.h"

#define COBJMACROS
#define INITGUID
#include <third_party/d3d12/d3d12.h>
#include <dxgi1_4.h>

#define CHUNK_SIZE 16
#define CHUNK_VOLUME (CHUNK_SIZE*CHUNK_SIZE*CHUNK_SIZE)

#ifdef GFX_FRAME_BUFFER_COUNT
#undef GFX_FRAME_BUFFER_COUNT
#endif
#define GFX_FRAME_BUFFER_COUNT 2

typedef enum direction_t
{
	DIRECTION_LEFT,
	DIRECTION_RIGHT,
	DIRECTION_UP,
	DIRECTION_DOWN,
	DIRECTION_FORWARD,
	DIRECTION_BACKWARD,
	
	DIRECTION_COUNT
} Direction;

const Vec3S32 DIRECTIONS[] = {
	{ -1,  0,  0 },
	{  1,  0,  0 },
	{  0,  1,  0 },
	{  0, -1,  0 },
	{  0,  0, -1 },
	{  0,  0,  1 }
};


const Vec3S32 VERTEX_MAP[] = {
	// Direction axes: X-Y-Z
	{ 0, 0, 0 }, // 0 - LEFT-DOWN-FRONT
	{ 0, 0, 1 }, // 1 - LEFT-DOWN-BACK
	{ 1, 0, 1 }, // 2 - RIGHT-DOWN-BACK
	{ 1, 0, 0 }, // 3 - RIGHT-DOWN_FRONT
	{ 0, 1, 0 }, // 4 - LEFT-TOP-FRONT
	{ 0, 1, 1 }, // 5 - LEFT-TOP-BACK
	{ 1, 1, 1 }, // 6 - RIGHT-TOP-BACK
	{ 1, 1, 0 }, // 7 - RIGHT-TOP-FRONT
};

const Vec4S32 FACES_VERTICES_MAP[] = {
	{ 1, 5, 4, 0 }, // LEFT
	{ 3, 7, 6, 2 }, // RIGHT
	{ 4, 5, 6, 7 }, // TOP
	{ 1, 0, 3, 2 }, // DOWN
	{ 0, 4, 7, 3 }, // FRONT
	{ 2, 6, 5, 1 }  // BACK
};


CONST UINT32 VERTEX_DATA[] =
{
	0x00008000,
	0x00000010,
	0x00800110,
	0x00808100,
};

CONST UINT INDEX_DATA[] =
{
	0, 1, 2,
	0, 2, 3,

	4, 6, 5,
	4, 7, 6,

	8, 9, 10,
	8, 10, 11,

	12, 14, 13,
	12, 15, 14,

	16, 17, 18,
	16, 18, 19
};

typedef struct aabb_t AABB;
struct aabb_t
{
	F32 x;
	F32 y;
	F32 z;
	
	F32 xx;
	F32 yy;
	F32 zz;
	
	F32 w;
	F32 h;
	F32 d;
};

typedef struct camera_t
{
	Mat4x4 projection;
	Mat4x4 view;

	F32 tex_w;
	F32 tex_h;
} Camera;

typedef enum block_type_t
{
    BLOCK_TYPE_AIR,
    BLOCK_TYPE_ICE
} BlockType;

typedef struct core_t
{
	Arena* permanent_arena;
	Arena* frame_arena;

	F32 delta_time;
	U32 fps;

	Camera camera;
	Vec3F32 position;
	Vec3F32 rotation;

	AABB bound;

    BlockType blocks[CHUNK_VOLUME];

	Vec3F32 velocity;
} Core;

typedef struct gfx_t
{
	ID3D12Device10 *device;
	IDXGISwapChain1 *swapchain;
	ID3D12Resource *swapchain_surfaces[GFX_FRAME_BUFFER_COUNT];
	ID3D12Resource *render_target_texture;
	IDXGIFactory4 *factory;

	ID3D12CommandQueue *command_queue;
	ID3D12GraphicsCommandList7 *command_list;
	ID3D12CommandAllocator *command_allocators[GFX_FRAME_BUFFER_COUNT];

	struct
	{
		D3D12_CPU_DESCRIPTOR_HANDLE rtv_cpu_start;
		D3D12_CPU_DESCRIPTOR_HANDLE dsv_cpu_start;
		D3D12_CPU_DESCRIPTOR_HANDLE srv_cpu_start;
		D3D12_GPU_DESCRIPTOR_HANDLE srv_gpu_start;

		ID3D12DescriptorHeap *RTV;
		ID3D12DescriptorHeap *DSV;
		ID3D12DescriptorHeap *SRV;
	} DescriptorHeap;

	struct
	{
		ID3D12Heap *buffer;
		ID3D12Heap *texture;
	} Heap;
	
	void *vertex_data;
	void *index_data;
	void *constant_buffer_data;

	ID3D12Resource *depth_buffer;
	ID3D12Resource *vertex_buffer;
	ID3D12Resource *index_buffer;
	ID3D12Resource *constant_buffer;

	ID3D12Resource *texture;

	ID3D12RootSignature *root_signature;
	ID3D12PipelineState *pipeline_state;

	UINT current_frame;
	ID3D12Fence *fence;
	UINT64 fence_values[GFX_FRAME_BUFFER_COUNT];
	HANDLE fence_event;
} GFX_D3D12;

typedef struct quad_t
{
	Vec3F32 start;
	Vec3F32 end;
} Quad;

global GFX_D3D12 *GFX = NULL;
global Core *CORE = NULL;

internal Direction GetDirectionFrom(Vec3F32 pValue)
{
	if (pValue.x != 0.0F)
		return pValue.x > 0.0F ? DIRECTION_RIGHT : DIRECTION_LEFT;

	if (pValue.y != 0.0F)
		return pValue.y > 0.0F ? DIRECTION_UP : DIRECTION_DOWN;

	return pValue.z > 0.0F ? DIRECTION_FORWARD : DIRECTION_BACKWARD;
}

internal Quad AABB_GetQuadFrom(AABB pBound, Direction pDirection)
{
	switch (pDirection)
	{
		case DIRECTION_LEFT:
			return (Quad){ .start = V3(pBound.x, pBound.y, pBound.z), .end = V3(pBound.x, pBound.y + pBound.h, pBound.z + pBound.d)};
		case DIRECTION_RIGHT:
			return (Quad){ .start = V3(pBound.x + pBound.w, pBound.y, pBound.z), .end = V3(pBound.x + pBound.w, pBound.y + pBound.h, pBound.z + pBound.d) };
		case DIRECTION_UP:
			return (Quad){ .start = V3(pBound.x, pBound.y + pBound.h, pBound.z), .end = V3(pBound.x + pBound.w, pBound.y + pBound.h, pBound.z + pBound.d) };
		case DIRECTION_DOWN:
			return (Quad){ .start = V3(pBound.x, pBound.y, pBound.z), .end = V3(pBound.x + pBound.w, pBound.y, pBound.z + pBound.d) };
		case DIRECTION_BACKWARD:
			return (Quad){ .start = V3(pBound.x, pBound.y, pBound.z), .end = V3(pBound.x + pBound.w, pBound.y + pBound.h, pBound.z) };
		case DIRECTION_FORWARD:
			return (Quad){ .start = V3(pBound.x, pBound.y, pBound.z + pBound.d), .end = V3(pBound.x + pBound.w, pBound.y + pBound.h, pBound.z + pBound.d) };
		
		default: return (Quad) { 0 };
	}
}

internal BlockType GetBlock(S32 pos_x, S32 pos_y, S32 pos_z)
{
    if ( (((pos_x | pos_y | pos_z)) & ~(CHUNK_SIZE-1)) != 0)
        return BLOCK_TYPE_AIR;

    return CORE->blocks[((pos_y) * CHUNK_SIZE + (pos_x)) + ((pos_z) * CHUNK_SIZE * CHUNK_SIZE)];
}

internal void D3D12_UpdateMesh(U32 *index_data, U32 *vertex_data, U32* pIndexCount, U32* pVertexCount)
{
	U8 block = BLOCK_TYPE_AIR;
    U32 vertices_count = 0;

    for (U8 z = 0; z < CHUNK_SIZE; z++)
    {
        for (U8 y = 0; y < CHUNK_SIZE; y++)
        {
            for (U8 x = 0; x < CHUNK_SIZE; x++)
            {
                block = GetBlock(x, y, z);
                if (!block)
                    continue;
            
                for (U8 dir = 0; dir < DIRECTION_COUNT; dir++)
                {
                    if (GetBlock(x + DIRECTIONS[dir].x, y + DIRECTIONS[dir].y, z + DIRECTIONS[dir].z))
                        continue;
                    
                    *(index_data)++ = vertices_count;
                    *(index_data)++ = vertices_count + 1;
                    *(index_data)++ = vertices_count + 2;
                    *(index_data)++ = vertices_count;
                    *(index_data)++ = vertices_count + 2;
                    *(index_data)++ = vertices_count + 3;
                    
                    *(vertex_data)++ = (VERTEX_MAP[FACES_VERTICES_MAP[dir].x].x + x) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].x].y + y << 5) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].x].z + z << 10);
                    *(vertex_data)++ = (0x08 << 15) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].y].x + x) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].y].y + y << 5) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].y].z + z << 10);
                    *(vertex_data)++ = (0x08 << 23) | (0x08 << 15) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].z].x + x) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].z].y + y << 5) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].z].z + z << 10);
                    *(vertex_data)++ = (0x08 << 23) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].w].x + x) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].w].y + y << 5) | (VERTEX_MAP[FACES_VERTICES_MAP[dir].w].z + z << 10);
                    vertices_count += 4;
                }
            }
        }
    }

    *pVertexCount = vertices_count;
    *pIndexCount = vertices_count / 4 * 6; 
}

internal AABB AABBMake(F32 pX, F32 pY, F32 pZ, F32 pWidth, F32 pHeight, F32 pDepth)
{
	Assert(pWidth > 0 && pHeight > 0 && pDepth > 0);

	return (AABB)
	{
		.x = pX,
		.y = pY,
		.z = pZ,
		.xx = pX + pWidth,
		.yy = pY + pHeight,
		.zz = pZ + pDepth,
		.w = pWidth,
		.h = pHeight,
		.d = pDepth
	};
}

internal AABB AABBMove(AABB pCollider, F32 pX, F32 pY, F32 pZ)
{
	return  (AABB)
	{
		.x = pCollider.x + pX,
		.y = pCollider.y + pY,
		.z = pCollider.z + pZ,
		.xx = pCollider.xx + pX,
		.yy = pCollider.yy + pY,
		.zz = pCollider.zz + pZ,
		.w = pCollider.w,
		.h = pCollider.h,
		.d = pCollider.d
	};
}

internal AABB AABBExpand(AABB pCollider, F32 pExpandFactor)
{
	return (AABB){
		.x = pCollider.x - pExpandFactor,
		.y = pCollider.y - pExpandFactor,
		.z = pCollider.z - pExpandFactor,
		.xx = pCollider.xx + pExpandFactor,
		.yy = pCollider.yy + pExpandFactor,
		.zz = pCollider.zz + pExpandFactor,
		.w = pCollider.w + pExpandFactor * 2,
		.h = pCollider.h + pExpandFactor * 2,
		.d = pCollider.d + pExpandFactor * 2
	};
}


internal AABB* GetCubesInAABB(Arena * arena, AABB bound, U32 *pLength)
{
	Vec3S32 start = V3S32(floorf(bound.x), floorf(bound.y), floorf(bound.z));
	Vec3S32 end = V3S32(floorf(bound.xx), floorf(bound.yy), floorf(bound.zz));
	
	U32 max_capacity = (end.x - start.x + 1) * (end.y - start.y + 1) * (end.z - start.z + 1);
	AABB * bounds = PushArrayNoZero(arena, AABB, max_capacity);
	U32 idx = 0;

	for (S32 z = start.z; z <= end.z; z++)
	{
		for (S32 y = start.y; y <= end.y; y++)
		{
			for (S32 x = start.x; x <= end.x; x++)
			{
				if (GetBlock(x, y, z) != BLOCK_TYPE_AIR)
				{
					bounds[idx++] = AABBMake(x, y, z, 1.0F, 1.0F, 1.0F);
				}
			}
		}
	}

	if (pLength)
		*pLength = idx + 1;

	return bounds;
}

internal F32 AABBClipVelocityX(AABB aabb, AABB collider, F32 velocity)
{
	if (aabb.yy <= collider.y || aabb.y >= collider.yy)
		return velocity;

	if (aabb.zz <= collider.z || aabb.z >= collider.zz)
		return velocity;

	if ((velocity > 0) && ((aabb.xx) <= (collider.x - EPSILON)))
	{
		F32 max = (collider.x - EPSILON) - (aabb.xx);
		if (max < velocity)
			velocity = max;
	}

	if ((velocity < 0) && ((aabb.x >= (collider.xx + EPSILON))))
	{
		F32 max = (collider.xx + EPSILON) - aabb.x;
		if (max > velocity)
			velocity = max;
	}

	return velocity;
}


internal F32 AABBClipVelocityY(AABB aabb, AABB collider, F32 velocity)
{
	if (aabb.xx <= collider.x || aabb.x >= collider.xx)
		return velocity;

	if (aabb.zz <= collider.z || aabb.z >= collider.zz)
		return velocity;

	if (velocity > 0 && (aabb.yy <= (collider.y - EPSILON)))
	{
		F32 max = (collider.y - EPSILON) - (aabb.yy);
		if (max < velocity)
			velocity = max;
	}

	if (velocity < 0 && (aabb.y >= (collider.yy + EPSILON)))
	{
		F32 max = (collider.yy + EPSILON) - aabb.y;
		if (max > velocity)
			velocity = max;
	}

	return velocity;
}

internal F32 AABBClipVelocityZ(AABB aabb, AABB collider, F32 velocity)
{
	if (aabb.yy <= collider.y || aabb.y >= collider.yy)
		return velocity;

	if (aabb.xx <= collider.x || aabb.x >= collider.xx)
		return velocity;

	if (velocity > 0 && (aabb.zz <= (collider.z - EPSILON)))
	{
		F32 max = (collider.z - EPSILON) - aabb.zz;
		if (max < velocity)
			velocity = max;
	}

	if (velocity < 0 && (aabb.z >= (collider.zz + EPSILON)))
	{
		F32 max = (collider.zz + EPSILON) - aabb.z;
		if (max > velocity)
			velocity = max;
	}

	return velocity;
}

internal void D3D12_CopyTextureData(qoi_desc *pDesc, void *src_data, void* dst_data, U32 *pRowPitch)
{
	DWORD row_size = pDesc->width * 4;
	DWORD row_aligned_size = (row_size + (D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1)) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);

	void* current_row = dst_data;
	void* current_image_row = src_data;

	for (DWORD y = 0; y < pDesc->height; y++)
	{
		memcpy(current_row, current_image_row, row_size);
		current_row = (void*)((UINT64)current_row + row_aligned_size);
		current_image_row = (void*)((UINT64)current_image_row + row_size);
	}

	if (pRowPitch)
		*pRowPitch = row_aligned_size;
}

internal void D3D12_WaitForGPU(ID3D12Fence *pFence, UINT64 *pValue)
{
	(*pValue)++;
	ID3D12CommandQueue_Signal(GFX->command_queue, pFence, *pValue);

	ID3D12Fence_SetEventOnCompletion(pFence, *pValue, GFX->fence_event);
    WaitForSingleObjectEx(GFX->fence_event, INFINITE, FALSE);
}

function void EntryPoint(CmdLine* pCmdLine)
{
	//////////////////////////////////
	// ~~ Memory Initialization
	{
		ThreadCtx* thread_ctx = GetThreadCtx();
		CORE = PushStruct(thread_ctx->arenas[0], Core);
		CORE->permanent_arena = thread_ctx->arenas[0];
		CORE->frame_arena = thread_ctx->arenas[1];

		GFX = PushStruct(CORE->permanent_arena, GFX_D3D12);
	}


	W32_App_InitReceipt app_receipt = W32_App_Init((W32_App_Config){
		.width = 1024,
		.height = 768,
		.title = Str8Lit("Game"),
		.is_shown = TRUE
	});

	CORE->position = V3(8, 20, 8);
	CORE->bound = AABBMake(CORE->position.x, CORE->position.y, CORE->position.z, 1.0F, 1.5F, 1.0F);
	CORE->rotation.x = 0.0F;
	{
		CORE->camera.projection = MakePerspective4x4(RadFromDeg(60.0F), 1024.0f/768.0f, 0.01F, 500.0F);
		
		Vec3F32 camera_pos = V3(-(CORE->bound.w / 2.0F), -(CORE->bound.h - 0.25F), -(CORE->bound.d / 2.0F));
		camera_pos = Sub3F32(camera_pos, CORE->position);
		CORE->camera.view = Mul4x4F32(MakeTranslate4x4F32(CORE->position), MakeRotate4x4F32(V3(0, 1, 0), RadFromDeg(100.0F)));
	}

    for (U32 z = 0; z < 16; z++)
	{
		for (U32 y = 0; y < 16; y++)
		{
			for (U32 x = 0; x < 16; x++)
			{
				CORE->blocks[((y) * CHUNK_SIZE + (x)) + ((z) * CHUNK_SIZE * CHUNK_SIZE)] = BLOCK_TYPE_ICE;
			}
		}
	}
	

	// ----------------------------------------------------- //

	#ifdef _DEBUG
		ID3D12Debug1 *debug = NULL;
		D3D12GetDebugInterface(&IID_ID3D12Debug1, (void**)&debug);

		ID3D12Debug_EnableDebugLayer(debug);
		ID3D12Debug1_SetEnableGPUBasedValidation(debug, TRUE);

	#endif

	if (FAILED(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_12_2, &IID_ID3D12Device10, (void**)&GFX->device)))
	{
		MessageBox(GetActiveWindow(), TEXT("D3D12 is not supported on your device"), TEXT("ERROR"), MB_OK | MB_ICONERROR);
		ExitProcess(-1);
	}


	// ~~ GFX: Enhanced Barrier Support 
	{
		D3D12_FEATURE_DATA_D3D12_OPTIONS12 options12 = { 0 };
    	ID3D12Device10_CheckFeatureSupport(GFX->device, D3D12_FEATURE_D3D12_OPTIONS12, &options12, sizeof(options12));
		if (!options12.EnhancedBarriersSupported)
		{
			MessageBox(GetActiveWindow(), TEXT("Enhanced Barrier is not supported! Try to update your driver ?"), TEXT("ERROR"), MB_OK | MB_ICONERROR);
			ExitProcess(-1);
		}
	}

	{
		D3D12_COMMAND_QUEUE_DESC command_queue_desc =
		{
			.Type = D3D12_COMMAND_LIST_TYPE_DIRECT,
			.Flags = D3D12_COMMAND_QUEUE_FLAG_NONE
		};
		HRESULT result = ID3D12Device10_CreateCommandList1(GFX->device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, D3D12_COMMAND_LIST_FLAG_NONE, &IID_ID3D12GraphicsCommandList7, (void**)&GFX->command_list);

		ID3D12Device_CreateCommandQueue(GFX->device, &command_queue_desc, &IID_ID3D12CommandQueue, (void**)&GFX->command_queue);

		for (WORD n = 0; n < GFX_FRAME_BUFFER_COUNT; n++)
			ID3D12Device_CreateCommandAllocator(GFX->device, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**)&GFX->command_allocators[n]);

		ID3D12Device_CreateFence(GFX->device, 0, 0, &IID_ID3D12Fence, (void**)&GFX->fence);
		GFX->fence_event = CreateEvent(NULL, FALSE, FALSE, NULL);
	}

	CreateDXGIFactory2(DXGI_CREATE_FACTORY_DEBUG, &IID_IDXGIFactory4, (void**)&GFX->factory);
	{
		DXGI_SWAP_CHAIN_DESC1 swapchain_desc =
		{
			.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT,
			.BufferCount = GFX_FRAME_BUFFER_COUNT,
			.Flags = 0,
			.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
			.Width = W32_App_GetWindowSize().x,
			.Height = W32_App_GetWindowSize().y,
			.SampleDesc.Count = 1,
			.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED,
			.Scaling = DXGI_SCALING_STRETCH,
			.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL
		};

		IDXGIFactory4_CreateSwapChainForHwnd(GFX->factory, (IUnknown*)GFX->command_queue, (HWND)W32_App_GetWindowHandle(), &swapchain_desc, NULL, NULL, &GFX->swapchain);
	}

	// ~~ GFX: Descriptor Heap 
	{
		D3D12_DESCRIPTOR_HEAP_DESC descriptor_heap_desc = { 0 };
		
		descriptor_heap_desc.NumDescriptors = GFX_FRAME_BUFFER_COUNT;
		descriptor_heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV;
		ID3D12Device_CreateDescriptorHeap(GFX->device, &descriptor_heap_desc, &IID_ID3D12DescriptorHeap, (void**)&GFX->DescriptorHeap.RTV);
		
		descriptor_heap_desc.NumDescriptors = 1;
		descriptor_heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV;
		ID3D12Device_CreateDescriptorHeap(GFX->device, &descriptor_heap_desc, &IID_ID3D12DescriptorHeap, (void**)&GFX->DescriptorHeap.DSV);
		
		descriptor_heap_desc.NumDescriptors = 3;
		descriptor_heap_desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
		descriptor_heap_desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
		ID3D12Device_CreateDescriptorHeap(GFX->device, &descriptor_heap_desc, &IID_ID3D12DescriptorHeap, (void**)&GFX->DescriptorHeap.SRV);

		ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(GFX->DescriptorHeap.RTV, &GFX->DescriptorHeap.rtv_cpu_start);
		ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(GFX->DescriptorHeap.DSV, &GFX->DescriptorHeap.dsv_cpu_start);
		ID3D12DescriptorHeap_GetCPUDescriptorHandleForHeapStart(GFX->DescriptorHeap.SRV, &GFX->DescriptorHeap.srv_cpu_start);
		ID3D12DescriptorHeap_GetGPUDescriptorHandleForHeapStart(GFX->DescriptorHeap.SRV, &GFX->DescriptorHeap.srv_gpu_start);
	}

	// ~~ GFX: Heaps
	{
		D3D12_HEAP_DESC heap_desc =
		{
			.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
			.Flags = D3D12_HEAP_FLAG_ALLOW_ONLY_BUFFERS,
			.Properties.Type = D3D12_HEAP_TYPE_GPU_UPLOAD,
			.SizeInBytes = Megabytes(1),
		};

		ID3D12Device10_CreateHeap(GFX->device, &heap_desc, &IID_ID3D12Heap, (void**)&GFX->Heap.buffer);

		heap_desc.SizeInBytes = Megabytes(8);
		heap_desc.Flags = D3D12_HEAP_FLAG_ALLOW_ALL_BUFFERS_AND_TEXTURES;
		heap_desc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
		ID3D12Device10_CreateHeap(GFX->device, &heap_desc, &IID_ID3D12Heap, (void**)&GFX->Heap.texture);
	}

	// ~~ GFX: Resources
	{

		void *img_data = NULL;
		qoi_desc img_desc;
		{
			String8 img_compressed_data = W32_ReadWholeFile(Str8C("res/game_tileset.qoi"), CORE->frame_arena);
			img_data = qoi_decode(img_compressed_data.str, (int)img_compressed_data.size, &img_desc, 4);
			CORE->camera.tex_w = img_desc.width; 
			CORE->camera.tex_h = img_desc.height; 
		}

		D3D12_RESOURCE_DESC1 resource_desc =
		{
			.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
			.DepthOrArraySize = 1,
			.Height = img_desc.width,
			.Width = img_desc.height,
			.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN,
			.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D,
			.Flags = D3D12_RESOURCE_FLAG_NONE,
			.MipLevels = 1,
			.SampleDesc.Count = 1,
			.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
		};
		
		ID3D12Device10_CreatePlacedResource2(GFX->device, GFX->Heap.texture, 0, &resource_desc, D3D12_BARRIER_LAYOUT_DIRECT_QUEUE_COMMON, NULL, 0, NULL, &IID_ID3D12Resource, (void**)&GFX->texture);
		
		// ~~ Depth Buffer
		{
			D3D12_CLEAR_VALUE clear_value =
			{
				.Format = DXGI_FORMAT_D32_FLOAT,
				.DepthStencil.Depth = 1.0F
			};

			resource_desc.Width = 1024;
			resource_desc.Height = 768;
			resource_desc.Format = DXGI_FORMAT_D32_FLOAT;
			resource_desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
			ID3D12Device10_CreatePlacedResource2(GFX->device, GFX->Heap.texture, Kilobytes(512), &resource_desc, D3D12_BARRIER_LAYOUT_DEPTH_STENCIL_WRITE, &clear_value, 0, NULL, &IID_ID3D12Resource, (void**)&GFX->depth_buffer);
		}



		resource_desc.Flags = 0;
		resource_desc.Width = Kilobytes(256);
		resource_desc.Height = 1;
		resource_desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
		resource_desc.Format = DXGI_FORMAT_UNKNOWN;
		resource_desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;

		ID3D12Device10_CreatePlacedResource2(GFX->device, GFX->Heap.buffer, 0, &resource_desc, D3D12_BARRIER_LAYOUT_UNDEFINED, NULL, 0, NULL, &IID_ID3D12Resource, (void**)&GFX->vertex_buffer);
		ID3D12Device10_CreatePlacedResource2(GFX->device, GFX->Heap.buffer, Kilobytes(256), &resource_desc, D3D12_BARRIER_LAYOUT_UNDEFINED, NULL, 0, NULL, &IID_ID3D12Resource, (void**)&GFX->index_buffer);
		ID3D12Device10_CreatePlacedResource2(GFX->device, GFX->Heap.buffer, Kilobytes(512), &resource_desc, D3D12_BARRIER_LAYOUT_UNDEFINED, NULL, 0, NULL, &IID_ID3D12Resource, (void**)&GFX->constant_buffer);

		ID3D12Resource_Map(GFX->vertex_buffer, 0, NULL, &GFX->vertex_data);
		ID3D12Resource_Map(GFX->index_buffer, 0, NULL, &GFX->index_data);
		ID3D12Resource_Map(GFX->constant_buffer, 0, NULL, &GFX->constant_buffer_data);
		
		{
			D3D12_TEXTURE_COPY_LOCATION destination =
			{
				.pResource = GFX->texture,
				.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
				.SubresourceIndex = 0
			};

			D3D12_TEXTURE_COPY_LOCATION source =
			{
				.pResource = GFX->vertex_buffer,
				.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,
				.PlacedFootprint.Offset = 0,
				.PlacedFootprint.Footprint.Width = img_desc.width,
				.PlacedFootprint.Footprint.Height = img_desc.height,
				.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
				.PlacedFootprint.Footprint.Depth = 1,
			};
			
			D3D12_CopyTextureData(&img_desc, img_data, GFX->vertex_data, &source.PlacedFootprint.Footprint.RowPitch);

			ID3D12CommandAllocator_Reset(GFX->command_allocators[0]);
			ID3D12GraphicsCommandList_Reset(GFX->command_list, GFX->command_allocators[0], NULL);
			ID3D12GraphicsCommandList_CopyTextureRegion(GFX->command_list, &destination, 0, 0, 0, &source, NULL);
			ID3D12GraphicsCommandList_Close(GFX->command_list);

			ID3D12CommandQueue_ExecuteCommandLists(GFX->command_queue, 1, (ID3D12CommandList *const *)&GFX->command_list);
		}
		
	}


	// ~~ GFX: Descriptors
	{
		D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle = GFX->DescriptorHeap.rtv_cpu_start;
		// ~~ RTV
		{
			D3D12_RENDER_TARGET_VIEW_DESC rtv_desc =
			{
				.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D,
				.Format = DXGI_FORMAT_R8G8B8A8_UNORM
			};
			for (WORD n = 0; n < GFX_FRAME_BUFFER_COUNT; n++)
			{
				IDXGISwapChain1_GetBuffer(GFX->swapchain, n, &IID_ID3D12Resource, (void**)&GFX->swapchain_surfaces[n]);
				ID3D12Device_CreateRenderTargetView(GFX->device, GFX->swapchain_surfaces[n], &rtv_desc, cpu_handle);
				cpu_handle.ptr += ID3D12Device_GetDescriptorHandleIncrementSize(GFX->device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
			}
		}

		// ~~ DSV
		{
			D3D12_DEPTH_STENCIL_VIEW_DESC dsv_desc =
			{
				.Format = DXGI_FORMAT_D32_FLOAT,
				.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D,
			};

			ID3D12Device_CreateDepthStencilView(GFX->device, GFX->depth_buffer, &dsv_desc, GFX->DescriptorHeap.dsv_cpu_start);
		}

		// ~~ SRV Texture
		{
			D3D12_SHADER_RESOURCE_VIEW_DESC shader_resource_view_desc =
			{
				.Format = DXGI_FORMAT_R8G8B8A8_UNORM,
				.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING,
				.Texture2D.MipLevels = 1,
				.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D
			};
			ID3D12Device_CreateShaderResourceView(GFX->device, GFX->texture, &shader_resource_view_desc, GFX->DescriptorHeap.srv_cpu_start);
			cpu_handle.ptr = GFX->DescriptorHeap.srv_cpu_start.ptr + ID3D12Device_GetDescriptorHandleIncrementSize(GFX->device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 2;

			ID3D12Device_CreateShaderResourceView(GFX->device, GFX->render_target_texture, &shader_resource_view_desc, cpu_handle);
		}

		// ~~ CBV

		{
			D3D12_CONSTANT_BUFFER_VIEW_DESC cbv_desc =
			{
				.BufferLocation = ID3D12Resource_GetGPUVirtualAddress(GFX->constant_buffer),
				.SizeInBytes = Kilobytes(64),
			};

			cpu_handle.ptr = GFX->DescriptorHeap.srv_cpu_start.ptr + ID3D12Device_GetDescriptorHandleIncrementSize(GFX->device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
			ID3D12Device_CreateConstantBufferView(GFX->device, &cbv_desc, cpu_handle);
		}
	}

	// ~~ GFX: Pipeline
	{
		String8 root_sig_data = W32_ReadWholeFile(Str8C("res/root_sig.bin"), CORE->frame_arena);
		ID3D12Device_CreateRootSignature(GFX->device, 0, root_sig_data.str, root_sig_data.size + 1, &IID_ID3D12RootSignature, (void**)&GFX->root_signature);

		String8 vertex_shader_data = W32_ReadWholeFile(Str8C("res/vertex.bin"), CORE->frame_arena);
		String8 pixel_shader_data = W32_ReadWholeFile(Str8C("res/pixel.bin"), CORE->frame_arena);

		D3D12_INPUT_ELEMENT_DESC input_element_desc[] =
		{
			{ "POSITION", 0, DXGI_FORMAT_R32_UINT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
			//{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		};

		D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline_desc =
		{
			.VS.BytecodeLength = (SIZE_T)vertex_shader_data.size + 1,
			.VS.pShaderBytecode = vertex_shader_data.str,
			.PS.BytecodeLength = (SIZE_T)pixel_shader_data.size + 1,
			.PS.pShaderBytecode = pixel_shader_data.str,
			.InputLayout.NumElements = ArrayCount(input_element_desc),
			.InputLayout.pInputElementDescs = input_element_desc,
			.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM,
			.DSVFormat = DXGI_FORMAT_D32_FLOAT,
			.NumRenderTargets = 1,
			.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
			.pRootSignature = GFX->root_signature,
			.SampleDesc.Count = 1,
			.Flags = D3D12_PIPELINE_STATE_FLAG_NONE,
			.SampleMask = D3D12_DEFAULT_SAMPLE_MASK,
			.BlendState.AlphaToCoverageEnable = FALSE,
			.BlendState.RenderTarget[0].BlendEnable = FALSE,
			.BlendState.RenderTarget[0].LogicOpEnable = FALSE,
			.BlendState.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE,
			.BlendState.RenderTarget[0].DestBlend = D3D12_BLEND_ZERO,
			.BlendState.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD,
			.BlendState.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE,
			.BlendState.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ZERO,
			.BlendState.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD,
			.BlendState.RenderTarget[0].LogicOp = D3D12_LOGIC_OP_NOOP,
			.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL,
			.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID,
			.RasterizerState.CullMode = D3D12_CULL_MODE_NONE,
			.RasterizerState.FrontCounterClockwise = FALSE,
			.RasterizerState.DepthBias = 0,
			.RasterizerState.DepthBiasClamp = 0.0F,
			.RasterizerState.SlopeScaledDepthBias = 0.0F,
			.RasterizerState.DepthClipEnable = TRUE,
			.RasterizerState.MultisampleEnable = FALSE,
			.RasterizerState.AntialiasedLineEnable = FALSE,
			.RasterizerState.ForcedSampleCount = 0,
			.RasterizerState.ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF,
			.DepthStencilState.DepthEnable = TRUE,
			.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL,
			.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS,
			.DepthStencilState.StencilEnable = FALSE,
			.DepthStencilState.StencilReadMask = D3D12_DEFAULT_STENCIL_READ_MASK,
			.DepthStencilState.StencilWriteMask = D3D12_DEFAULT_STENCIL_WRITE_MASK,
			.DepthStencilState.FrontFace.StencilFailOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.BackFace.StencilFailOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.FrontFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.BackFace.StencilDepthFailOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.FrontFace.StencilPassOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.BackFace.StencilPassOp = D3D12_STENCIL_OP_KEEP,
			.DepthStencilState.FrontFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS,
			.DepthStencilState.BackFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS
		};

		ID3D12Device_CreateGraphicsPipelineState(GFX->device, &pipeline_desc, &IID_ID3D12PipelineState, (void**)&GFX->pipeline_state);
	}
    
	// ~~ GFX: Mesh Uploading
	D3D12_WaitForGPU(GFX->fence, &GFX->fence_values[GFX->current_frame]);
    U32 vertex_count = 0, index_count = 0;
    D3D12_UpdateMesh(GFX->index_data, GFX->vertex_data, &index_count, &vertex_count);
	memcpy(GFX->constant_buffer_data, &CORE->camera, sizeof(Camera));

    D3D12_VERTEX_BUFFER_VIEW vertex_buffer_view =
    {
        .BufferLocation = ID3D12Resource_GetGPUVirtualAddress(GFX->vertex_buffer),
        .SizeInBytes = sizeof(UINT) * vertex_count,
        .StrideInBytes = sizeof(UINT),
    };

    D3D12_INDEX_BUFFER_VIEW index_buffer_view =
    {
        .BufferLocation = ID3D12Resource_GetGPUVirtualAddress(GFX->index_buffer),
        .Format = DXGI_FORMAT_R32_UINT,
        .SizeInBytes = sizeof(UINT) * index_count
    };

	// ----------------------------------------------------- //


	D3D12_VIEWPORT viewport =
	{
		.Width = 1024,
		.Height = 768,
		.MaxDepth = 1.0F,
		.MinDepth = 0.0F,
	};

	D3D12_RECT scissor_rect =
	{
		.right = 1024,
		.bottom = 768
	};

	D3D12_CPU_DESCRIPTOR_HANDLE cpu_handle;
	FLOAT clear_color[4] = { 0.0F, 0.2F, 0.9F, 1.0F };
	
	ShowCursor(FALSE);
	W32_App_SetMousePos(V2S32(512, 384));

	B32 was_set = FALSE;
	B32 space_set = FALSE;

	while (!W32_App_IsClose())
	{
		U64 old_time = W32_App_GetElapsedNanoseconds();

		W32_App_Tick();
		W32_App_SetMousePos(V2S32(512, 384));

		Vec3F32 movement = V3(
			W32_App_IsKeydown('D') - W32_App_IsKeydown('A'), 
			W32_App_IsKeydown(VK_SPACE),
			W32_App_IsKeydown('W') - W32_App_IsKeydown('S')
		);

		was_set = space_set;
		space_set = W32_App_IsKeydown(VK_SPACE);
		if (space_set && !was_set)
		{
			CORE->velocity.y = movement.y * 60.0F;
		}


		if (!IsZeroV3F32(movement))
		{
			CORE->velocity.x = (movement.z * -SinF32(CORE->rotation.y)) + (movement.x * CosF32(CORE->rotation.y));
			//CORE->velocity.y = movement.y * 5.0F;
			CORE->velocity.z = (movement.z * CosF32(CORE->rotation.y)) + (movement.x * SinF32(CORE->rotation.y));
			CORE->velocity = Scale3F32(CORE->velocity, 5.0F * CORE->delta_time);
		}

		CORE->velocity.x *= 0.91F;
		CORE->velocity.y -= CORE->delta_time * 15.0F;
		CORE->velocity.y *= 0.98F;
		CORE->velocity.z *= 0.91F;

		ArenaTempBlock(CORE->frame_arena, scratch)
		{
			AABB bound = AABBMake(CORE->position.x, CORE->position.y, CORE->position.z, 1.0, 1.5F, 1.0F);
			
			U32 length = 0;
			AABB * cubes = GetCubesInAABB(scratch.arena, AABBExpand(bound, 1.0f), &length);

			for (U32 i = 0; i < length; i++)
				CORE->velocity.x = AABBClipVelocityX(bound, cubes[i], CORE->velocity.x);
			bound = AABBMove(bound, CORE->velocity.x, 0.0F, 0.0F);
			
			for (U32 i = 0; i < length; i++)
				CORE->velocity.y = AABBClipVelocityY(bound, cubes[i], CORE->velocity.y); 
			bound = AABBMove(bound, 0.0F, CORE->velocity.y, 0.0F);
				
			for (U32 i = 0; i < length; i++)
				CORE->velocity.z = AABBClipVelocityZ(bound, cubes[i], CORE->velocity.z);
		}


		CORE->position = Add3F32(CORE->position, CORE->velocity);
		CORE->bound = AABBMake(CORE->position.x, CORE->position.y, CORE->position.z, 1.0F, 1.5F, 1.0F);



		


		
		CORE->rotation.y -= W32_App_GetMouseDelta().x * CORE->delta_time * 8.0F;
		CORE->rotation.x -= W32_App_GetMouseDelta().y * CORE->delta_time * 8.0F;
		
		if (CORE->rotation.x < 0.0F)
			CORE->rotation.x = max(CORE->rotation.x, -90.0F);

		if (CORE->rotation.x > 0.0F)
			CORE->rotation.x = min(CORE->rotation.x, 90.0F);
		
        OutputDebugStringA(PushStr8F(CORE->frame_arena, "%f\n", CORE->rotation.x).str);

		Mat4x4F32 rotation = Mul4x4F32(MakeRotate4x4F32(V3(1, 0, 0), CORE->rotation.x), MakeRotate4x4F32(V3(0, 1, 0), CORE->rotation.y));
		Vec3F32 camera_pos = V3(-(CORE->bound.w / 2.0F), -(CORE->bound.h - 0.25F), -(CORE->bound.d / 2.0F));
		camera_pos = Sub3F32(camera_pos, CORE->position);
		CORE->camera.view = Mul4x4F32(rotation, MakeTranslate4x4F32(camera_pos));
		memcpy(GFX->constant_buffer_data, &CORE->camera, sizeof(Camera));


	
		ID3D12CommandAllocator_Reset(GFX->command_allocators[GFX->current_frame]);
		ID3D12GraphicsCommandList_Reset(GFX->command_list, GFX->command_allocators[GFX->current_frame], GFX->pipeline_state);
		{
			ID3D12GraphicsCommandList_SetDescriptorHeaps(GFX->command_list, 1, &GFX->DescriptorHeap.SRV);
			ID3D12GraphicsCommandList_SetGraphicsRootSignature(GFX->command_list, GFX->root_signature);
			ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(GFX->command_list, 0, ID3D12Resource_GetGPUVirtualAddress(GFX->constant_buffer));
			ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(GFX->command_list, 1, GFX->DescriptorHeap.srv_gpu_start);

	
			ID3D12GraphicsCommandList_RSSetViewports(GFX->command_list, 1, &viewport);
			ID3D12GraphicsCommandList_RSSetScissorRects(GFX->command_list, 1, &scissor_rect);
			ID3D12GraphicsCommandList_IASetPrimitiveTopology(GFX->command_list, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
			ID3D12GraphicsCommandList_IASetVertexBuffers(GFX->command_list, 0, 1, &vertex_buffer_view);
			ID3D12GraphicsCommandList_IASetIndexBuffer(GFX->command_list, &index_buffer_view);

			
			cpu_handle.ptr = GFX->DescriptorHeap.rtv_cpu_start.ptr + (GFX->current_frame * ID3D12Device_GetDescriptorHandleIncrementSize(GFX->device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV));

			D3D12_TEXTURE_BARRIER texture_barrier = { 0 }; 
			texture_barrier.pResource = GFX->swapchain_surfaces[GFX->current_frame];
			texture_barrier.LayoutBefore = D3D12_BARRIER_LAYOUT_COMMON;
			texture_barrier.LayoutAfter = D3D12_BARRIER_LAYOUT_RENDER_TARGET;
			texture_barrier.AccessBefore = D3D12_BARRIER_ACCESS_NO_ACCESS;
			texture_barrier.AccessAfter = D3D12_BARRIER_ACCESS_RENDER_TARGET;
			texture_barrier.SyncBefore = D3D12_BARRIER_SYNC_NONE;
			texture_barrier.SyncAfter = D3D12_BARRIER_SYNC_DRAW;
			ID3D12GraphicsCommandList7_Barrier(GFX->command_list, 1, &((D3D12_BARRIER_GROUP){.NumBarriers = 1, .Type = D3D12_BARRIER_TYPE_TEXTURE, .pTextureBarriers = &texture_barrier}));

			ID3D12GraphicsCommandList_OMSetRenderTargets(GFX->command_list, 1, &cpu_handle, TRUE, &GFX->DescriptorHeap.dsv_cpu_start);
			ID3D12GraphicsCommandList_ClearRenderTargetView(GFX->command_list, cpu_handle, clear_color, 0, NULL);
			ID3D12GraphicsCommandList_ClearDepthStencilView(GFX->command_list, GFX->DescriptorHeap.dsv_cpu_start, D3D12_CLEAR_FLAG_DEPTH, 1.0F, 0, 0, NULL);
			ID3D12GraphicsCommandList_DrawIndexedInstanced(GFX->command_list, index_count, 1, 0, 0, 0);
			
			texture_barrier.LayoutBefore = D3D12_BARRIER_LAYOUT_RENDER_TARGET;
			texture_barrier.LayoutAfter = D3D12_BARRIER_LAYOUT_COMMON;
			texture_barrier.AccessBefore = D3D12_BARRIER_ACCESS_RENDER_TARGET;
			texture_barrier.AccessAfter = D3D12_BARRIER_ACCESS_NO_ACCESS;
			texture_barrier.SyncBefore = D3D12_BARRIER_SYNC_DRAW;
			texture_barrier.SyncAfter = D3D12_BARRIER_SYNC_NONE;

			ID3D12GraphicsCommandList7_Barrier(GFX->command_list, 1, &((D3D12_BARRIER_GROUP){.NumBarriers = 1, .Type = D3D12_BARRIER_TYPE_TEXTURE, .pTextureBarriers = &texture_barrier}));

			ID3D12GraphicsCommandList_Close(GFX->command_list);
		}

		ID3D12CommandQueue_ExecuteCommandLists(GFX->command_queue, 1, (ID3D12CommandList**)&GFX->command_list);
		IDXGISwapChain1_Present(GFX->swapchain, 1, 0);



		const UINT64 currentFenceValue = GFX->fence_values[GFX->current_frame];
		ID3D12CommandQueue_Signal(GFX->command_queue, GFX->fence, currentFenceValue);


		// Update the frame index.
		GFX->current_frame ^= 1;

		// If the next frame is not ready to be rendered yet, wait until it is ready.
		if (ID3D12Fence_GetCompletedValue(GFX->fence) < GFX->fence_values[GFX->current_frame])
		{
			ID3D12Fence_SetEventOnCompletion(GFX->fence, GFX->fence_values[GFX->current_frame], GFX->fence_event);
			WaitForSingleObjectEx(GFX->fence_event, INFINITE, FALSE);
		}

		// Set the fence value for the next frame.
		GFX->fence_values[GFX->current_frame] = currentFenceValue + 1;



		CORE->delta_time = (F32)(W32_App_GetElapsedNanoseconds() - old_time) / NanosecondPerSecond;
		CORE->fps = (U32)(1.0F / CORE->delta_time);

		ArenaClear(CORE->frame_arena);
	}

}