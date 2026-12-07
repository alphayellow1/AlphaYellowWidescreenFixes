#include "..\..\common\FixBase.hpp"
#include <d3d8.h>

extern "C" HRESULT __stdcall PearlScaleUICopyRects(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface, const RECT* sourceRects, UINT rectangleCount,
    IDirect3DSurface8* destinationSurface, const POINT* destinationPoints);

class PearlHarborDefendTheFleetFix final : public FixBase
{
public:
    explicit PearlHarborDefendTheFleetFix(HMODULE selfModule) : FixBase(selfModule)
    {
        s_instance_ = this;
    }

    ~PearlHarborDefendTheFleetFix() override
    {
        ReleaseUICache();

        if (s_instance_ == this)
        {
            s_instance_ = nullptr;
        }
    }

    static HRESULT __stdcall DispatchScaleUICopyRects(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface, const RECT* sourceRects, UINT rectangleCount,
        IDirect3DSurface8* destinationSurface, const POINT* destinationPoints)
    {
        return ScaleUICopyRects(device, sourceSurface, sourceRects, rectangleCount, destinationSurface, destinationPoints);
    }

protected:
    const char* FixName() const override
    {
        return "PearlHarborDefendTheFleetWidescreenFix";
    }

    const char* FixVersion() const override
    {
        return "1.0";
    }

    const char* TargetName() const override
    {
        return "Pearl Harbor: Defend the Fleet";
    }

    InitMode GetInitMode() const override
    {
        // return InitMode::Direct;
        return InitMode::WorkerThread;
        // return InitMode::ExportedOnly;
    }

    bool IsCompatibleExecutable(const std::string& exeName) const override
    {
        return Util::stringcmp_caseless(exeName, "Pearl.exe");
    }

    void ParseFixConfig(inipp::Ini<char>& ini) override
    {
        inipp::get_value(ini.sections["Settings"], "Width", m_newResX);
        inipp::get_value(ini.sections["Settings"], "Height", m_newResY);
        inipp::get_value(ini.sections["Settings"], "UnzoomedFOVFactor", m_unzoomedFovFactor);
        inipp::get_value(ini.sections["Settings"], "ZoomedFOVFactor", m_zoomedFovFactor);
        inipp::get_value(ini.sections["Settings"], "SkipIntroImages", m_skipIntroImages);

        FallbackToDesktopResolution(m_newResX, m_newResY);

        spdlog_confparse(m_newResX);
        spdlog_confparse(m_newResY);
        spdlog_confparse(m_unzoomedFovFactor);
        spdlog_confparse(m_zoomedFovFactor);
        spdlog_confparse(m_skipIntroImages);
    }

