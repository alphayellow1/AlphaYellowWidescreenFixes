#include "..\..\common\FixBase.hpp"

class ProStrokeGolfWT2007Fix final : public FixBase
{
public:
    explicit ProStrokeGolfWT2007Fix(HMODULE selfModule) : FixBase(selfModule)
    {
        s_instance_ = this;
    }

    ~ProStrokeGolfWT2007Fix() override
    {
        if (s_instance_ == this)
        {
            s_instance_ = nullptr;
        }
    }

protected:
    const char* FixName() const override
    {
        return "ProStrokeGolfWorldTour2007WidescreenFix";
    }

    const char* FixVersion() const override
    {
        return "1.2";
    }

    const char* TargetName() const override
    {
        return "Pro Stroke Golf World Tour 2007";
    }

    InitMode GetInitMode() const override
    {
        return InitMode::Direct;
    }

    bool IsCompatibleExecutable(const std::string& exeName) const override
    {
        return Util::stringcmp_caseless(exeName, "Main.exe");
    }

    void ParseFixConfig(inipp::Ini<char>& ini) override
    {
        inipp::get_value(ini.sections["Settings"], "MainMenuResolutionWidth", m_newMainMenuResX);
        inipp::get_value(ini.sections["Settings"], "MainMenuResolutionHeight", m_newMainMenuResY);
        inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
        inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
        inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);

		FallbackToDesktopResolution(m_newMainMenuResX, m_newMainMenuResY);

