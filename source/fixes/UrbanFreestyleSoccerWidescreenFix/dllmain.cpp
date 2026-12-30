#include "..\..\common\FixBase.hpp"

class UrbanFreestyleSoccerFix final : public FixBase
{
public:
    explicit UrbanFreestyleSoccerFix(HMODULE selfModule) : FixBase(selfModule)
    {
        s_instance_ = this;
    }

    ~UrbanFreestyleSoccerFix() override
    {
        if (s_instance_ == this)
        {
            s_instance_ = nullptr;
        }
    }

protected:
    const char* FixName() const override
    {
        return "UrbanFreestyleSoccerWidescreenFix";
    }

    const char* FixVersion() const override
    {
        return "1.4";
    }

    const char* TargetName() const override
    {
        return "Urban Freestyle Soccer";
    }

    InitMode GetInitMode() const override
    { 
        return InitMode::WorkerThread;
    }

    bool IsCompatibleExecutable(const std::string& exeName) const override
    {
        return Util::stringcmp_caseless(exeName, "PlayUFS.exe");
    }

    void ParseFixConfig(inipp::Ini<char>& ini) override
    {
        inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
        inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
        inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
        inipp::get_value(ini.sections["Settings"], "DisableDemoMode", m_disableDemoMode);        
        spdlog_confparse(m_fovFactor);
        spdlog_confparse(m_runMultipleInstances);
        spdlog_confparse(m_skipIntroVideos);
        spdlog_confparse(m_disableDemoMode);
    }

