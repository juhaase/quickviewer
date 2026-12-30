// QuickViewer's zimg filter taps use signed 2.14 fixed point. Each row
// of the coefficient buffer holds the starting source coordinate and taps.
Buffer<int> weights : register(t0);
Texture2D<uint> source : register(t1);
Texture2D<uint4> rows : register(t2);
Buffer<int> curve : register(t3);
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
    if (p.x >= (uint)weights[2] || p.y >= (uint)weights[3])
        return;
    uint taps = weights[0];
    uint offset = 4 + p.y * (1 + taps);
    uint start = weights[offset];
    int4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += (int4(unpack(source[uint2(p.x, start + i)])) - 32768) * weights[offset + i + 1];
    intermediate[p.xy] = filtered(sum);
}

[numthreads(16, 8, 1)]
void horizontal(uint3 p : SV_DispatchThreadID)
{
    if (p.x >= (uint)weights[2] || p.y >= (uint)weights[3])
        return;
    uint taps = weights[0];
    uint offset = 4 + p.x * (1 + taps);
    uint start = weights[offset];
    int4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += (int4(rows[uint2(start + i, p.y)]) - 32768) * weights[offset + i + 1];
    result[p.xy] = pack(filtered(sum));
}

// The first 256 entries hold the CPU's floating-point input samples.
// The remaining entries map the filtered working values to sRGB bytes.
float4 sigmoidInput(uint pixel, bool alpha)
{
    uint4 rgba = (pixel >> uint4(0, 8, 16, 24)) & 255;
    float a = alpha ? rgba.a / 255.0 : 1.0;
    return float4(asfloat(int3(curve[rgba.r], curve[rgba.g], curve[rgba.b])) * a, a);
}

uint sigmoidOutput(float4 sum, float total)
{
    if (sum.a <= 0 || total <= 0)
        return 0;
    uint a = uint(saturate(sum.a / total) * 255 + 0.5);
    uint3 index = 256 + uint3(saturate(sum.rgb / sum.a) * 16383 + 0.5);
    return a ? curve[index.r] | (curve[index.g] << 8) | (curve[index.b] << 16) | (a << 24) : 0;
}

// Keep signed overshoot between axes in the existing 16-bit lanes.
[numthreads(16, 8, 1)]
void sigmoidVertical(uint3 p : SV_DispatchThreadID)
{
    if (p.x >= (uint)weights[2] || p.y >= (uint)weights[3])
        return;
    uint taps = weights[0], offset = 4 + p.y * (1 + taps);
    uint start = weights[offset];
    float4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += sigmoidInput(source[uint2(p.x, start + i)], weights[1] != 0) * weights[offset + i + 1];
    intermediate[p.xy] = f32tof16(sum / 16384);
}

[numthreads(16, 8, 1)]
void sigmoidHorizontal(uint3 p : SV_DispatchThreadID)
{
    if (p.x >= (uint)weights[2] || p.y >= (uint)weights[3])
        return;
    uint taps = weights[0], offset = 4 + p.x * (1 + taps);
    uint start = weights[offset];
    float4 sum = 0;
    for (uint i = 0; i < taps; ++i)
        sum += f16tof32(rows[uint2(start + i, p.y)]) * weights[offset + i + 1];
    result[p.xy] = sigmoidOutput(sum, 16384);
}

// A large alpha footprint needs more than 32 bits for the premultiplied
// color sum. Accumulate its two bytes independently. Long division only
// needs the eight output bits and stays exact on Shader Model 5 hardware.
uint3 wideQuotient(int3 high, int3 low, uint divisor)
{
    low += int(divisor >> 1);
    high += low >> 8;
    uint3 rem = uint3(clamp(high, 0, int(divisor)));
    uint3 resultByte = 0;
    [unroll]
    for (int bit = 7; bit >= 0; --bit) {
        rem = (rem << 1) | ((uint3(low) >> bit) & 1u);
        uint3 take = rem >= divisor ? 1u : 0u;
        rem -= take * divisor;
        resultByte = (resultByte << 1) | take;
    }
    return high < 0 ? 0u : resultByte;
}

// Each 16 x 8 output group advances at most one source pixel per step
// when enlarging. Allow another six samples for the widest EWA kernel.
groupshared float4 tile[14][22];

// Polar resampling. The CPU and GPU use identical squared-distance tables
// and signed weights, including the cut-off at the image boundary.
void ellipse(uint3 p, bool wide, bool sigmoid, uint2 origin)
{
    if (p.x >= (uint)weights[2] || p.y >= (uint)weights[3])
        return;
    uint nx = weights[0], ny = weights[1];
    bool alpha = weights[4] != 0;
    uint u = 8 + p.x * (nx + 1);
    uint v = weights[5] + p.y * (ny + 1);
    uint2 start = uint2(weights[u], weights[v]);
    int3 sum = 0, low = 0;
    float4 working = 0;
    int total = 0, opacity = 0;
    for (uint j = 0; j < ny; ++j) {
        int dy = weights[v + 1 + j];
        for (uint i = 0; i < nx; ++i) {
            int d2 = dy + weights[u + 1 + i];
            int w = weights[weights[6] + min(d2, weights[7])];
            total += w;
            if (sigmoid) {
                uint2 local = start - origin + uint2(i, j);
                working += tile[local.y][local.x] * w;
                continue;
            }
            uint texel = source[start + uint2(i, j)];
            int4 rgba = int4((texel >> uint4(0, 8, 16, 24)) & 255);
            int c = alpha ? w * rgba.a : w;
            opacity += c;
            if (wide) {
                int3 color = rgba.rgb * rgba.a;
                sum += (color >> 8) * w;
                low += (color & 255) * w;
            } else {
                sum += rgba.rgb * c;
            }
        }
    }

    if (sigmoid) {
        result[p.xy] = sigmoidOutput(working, total);
        return;
    }
    uint a = alpha ? min(255u, (uint)max(0, opacity + (total >> 1)) / (uint)max(1, total)) : 255u;
    uint divisor = (uint)max(1, opacity);
    uint3 rgb = wide ? wideQuotient(sum, low, divisor)
                     : min(255u, uint3(max(0, sum + (opacity >> 1))) / divisor);
    result[p.xy] = a && opacity > 0 ? rgb.r | (rgb.g << 8) | (rgb.b << 16) | (a << 24) : 0;
}

[numthreads(16, 8, 1)]
void polar(uint3 p : SV_DispatchThreadID)
{
    ellipse(p, false, false, 0);
}

[numthreads(16, 8, 1)]
void polarWide(uint3 p : SV_DispatchThreadID)
{
    ellipse(p, true, false, 0);
}

[numthreads(16, 8, 1)]
void sigmoidPolar(uint3 p : SV_DispatchThreadID, uint3 lane : SV_GroupThreadID)
{
    uint2 base = p.xy - lane.xy;
    uint2 origin = uint2(weights[8 + base.x * (weights[0] + 1)],
                         weights[weights[5] + base.y * (weights[1] + 1)]);
    // Share the converted texels across all overlapping ellipses. Extra
    // reads past a texture edge return zero and are never sampled.
    for (uint j = lane.y; j < 14; j += 8)
        for (uint i = lane.x; i < 22; i += 16)
            tile[j][i] = sigmoidInput(source[origin + uint2(i, j)], weights[4] != 0);
    GroupMemoryBarrierWithGroupSync();
    ellipse(p, false, true, origin);
}