        spdlog_confparse(m_newMainMenuResX);
        spdlog_confparse(m_newMainMenuResY);
        spdlog_confparse(m_fovFactor);
        spdlog_confparse(m_runMultipleInstances);
        spdlog_confparse(m_skipIntroVideos);
    }

    void ApplyFix() override
    {
        m_resolutionScansResult = Memory::PatternScan(ExeModule(), "C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 05",
		"C7 40 ?? ?? ?? ?? ?? C7 40 ?? ?? ?? ?? ?? C7 40 ?? ?? ?? ?? ?? 89 48 ?? C7 40", "89 39 89 69 ?? 89 56", "8b 08 89 54 24 ?? 8b 50 ?? 8b 40");
        if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
        {
            spdlog::info("Main Menu Resolution Instructions 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[MainMenu1] - (std::uint8_t*)ExeModule());
            spdlog::info("Main Menu Resolution Instructions 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[MainMenu2] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Globals Instruction 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Globals1] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Globals Instruction 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Globals2] - (std::uint8_t*)ExeModule());

			Memory::Write(m_resolutionScansResult[MainMenu1] + 4, m_newMainMenuResX);
			Memory::Write(m_resolutionScansResult[MainMenu1] + 12, m_newMainMenuResY);
			Memory::Write(m_resolutionScansResult[MainMenu2] + 3, m_newMainMenuResX);
			Memory::Write(m_resolutionScansResult[MainMenu2] + 10, m_newMainMenuResY);

			m_resolutionGlobals1Hook = safetyhook::create_mid(m_resolutionScansResult[Globals1], [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = std::bit_cast<int>(ctx.edi);
				s_instance_->m_newResY = std::bit_cast<int>(ctx.ebp);				
				s_instance_->UpdateAspectRatio();
			});

			m_resolutionWidthGlobal2Hook = safetyhook::create_mid(m_resolutionScansResult[Globals2], [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = *reinterpret_cast<int*>(ctx.eax);
			});

			m_resolutionHeightGlobal2Hook = safetyhook::create_mid(m_resolutionScansResult[Globals2] + 48, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResY = *reinterpret_cast<int*>(ctx.eax + 0x4);
				s_instance_->UpdateAspectRatio();
			});			
        }

		m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "C7 05 ?? ?? ?? ?? ?? ?? ?? ?? 75 ?? C7 05 ?? ?? ?? ?? ?? ?? ?? ?? 8B 4C 24",
		"C7 05 ?? ?? ?? ?? ?? ?? ?? ?? D9 5C 24 ?? 8B 4C 24 ?? 89 0D", "C7 80 ?? ?? ?? ?? ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? C7 80 ?? ?? ?? ?? ?? ?? ?? ?? C6 80",
		"C7 87 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 87", "C7 86 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 86 ?? ?? ?? ?? ?? ?? ?? ?? 8B 8E");
		if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
		{
			spdlog::info("Aspect Ratio Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR1] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR2] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR3] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 4: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR4] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 5: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR5] - (std::uint8_t*)ExeModule());

			m_aspectRatioAddress = Memory::GetPointerFromAddress(m_aspectRatioScansResult[AR1] + 2, Memory::PointerMode::Absolute);

			Memory::WriteNOPs(m_aspectRatioScansResult[AR1], 10);

			m_aspectRatio1Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR1], [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(s_instance_->m_aspectRatioAddress);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR1] + 12, 10);

			m_aspectRatio2Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR1] + 12, [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(s_instance_->m_aspectRatioAddress);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR2], 10);

			m_aspectRatio3Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR2], [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(s_instance_->m_aspectRatioAddress);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR2] + 46, 10);

			m_aspectRatio4Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR2] + 46, [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(s_instance_->m_aspectRatioAddress);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR3], 10);

			m_aspectRatio5Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR3], [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(ctx.eax + 0xC4);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR4], 10);

			m_aspectRatio6Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR4], [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(ctx.edi + 0x2C4);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR4] + 12, 10);

			m_aspectRatio7Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR4] + 12, [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(ctx.edi + 0x2C4);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR5], 10);

			m_aspectRatio8Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR5], [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(ctx.esi + 0x2B4);
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[AR5] + 12, 10);

			m_aspectRatio9Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR5] + 12, [](SafetyHookContext& ctx)
			{
				s_instance_->AspectRatioMidHook(ctx.esi + 0x2B4);
			});
		}		

		m_uiScalingScanResult = Memory::PatternScan(ExeModule(), "D9 15 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? D9 44 24 ?? D8 35");
		if (m_uiScalingScanResult)
		{
			spdlog::info("UI Scaling Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_uiScalingScanResult - (std::uint8_t*)ExeModule());

			static float* pfUIScaleX = *reinterpret_cast<float**>(m_uiScalingScanResult + 2);
			static float* pfUIScaleY = *reinterpret_cast<float**>(m_uiScalingScanResult + 8);

			Memory::WriteNOPs(m_uiScalingScanResult, 6);
			Memory::PatchBytes(m_uiScalingScanResult + 6, "\xDD\xD8");
			Memory::WriteNOPs(m_uiScalingScanResult + 8, 4);

			m_uiScalingHook = safetyhook::create_mid(m_uiScalingScanResult, [](SafetyHookContext& ctx)
			{
				const float fUIScale = static_cast<float>(s_instance_->m_newResY) / 480.0f;
				*pfUIScaleX = fUIScale;
				*pfUIScaleY = fUIScale;
			});
		}
		else
		{
			spdlog::error("Failed to locate UI scaling instruction scan memory address.");
			return;
		}

		m_fmvScanResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D9 E0");
		if (m_fmvScanResult)
		{
			spdlog::info("FMV Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_fmvScanResult - (std::uint8_t*)ExeModule());

			m_fmvOffsets = *reinterpret_cast<float**>(m_fmvScanResult + 37);
			m_fmvProjection = *reinterpret_cast<float**>(m_fmvScanResult + 50);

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

				const float fNewVideoWidth = (std::min)(fScreenWidth, fScreenHeight * m_oldAspectRatio);
				const float fNewVideoHeight = fNewVideoWidth / m_oldAspectRatio;

				const float fScaleX = (fNewVideoWidth / fVideoWidth) * (fDivisor / 640.0f);
				const float fScaleY = (fNewVideoHeight / fVideoHeight) * (fDivisor / 640.0f);

				for (int i = 0; i < 4; i++)
				{
					float& fCurrentX = *reinterpret_cast<float*>(ctx.esp + 0x24 + i * 0x18);
					float& fCurrentY = *reinterpret_cast<float*>(ctx.esp + 0x28 + i * 0x18);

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

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "DB 87 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D8 0D", "DB 86 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D8 0D",
		"DB 80 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 89 4C 24 ?? D8 0D ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 54 24 ?? D9 5C 24 ?? E8 ?? ?? ?? ?? 89 04 24 DB 04 24 D8 0D ?? ?? ?? ?? D9 44 24 ?? D9 FF D9 C9 D9 C9 D8 7C 24 ?? D9 44 24 ?? D9 FE D9 54 24 ?? DE C9 D8 74 24 ?? D8 4C 24 ?? DE F9 D8 7C 24");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV3] - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScansResult[FOV1], 6);

			m_cameraFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0xC0);
			});

			Memory::WriteNOPs(m_cameraFOVScansResult[FOV2], 6);

			m_cameraFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.esi + 0xC0);
			});

			Memory::WriteNOPs(m_cameraFOVScansResult[FOV3], 6);

			m_cameraFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV3], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.eax + 0xC0);
			});
		}

		if (m_runMultipleInstances == true)
		{
			m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "75 ?? 6A ?? E8 ?? ?? ?? ?? 56");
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
			m_skipIntroVideosScansResult = Memory::PatternScan(ExeModule(), "8A 84 24 ?? ?? ?? ?? 83 C4 14 84 C0 0F 85 ?? ?? ?? ??",
			"8A 84 24 ?? ?? ?? ?? 84 C0 75 ?? 68 88 13 00 00");
			if (Memory::AreAllSignaturesValid(m_skipIntroVideosScansResult) == true)
			{
				spdlog::info("Legal Screen, Gusto FMV and Oxygen Logo Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[LegalScreen] - (std::uint8_t*)ExeModule());
				spdlog::info("WTG Splash Screen Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[WTGSplash] - (std::uint8_t*)ExeModule());

				m_skipIntroVideosHook1 = safetyhook::create_mid(m_skipIntroVideosScansResult[LegalScreen] + 10, [](SafetyHookContext& ctx)
				{
					ctx.eax |= 0x01;
				});

				m_skipIntroVideosHook2 = safetyhook::create_mid(m_skipIntroVideosScansResult[WTGSplash] + 7, [](SafetyHookContext& ctx)
				{
					ctx.eax |= 0x01;
				});
			}
		}
    }

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;

	std::vector<uint8_t*> m_resolutionScansResult{};
	std::vector<uint8_t*> m_aspectRatioScansResult{};
	uint8_t* m_uiScalingScanResult{};
	uint8_t* m_fmvScanResult{};
	std::vector<uint8_t*> m_cameraFOVScansResult{};
	uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::vector<uint8_t*> m_skipIntroVideosScansResult{};

	int m_newCameraFOV = 0;
	int m_newMainMenuResX = 0;
	int m_newMainMenuResY = 0;

	uintptr_t m_aspectRatioAddress = 0;

	float* m_fmvOffsets{};
	float* m_fmvProjection{};
	
	SafetyHookMid m_resolutionGlobals1Hook{};
	SafetyHookMid m_resolutionWidthGlobal2Hook{};
	SafetyHookMid m_resolutionHeightGlobal2Hook{};
	SafetyHookMid m_aspectRatio1Hook{};
	SafetyHookMid m_aspectRatio2Hook{};
	SafetyHookMid m_aspectRatio3Hook{};
	SafetyHookMid m_aspectRatio4Hook{};
	SafetyHookMid m_aspectRatio5Hook{};
	SafetyHookMid m_aspectRatio6Hook{};
	SafetyHookMid m_aspectRatio7Hook{};
	SafetyHookMid m_aspectRatio8Hook{};
	SafetyHookMid m_aspectRatio9Hook{};
	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_cameraFOV1Hook{};
	SafetyHookMid m_cameraFOV2Hook{};
	SafetyHookMid m_cameraFOV3Hook{};
	SafetyHookMid m_uiScalingHook{};
	SafetyHookMid m_fmvHook{};
	SafetyHookMid m_skipIntroVideosHook1{};
	SafetyHookMid m_skipIntroVideosHook2{};

	enum ResolutionScans
	{
		MainMenu1,
		MainMenu2,
		Globals1,
		Globals2
	};

	enum AspectRatioScans
	{
		AR1,
		AR2,
		AR3,
		AR4,
		AR5
	};

	enum CameraFOVScans
	{
		FOV1,
		FOV2,
		FOV3
	};

	enum IntroVideosScans
	{
		LegalScreen,
		WTGSplash
	};

	void AspectRatioMidHook(uintptr_t aspectRatioAddress)
	{
		Memory::Write(aspectRatioAddress, m_newAspectRatio);
	}

	void CameraFOVMidHook(uintptr_t CameraFOVAddress)
	{
		int& iCurrentCameraFOV = Memory::ReadMem(CameraFOVAddress);
		m_newCameraFOV = (int)(iCurrentCameraFOV * m_fovFactor);
		FPU::FILD(m_newCameraFOV);
	}

	void UpdateAspectRatio()
	{
		m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
		m_aspectRatioScale = static_cast<float>(m_newAspectRatio) / static_cast<float>(m_oldAspectRatio);
	}

    inline static ProStrokeGolfWT2007Fix* s_instance_ = nullptr;
};

static std::unique_ptr<ProStrokeGolfWT2007Fix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
        case DLL_PROCESS_ATTACH:
        {
            DisableThreadLibraryCalls(hModule);
            g_fix = std::make_unique<ProStrokeGolfWT2007Fix>(hModule);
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