    void ApplyFix() override
    {
        m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
        m_aspectRatioScale = m_newAspectRatio / m_oldAspectRatio;

        m_resolutionScansResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B 55 ?? 52 E8 ?? ?? ?? ?? 89 45",
        "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 25", "C7 40 ?? ?? ?? ?? ?? 8B 4D ?? C7 41 ?? ?? ?? ?? ?? 8B 55 ?? C7 42 ?? ?? ?? ?? ?? 8B 45 ?? C7 80",
        "C7 41 ?? ?? ?? ?? ?? 8B 55 ?? C7 42 ?? ?? ?? ?? ?? 8B 45 ?? C7 40 ?? ?? ?? ?? ?? 8B 45");
        if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
        {
            spdlog::info("Window Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Window] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Renderer Init Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[RendererInit] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Window Render Defaults Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[WindowRenderDefaults] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Screen-to-space Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ScreenToSpace] - reinterpret_cast<std::uint8_t*>(ExeModule()));

            Memory::Write(m_resolutionScansResult[Window] + 6, m_newResX);
            Memory::Write(m_resolutionScansResult[Window] + 1, m_newResY);
            Memory::Write(m_resolutionScansResult[RendererInit] + 6, m_newResX);
            Memory::Write(m_resolutionScansResult[RendererInit] + 1, m_newResY);
            Memory::Write(m_resolutionScansResult[WindowRenderDefaults] + 3, m_newResX);
            Memory::Write(m_resolutionScansResult[WindowRenderDefaults] + 13, m_newResY);
            Memory::Write(m_resolutionScansResult[ScreenToSpace] + 3, m_newResX);
            Memory::Write(m_resolutionScansResult[ScreenToSpace] + 23, m_newResY);
        }

        m_aspectRatioScanResult = Memory::PatternScan(ExeModule(), "8B 8D ?? ?? ?? ?? 51 8B 55 ?? 8B 82 ?? ?? ?? ?? 50 8D 8D");
        if (m_aspectRatioScanResult)
        {
            spdlog::info("Aspect Ratio Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScanResult - reinterpret_cast<std::uint8_t*>(ExeModule()));

            Memory::WriteNOPs(m_aspectRatioScanResult, 6);

            m_aspectRatioHook = safetyhook::create_mid(m_aspectRatioScanResult, [](SafetyHookContext& ctx)
            {
                ctx.ecx = std::bit_cast<std::uintptr_t>(s_instance_->m_newAspectRatio);
            });
        }
        else
        {
			spdlog::info("Failed to locate aspect ratio instruction memory address.");
			return;
        }

        m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "C7 81 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? 8B 55", "DC 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 75 ?? 8B 4D ?? C7 81",
        "C7 80 ?? ?? ?? ?? ?? ?? ?? ?? 8B 4D ?? C7 81 ?? ?? ?? ?? ?? ?? ?? ?? 8B 4D ?? 81 C1 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 4D", "D8 98 ?? ?? ?? ?? DF E0", "8B 82 ?? ?? ?? ?? 89 81 ?? ?? ?? ?? E8");
        if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
        {
            spdlog::info("Unzoomed FOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Unzoomed1] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Unzoomed FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Unzoomed2] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Unzoomed FOV Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Unzoomed3] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Zoomed FOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Zoomed1] - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Zoomed FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Zoomed2] - reinterpret_cast<std::uint8_t*>(ExeModule()));

            Memory::WriteNOPs(m_cameraFOVScansResult[Unzoomed1], 10);

            m_unzoomedFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[Unzoomed1], [](SafetyHookContext& ctx)
            {
                *reinterpret_cast<float*>(ctx.ecx + 0x184) = m_fOriginalUnzoomedFOV * s_instance_->m_unzoomedFovFactor;
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[Unzoomed2], 6);

            m_unzoomedFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[Unzoomed2], [](SafetyHookContext&)
            {
                FPU::FCOMP(m_dOriginalUnzoomedFOV * static_cast<double>(s_instance_->m_unzoomedFovFactor));
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[Unzoomed3], 10);

            m_unzoomedFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[Unzoomed3], [](SafetyHookContext& ctx)
            {
                *reinterpret_cast<float*>(ctx.eax + 0x184) = m_fOriginalUnzoomedFOV * s_instance_->m_unzoomedFovFactor;
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[Zoomed1], 6);

            m_zoomedFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[Zoomed1], [](SafetyHookContext& ctx)
            {
                float& currentZoomedFOV = *reinterpret_cast<float*>(ctx.eax + 0x44B0);
                s_instance_->m_newZoomedFOV1 = currentZoomedFOV / s_instance_->m_zoomedFovFactor;
                FPU::FCOMP(s_instance_->m_newZoomedFOV1);
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[Zoomed2], 6);

            m_zoomedFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[Zoomed2], [](SafetyHookContext& ctx)
            {
                ctx.eax = std::bit_cast<std::uintptr_t>(s_instance_->m_newZoomedFOV1);
            });
        }

        m_uiScaleScanResult = Memory::PatternScan(ExeModule(), "8B 45 ?? 8B 08 8B 55 ?? 52 FF 51 70 3B F4 E8 ?? ?? ?? ??");
        if (m_uiScaleScanResult)
        {
            auto* callSite = m_uiScaleScanResult + 9;

            if (callSite[0] != 0xFF || callSite[1] != 0x51 || callSite[2] != 0x70 || callSite[3] != 0x3B || callSite[4] != 0xF4 || callSite[5] != 0xE8)
            {
                return;
            }

            auto* rtcCheckCall = callSite + 5;

            const auto patchResult = Memory::PatchCALL(callSite, reinterpret_cast<std::uint8_t*>(&::PearlScaleUICopyRects));

            if (!patchResult.has_value())
            {
                return;
            }

            m_uiCopyRectsCall = callSite;
            m_uiCopyRectsOriginalBytes = patchResult.value();

            Memory::WriteNOPs(rtcCheckCall, 5);

            m_uiRtcCheckAddress = rtcCheckCall;
        }

        m_cursorCoordinatesScanResult = Memory::PatternScan(ExeModule(), "8B 45 ?? 8B 4D ?? 8B 91 ?? ?? ?? ?? 89 90 ?? ?? ?? ?? 8B 45 ?? 8B 4D ?? 8B 91 ?? ?? ?? ?? 89 90 ?? ?? ?? ?? A1");
		if (m_cursorCoordinatesScanResult)
		{
            auto* hookAddress = m_cursorCoordinatesScanResult + 0x24;

            if (hookAddress[0] != 0xA1)
            {
                return;
            }

            m_startupStateAddress = *reinterpret_cast<std::uint32_t*>(hookAddress + 1);

            spdlog::info("Centered UI cursor hook: Address is {:s}+{:x}.", ExeName().c_str(), hookAddress - reinterpret_cast<std::uint8_t*>(ExeModule()));
            spdlog::info("Startup UI state variable: Address is {:s}+{:x}.", ExeName().c_str(), reinterpret_cast<std::uint8_t*>(m_startupStateAddress) - reinterpret_cast<std::uint8_t*>(ExeModule()));

            m_centeredUICursorHook = safetyhook::create_mid(m_cursorCoordinatesScanResult + 0x24, [](SafetyHookContext& ctx)
            {
                auto* instance = s_instance_;

                if (!instance)
                {
                    return;
                }

                if (instance->m_skipIntroImages && !instance->m_startupImagesSkipped && instance->m_startupStateAddress)
                {
                    auto& uiState = *reinterpret_cast<std::uint32_t*>(instance->m_startupStateAddress);

                    if (uiState == 1 || uiState == 2)
                    {
                        uiState = 3;
                        instance->m_startupImagesSkipped = true;
                    }
                }

                const auto uiManager = *reinterpret_cast<std::uintptr_t*>(ctx.ebp - 0x10);

                if (!uiManager)
                {
                    return;
                }

                float& cursorX = *reinterpret_cast<float*>(uiManager + 0xB4);
                float& cursorY = *reinterpret_cast<float*>(uiManager + 0xB8);
                const float outputWidth = static_cast<float>(instance->m_newResX);
                const float outputHeight = static_cast<float>(instance->m_newResY);

                if (outputWidth <= 0.0f || outputHeight <= 0.0f)
                {
                    return;
                }

                const float uiScale = std::min(outputWidth / m_originalUIWidth, outputHeight / m_originalUIHeight);

                if (uiScale <= 0.0f)
                {
                    return;
                }

                const float scaledUIWidth = m_originalUIWidth * uiScale;
                const float scaledUIHeight = m_originalUIHeight * uiScale;
                const float offsetX = (outputWidth - scaledUIWidth) * 0.5f;
                const float offsetY = (outputHeight - scaledUIHeight) * 0.5f;
                const float physicalX = cursorX * outputWidth;
                const float physicalY = cursorY * outputHeight;
                
                cursorX = (physicalX - offsetX) / scaledUIWidth;
                cursorY = (physicalY - offsetY) / scaledUIHeight;
            });
		}        
    }

private:
    std::vector<std::uint8_t*> m_resolutionScansResult{};
    std::uint8_t* m_aspectRatioScanResult = nullptr;
    std::vector<std::uint8_t*> m_cameraFOVScansResult{};
    std::uint8_t* m_uiScaleScanResult = nullptr;
    std::uint8_t* m_cursorCoordinatesScanResult = nullptr;

