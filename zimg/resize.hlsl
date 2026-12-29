// QuickViewer's zimg filter taps use signed 2.14 fixed point. Each row
// of the coefficient buffer holds the starting source coordinate and taps.
Buffer<int> weights : register(t0);
Texture2D<uint> source : register(t1);
Texture2D<uint4> rows : register(t2);
RWTexture2D<uint4> intermediate : register(u0);
RWTexture2D<uint> result : register(u1);

int4 filtered(int4 sum)
{
    return clamp(((sum + 8192) >> 14) + 32768, 0, 65535);
}

uint4 unpack(uint pixel)
{
    uint4 rgba = (pixel >> uint4(0, 8, 16, 24)) & 255;
    // Full-range bytes go through zimg's lossless left shift. The
    // transparent path has separate 16-bit premultiplied color planes.
    if (weights[1])
        return uint4(rgba.rgb * rgba.a * 257u / 255u, rgba.a << 8);
    return rgba << 8;
}

uint pack(uint4 color)
{
    // Round the final conversion to even, including the half-way case.
    uint4 pixel = min(255u, (color + 127u + ((color >> 8) & 1u)) >> 8);
    if (weights[1])
        pixel.rgb = min(255u, color.rgb * 255u / (257u * max(1u, pixel.a)));
    else
        pixel.a = 255u;
    return pixel.r | (pixel.g << 8) | (pixel.b << 16) | (pixel.a << 24);
}

[numthreads(16, 8, 1)]
void vertical(uint3 p : SV_DispatchThreadID)
{
    uint width, height;
    intermediate.GetDimensions(width, height);
    if (p.x >= width || p.y >= height)
        return;
    uint taps = weights[0];
    uint offset = 2 + p.y * (1 + taps);
    uint start = weights[offset];
    int4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += (int4(unpack(source[uint2(p.x, start + i)])) - 32768) * weights[offset + i + 1];
    intermediate[p.xy] = filtered(sum);
}

[numthreads(16, 8, 1)]
void horizontal(uint3 p : SV_DispatchThreadID)
{
    uint width, height;
    result.GetDimensions(width, height);
    if (p.x >= width || p.y >= height)
        return;
    uint taps = weights[0];
    uint offset = 2 + p.x * (1 + taps);
    uint start = weights[offset];
    int4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += (int4(rows[uint2(start + i, p.y)]) - 32768) * weights[offset + i + 1];
    result[p.xy] = pack(filtered(sum));
}
