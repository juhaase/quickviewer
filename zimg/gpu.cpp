#include "gpu.h"
#include "ewa.h"
#include "reduction.h"
#include "sigmoid.h"
#include <bit>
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
#include "polar.h"
#include "polarWide.h"
#include "sigmoidVertical.h"
#include "sigmoidHorizontal.h"
#include "sigmoidPolar.h"

using Microsoft::WRL::ComPtr;

namespace QZimg::gpu {
namespace {
using namespace zimg::resize;

using Input = ComPtr<ID3D11ShaderResourceView>;
using Output = ComPtr<ID3D11UnorderedAccessView>;
using Texture = ComPtr<ID3D11Texture2D>;

bool uploadWeights(ID3D11Device *device, Input &result, const std::vector<int> &values);

bool makePolarWeights(ID3D11Device *device, Input &result, const EwaPlan &plan)
{
    const int y = 8 + int(plan.x.rows.size());
    const int table = y + int(plan.y.rows.size());
    std::vector<int> values{plan.x.taps, plan.y.taps, plan.target.width(), plan.target.height(),
                            plan.alpha, y, table, EwaPlan::steps};
    values.reserve(table + plan.weights.size());
    for (const auto *part : {&plan.x.rows, &plan.y.rows, &plan.weights})
        values.insert(values.end(), part->begin(), part->end());
    return uploadWeights(device, result, values);
}

bool makeWeights(ID3D11Device *device, Input &result, FilterMode mode,
                 unsigned src, unsigned dst, unsigned offset, unsigned count, bool alpha, QSize extent)
{
    // Slice the global filter table so the sample phase and edge handling
    // are identical to the full pass, even for one-pixel pan updates.
    const auto context = compute_filter(*kernel(mode, src, dst), src, dst, 0, src);
    const auto taps = context.filter_width;
    std::vector<int> values(4 + count * (taps + 1));
    values[0] = taps;
    values[1] = alpha;
    values[2] = extent.width();
    values[3] = extent.height();
    for (unsigned i = 0; i < count; ++i) {
        auto *row = values.data() + 4 + i * (1 + taps);
        row[0] = context.left[offset + i];
        std::copy_n(context.data_i16.data() + (offset + i) * context.stride_i16, taps, row + 1);
    }
    return uploadWeights(device, result, values);
}

bool uploadWeights(ID3D11Device *device, Input &result, const std::vector<int> &values)
{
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

quint64 textureBytes(QSize src, QSize dst, bool separable)
{
    // A single-pass ellipse needs no full RGBA16 intermediate.
    return quint64(src.width()) * (4 * src.height() + (separable ? 8 * dst.height() : 0))
           + quint64(dst.width()) * dst.height() * 8;
}

QSize capacity(QSize src, QSize dst)
{
    return QSize((dst.width() + 255) & ~255, (dst.height() + 255) & ~255).boundedTo(src.expandedTo(dst));
}

struct Surfaces {
    QSize source, target;
    Texture input, intermediate, output, staging;
    Input inputView, intermediateView;
    Output vertical, horizontal;
    qint64 uploaded = 0;

    bool create(ID3D11Device *device, QSize src, QSize dst, bool separable)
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
        if (!input && (!texture(input, src, DXGI_FORMAT_R32_UINT, read)
                || FAILED(device->CreateShaderResourceView(input.Get(), nullptr, &inputView))))
            return false;
        if (separable && (!texture(intermediate, {src.width(), dst.height()}, DXGI_FORMAT_R16G16B16A16_UINT, read | write)
                || FAILED(device->CreateShaderResourceView(intermediate.Get(), nullptr, &intermediateView))
                || FAILED(device->CreateUnorderedAccessView(intermediate.Get(), nullptr, &vertical))))
            return false;
        return texture(output, dst, DXGI_FORMAT_R32_UINT, write)
                && texture(staging, dst, DXGI_FORMAT_R32_UINT, 0)
                && SUCCEEDED(device->CreateUnorderedAccessView(output.Get(), nullptr, &horizontal));
    }
};

class Scaler
{
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11ComputeShader> vertical, horizontal, polar, polarWide;
    ComPtr<ID3D11ComputeShader> sigmoidVertical, sigmoidHorizontal, sigmoidPolar;
    Input curve;
    bool wide = false;
    Surfaces buffers;
    Input yTaps, xTaps;
    FilterMode filter{};
    QSize extent;
    QRect region;
    bool alpha = false;
    bool attempted = false;