    SafetyHookMid m_aspectRatioHook{};
    SafetyHookMid m_unzoomedFOV1Hook{};
    SafetyHookMid m_unzoomedFOV2Hook{};
    SafetyHookMid m_unzoomedFOV3Hook{};
    SafetyHookMid m_zoomedFOV1Hook{};
    SafetyHookMid m_zoomedFOV2Hook{};
    SafetyHookMid m_centeredUICursorHook{};
    SafetyHookMid m_skipStartupImagesHook{};

    static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
    static constexpr float m_fOriginalUnzoomedFOV = 1.0f;
    static constexpr double m_dOriginalUnzoomedFOV = 1.0;

    static constexpr float m_originalUIWidth = 640.0f;
    static constexpr float m_originalUIHeight = 480.0f;

    float m_unzoomedFovFactor = 1.0f;
    float m_zoomedFovFactor = 1.0f;
    float m_newZoomedFOV1 = 1.0f;

    bool m_startupImagesSkipped = false;
    bool m_skipIntroImages = false;    

    enum ResolutionInstructionsIndex
    {
        Window,
        RendererInit,
        WindowRenderDefaults,
        ScreenToSpace
    };

    enum CameraFOVInstructionsIndex
    {
        Unzoomed1,
        Unzoomed2,
        Unzoomed3,
        Zoomed1,
        Zoomed2
    };

