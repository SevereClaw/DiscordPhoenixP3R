// Draws the transition between two pages on the graphics card.
#pragma once
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dwmapi.h>
#include <string>
#include "palette.h"

/** Owns a COM object. */
template <class T> class Com {
  public:
    Com() = default;
    Com(const Com &) = delete;
    ~Com() { reset(); }
    T *operator->() const { return object; }
    T *get() const { return object; }
    T **put() {
        reset();
        return &object;
    }
    void reset() {
        if (object) {
            object->Release();
        }
        object = nullptr;
    }

  private:
    T *object = nullptr;
};

// The colors of the palette come before this code. The old page stays in front of the bands. Behind them the window is transparent and shows the new page live.
const char transitionShader[] = R"(
Texture2D oldPage : register(t0);
cbuffer Frame : register(b0) { float2 size; float scale; float progress; float time; float3 unused; };

float4 vertex(uint id : SV_VertexID) : SV_Position {
    return float4(id == 1 ? 3.0 : -1.0, id == 2 ? -3.0 : 1.0, 0.0, 1.0);
}

float band(float position, float start, float end) {
    return saturate(position - start + 0.5) - saturate(position - end + 0.5);
}

float random(float2 cell) { return frac(sin(dot(cell, float2(12.9898, 78.233))) * 43758.5453); }

void cover(inout float4 below, float3 color, float alpha) { below = float4(color * alpha, alpha) + below * (1.0 - alpha); }

float3 shimmer(float across, float down, float2 position) {
    float wave = across * 1.5 + down * 0.9 - time * 1.5 + 0.10 * sin(down * 11.0 + time * 7.0) + 0.06 * sin(across * 17.0 - time * 9.0);
    float turn = wave * 6.2832;
    float3 color = lerp(shimmerDeep, shimmerMain, 0.5 + 0.5 * sin(turn));
    color = lerp(color, shimmerLight, 0.85 * pow(0.5 + 0.5 * sin(turn + 1.9), 2.0));
    color = lerp(color, shimmerTint, 0.45 * pow(0.5 + 0.5 * sin(turn * 0.5 + 0.6), 4.0));
    color = lerp(color, shimmerGlow, 0.35 * pow(0.5 + 0.5 * sin(turn * 0.5 + 3.4), 8.0));
    color += 0.55 * pow(0.5 + 0.5 * sin(turn + 2.6), 22.0);

    // Bubbles drift up and diamonds glitter.
    float2 place = (position + float2(0.0, time * 150.0 * scale)) / (92.0 * scale);
    float2 cell = floor(place);
    float2 center = 0.3 + 0.4 * float2(random(cell), random(cell + 7.0));
    float ring = abs(length(place - cell - center) - (0.06 + 0.14 * random(cell + 3.0))) * 92.0;
    color += bubbleColor * saturate(1.9 - ring) * step(0.45, random(cell + 11.0));
    place = position / (34.0 * scale);
    cell = floor(place);
    float2 diamond = abs(place - cell - 0.5);
    float twinkle = pow(0.5 + 0.5 * sin(time * 13.0 + random(cell) * 6.2832), 10.0);
    color += twinkle * step(0.6, random(cell + 5.0)) * saturate((0.17 * twinkle - diamond.x - diamond.y) * 34.0 * scale);
    return saturate(color);
}

