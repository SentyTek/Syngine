// ╒════════════════ imgui_impl_bgfx.cpp ═╕
// │ Syngine                              │
// │ Created 2026-08-22                   │
// ├──────────────────────────────────────┤
// │ Copyright (c) SentyTek 2025-2026     │
// │ Licensed under the MIT License       │
// ╰──────────────────────────────────────╯

#include "imgui_impl_bgfx.hpp"
#include "Syngine/Core/Logger.h"
#include "Syngine/Graphics/Rendering/Renderer.h"
#include "Syngine/Graphics/Resources/TextureHelpers.h"
#include "bgfx/bgfx.h"

#include "bgfx/defines.h"
#include "imgui/backends/imgui_impl_sdl3.h"
#include "imgui/imgui.h"

#include <Syngine/Graphics/Rendering/RenderDirector.h>
#include <Syngine/Graphics/Resources/ShaderManager.h>
#include <Syngine/Graphics/Windowing.h>

#include <bx/math.h>

namespace Syngine::UI::Debug {
Syngine::Shader* ImGui_ImplBgfx::m_shader = nullptr;

void ImGui_ImplBgfx::Init() {
    IMGUI_CHECKVERSION();
    m_imguiContext = ImGui::CreateContext();

    // yay imgui
    ImGuiIO& io = ::ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.ConfigFlags |=
        ImGuiConfigFlags_NavEnableKeyboard; // Enable Keyboard Controls
    io.ConfigWindowsMoveFromTitleBarOnly = true;

    ImGui_ImplSDL3_InitForOther(Syngine::Window::_GetSDLWindow());

    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    // bgfx stuff
    ShaderManager::LoadShader(
        SYNINT_DEFAULT_SHADERBUNDLE_NAME, "debug_ui", ViewID::VIEW_UI);
    m_layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();

    m_shader = ShaderManager::Get("debug_ui").get();
}

void ImGui_ImplBgfx::DestroyTexture(ImTextureData* texture) {
    const bgfx::TextureHandle handle = ToBGFX(texture->GetTexID());
    if (bgfx::isValid(handle)) bgfx::destroy(handle);
    texture->SetTexID(ImTextureID_Invalid);
    texture->SetStatus(ImTextureStatus_Destroyed);
}

void ImGui_ImplBgfx::UpdateTexture(ImTextureData* texture) {
    const bgfx::TextureFormat::Enum format =
        texture->Format == ImTextureFormat_Alpha8 ? bgfx::TextureFormat::A8
                                                  : bgfx::TextureFormat::RGBA8;
    const uint32_t bpp = texture->BytesPerPixel;

    if (texture->Status == ImTextureStatus_WantCreate) {
        // Textures created with initial data are immutable in bgfx, so create
        // empty and upload the pixels, letting later updates go through.
        const bgfx::TextureHandle handle =
            bgfx::createTexture2D(static_cast<uint16_t>(texture->Width),
                                  static_cast<uint16_t>(texture->Height),
                                  false,
                                  1,
                                  format,
                                  BGFX_TEXTURE_NONE,
                                  nullptr);
        bgfx::updateTexture2D(
            handle,
            0,
            0,
            0,
            0,
            static_cast<uint16_t>(texture->Width),
            static_cast<uint16_t>(texture->Height),
            bgfx::copy(texture->GetPixels(), texture->GetSizeInBytes()));
        texture->SetTexID(ToImGui(handle));
        texture->SetStatus(ImTextureStatus_OK);
    } else if (texture->Status == ImTextureStatus_WantUpdates) {
        const bgfx::TextureHandle handle = ToBGFX(texture->GetTexID());
        for (const ImTextureRect& rect : texture->Updates) {
            const bgfx::Memory* memory = bgfx::alloc(rect.w * rect.h * bpp);
            for (int row = 0; row < rect.h; ++row) {
                memcpy(memory->data + row * rect.w * bpp,
                       texture->GetPixelsAt(rect.x, rect.y + row),
                       rect.w * bpp);
            }
            bgfx::updateTexture2D(
                handle, 0, 0, rect.x, rect.y, rect.w, rect.h, memory);
        }
        texture->SetStatus(ImTextureStatus_OK);
    } else if (texture->Status == ImTextureStatus_WantDestroy &&
               texture->UnusedFrames > 0) {
        DestroyTexture(texture);
    }
}

void ImGui_ImplBgfx::Shutdown() {
    if (m_imguiContext) {
        for (ImTextureData* texture : ImGui::GetPlatformIO().Textures) {
            if (texture->RefCount == 1) DestroyTexture(texture);
        }
    }
    if (m_shader) ShaderManager::UnloadShader(m_shader->id);
    m_shader = nullptr;
    if (m_imguiContext) {
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext(m_imguiContext);
        m_imguiContext = nullptr;
    }
}

void ImGui_ImplBgfx::NewFrame() {
    // Actually a pretty boring function since the renderer manages the bgfx
    // view data
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGui_ImplBgfx::EndFrame() { ImGui::EndFrame(); }

void ImGui_ImplBgfx::Render(ViewID viewID) {
    // Actually not a boring function (interrobang)
    static_assert(sizeof(ImDrawIdx) == 2);
    ImGui::Render();

    ImDrawData* drawData = ImGui::GetDrawData();

    // Texture requests (font atlas growth, etc.) must be honored even on
    // frames with nothing to draw.
    if (drawData && drawData->Textures) {
        for (ImTextureData* texture : *drawData->Textures) {
            if (texture->Status != ImTextureStatus_OK) UpdateTexture(texture);
        }
    }
    // bgfx errors when rendering 0 vertices, so we early out here.
    if (!drawData || drawData->TotalVtxCount == 0) {
        return;
    }

    float viewProjection[16];
    bx::mtxOrtho(viewProjection,
                 drawData->DisplayPos.x,
                 drawData->DisplayPos.x + drawData->DisplaySize.x,
                 drawData->DisplayPos.y + drawData->DisplaySize.y,
                 drawData->DisplayPos.y,
                 0.0f,
                 1000.0f,
                 0.0f,
                 bgfx::getCaps()->homogeneousDepth);
    bgfx::setViewTransform(viewID, nullptr, viewProjection);

    // if there are not enough transient buffers available, we early out
    if (bgfx::getAvailTransientVertexBuffer(drawData->TotalVtxCount, m_layout) <
            drawData->TotalVtxCount ||
        bgfx::getAvailTransientIndexBuffer(drawData->TotalIdxCount,
                                           sizeof(ImDrawIdx) == 4) <
            drawData->TotalIdxCount) {
        return;
    }

    bgfx::TransientVertexBuffer vb;
    bgfx::TransientIndexBuffer  ib;
    bgfx::allocTransientVertexBuffer(&vb, drawData->TotalVtxCount, m_layout);
    bgfx::allocTransientIndexBuffer(
        &ib, drawData->TotalIdxCount, sizeof(ImDrawIdx) == 4);

    uint64_t state = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A |
                     BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA,
                                           BGFX_STATE_BLEND_INV_SRC_ALPHA);

    uint32_t vertexOffset = 0;
    uint32_t indexOffset  = 0;

    for (int i = 0; i < drawData->CmdListsCount; i++) {
        const ImDrawList* cmdList = drawData->CmdLists[i];

        memcpy(vb.data + vertexOffset * sizeof(ImDrawVert),
               cmdList->VtxBuffer.Data,
               cmdList->VtxBuffer.Size * sizeof(ImDrawVert));
        memcpy(ib.data + indexOffset * sizeof(ImDrawIdx),
               cmdList->IdxBuffer.Data,
               cmdList->IdxBuffer.Size * sizeof(ImDrawIdx));

        for (const ImDrawCmd& cmd : cmdList->CmdBuffer) {
            if (cmd.UserCallback) {
                if (cmd.UserCallback == ImDrawCallback_ResetRenderState) {
                    bgfx::setState(state);
                } else {
                    cmd.UserCallback(cmdList, &cmd);
                }
                continue;
            }

            bgfx::setVertexBuffer(0,
                                  &vb,
                                  vertexOffset + cmd.VtxOffset,
                                  cmdList->VtxBuffer.Size - cmd.VtxOffset);

            bgfx::setIndexBuffer(
                &ib, indexOffset + cmd.IdxOffset, cmd.ElemCount);

            int x = static_cast<int>((cmd.ClipRect.x - drawData->DisplayPos.x) *
                                     drawData->FramebufferScale.x);

            int y = static_cast<int>((cmd.ClipRect.y - drawData->DisplayPos.y) *
                                     drawData->FramebufferScale.y);

            int w = static_cast<int>((cmd.ClipRect.z - cmd.ClipRect.x) *
                                     drawData->FramebufferScale.x);

            int h = static_cast<int>((cmd.ClipRect.w - cmd.ClipRect.y) *
                                     drawData->FramebufferScale.y);

            bgfx::setScissor(static_cast<uint16_t>(x),
                             static_cast<uint16_t>(y),
                             static_cast<uint16_t>(w),
                             static_cast<uint16_t>(h));

            bgfx::TextureHandle tex = ToBGFX(cmd.GetTexID());

            bgfx::setTexture(0,
                             m_shader->m_textureParams[0].handle,
                             tex,
                             BGFX_SAMPLER_MAG_POINT | BGFX_SAMPLER_MIN_POINT);
            bgfx::setState(state);
            bgfx::submit(viewID, m_shader->GetProgram());
        }

        vertexOffset += cmdList->VtxBuffer.Size;
        indexOffset += cmdList->IdxBuffer.Size;
    }
}

void ImGui_ImplBgfx::HandleEvent(SDL_Event* event) {
    if (!event || !m_imguiContext) return;
    ImGui_ImplSDL3_ProcessEvent(event);
}

bool ImGui_ImplBgfx::WantCaptureMouse() {
    if (!m_imguiContext) return false;
    ImGuiIO& io = ::ImGui::GetIO();
    return io.WantCaptureMouse;
}

bool ImGui_ImplBgfx::WantCaptureKeyboard() {
    if (!m_imguiContext) return false;
    ImGuiIO& io = ::ImGui::GetIO();
    return io.WantCaptureKeyboard;
}

[[nodiscard]] bgfx::TextureHandle
ImGui_ImplBgfx::LoadTex(const std::string& bundlePath,
                        const std::string& textureName) {
    return Syngine::LoadTextureFromBundle(bundlePath.c_str(),
                                          textureName.c_str());
}

} // namespace Syngine::UI::Debug