    struct UIVertex
    {
        float x;
        float y;
        float z;
        float rhw;
        D3DCOLOR color;
        float u;
        float v;
    };

    static constexpr DWORD kUIVertexFVF = D3DFVF_XYZRHW | D3DFVF_DIFFUSE | D3DFVF_TEX1;

    struct CachedUITexture
    {
        IDirect3DTexture8* texture = nullptr;
        UINT width = 0;
        UINT height = 0;
    };

    using CopyRectsFn = HRESULT(__stdcall*)(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface,
        const RECT* sourceRects, UINT rectangleCount, IDirect3DSurface8* destinationSurface, const POINT* destinationPoints);

    static HRESULT __stdcall ScaleUICopyRects(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface, const RECT* sourceRects, UINT rectangleCount,
        IDirect3DSurface8* destinationSurface, const POINT* destinationPoints)
    {
        auto* instance = s_instance_;

        if (!instance || !device)
        {
            return D3DERR_INVALIDCALL;
        }

        instance->CaptureOriginalCopyRects(device);

        if (!instance->m_originalCopyRects)
        {
            return D3DERR_INVALIDCALL;
        }

        if (!sourceSurface || !destinationSurface || !sourceRects || !destinationPoints || rectangleCount != 1)
        {
            return instance->m_originalCopyRects(device, sourceSurface, sourceRects, rectangleCount, destinationSurface, destinationPoints);
        }

        return instance->DrawScaledUISurface(device, sourceSurface, sourceRects[0], destinationSurface, destinationPoints[0]);
    }

    void CaptureOriginalCopyRects(IDirect3DDevice8* device)
    {
        if (m_originalCopyRects || !device)
        {
            return;
        }

        auto*** object = reinterpret_cast<void***>(device);

        if (!object || !*object)
        {
            return;
        }

        m_originalCopyRects = reinterpret_cast<CopyRectsFn>((*object)[28]);
    }