float4 pixel(float4 position : SV_Position) : SV_Target {
    float lean = size.y * 0.32, body = size.x * 0.36, down = position.y / size.y;
    float edge = lerp(-lean - 50.0 * scale, size.x + body + 190.0 * scale, progress);
    // Distance behind the leading edge.
    float behind = edge - (position.x - lean * (1.0 - down));
    float units = behind / scale;

    float4 color = float4(oldPage.Load(int3(position.xy, 0)).rgb, 1.0) * (1.0 - saturate(behind - 20.0 * scale));
    float start = 38.0 * scale, end = start + body;
    float across = saturate((behind - start) / body);
    float inside = band(behind, start - 1.0, end);
    if (inside > 0.0) {
        cover(color, shimmer(across, down, position.xy), inside * lerp(1.0, 0.86, across * across));
    }
    float3 stripe = lerp(accent, edgeColor, 0.5 + 0.5 * sin(down * 9.0 - time * 12.0));
    cover(color, light, 0.9 * band(units, -34.0, -28.0));
    cover(color, float3(1.0, 1.0, 1.0), band(units, 0.0, 12.0));
    cover(color, stripe, band(units, 12.0, 38.0));
    float tail = units - end / scale;
    cover(color, float3(1.0, 1.0, 1.0), 0.95 * band(tail, 0.0, 8.0));
    cover(color, mainColor, 0.8 * band(tail, 32.0, 78.0));
    cover(color, stripe, 0.9 * band(tail, 104.0, 114.0));
    return color;
}
)";

inline std::string shaderWithPalette() {
    const std::pair<const char *, int> colors[] = {
        {"shimmerDeep", palette->shimmerDeep}, {"shimmerMain", palette->shimmerMain}, {"shimmerLight", palette->shimmerLight}, {"shimmerTint", palette->shimmerTint},
        {"shimmerGlow", palette->shimmerGlow}, {"bubbleColor", palette->bubble},      {"edgeColor", palette->edge},            {"accent", palette->accent},
        {"light", palette->light},             {"mainColor", palette->main}};
    std::string code;
    for (auto &[name, color] : colors) {
        code += std::string("static const float3 ") + name + " = float3(" + std::to_string(color >> 16) + ", " + std::to_string(color >> 8 & 255) + ", " +
                std::to_string(color & 255) + ") / 255.0;\n";
    }
    return code + transitionShader;
}

class Transition {
  public:
    static constexpr double length = .62;

