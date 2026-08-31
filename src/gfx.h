#ifndef _GFX_H_
#define _GFX_H_

#include <base/base_inc.h>
#include "w32_app.h"

#ifdef GFX_FRAME_BUFFER_COUNT
#undef GFX_FRAME_BUFFER_COUNT
#endif
#define GFX_FRAME_BUFFER_COUNT 2

#define GFX_EMPTY_HANDLE ((GFX_Handle){ 0 })


typedef struct gfx_init_receipt_t GFX_Init_Receipt;
struct gfx_init_receipt_t
{
    U64 v[1];
};


typedef struct gfx_handle_t GFX_Handle;
struct gfx_handle_t
{
    U64 v[1];
};

typedef enum gfx_resource_type_t
{
    GFX_RESOURCE_TYPE_BUFFER,
    GFX_RESOURCE_TYPE_TEXTURE,
    
    GFX_RESOURCE_TYPE_COUNT,
} GFX_ResourceType;

typedef enum gfx_texture_flags_t
{
    GFX_TEXTURE_FLAG_DEPTH_NONE,
    GFX_TEXTURE_FLAG_DEPTH_STENCIL,
    
    GFX_TEXTURE_FLAG_COUNT,
} GFX_TextureFlags;

root_function GFX_Init_Receipt GFX_Init(B32 pIsDebug, W32_App_InitReceipt pAppReceipt);
root_function GFX_Handle GFX_CreateTexture2D(Vec2S32 pSize, const void *data, GFX_TextureFlags pFlags);
root_function Vec2S32 GFX_GetTextureSize(GFX_Handle pHandle);


#endif