    CachedUITexture* GetOrCreateUITexture(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface)
    {
        const auto existing = m_uiTextureCache.find(sourceSurface);

        if (existing != m_uiTextureCache.end())
        {
            return &existing->second;
        }

        if (!m_originalCopyRects)
        {
            return nullptr;
        }

        D3DSURFACE_DESC sourceDesc{};

        HRESULT result = sourceSurface->GetDesc(&sourceDesc);

        if (FAILED(result) || sourceDesc.Width == 0 || sourceDesc.Height == 0)
        {
            return nullptr;
        }

        IDirect3DTexture8* texture = nullptr;

        result = device->CreateTexture(sourceDesc.Width, sourceDesc.Height, 1, 0, sourceDesc.Format, D3DPOOL_DEFAULT, &texture);

        if (FAILED(result) || !texture)
        {
            return nullptr;
        }

        IDirect3DSurface8* textureSurface = nullptr;

        result = texture->GetSurfaceLevel(0, &textureSurface);

        if (FAILED(result) || !textureSurface)
        {
            texture->Release();
            return nullptr;
        }

        result = m_originalCopyRects(device, sourceSurface, nullptr, 0, textureSurface, nullptr);

        textureSurface->Release();

        if (FAILED(result))
        {
            texture->Release();
            return nullptr;
        }

        CachedUITexture cached{};
        cached.texture = texture;
        cached.width = sourceDesc.Width;
        cached.height = sourceDesc.Height;

        const auto [iterator, inserted] = m_uiTextureCache.emplace(sourceSurface, cached);

        if (!inserted)
        {
            texture->Release();
        }

        return &iterator->second;
    }