    void ApplyFix() override
    {
        m_resolutionScansResult = Memory::PatternScan(ExeModule(), "C7 06 ?? ?? ?? ?? 8B 87 ?? ?? ?? ?? 83 C4", "E8 ?? ?? ?? ?? 8B D8 33 D2",
        "8B 82 ?? ?? ?? ?? 6A ?? 8D 4C 24", "56 81 C9 ?? ?? ?? ?? 57", "52 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 4C 24", "8B 88 ?? ?? ?? ?? 33 DB 83 F9",
        "89 96 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 85 C0 0F 85 ?? ?? ?? ?? C7 86", "0F B7 15 ?? ?? ?? ?? 66 8B 35", "C6 05 ?? ?? ?? ?? ?? 8A 0D",
        "66 C7 05 ?? ?? ?? ?? ?? ?? 66 C7 05");
        if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
        {
            spdlog::info("Resolution Menu Reset Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMenuReset] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Enumeration Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionEnumeration] + 5 - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Menu Populate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMenuPopulate] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Draw Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionDraw] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Measure Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMeasure] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Apply Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionApply] + 6 - (std::uint8_t*)ExeModule());
            spdlog::info("Refresh Rate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[RefreshRate] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Dimensions Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionDimensions] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Index Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionIndex] - (std::uint8_t*)ExeModule());
            spdlog::info("Default Resolution Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[DefaultResolution] - (std::uint8_t*)ExeModule());

            config = *reinterpret_cast<std::uint8_t**>(m_resolutionScansResult[ResolutionDimensions] + 3);
            savedIndex = *reinterpret_cast<std::uint8_t**>(m_resolutionScansResult[ResolutionIndex] + 2);
            getModes = reinterpret_cast<GetModes>(m_resolutionScansResult[ResolutionEnumeration] + 5 + *reinterpret_cast<std::int32_t*>(m_resolutionScansResult[ResolutionEnumeration] + 1));

            m_resolutionResetHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMenuReset], [](SafetyHookContext& ctx)
            {
                OnResolutionMenuReset(ctx);
            });

            m_resolutionEnumerationHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionEnumeration] + 5, [](SafetyHookContext& ctx)
            {
                OnResolutionEnumeration(ctx);
            });

            m_resolutionPopulateHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMenuPopulate], [](SafetyHookContext& ctx)
            {
                OnResolutionMenuPopulate(ctx);
            });

            m_resolutionDrawHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionDraw], [](SafetyHookContext& ctx)
            {
                OnResolutionDraw(ctx);
            });

            m_resolutionMeasureHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMeasure], [](SafetyHookContext& ctx)
            {
                OnResolutionMeasure(ctx);
            });

            m_resolutionApplyHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionApply] + 6, [](SafetyHookContext& ctx)
            {
                OnResolutionApply(ctx);
            });

            m_refreshRateHook = safetyhook::create_mid(m_resolutionScansResult[RefreshRate], [](SafetyHookContext& ctx)
            {
                OnRefreshRate(ctx);
            });

            Memory::WriteNOPs(m_resolutionScansResult[DefaultResolution], 18);

            m_defaultResolutionHook = safetyhook::create_mid(m_resolutionScansResult[DefaultResolution], [](SafetyHookContext& ctx)
            {
                if (!config)
                {
                   return;
                }

                const U w = Screen::GetDesktopResolutionWidth();
                const U h = Screen::GetDesktopResolutionHeight();

                *reinterpret_cast<std::uint16_t*>(config) = static_cast<std::uint16_t>(w);
                *reinterpret_cast<std::uint16_t*>(config + 2) = static_cast<std::uint16_t>(h);

                char* label = reinterpret_cast<char*>(config + 4);

                std::memset(label, 0, 20);
                std::snprintf(label, 20, "%ux%u", w, h);
            });
        }

        m_frontendScansResult = Memory::PatternScan(ExeModule(), "C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 83 C4 ?? 5F",
        "C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 8B CE", "D8 4C B4 ?? D8 44 24 ?? D9 54 24 ?? D9 05",
        "8D 44 24 ?? 68 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 6A ?? 68 ?? ?? ?? ?? E8", "6A 48 05 ?? ?? ?? ?? 50 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A 00 68", "83 7E ?? ?? 75 ?? E8 ?? ?? ?? ?? 83 7E",
        "51 56 E8 ?? ?? ?? ?? 8B 74 24", "8B 44 24 ?? 85 C0 74 ?? 8B 4C 24 ?? 83 F9 ?? 7E ?? 8B 54 24", "8D 4C 24 ?? 51 E8 ?? ?? ?? ?? 8B 55", "E8 ?? ?? ?? ?? 0F BF 46 ?? 03 F8",
        "D9 5C 24 ?? E8 ?? ?? ?? ?? 83 C4 ?? 5E 83 C4 ?? C3 90", "6A ?? 6A ?? 56 E8 ?? ?? ?? ?? 83 C4 ?? E8");
        if (Memory::AreAllSignaturesValid(m_frontendScansResult) == true)
        {
            spdlog::info("Frontend Mode 1 Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendMode1] + 32 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Mode 2 Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendMode2] + 32 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Border Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendBorder] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Startup Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendStartup] + 15 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Profile Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendProfile] + 18 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Black Borders Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendBlackBorders] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Get Screen Rectangle Function Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendGetScreenRect] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Draw Rectangle Function Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendDrawRectangle] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Clip Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenClip] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Tile Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenTile] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Renderer Return Address: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenRendererReturn] + 9 - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Caller Return Address: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenCallerReturn] + 10 - (std::uint8_t*)ExeModule());

            const auto pModeFunction1 = m_frontendScansResult[FrontendMode1] + 37 + *reinterpret_cast<std::int32_t*>(m_frontendScansResult[FrontendMode1] + 33);
            const auto pModeFunction2 = m_frontendScansResult[FrontendMode2] + 37 + *reinterpret_cast<std::int32_t*>(m_frontendScansResult[FrontendMode2] + 33);

            if (pModeFunction1 != pModeFunction2 || pModeFunction1 != (std::uint8_t*)ExeModule() + 0xBA150)
            {
                spdlog::error("Unexpected menu mode function.");
                return;
            }

            m_frontendMode1Hook = safetyhook::create_mid(m_frontendScansResult[FrontendMode1] + 32, [](SafetyHookContext& ctx)
            {
                OnMenuRequest(ctx);
            });

            m_frontendMode2Hook = safetyhook::create_mid(m_frontendScansResult[FrontendMode2] + 32, [](SafetyHookContext& ctx)
            {
                OnMenuRequest(ctx);
            });

            m_frontendStartupHook = safetyhook::create_mid(m_frontendScansResult[FrontendStartup] + 15, [](SafetyHookContext& ctx)
            {
                OnDefaultMode(ctx);
            });

            m_frontendProfileHook = safetyhook::create_mid(m_frontendScansResult[FrontendProfile] + 18, [](SafetyHookContext& ctx)
            {
                OnProfileLoaded(ctx);
            });

            Memory::WriteNOPs(m_frontendScansResult[FrontendBorder] + 4, 4);
            Memory::WriteNOPs(m_frontendScansResult[FrontendBorder] + 22, 4);

            m_getScreenRect = reinterpret_cast<GetScreenRectFn>(m_frontendScansResult[FrontendGetScreenRect]);
            m_drawRectangle = reinterpret_cast<DrawRectangleFn>(m_frontendScansResult[FrontendDrawRectangle]);

            m_frontendBlackBordersHook = safetyhook::create_mid(m_frontendScansResult[FrontendBlackBorders], [](SafetyHookContext& ctx)
            {
                if (*reinterpret_cast<std::uint32_t*>(ctx.esi + 0xC) == 0)
                {
                    s_instance_->DrawFrontendBlackBorders();
                }
            });

            m_legalScreenRendererReturn = reinterpret_cast<std::uintptr_t>(m_frontendScansResult[LegalScreenRendererReturn] + 9);
            m_legalScreenCallerReturn = reinterpret_cast<std::uintptr_t>(m_frontendScansResult[LegalScreenCallerReturn] + 10);

            m_legalScreenClipHook = safetyhook::create_mid(m_frontendScansResult[LegalScreenClip], [](SafetyHookContext& ctx)
            {
                if (!s_instance_->IsLegalScreen(ctx))
                {
                    return;
                }

                auto& rect = *reinterpret_cast<FrontendRect*>(ctx.esp + 0x20);

                s_instance_->ScaleLegalScreenRect(rect);
            });

            m_legalScreenTileHook = safetyhook::create_mid(m_frontendScansResult[LegalScreenTile], [](SafetyHookContext& ctx)
            {
                if (!s_instance_->IsLegalScreen(ctx))
                {
                   return;
                }

                auto* rect = *reinterpret_cast<FrontendRect**>(ctx.esp + 0x4);

                if (rect)
                {
                    s_instance_->ScaleLegalScreenRect(*rect);
                }
            });
        }

        m_fmvScanResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D9 E0");
        if (m_fmvScanResult)
        {
            spdlog::info("FMV Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_fmvScanResult - (std::uint8_t*)ExeModule());

            m_fmvOffsets = *reinterpret_cast<float**>(m_fmvScanResult + 36);
            m_fmvProjection = *reinterpret_cast<float**>(m_fmvScanResult + 49);

            m_fmvHook = safetyhook::create_mid(m_fmvScanResult, [](SafetyHookContext& ctx)
            {
                const float fVideoWidth = (float)*reinterpret_cast<std::uint32_t*>(ctx.esi + 0x184);
                const float fVideoHeight = (float)*reinterpret_cast<std::uint32_t*>(ctx.esi + 0x188);
                const float fDivisor = (float)*reinterpret_cast<std::int32_t*>(ctx.esi + 0x170);

                const float fScreenWidth = std::abs(s_instance_->m_fmvProjection[2]) * 2.0f;
                const float fScreenHeight = std::abs(s_instance_->m_fmvProjection[3]) * 2.0f;

                if (fVideoWidth <= 0.0f || fVideoHeight <= 0.0f || fDivisor <= 0.0f || fScreenWidth <= 0.0f || fScreenHeight <= 0.0f)
                {
                    return;
                }

                const float fNewVideoWidth = (std::min)(fScreenWidth, fScreenHeight * (4.0f / 3.0f));
                const float fNewVideoHeight = fNewVideoWidth / (4.0f / 3.0f);

                const float fScaleX = (fNewVideoWidth / fVideoWidth) * (fDivisor / 640.0f);
                const float fScaleY = (fNewVideoHeight / fVideoHeight) * (fDivisor / 640.0f);

                for (int i = 0; i < 4; i++)
                {
                    float& fCurrentX = *reinterpret_cast<float*>(ctx.ebp - 0x78 + i * 0x18);
                    float& fCurrentY = *reinterpret_cast<float*>(ctx.ebp - 0x74 + i * 0x18);

                    fCurrentX = (fCurrentX - 320.0f) * fScaleX - s_instance_->m_fmvOffsets[0] - s_instance_->m_fmvProjection[0];
                    fCurrentY = (fCurrentY - 240.0f) * fScaleY - s_instance_->m_fmvOffsets[1] - s_instance_->m_fmvProjection[1];
                }
            });
        }
        else
        {
            spdlog::error("Failed to locate FMV instruction memory address.");
            return;
        }

        m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "C7 86 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 86 ?? ?? ?? ?? ?? ?? ?? ?? 8B 83",
        "C7 05 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 05 ?? ?? ?? ?? ?? ?? ?? ?? A0");
        if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
        {
            spdlog::info("Aspect Ratio Instruction 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR1] - (std::uint8_t*)ExeModule());
            spdlog::info("Aspect Ratio Instruction 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR2] - (std::uint8_t*)ExeModule());

            Memory::WriteNOPs(m_aspectRatioScansResult[AR1], 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR1] + 12, 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR2], 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR2] + 12, 10);

            m_aspectRatioHook1 = safetyhook::create_mid(m_aspectRatioScansResult[AR1], [](SafetyHookContext& ctx)
            {
                s_instance_->AspectRatioMidHook(ctx.esi + 0xC4);
            });

            m_aspectRatioHook2 = safetyhook::create_mid(m_aspectRatioScansResult[AR1] + 12, [](SafetyHookContext& ctx)
            {
                s_instance_->AspectRatioMidHook(ctx.esi + 0xC4);
            });

            m_aspectRatioHook3 = safetyhook::create_mid(m_aspectRatioScansResult[AR2], [](SafetyHookContext& ctx)
            {
                s_instance_->AspectRatioMidHook((uintptr_t)s_instance_->ExeModule() + 0x2C73F4);
            });

            m_aspectRatioHook4 = safetyhook::create_mid(m_aspectRatioScansResult[AR2] + 12, [](SafetyHookContext& ctx)
            {
                s_instance_->AspectRatioMidHook((uintptr_t)s_instance_->ExeModule() + 0x2C73F4);
            });
        }

        m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "DB 87 ?? ?? ?? ?? D8 0D", "DB 86 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? DC 0D",
        "8B 91 C0 00 00 00 89 90 C0 00 00 00 8B 91 C4 00 00 00 89 90 C4 00 00 00");
        if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
        {
            spdlog::info("Camera FOV Instruction 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
            spdlog::info("Camera FOV Instruction 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
            spdlog::info("Camera FOV Instruction 3 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV3] - (std::uint8_t*)ExeModule());

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV1], 6);

            m_cameraFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.edi + 0xC0, FILD, ctx);
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV2], 6);

            m_cameraFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.esi + 0xC0, FILD, ctx);
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV3], 6);

            m_cameraFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV3], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.ecx + 0xC0, EDX, ctx);
            });
        }

        if (m_runMultipleInstances == true)
        {
            m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "75 ?? 50 FF 15 ?? ?? ?? ?? C7 05");
            if (m_multipleInstancesCheckScanResult)
            {
                spdlog::info("Multiple Instance Check Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

                Memory::PatchBytes(m_multipleInstancesCheckScanResult, "\xEB");
            }
            else
            {
                spdlog::error("Failed to locate multiple instance check instruction memory address.");
                return;
            }
        }

        if (m_skipIntroVideos == true)
        {
            m_skipIntroVideoScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A ?? 32 DB", "72 ?? E8 ?? ?? ?? ?? E8", "0F B6 44 24 ?? 83 E8",
            "E8 ?? ?? ?? ?? 6A ?? E8 ?? ?? ?? ?? 6A ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? 83 C4 ?? 5F");
            if (Memory::AreAllSignaturesValid(m_skipIntroVideoScansResult) == true)
            {
                spdlog::info("Acclaim Intro Video Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[AcclaimVid] - (std::uint8_t*)ExeModule());
                spdlog::info("Legal Screen Timer Check Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[LegalScreenTimerCheck] - (std::uint8_t*)ExeModule());
                spdlog::info("Gusto Games Image Fade/Loop Logic Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[GustoGamesLoop] - (std::uint8_t*)ExeModule());
                spdlog::info("UFIntro Video Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[UFIntro] - (std::uint8_t*)ExeModule());

                Memory::WriteNOPs(m_skipIntroVideoScansResult[AcclaimVid], 5);
                Memory::WriteNOPs(m_skipIntroVideoScansResult[LegalScreenTimerCheck], 2);
                Memory::PatchBytes(m_skipIntroVideoScansResult[GustoGamesLoop], "\xE9\xAC\x00\x00\x00");
                Memory::WriteNOPs(m_skipIntroVideoScansResult[UFIntro], 5);
            }
        }

        if (m_disableDemoMode == true)
        {
            m_demoModeScansResult = Memory::PatternScan(ExeModule(), "74 ?? 8B 4C 24 ?? 8A 44 24", "75 ?? E8 ?? ?? ?? ?? 89 1D");
            if (Memory::AreAllSignaturesValid(m_demoModeScansResult) == true)
            {
                spdlog::info("Title Screen Demo Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_demoModeScansResult[TitleScreenDemo] - (std::uint8_t*)ExeModule());
                spdlog::info("Main Menu Demo Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_demoModeScansResult[MainMenuDemo] - (std::uint8_t*)ExeModule());

                Memory::WriteNOPs(m_demoModeScansResult[TitleScreenDemo], 2);
                Memory::PatchBytes(m_demoModeScansResult[MainMenuDemo], "\xEB");
            }
        }
    }

private:
    bool m_runMultipleInstances = false;
    bool m_skipIntroVideos = false;
    bool m_disableDemoMode = false;

    SafetyHookMid m_resolutionResetHook{};
    SafetyHookMid m_resolutionEnumerationHook{};
    SafetyHookMid m_resolutionPopulateHook{};
    SafetyHookMid m_resolutionDrawHook{};
    SafetyHookMid m_resolutionMeasureHook{};
    SafetyHookMid m_resolutionApplyHook{};
    SafetyHookMid m_defaultResolutionHook{};
    SafetyHookMid m_refreshRateHook{};
    SafetyHookMid m_aspectRatioHook1{};
    SafetyHookMid m_aspectRatioHook2{};
    SafetyHookMid m_aspectRatioHook3{};
    SafetyHookMid m_aspectRatioHook4{};
    SafetyHookMid m_cameraFOV1Hook{};
    SafetyHookMid m_cameraFOV2Hook{};
    SafetyHookMid m_cameraFOV3Hook{};
    SafetyHookMid m_fmvHook{};
    SafetyHookMid m_frontendMode1Hook{};
    SafetyHookMid m_frontendMode2Hook{};
    SafetyHookMid m_frontendStartupHook{};
    SafetyHookMid m_frontendProfileHook{};
    SafetyHookMid m_frontendBlackBordersHook{};
    SafetyHookMid m_legalScreenClipHook{};
    SafetyHookMid m_legalScreenTileHook{};

    std::uintptr_t m_legalScreenRendererReturn{};
    std::uintptr_t m_legalScreenCallerReturn{};

    std::vector<uint8_t*> m_resolutionScansResult{};
    std::vector<uint8_t*> m_aspectRatioScansResult{};
    std::vector<uint8_t*> m_cameraFOVScansResult{};
    uint8_t* m_multipleInstancesCheckScanResult = nullptr;
    std::vector<uint8_t*> m_skipIntroVideoScansResult{};
    uint8_t* m_fmvScanResult = nullptr;
    std::vector<std::uint8_t*> m_frontendScansResult{};
    std::vector<std::uint8_t*> m_demoModeScansResult{};

    float* m_fmvOffsets{};
    float* m_fmvProjection{};

    int m_newCameraFOV = 0;

    enum ResolutionScans
    {
        ResolutionMenuReset,
        ResolutionEnumeration,
        ResolutionMenuPopulate,
        ResolutionDraw,
        ResolutionMeasure,
        ResolutionApply,
        RefreshRate,
        ResolutionDimensions,
        ResolutionIndex,
        DefaultResolution
    };

    enum AspectRatioInstructionsIndex
    {
        AR1,
        AR2
    };

    enum CameraFOVInstructionsIndex
    {
        FOV1,
        FOV2,
        FOV3
    };

    enum SkipIntroVideosInstructionsIndex
    {
        AcclaimVid,
        LegalScreenTimerCheck,
        GustoGamesLoop,
        UFIntro
    };

    enum DestInstruction
    {
        FILD,
        EDX
    };

    enum FrontendInstructionsIndex
    {
        FrontendMode1,
        FrontendMode2,
        FrontendBorder,
        FrontendStartup,
        FrontendProfile,
        FrontendBlackBorders,
        FrontendGetScreenRect,
        FrontendDrawRectangle,
        LegalScreenClip,
        LegalScreenTile,
        LegalScreenRendererReturn,
        LegalScreenCallerReturn
    };

    enum DemoModeInstructionsIndex
    {
        TitleScreenDemo,
        MainMenuDemo
    };

    void AspectRatioMidHook(uintptr_t address)
    {
        *reinterpret_cast<float*>(address) = m_newAspectRatio;
    }

    void CameraFOVMidHook(uintptr_t FOVAddress, DestInstruction destInstruction, SafetyHookContext& ctx)
    {
        int& iCurrentCameraFOV = Memory::ReadMem(FOVAddress);

        m_newCameraFOV = (int)(iCurrentCameraFOV * m_fovFactor);

        switch (destInstruction)
        {
            case FILD:
            {
                FPU::FILD(m_newCameraFOV);
                break;
            }

            case EDX:
            {
                ctx.edx = std::bit_cast<uintptr_t>(m_newCameraFOV);
                break;
            }
        }
    }

    // The configuration holds two adjacent WORDs followed by a 20-byte label
    float ConfiguredAspect()
    {
        const auto p = reinterpret_cast<std::uintptr_t>(config);
        const uint16_t w = Memory::ReadMem(p);
        const uint16_t h = Memory::ReadMem(p + 2);

        if (!w || !h)
        {
            return 0.0f;
        }

        m_newResX = w;
        m_newResY = h;
        m_newAspectRatio = static_cast<float>(w) / h;
        m_aspectRatioScale = m_newAspectRatio / (4.0f / 3.0f);
        return m_newAspectRatio;
    }

    using U = std::uint32_t;
    using Byte = std::uint8_t;
    using Context = SafetyHookContext;
    struct Mode { U width, height, hz, extra[3], bits; };
    static_assert(sizeof(Mode) == 0x1C);
    using GetModes = int(__cdecl*)(Mode*, int, int);
    static inline GetModes getModes{};
    static inline Byte* config{}, * savedIndex{};
    static inline std::uintptr_t active{};
    struct Entry { U w, h; bool has60; char label[20]; };
    static inline std::array<Entry, 256> modes{};
    static inline U count{};

    static inline U FindResolution(U w, U h)
    {
        for (U i = 0; i < count; ++i)
        {
            if (modes[i].w == w && modes[i].h == h)
            {
                return i;
            }
        }

        return count;
    }

    static inline bool EnumerateResolutions()
    {
        count = 0;
        Mode page[16]{};

        for (int start = 0; start < 65536; start += 16)
        {
            const int n = getModes(page, 16, start);

            if (n < 0 || n > 16)
            {
                break;
            }

            for (int k = 0; k < n; ++k)
            {
                const auto& m = page[k];
                
                if (m.bits != 32 || !m.width || !m.height || m.width > 9999 || m.height > 9999)
                {
                    continue;
                }

                const U i = FindResolution(m.width, m.height);

                if (i == count)
                {
                    if (count == modes.size())
                    {
                        continue;
                    }

                    auto& e = modes[count++];
                    e = Entry{ m.width, m.height, false,{} };
                    std::snprintf(e.label, sizeof(e.label), "%ux%u", e.w, e.h);
                }

                if (m.hz == 60)
                {
                    modes[i].has60 = true;
                }
            }

            if (n < 16)
            {
                return count != 0;
            }
        }

        count = 0;
        return false;
    }

    static inline void OnResolutionMenuReset(Context&)
    {
        active = 0;
    }

    static inline void OnResolutionEnumeration(Context& c)
    {
        if (c.edi == 0 && EnumerateResolutions())
        {
            active = c.esi;
            c.eax = 0;
        }
    }

    static inline void OnResolutionMenuPopulate(Context& c)
    {
        if (!active || active != c.edx || !count)
        {
            return;
        }

        const auto p = reinterpret_cast<std::uintptr_t>(config);

        U i = FindResolution(*reinterpret_cast<std::uint16_t*>(p), *reinterpret_cast<std::uint16_t*>(p + 2));

        if (i == count)
        {
            i = 0;
        }

        std::memcpy(reinterpret_cast<void*>(active), &count, 4);
        std::memcpy(reinterpret_cast<void*>(active + 0x2F4), &i, 4);
    }

    static inline const Entry* SelectedResolution(std::uintptr_t menu)
    {
        if (!active || menu != active || *reinterpret_cast<U*>(menu) != count)
        {
            return nullptr;
        }

        const U i = *reinterpret_cast<U*>(menu + 0x2F4);
        return i < count ? &modes[i] : nullptr;
    }

    static inline void OnResolutionDraw(Context& c)
    {
        if (auto e = SelectedResolution(c.ebp))
        {
            c.esi = reinterpret_cast<std::uintptr_t>(e->label);
        }
    }

    static inline void OnResolutionMeasure(Context& c)
    {
        if (auto e = SelectedResolution(c.esi))
        {
            c.edx = reinterpret_cast<std::uintptr_t>(e->label);
        }
    }

    static inline void OnResolutionApply(Context& c)
    {
        if (auto e = SelectedResolution(c.eax))
        {
            std::memcpy(config + 4, e->label, sizeof(e->label));
            *savedIndex = static_cast<Byte>(e - modes.data());

            c.ecx = 15;
        }
    }

    void UpdateAspectRatio(U width, U height)
    {
        if (!width || !height)
        {
            return;
        }

        m_newResX = width;
        m_newResY = height;

        m_newAspectRatio = static_cast<float>(width) / height;
        m_aspectRatioScale = m_newAspectRatio / (4.0f / 3.0f);
    }

    static inline void OnRefreshRate(Context& c)
    {
        const U w = *reinterpret_cast<U*>(c.esi + 0xA8);
        const U h = *reinterpret_cast<U*>(c.esi + 0xAC);

        s_instance_->UpdateAspectRatio(w, h);

        if (c.edx != 50 || *reinterpret_cast<U*>(c.esi + 0xC8))
        {
            return;
        }

        if (w == 640 && h == 480)
        {
            return;
        }

        if (!count && !EnumerateResolutions())
        {
            return;
        }

        const U i = FindResolution(w, h);

        if (i < count && modes[i].has60)
        {
            c.edx = 60;
        }
    }

    bool ReadSavedResolution(U& width, U& height)
    {
        wchar_t path[1024]{};

        const DWORD length = GetModuleFileNameW(ExeModule(), path, 1024);

        if (!length || length >= 1024)
        {
            return false;
        }

        const auto savePath = std::filesystem::path(path).parent_path() / L"UFStyle.SAV";

        std::ifstream file(savePath, std::ios::binary);

        if (!file)
        {
            return false;
        }

        file.seekg(0x1037C, std::ios::beg);

        std::uint16_t dimensions[2]{};

        if (!file.read(reinterpret_cast<char*>(dimensions), sizeof(dimensions)))
        {
            return false;
        }

        width = dimensions[0];
        height = dimensions[1];

        if (!width || !height || width > 9999 || height > 9999)
        {
            return false;
        }

        return true;
    }

    static void OnProfileLoaded(Context&)
    {
        if (!config)
        {
            return;
        }

        const U w = *reinterpret_cast<std::uint16_t*>(config);
        const U h = *reinterpret_cast<std::uint16_t*>(config + 2);
    }

    static void OnDefaultMode(Context& ctx)
    {
        const auto p = *reinterpret_cast<U*>(ctx.esp);

        if (p != ctx.esp + 0x1C)
        {
            return;
        }

        auto& mode = *reinterpret_cast<Mode*>(static_cast<std::uintptr_t>(p));

        if (mode.width != 640 || mode.height != 480)
        {
            return;
        }

        U w{}, h{};

        if (!s_instance_->ReadSavedResolution(w, h))
        {
            w = Screen::GetDesktopResolutionWidth();
            h = Screen::GetDesktopResolutionHeight();
        }

        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);

        for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i)
        {
            if (dm.dmPelsWidth != w || dm.dmPelsHeight != h || dm.dmBitsPerPel != 32)
            {
                continue;
            }

            mode.width = w;
            mode.height = h;

            return;
        }
    }

    static bool UseSavedSize(Mode& mode)
    {
        const auto p = reinterpret_cast<std::uintptr_t>(config);
        const U w = *reinterpret_cast<uint16_t*>(p);
        const U h = *reinterpret_cast<uint16_t*>(p + 2);

        if (!w || !h || w > 9999 || h > 9999)
        {
            return false;
        }

        if (!count && !EnumerateResolutions())
        {
            return false;
        }

        if (FindResolution(w, h) == count)
        {
            return false;
        }
        mode.width = w;
        mode.height = h;
        return true;
    }

    static void OnMenuRequest(SafetyHookContext& ctx)
    {
        auto* mode = reinterpret_cast<Mode*>(ctx.eax);

        if (mode && mode->width == 640 && mode->height == 480)
        {
            UseSavedSize(*mode);
        }
    }

    void RestoreFrontend()
    {
        m_frontendMode1Hook = {};
        m_frontendMode2Hook = {};
        m_frontendStartupHook = {};
        m_frontendProfileHook = {};
        m_frontendBlackBordersHook = {};
        m_legalScreenClipHook = {};
        m_legalScreenTileHook = {};

        if (m_frontendScansResult.size() > FrontendBorder && m_frontendScansResult[FrontendBorder])
        {
            Memory::PatchBytes(m_frontendScansResult[FrontendBorder] + 4, "\xD8\x44\x24\x20");
            Memory::PatchBytes(m_frontendScansResult[FrontendBorder] + 22, "\xD8\x44\x24\x24");
        }
    }

    struct FrontendRect
    {
        float left;
        float top;
        float right;
        float bottom;
    };

    struct FrontendVertex
    {
        float x;
        float y;
        std::uint32_t color;
    };

    static_assert(sizeof(FrontendVertex) == 12);

    using GetScreenRectFn = void(__cdecl*)(FrontendRect*);
    using DrawRectangleFn = void(__cdecl*)(FrontendVertex*, int, int);

    GetScreenRectFn m_getScreenRect{};
    DrawRectangleFn m_drawRectangle{};

    void DrawBlackRectangle(float left, float top, float right, float bottom)
    {
        constexpr std::uint32_t black = 0xFF000000;

        FrontendVertex vertices[4] =
        {
            { left,  top,    black },
            { right, top,    black },
            { left,  bottom, black },
            { right, bottom, black }
        };

        m_drawRectangle(vertices, 4, 3);
    }

    void DrawFrontendBlackBorders()
    {
        FrontendRect rect{};

        m_getScreenRect(&rect);

        if (rect.left < 0.0f)
        {
            DrawBlackRectangle(rect.left, rect.top, 0.0f, rect.bottom);
        }

        if (rect.right > 640.0f)
        {
            DrawBlackRectangle(640.0f, rect.top, rect.right, rect.bottom);
        }
    }

    bool IsLegalScreen(const SafetyHookContext& ctx) const
    {
        return *reinterpret_cast<const std::uintptr_t*>(ctx.ebp + 0x4) == m_legalScreenRendererReturn && *reinterpret_cast<const std::uintptr_t*>(ctx.ebp + 0x30) == m_legalScreenCallerReturn;
    }

    void ScaleLegalScreenRect(FrontendRect& rect)
    {
        FrontendRect screen{};

        m_getScreenRect(&screen);

        const float width = screen.right - screen.left;
        const float height = screen.bottom - screen.top;

        if (width <= 0.0f || height <= 0.0f)
        {
            return;
        }

        const float scale = (std::min)(width / 640.0f, height / 480.0f);

        rect.left = (rect.left - 320.0f) * scale + 320.0f;
        rect.top = (rect.top - 240.0f) * scale + 240.0f;
        rect.right = (rect.right - 320.0f) * scale + 320.0f;
        rect.bottom = (rect.bottom - 240.0f) * scale + 240.0f;
    }

    inline static UrbanFreestyleSoccerFix* s_instance_ = nullptr;
};

static std::unique_ptr<UrbanFreestyleSoccerFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
        case DLL_PROCESS_ATTACH:
        {
            DisableThreadLibraryCalls(hModule);
            g_fix = std::make_unique<UrbanFreestyleSoccerFix>(hModule);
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