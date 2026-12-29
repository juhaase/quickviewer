#include "gpu.h"
#include "resize/filter.h"
#include "common/except.h"
#include <algorithm>
#include <cstring>
#include <QtCore/qt_windows.h>
#include <d3d11.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <mutex>
#include <vector>
#include "horizontal.h"
#include "vertical.h"

using Microsoft::WRL::ComPtr;

namespace QZimg::gpu {
namespace {
using namespace zimg::resize;

FilterContext coefficients(FilterMode mode, unsigned src, unsigned dst)
{
    auto build = [src, dst](const Filter &filter) {
        return compute_filter(filter, src, dst, 0, src);
    };
    switch (mode) {
    case ResizeSpline16: return build(Spline16Filter{});
    case ResizeSpline36: return build(Spline36Filter{});
    case ResizeLanczos3: return build(LanczosFilter{3});
    case ResizeLanczos4: return build(LanczosFilter{4});
    default: return build(BicubicFilter{1.0 / 3.0, 1.0 / 3.0});
    }
}

using Input = ComPtr<ID3D11ShaderResourceView>;
using Output = ComPtr<ID3D11UnorderedAccessView>;
using Texture = ComPtr<ID3D11Texture2D>;

bool makeWeights(ID3D11Device *device, Input &result, FilterMode mode,
                 unsigned src, unsigned dst, bool alpha)
{
    const auto context = coefficients(mode, src, dst);
    const auto taps = context.filter_width;
    std::vector<int> values(2 + dst * (taps + 1));
    values[0] = taps;
    values[1] = alpha;
    for (unsigned i = 0; i < dst; ++i) {
        auto *row = values.data() + 2 + i * (1 + taps);
        row[0] = context.left[i];
        std::copy_n(context.data_i16.data() + i * context.stride_i16, taps, row + 1);
    }
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = UINT(values.size() * sizeof(int));
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA data{values.data()};
    ComPtr<ID3D11Buffer> buffer;
    if (FAILED(device->CreateBuffer(&desc, &data, &buffer)))
        return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC view{};
    view.Format = DXGI_FORMAT_R32_SINT;
    view.ViewDimension = D3D11_SRV_DIMENSION_BUFFER;
    view.Buffer.NumElements = UINT(values.size());
    return SUCCEEDED(device->CreateShaderResourceView(buffer.Get(), &view, &result));
}

quint64 textureBytes(QSize src, QSize dst)
{
    // Packed input, RGBA16 intermediate, packed output and CPU staging copy.
    return quint64(src.width()) * (4 * src.height() + 8 * dst.height())
           + quint64(dst.width()) * dst.height() * 8;
}

struct Surfaces {
    QSize source, target;
    Texture input, intermediate, output, staging;
    Input inputView, intermediateView;
    Output vertical, horizontal;
    qint64 uploaded = 0;

    bool create(ID3D11Device *device, QSize src, QSize dst)
    {
        source = src;
        target = dst;
        const auto texture = [device](Texture &result, QSize size, DXGI_FORMAT format, UINT flags) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width = size.width();
            desc.Height = size.height();
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = format;
            desc.BindFlags = flags;
            if (!flags) {
                desc.Usage = D3D11_USAGE_STAGING;
                desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            }
            return SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &result));
        };
        constexpr UINT read = D3D11_BIND_SHADER_RESOURCE;
        constexpr UINT write = D3D11_BIND_UNORDERED_ACCESS;
        return texture(input, src, DXGI_FORMAT_R32_UINT, read)
                && texture(intermediate, {src.width(), dst.height()}, DXGI_FORMAT_R16G16B16A16_UINT, read | write)
                && texture(output, dst, DXGI_FORMAT_R32_UINT, write)
                && texture(staging, dst, DXGI_FORMAT_R32_UINT, 0)
                && SUCCEEDED(device->CreateShaderResourceView(input.Get(), nullptr, &inputView))
                && SUCCEEDED(device->CreateShaderResourceView(intermediate.Get(), nullptr, &intermediateView))
                && SUCCEEDED(device->CreateUnorderedAccessView(intermediate.Get(), nullptr, &vertical))
                && SUCCEEDED(device->CreateUnorderedAccessView(output.Get(), nullptr, &horizontal));
    }
};