    bool prepareSigmoid(bool radial)
    {
        if (!curve) {
            const auto &lut = sigmoidCurve();
            std::vector<int> values;
            values.reserve(lut.input.size() + lut.output.size());
            for (float sample : lut.input)
                values.push_back(std::bit_cast<int>(sample));
            values.insert(values.end(), lut.output.begin(), lut.output.end());
            if (!uploadWeights(device.Get(), curve, values))
                return false;
        }
        const auto load = [&](auto &shader, const auto &bytes) {
            return shader || SUCCEEDED(device->CreateComputeShader(bytes, sizeof(bytes), nullptr, &shader));
        };
        return radial ? load(sigmoidPolar, sigmoidPolarShader)
                      : load(sigmoidVertical, sigmoidVerticalShader) && load(sigmoidHorizontal, sigmoidHorizontalShader);
    }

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

public:
    bool resident(qint64 key) const { return key == buffers.uploaded && buffers.input; }
    bool ready() const { return device && vertical && horizontal; }
    bool disabled() const { return attempted && !ready(); }

    bool prepare(const QImage &image, QSize full, FilterMode mode, QRect window)
    {
        if (!create())
            return false;
        const auto src = image.size();
        const auto target = window.size();
        const bool separable = !isEwa(mode);
        if (buffers.source != src || (separable && !buffers.intermediate)
            || buffers.target.width() < target.width() || buffers.target.height() < target.height()) {
            Surfaces next;
            if (buffers.source == src) {
                next.input = std::move(buffers.input);
                next.inputView = std::move(buffers.inputView);
                next.uploaded = buffers.uploaded;
            }
            buffers = {};
            metrics.textureBytes = 0;
            if (!next.create(device.Get(), src, capacity(src, target), separable))
                return false;
            buffers = std::move(next);
            metrics.textureBytes = textureBytes(src, buffers.target, separable);
            filter = {};
        }
        if (extent != full || region != window || mode != filter || alpha != image.hasAlphaChannel()
                || !xTaps || (!isEwa(mode) && !yTaps)) {
            xTaps.Reset();
            yTaps.Reset();
            alpha = image.hasAlphaChannel();
            if (isEwa(mode)) {
                const auto plan = ewaPlan(src, full, mode, alpha, window);
                wide = plan->wide;
                auto &shader = wide ? polarWide : polar;
                if (!shader && FAILED(device->CreateComputeShader(
                        wide ? polarWideShader : polarShader, wide ? sizeof(polarWideShader) : sizeof(polarShader),
                        nullptr, &shader)))
                    return false;
                if (!makePolarWeights(device.Get(), xTaps, *plan))
                    return false;
            } else {
                bool verticalReady = false, horizontalReady = false;
                prepareAxes([&] {
                    verticalReady = makeWeights(device.Get(), yTaps, mode, src.height(), full.height(),
                                                window.y(), target.height(), alpha, {src.width(), target.height()});
                }, [&] {
                    horizontalReady = makeWeights(device.Get(), xTaps, mode, src.width(), full.width(),
                                                  window.x(), target.width(), alpha, target);
                });
                if (!verticalReady || !horizontalReady)
                    return false;
            }
            filter = mode;
            extent = full;
            region = window;
        }
        if (image.cacheKey() != buffers.uploaded) {
            context->UpdateSubresource(buffers.input.Get(), 0, nullptr, image.constBits(), UINT(image.bytesPerLine()), 0);
            context->Flush();
            buffers.uploaded = image.cacheKey();
            ++metrics.uploads;
        }
        return true;
    }

private:
    void dispatch(ID3D11ComputeShader *shader, ID3D11ShaderResourceView *weights,
                  ID3D11ShaderResourceView *pixels, ID3D11UnorderedAccessView *out,
                  UINT inputSlot, UINT outputSlot, QSize size)
    {
        context->CSSetShader(shader, nullptr, 0);
        context->CSSetShaderResources(0, 1, &weights);
        context->CSSetShaderResources(inputSlot, 1, &pixels);
        context->CSSetUnorderedAccessViews(outputSlot, 1, &out, nullptr);
        context->Dispatch((size.width() + 15) / 16, (size.height() + 7) / 8, 1);
        // Release each binding before using the same surface in a different role.
        ID3D11ShaderResourceView *clear[] = {nullptr, nullptr, nullptr};
        context->CSSetShaderResources(0, 3, clear);
        out = nullptr;
        context->CSSetUnorderedAccessViews(outputSlot, 1, &out, nullptr);
    }

public:
    Stats metrics;
    QImage run(const QImage &image, QSize full, FilterMode mode, bool sigmoid, QRect window)
    {
        if (!prepare(image, full, mode, window))
            return {};
        const auto target = window.size();
        if (sigmoid) {
            if (!prepareSigmoid(isEwa(mode)))
                return {};
            context->CSSetShaderResources(3, 1, curve.GetAddressOf());
        }
        if (isEwa(mode)) {
            const auto &shader = sigmoid ? sigmoidPolar : (wide ? polarWide : polar);
            dispatch(shader.Get(), xTaps.Get(), buffers.inputView.Get(),
                     buffers.horizontal.Get(), 1, 1, target);
        } else {
            dispatch((sigmoid ? sigmoidVertical : vertical).Get(), yTaps.Get(), buffers.inputView.Get(), buffers.vertical.Get(),
                     1, 0, {image.width(), target.height()});
            dispatch((sigmoid ? sigmoidHorizontal : horizontal).Get(), xTaps.Get(), buffers.intermediateView.Get(), buffers.horizontal.Get(),
                     2, 1, target);
        }
        const D3D11_BOX area{0, 0, 0, UINT(target.width()), UINT(target.height()), 1};
        context->CopySubresourceRegion(buffers.staging.Get(), 0, 0, 0, 0, buffers.output.Get(), 0, &area);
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
                polar.Reset();
                polarWide.Reset();
                curve.Reset();
                sigmoidVertical.Reset();
                sigmoidHorizontal.Reset();
                sigmoidPolar.Reset();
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
qint64 candidate = 0;
unsigned requests = 0;
bool queued = false;

void prepareLater(const QImage &image, QSize target, FilterMode mode, QRect window)
{
    // Startup always runs off the caller's path. For a costly ellipse,
    // start preparing on the first request so the next page can use it.
    if (candidate != image.cacheKey()) {
        candidate = image.cacheKey();
        requests = 0;
    }
    if (++requests < (isEwa(mode) ? 1u : 3u) || queued || scaler.disabled())
        return;
    QThreadPool::globalInstance()->start([image, target, mode, window] {
        std::lock_guard lock(gate);
        queued = false;
        if (candidate != image.cacheKey())
            return;
        try {
            scaler.prepare(image, target, mode, window);
        } catch (const zimg::error::Exception &) {
        } catch (const std::bad_alloc &) {
        }
    }, -1);
    queued = true;
    requests = 0;
}
}

QImage reduce(const QImage &image, QSize target, FilterMode mode, bool sigmoid, QRect window)
{
    const auto src = image.size();
    const bool regional = !window.isNull();
    if (!regional)
        window = QRect({}, target);
    else if (window.isEmpty() || !QRect({}, target).contains(window)
             || (!isEwa(mode) && (target.width() > 16384 || target.height() > 16384)))
        return {};
    sigmoid = sigmoid && usesSigmoid(mode, src, target);
    if (mode == ResizeArea || src.isEmpty() || target.isEmpty()
        || (isEwa(mode) && ewaFootprint(src, target) > EwaPlan::maxByteArea)
        || (!sigmoid && !isEwa(mode) && mode != ResizeMks2021 && !verticalFirst(src, target))
        || src.width() > 16384 || src.height() > 16384 || window.width() > 16384 || window.height() > 16384
        || 64LL * target.width() < src.width() || 64LL * target.height() < src.height()
        || textureBytes(src, capacity(src, window.size()), !isEwa(mode)) > 192 * 1024 * 1024)
        return {};
    // The initial window is built on a worker. Serialize its subsequent
    // strips with speculative fills: mixing CPU and GPU floating point at a
    // strip boundary can change a channel by one level. Independent full
    // pages still bypass a busy device and never wait for initialization.
    std::unique_lock lock(gate, std::defer_lock);
    if (regional)
        lock.lock();
    else if (!lock.try_lock())
        return {};
    try {
        if (!regional && !scaler.resident(image.cacheKey()) && !(isEwa(mode) && scaler.ready())) {
            prepareLater(image, target, mode, window);
            return {};
        }
        candidate = image.cacheKey();
        requests = 0;
        return scaler.run(image, target, mode, sigmoid, window);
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
