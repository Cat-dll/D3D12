#define MainRootSignature "RootFlags( ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT), CBV(b0, flags = DATA_VOLATILE), DescriptorTable(SRV(t0, numDescriptors = 1, flags = DATA_VOLATILE)), StaticSampler(s0, filter = FILTER_MIN_MAG_MIP_POINT, addressU = TEXTURE_ADDRESS_MIRROR, addressV = TEXTURE_ADDRESS_MIRROR)" 

struct PSInput
{
    float4 position : SV_POSITION;
    float2 texcoord : TEXCOORD;
};

Texture2D mainTexture : register(t0);
SamplerState mainSampler : register(s0);

cbuffer MainConstantBuffer : register(b0)
{
    float4x4 ProjectionMatrix;
    float4x4 ViewMatrix;

    float tex_w;
    float tex_h;
};



PSInput VSMain(uint vert : POSITION)
{
    PSInput result;

    //0b0UUUUUUUUVVVVVVVVZZZZZYYYYYXXXXX
    //float zz = (position.z) / (1000.0 - 0.01);
    //float a = 768.0 / 1024.0;
    //float sx = (1.0/tan(radians(60.0/2.0)));

    //result.position = float4((a * position.x * sx)/position.z, (position.y * sx)/position.z, zz - (position.z * 0.01)/(1000.0 - 0.01), 1.0F);
    
    //result.position = mul(ViewMatrix, result.position);
    //result.position = mul(ProjectionMatrix, float4(position.xyz, 1.0));
    result.texcoord.x = float((vert & uint(0x7F800000)) >> 23) / tex_w;
    result.texcoord.y = float((vert & uint(0x7F8000)) >> 15) / tex_h;

    result.position.z = ((vert & uint(0x7C00))) >> 10;
    result.position.y = ((vert & uint(0x3E0))) >> 5;
    result.position.x = ((vert & uint(0x1F)));
    result.position.w = 1.0;

    result.position = mul(ViewMatrix, result.position);
    result.position = mul(ProjectionMatrix, result.position);


    return result;
}

float4 PSMain(PSInput input) : SV_TARGET
{
    return mainTexture.Sample(mainSampler, input.texcoord);
}