    Transition(HINSTANCE instance, const wchar_t *className) {
        // Clicks and keys go through to Discord.
        window = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, className,
                                 L"Discord P3R", WS_POPUP, 0, 0, 64, 64, nullptr, nullptr, instance, nullptr);
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        MARGINS everything = {-1, -1, -1, -1};
        DwmExtendFrameIntoClientArea(window, &everything);
        // Lets the program see Discord behind this window. Windows older than 10 2004 cannot do that.
        unseen = SetWindowDisplayAffinity(window, 0x11);
    }
    ~Transition() { DestroyWindow(window); }

    /** Whether pictures of the screen leave this window out. */
    bool isUnseen() const { return unseen; }

    /** Uploads the old page. Returns false when the graphics card cannot be used. */
    bool load(const DWORD *pixels, int newWidth, int newHeight) {
        if (!device.get() && !createDevice()) {
            return false;
        }
        if (newWidth != width || newHeight != height) {
            width = height = 0;
            target.reset();
            context->ClearState();
            SetWindowPos(window, nullptr, 0, 0, newWidth, newHeight, SWP_NOMOVE | SWP_NOACTIVATE | SWP_NOZORDER);
            D3D11_TEXTURE2D_DESC description = {};
            description.Width = newWidth;
            description.Height = newHeight;
            description.MipLevels = description.ArraySize = description.SampleDesc.Count = 1;
            description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
            description.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            Com<ID3D11Texture2D> buffer;
            if (FAILED(chain->ResizeBuffers(0, newWidth, newHeight, DXGI_FORMAT_UNKNOWN, 0)) ||
                FAILED(chain->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)buffer.put())) ||
                FAILED(device->CreateRenderTargetView(buffer.get(), nullptr, target.put())) ||
                FAILED(device->CreateTexture2D(&description, nullptr, page.put())) ||
                FAILED(device->CreateShaderResourceView(page.get(), nullptr, view.put()))) {
                releaseDevice();
                return false;
            }
            width = newWidth;
            height = newHeight;
        }
        context->UpdateSubresource(page.get(), 0, nullptr, pixels, width * 4, 0);
        return true;
    }

    /** Waits for the next refresh of the screen. `progress` runs from 0, which only shows the old page, to 1. */
    bool present(POINT corner, float scale, double progress, double time) {
        float frame[] = {(float)width, (float)height, scale, (float)progress, (float)time, 0, 0, 0};
        context->UpdateSubresource(constants.get(), 0, nullptr, frame, 0, 0);
        D3D11_VIEWPORT viewport = {0, 0, (float)width, (float)height, 0, 1};
        ID3D11RenderTargetView *targets[] = {target.get()};
        ID3D11ShaderResourceView *views[] = {view.get()};
        ID3D11Buffer *buffers[] = {constants.get()};
        context->OMSetRenderTargets(1, targets, nullptr);
        context->RSSetViewports(1, &viewport);
        context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->VSSetShader(vertex.get(), nullptr, 0);
        context->PSSetShader(pixel.get(), nullptr, 0);
        context->PSSetShaderResources(0, 1, views);
        context->PSSetConstantBuffers(0, 1, buffers);
        context->Draw(3, 0);
        if (FAILED(chain->Present(visible ? 1 : 0, 0))) {
            hide();
            releaseDevice();
            return false;
        }
        if (!visible) {
            SetWindowPos(window, HWND_TOPMOST, corner.x, corner.y, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            visible = true;
        }
        return true;
    }

    void hide() {
        if (visible) {
            ShowWindow(window, SW_HIDE);
        }
        visible = false;
    }

  private:
    HWND window;
    bool unseen, visible = false;
    int width = 0, height = 0;
    Com<ID3D11Device> device;
    Com<ID3D11DeviceContext> context;
    Com<IDXGISwapChain> chain;
    Com<ID3D11VertexShader> vertex;
    Com<ID3D11PixelShader> pixel;
    Com<ID3D11Buffer> constants;
    Com<ID3D11Texture2D> page;
    Com<ID3D11ShaderResourceView> view;
    Com<ID3D11RenderTargetView> target;

    bool createDevice() {
        DXGI_SWAP_CHAIN_DESC description = {};
        description.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        description.SampleDesc.Count = 1;
        description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        description.BufferCount = 1;
        description.OutputWindow = window;
        description.Windowed = TRUE;
        description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
        Com<ID3DBlob> vertexCode, pixelCode;
        D3D11_BUFFER_DESC buffer = {32, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0};
        const std::string shader = shaderWithPalette();
        auto compile = [&](const char *entry, const char *profile, Com<ID3DBlob> &code) {
            return D3DCompile(shader.data(), shader.size(), nullptr, nullptr, nullptr, entry, profile, 0, 0, code.put(), nullptr);
        };
        if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                                 D3D11_SDK_VERSION, &description, chain.put(), device.put(), nullptr, context.put())) ||
            FAILED(compile("vertex", "vs_4_0", vertexCode)) || FAILED(compile("pixel", "ps_4_0", pixelCode)) ||
            FAILED(device->CreateVertexShader(vertexCode->GetBufferPointer(), vertexCode->GetBufferSize(), nullptr, vertex.put())) ||
            FAILED(device->CreatePixelShader(pixelCode->GetBufferPointer(), pixelCode->GetBufferSize(), nullptr, pixel.put())) ||
            FAILED(device->CreateBuffer(&buffer, nullptr, constants.put()))) {
            releaseDevice();
            return false;
        }
        Com<IDXGIDevice1> graphics;
        if (SUCCEEDED(device->QueryInterface(__uuidof(IDXGIDevice1), (void **)graphics.put()))) {
            graphics->SetMaximumFrameLatency(1);
        }
        return true;
    }

    void releaseDevice() {
        width = height = 0;
        target.reset();
        view.reset();
        page.reset();
        constants.reset();
        pixel.reset();
        vertex.reset();
        chain.reset();
        context.reset();
        device.reset();
    }
};