    HRESULT DrawScaledUISurface(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface, const RECT& sourceRect, IDirect3DSurface8* destinationSurface, const POINT& destinationPoint)
    {
        CaptureOriginalCopyRects(device);

        if (!m_originalCopyRects)
        {
            return D3DERR_INVALIDCALL;
        }

        const LONG sourceWidthInt = sourceRect.right - sourceRect.left;
        const LONG sourceHeightInt = sourceRect.bottom - sourceRect.top;

        if (sourceWidthInt <= 0 || sourceHeightInt <= 0)
        {
            return m_originalCopyRects(device, sourceSurface, &sourceRect, 1, destinationSurface, &destinationPoint);
        }

        CachedUITexture* cached = GetOrCreateUITexture(device, sourceSurface);

        if (!cached || !cached->texture)
        {
            return m_originalCopyRects(device, sourceSurface, &sourceRect, 1, destinationSurface, &destinationPoint);
        }

        const float outputWidth = static_cast<float>(m_newResX);
        const float outputHeight = static_cast<float>(m_newResY);
        const float scaleX = outputWidth / m_originalUIWidth;
        const float scaleY = outputHeight / m_originalUIHeight;

        const float uiScale = std::min(scaleX, scaleY);
        const float scaledUIWidth = m_originalUIWidth * uiScale;
        const float scaledUIHeight = m_originalUIHeight * uiScale;
        const float offsetX = (outputWidth - scaledUIWidth) * 0.5f;
        const float offsetY = (outputHeight - scaledUIHeight) * 0.5f;
        const float left = offsetX + static_cast<float>(destinationPoint.x) * uiScale - 0.5f;
        const float top = offsetY + static_cast<float>(destinationPoint.y) * uiScale - 0.5f;

        const float sourceWidth = static_cast<float>(sourceWidthInt);
        const float sourceHeight = static_cast<float>(sourceHeightInt);
        const float right = left + sourceWidth * uiScale;
        const float bottom = top + sourceHeight * uiScale;
        const float textureWidth = static_cast<float>(cached->width);
        const float textureHeight = static_cast<float>(cached->height);

        if (textureWidth <= 0.0f || textureHeight <= 0.0f)
        {
            return D3DERR_INVALIDCALL;
        }

        const float u0 = static_cast<float>(sourceRect.left) / textureWidth;
        const float v0 = static_cast<float>(sourceRect.top) / textureHeight;
        const float u1 = static_cast<float>(sourceRect.right) / textureWidth;
        const float v1 = static_cast<float>(sourceRect.bottom) / textureHeight;

        const UIVertex vertices[4] =
        {
            { left, top, 0.0f, 1.0f, 0xFFFFFFFF, u0, v0 },
            { right, top, 0.0f, 1.0f, 0xFFFFFFFF, u1, v0 },
            { left, bottom, 0.0f, 1.0f, 0xFFFFFFFF, u0, v1 },
            { right, bottom, 0.0f, 1.0f, 0xFFFFFFFF, u1, v1 }
        };

        IDirect3DSurface8* previousRenderTarget = nullptr;
        IDirect3DSurface8* previousDepthStencil = nullptr;

        HRESULT result = device->GetRenderTarget(&previousRenderTarget);

        if (FAILED(result) || !previousRenderTarget)
        {
            return m_originalCopyRects(device, sourceSurface, &sourceRect, 1, destinationSurface, &destinationPoint);
        }

        device->GetDepthStencilSurface(&previousDepthStencil);

        const bool targetChanged = previousRenderTarget != destinationSurface;

        if (targetChanged)
        {
            result = device->SetRenderTarget(destinationSurface, nullptr);

            if (FAILED(result))
            {
                if (previousDepthStencil)
                {
                    previousDepthStencil->Release();
                }

                previousRenderTarget->Release();

                return m_originalCopyRects(device, sourceSurface, &sourceRect, 1, destinationSurface, &destinationPoint);
            }
        }

        const HRESULT beginSceneResult = device->BeginScene();

        const bool beganScene = SUCCEEDED(beginSceneResult);

        IDirect3DBaseTexture8* oldTexture = nullptr;
        DWORD oldVertexShader = 0;

        DWORD oldAlphaBlend = FALSE;
        DWORD oldSourceBlend = D3DBLEND_ONE;
        DWORD oldDestinationBlend = D3DBLEND_ZERO;
        DWORD oldZEnable = D3DZB_FALSE;
        DWORD oldZWriteEnable = FALSE;
        DWORD oldCullMode = D3DCULL_NONE;
        DWORD oldLighting = FALSE;

        DWORD oldColorOp = D3DTOP_DISABLE;
        DWORD oldColorArg1 = D3DTA_TEXTURE;
        DWORD oldColorArg2 = D3DTA_CURRENT;
        DWORD oldAlphaOp = D3DTOP_DISABLE;
        DWORD oldAlphaArg1 = D3DTA_TEXTURE;
        DWORD oldAlphaArg2 = D3DTA_CURRENT;
        DWORD oldMinFilter = D3DTEXF_POINT;
        DWORD oldMagFilter = D3DTEXF_POINT;

        device->GetTexture(0, &oldTexture);
        device->GetVertexShader(&oldVertexShader);
        device->GetRenderState(D3DRS_ALPHABLENDENABLE, &oldAlphaBlend);
        device->GetRenderState(D3DRS_SRCBLEND, &oldSourceBlend);
        device->GetRenderState(D3DRS_DESTBLEND, &oldDestinationBlend);
        device->GetRenderState(D3DRS_ZENABLE, &oldZEnable);
        device->GetRenderState(D3DRS_ZWRITEENABLE, &oldZWriteEnable);
        device->GetRenderState(D3DRS_CULLMODE, &oldCullMode);
        device->GetRenderState(D3DRS_LIGHTING, &oldLighting);
        device->GetTextureStageState(0, D3DTSS_COLOROP, &oldColorOp);
        device->GetTextureStageState(0, D3DTSS_COLORARG1, &oldColorArg1);
        device->GetTextureStageState(0, D3DTSS_COLORARG2, &oldColorArg2);
        device->GetTextureStageState(0, D3DTSS_ALPHAOP, &oldAlphaOp);
        device->GetTextureStageState(0, D3DTSS_ALPHAARG1, &oldAlphaArg1);
        device->GetTextureStageState(0, D3DTSS_ALPHAARG2, &oldAlphaArg2);
        device->GetTextureStageState(0, D3DTSS_MINFILTER, &oldMinFilter);
        device->GetTextureStageState(0, D3DTSS_MAGFILTER, &oldMagFilter);
        device->SetTexture(0, cached->texture);
        device->SetVertexShader(kUIVertexFVF);
        device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_LIGHTING, FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_COLORARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG2, D3DTA_DIFFUSE);
        device->SetTextureStageState(0, D3DTSS_MINFILTER, D3DTEXF_POINT);
        device->SetTextureStageState(0, D3DTSS_MAGFILTER, D3DTEXF_POINT);