class Scaler
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11ComputeShader> vertical, horizontal;
    Surfaces buffers;
    Input yTaps, xTaps;
    FilterMode filter{};
    bool alpha = false;
    bool attempted = false;

    bool create()
    {
        if (attempted)
            return device && vertical && horizontal;
        attempted = true;
        ComPtr<IDXGIFactory6> factory;
        ComPtr<IDXGIAdapter1> adapter;
        if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))))
            factory->EnumAdapterByGpuPreference(0, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE,
                                                IID_PPV_ARGS(&adapter));
        constexpr D3D_FEATURE_LEVEL level = D3D_FEATURE_LEVEL_11_0;
        if (FAILED(D3D11CreateDevice(adapter.Get(), adapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
                                    nullptr, 0, &level, 1, D3D11_SDK_VERSION, &device, nullptr, &context))
            || FAILED(device->CreateComputeShader(verticalShader, sizeof(verticalShader), nullptr, &vertical))
            || FAILED(device->CreateComputeShader(horizontalShader, sizeof(horizontalShader), nullptr, &horizontal)))
            return false;
        DXGI_ADAPTER_DESC1 desc{};
        metrics.adapter = adapter && SUCCEEDED(adapter->GetDesc1(&desc))
                ? QString::fromWCharArray(desc.Description) : QStringLiteral("Default D3D11 hardware");
        return true;
    }

    bool prepare(const QImage &image, QSize target, FilterMode mode)
    {
        if (!create())
            return false;
        const auto src = image.size();
        if (buffers.source != src || buffers.target != target) {
            buffers = {};
            metrics.textureBytes = 0;
            Surfaces next;
            if (!next.create(device.Get(), src, target))
                return false;
            buffers = std::move(next);
            metrics.textureBytes = textureBytes(src, target);
            filter = {};
        }
        if (mode != filter || alpha != image.hasAlphaChannel() || !xTaps || !yTaps) {
            xTaps.Reset();
            yTaps.Reset();
            alpha = image.hasAlphaChannel();
            if (!makeWeights(device.Get(), yTaps, mode, src.height(), target.height(), alpha)
                    || !makeWeights(device.Get(), xTaps, mode, src.width(), target.width(), alpha))
                return false;
            filter = mode;
        }
        if (image.cacheKey() != buffers.uploaded) {
            context->UpdateSubresource(buffers.input.Get(), 0, nullptr, image.constBits(), UINT(image.bytesPerLine()), 0);
            buffers.uploaded = image.cacheKey();
            ++metrics.uploads;
        }
        return true;
    }

    void dispatch(ID3D11ComputeShader *shader, ID3D11ShaderResourceView *weights,
                  ID3D11ShaderResourceView *pixels, ID3D11UnorderedAccessView *out,
                  UINT pass, QSize size)
    {
        context->CSSetShader(shader, nullptr, 0);
        context->CSSetShaderResources(0, 1, &weights);
        context->CSSetShaderResources(1 + pass, 1, &pixels);
        context->CSSetUnorderedAccessViews(pass, 1, &out, nullptr);
        context->Dispatch((size.width() + 15) / 16, (size.height() + 7) / 8, 1);
        // Release each binding before using the same surface in a different role.
        ID3D11ShaderResourceView *clear[] = {nullptr, nullptr, nullptr};
        context->CSSetShaderResources(0, 3, clear);
        out = nullptr;
        context->CSSetUnorderedAccessViews(pass, 1, &out, nullptr);
    }

public:
    Stats metrics;
    QImage run(const QImage &image, QSize target, FilterMode mode)
    {
        if (!prepare(image, target, mode))
            return {};
        dispatch(vertical.Get(), yTaps.Get(), buffers.inputView.Get(), buffers.vertical.Get(),
                 0, {image.width(), target.height()});
        dispatch(horizontal.Get(), xTaps.Get(), buffers.intermediateView.Get(), buffers.horizontal.Get(),
                 1, target);
        context->CopyResource(buffers.staging.Get(), buffers.output.Get());
        QImage output(target, image.format());
        if (output.isNull())
            return {};
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(context->Map(buffers.staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) {
            // Device removal invalidates all surfaces and contexts.
            if (FAILED(device->GetDeviceRemovedReason())) {
                buffers = {};
                metrics.textureBytes = 0;
                context.Reset();
                device.Reset();
                xTaps.Reset();
                yTaps.Reset();
                horizontal.Reset();
                vertical.Reset();
            }
            return {};
        }
        auto *dst = output.bits();
        const auto *pixels = static_cast<const uchar *>(mapped.pData);
        for (int i = 0; i < target.height(); ++i)
            std::memcpy(dst + i * output.bytesPerLine(), pixels + i * mapped.RowPitch, size_t(target.width()) * 4);
        context->Unmap(buffers.staging.Get(), 0);
        ++metrics.frames;
        return output;
    }
};

// One immediate context and one bounded set of textures. Competing jobs
// use the CPU without waiting for an upload, dispatch or readback.
std::mutex gate;
Scaler scaler;
}

QImage reduce(const QImage &image, QSize target, FilterMode mode)
{
    const auto src = image.size();
    if (target.isEmpty() || src.width() <= target.width() || src.height() <= target.height()
        || src.width() > 16384 || src.height() > 16384
        || 64 * target.width() < src.width() || 64 * target.height() < src.height()
        || textureBytes(src, target) > 192 * 1024 * 1024)
        return {};
    // Match zimg's pass order. Its horizontal-first case needs different
    // rounding at the intermediate stage, so leave that case on the CPU.
    if (qint64(src.height()) * (src.width() + target.width()) < 2 * qint64(src.width()) * target.height())
        return {};
    std::unique_lock lock(gate, std::try_to_lock);
    if (!lock)
        return {};
    try {
        return scaler.run(image, target, mode);
    } catch (const zimg::error::Exception &) {
        return {};
    } catch (const std::bad_alloc &) {
        return {};
    }
}

Stats stats()
{
    std::lock_guard lock(gate);
    return scaler.metrics;
}
}