        result = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(UIVertex));

        device->SetTextureStageState(0, D3DTSS_COLOROP, oldColorOp);
        device->SetTextureStageState(0, D3DTSS_COLORARG1, oldColorArg1);
        device->SetTextureStageState(0, D3DTSS_COLORARG2, oldColorArg2);
        device->SetTextureStageState(0, D3DTSS_ALPHAOP, oldAlphaOp);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG1, oldAlphaArg1);
        device->SetTextureStageState(0, D3DTSS_ALPHAARG2, oldAlphaArg2);
        device->SetTextureStageState(0, D3DTSS_MINFILTER, oldMinFilter);
        device->SetTextureStageState(0, D3DTSS_MAGFILTER, oldMagFilter);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, oldAlphaBlend);
        device->SetRenderState(D3DRS_SRCBLEND, oldSourceBlend);
        device->SetRenderState(D3DRS_DESTBLEND, oldDestinationBlend);
        device->SetRenderState(D3DRS_ZENABLE, oldZEnable);
        device->SetRenderState(D3DRS_ZWRITEENABLE, oldZWriteEnable);
        device->SetRenderState(D3DRS_CULLMODE, oldCullMode);
        device->SetRenderState(D3DRS_LIGHTING, oldLighting);
        device->SetTexture(0, oldTexture);
        device->SetVertexShader(oldVertexShader);

        if (oldTexture)
        {
            oldTexture->Release();
        }

        if (beganScene)
        {
            device->EndScene();
        }

        if (targetChanged)
        {
            const HRESULT restoreResult = device->SetRenderTarget(previousRenderTarget, previousDepthStencil);
        }

        if (previousDepthStencil)
        {
            previousDepthStencil->Release();
        }

        previousRenderTarget->Release();

        if (FAILED(result))
        {
            static bool loggedDrawFailure = false;

            if (!loggedDrawFailure)
            {
                loggedDrawFailure = true;
            }
        }

        return result;
    }

    void ReleaseUICache()
    {
        for (auto& entry : m_uiTextureCache)
        {
            CachedUITexture& cached = entry.second;

            if (cached.texture)
            {
                cached.texture->Release();
                cached.texture = nullptr;
            }
        }

        m_uiTextureCache.clear();
    }

    std::uintptr_t m_startupStateAddress = 0;
    std::uint8_t* m_uiCopyRectsCall = nullptr;
    std::uint8_t* m_uiRtcCheckAddress = nullptr;
    std::vector<std::uint8_t> m_uiCopyRectsOriginalBytes{};
    CopyRectsFn m_originalCopyRects = nullptr;
    std::unordered_map<IDirect3DSurface8*, CachedUITexture> m_uiTextureCache{};

    inline static PearlHarborDefendTheFleetFix* s_instance_ = nullptr;
};

extern "C" HRESULT __stdcall PearlScaleUICopyRects(IDirect3DDevice8* device, IDirect3DSurface8* sourceSurface, const RECT* sourceRects, UINT rectangleCount,
    IDirect3DSurface8* destinationSurface, const POINT* destinationPoints)
{
    return PearlHarborDefendTheFleetFix::DispatchScaleUICopyRects(device, sourceSurface, sourceRects, rectangleCount, destinationSurface, destinationPoints);
}

static std::unique_ptr<PearlHarborDefendTheFleetFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
        case DLL_PROCESS_ATTACH:
        {
            DisableThreadLibraryCalls(hModule);
            g_fix = std::make_unique<PearlHarborDefendTheFleetFix>(hModule);
            g_fix->Start();
            break;
        }

        case DLL_PROCESS_DETACH:
        {
            g_fix->Shutdown();
            g_fix.reset();
            break;
        }

        case DLL_THREAD_ATTACH:
        case DLL_THREAD_DETACH:
        default:
            break;
    }

    return TRUE;
}