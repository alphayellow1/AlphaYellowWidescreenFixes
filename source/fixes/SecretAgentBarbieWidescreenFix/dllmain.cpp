#include "..\..\common\FixBase.hpp"
#include <ddraw.h>

class SecretAgentBarbieFix final : public FixBase
{
public:
	explicit SecretAgentBarbieFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~SecretAgentBarbieFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "SecretAgentBarbieWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.5.1";
	}

	const char* TargetName() const override
	{
		return "Secret Agent Barbie";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::Direct;
		// return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "SecretAgent.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "Width", m_newResX);
		inipp::get_value(ini.sections["Settings"], "Height", m_newResY);
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);

		FallbackToDesktopResolution(m_newResX, m_newResY);		

		spdlog_confparse(m_newResX);
		spdlog_confparse(m_newResY);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
	}

	void ApplyFix() override
	{
		m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
		m_aspectRatioScale = m_newAspectRatio / m_oldAspectRatio;

		m_resolutionScansResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? E8 ?? ?? ?? ?? E8",
		"68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 6A ?? E8 ?? ?? ?? ?? 8B 4C 24", "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? A0",
		"C7 46 ?? ?? ?? ?? ?? 89 46 ?? 89 46 ?? 8A 46 ?? C7 46 ?? ?? ?? ?? ?? 24 ?? 88 5E", "C7 46 ?? ?? ?? ?? ?? 89 46 ?? 89 46 ?? 8A 46 ?? C7 46 ?? ?? ?? ?? ?? 24 ?? C7 46",
		"68 ?? ?? ?? ?? 6A ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 6A ?? 6A ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 6A ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 6A ?? 6A ?? 68 ?? ?? ?? ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 6A ?? 6A ?? 68 ?? ?? ?? ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 6A",
		"68 ?? ?? ?? ?? 8B D9 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4");
		if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
		{
			spdlog::info("Resolution Instructions 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res1] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res2] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 3 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res3] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 4 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res4] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 5 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res5] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 6 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res6] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 7 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res7] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 8 Scan: Address is {:s}+{:x}", ExeName().c_str(), static_cast<std::uintptr_t>(0x004E0E98) - (std::uintptr_t)ExeModule());
			spdlog::info("Resolution Instructions 9 Scan: Address is {:s}+{:x}", ExeName().c_str(), static_cast<std::uintptr_t>(0x004F47BD) - (std::uintptr_t)ExeModule());

			Memory::Write(m_resolutionScansResult[Res1] + 6, m_newResX);
			Memory::Write(m_resolutionScansResult[Res1] + 1, m_newResY);
			Memory::Write(m_resolutionScansResult[Res2] + 6, m_newResX);
			Memory::Write(m_resolutionScansResult[Res2] + 1, m_newResY);
			Memory::Write(m_resolutionScansResult[Res3] + 6, m_newResX);
			Memory::Write(m_resolutionScansResult[Res3] + 1, m_newResY);
			Memory::Write(m_resolutionScansResult[Res4] + 3, m_newResX);
			Memory::Write(m_resolutionScansResult[Res4] + 19, m_newResY);
			Memory::Write(m_resolutionScansResult[Res5] + 3, m_newResX);
			Memory::Write(m_resolutionScansResult[Res5] + 19, m_newResY);
			Memory::Write(m_resolutionScansResult[Res6] + 1, m_newResX);
			Memory::Write(m_resolutionScansResult[Res6] + 29, m_newResY);
			Memory::Write(m_resolutionScansResult[Res7] + 8, m_newResX);
			Memory::Write(m_resolutionScansResult[Res7] + 1, m_newResY);
			
			Memory::Write((uint8_t*)ExeModule() + 0xE0E98 + 1, m_newResX);
			Memory::Write((uint8_t*)ExeModule() + 0xE0E98 + 20, m_newResY);
			Memory::Write((uint8_t*)ExeModule() + 0xF47BD + 8, m_newResX);
			Memory::Write((uint8_t*)ExeModule() + 0xF47BD + 1, m_newResY);
		}

		m_moviesBltCallScanResult = Memory::PatternScan(ExeModule(), "FF 52 ?? 85 C0 74 ?? 50 8B CB E8 ?? ?? ?? ?? E8");
		if (m_moviesBltCallScanResult)
		{
			spdlog::info("Movies Blt Call Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_moviesBltCallScanResult - (std::uint8_t*)ExeModule());

			// Since the game uses DirectDraw 7 and Cinepak compressed AVI videos through DirectShow, it displays the video frames through a DirectDraw 7 surface.
			// The game displays those frames through a bit blitting call (IDirectDrawSurface7::Blt).
			m_movieBltHook = safetyhook::create_mid(reinterpret_cast<uintptr_t>(ExeModule()) + 0x9560E, [](SafetyHookContext& ctx)
			{
				auto* dstSurface = *reinterpret_cast<IDirectDrawSurface7**>(ctx.esp);
				auto* srcSurface = *reinterpret_cast<IDirectDrawSurface7**>(ctx.esp + 0x8);

				if (!dstSurface || !srcSurface)
				{
					return;
				}

				DDSURFACEDESC2 dstDesc{};
				dstDesc.dwSize = sizeof(dstDesc);
				DDSURFACEDESC2 srcDesc{};
				srcDesc.dwSize = sizeof(srcDesc);

				if (FAILED(dstSurface->GetSurfaceDesc(&dstDesc)) || FAILED(srcSurface->GetSurfaceDesc(&srcDesc)))
				{
					return;
				}

				const int screenWidth = static_cast<int>(dstDesc.dwWidth);
				const int screenHeight = static_cast<int>(dstDesc.dwHeight);
				const int videoWidth = static_cast<int>(srcDesc.dwWidth);
				const int videoHeight = static_cast<int>(srcDesc.dwHeight);

				if (screenWidth <= 0 || screenHeight <= 0 || videoWidth <= 0 || videoHeight <= 0)
				{
					return;
				}

				const double scale = std::min(static_cast<double>(screenWidth) / videoWidth, static_cast<double>(screenHeight) / videoHeight);
				const int width = static_cast<int>(std::lround(videoWidth * scale));
				const int height = static_cast<int>(std::lround(videoHeight * scale));
				const int x = (screenWidth - width) / 2;
				const int y = (screenHeight - height) / 2;
				static thread_local RECT movieRect;
				movieRect = { x, y, x + width, y + height };
				*reinterpret_cast<RECT**>(ctx.esp + 0x4) = &movieRect;
			});
		}

		m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 5C 24",
		"68 ?? ?? ?? ?? 68 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D8 0D", "68 ?? ?? ?? ?? 68 ?? ?? ?? ?? C7 84 24 ?? ?? ?? ?? ?? ?? ?? ?? E8");
		if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
		{
			spdlog::info("Outfit Selection Aspect Ratio Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[OutfitSelectionAR] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR2] - (std::uint8_t*)ExeModule());
			spdlog::info("Aspect Ratio Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR3] - (std::uint8_t*)ExeModule());

			m_newOutfitSelectionAR = m_originalOutfitSelectionAR * m_aspectRatioScale;

			Memory::Write(m_aspectRatioScansResult[OutfitSelectionAR] + 1, m_newOutfitSelectionAR);
			Memory::Write(m_aspectRatioScansResult[AR2] + 1, m_newAspectRatio);
			Memory::Write(m_aspectRatioScansResult[AR3] + 1, m_newAspectRatio);
		}

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "D9 44 24 ?? D8 0D ?? ?? ?? ?? 8B 44 24 ?? 8B 54 24", "D9 81 ?? ?? ?? ?? 51 D9 1C 24 E8 ?? ?? ?? ?? 8B 4C 24");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Overall Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Overall] - (std::uint8_t*)ExeModule());
			spdlog::info("Gameplay Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Gameplay] - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScansResult[Overall], 4);
			Memory::WriteNOPs(m_cameraFOVScansResult[Gameplay], 6);

			m_overallFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Overall], [](SafetyHookContext& ctx)
			{
				s_instance_->OverallFOVMidHook(ctx.esp + 0x4);
			});

			m_gameplayFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Gameplay], [](SafetyHookContext& ctx)
			{
				s_instance_->GameplayFOVMidHook(ctx.ecx + 0xB0);
			});
		}

		m_windowNameScanResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? C3");
		if (m_windowNameScanResult)
		{
			spdlog::info("Window Name Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_windowNameScanResult - (std::uint8_t*)ExeModule());

			Memory::Write(m_windowNameScanResult + 1, m_newWindowName);
		}

		if (m_runMultipleInstances == true)
		{
			m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "74 ?? 56 FF 15 ?? ?? ?? ?? 85 C0");
			if (m_multipleInstancesCheckScanResult)
			{
				spdlog::info("Multiple Instance Check Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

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
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? A3 ?? ?? ?? ?? 8B 10 8B C8 FF 52 ?? 8B 0D ?? ?? ?? ?? 8B 01 FF 50 ?? 8B 0D");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::Write(m_skipIntroVideosScanResult + 1, m_mainMenuMode);
			}
			else
			{
				spdlog::error("Failed to locate skip intro videos instruction memory address");
				return;
			}
		}	
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_originalOutfitSelectionAR = 0.9710000157f;
	const char* m_mainMenuMode = "MENUS";
	const char* m_newWindowName = "Secret Agent Barbie";

	float m_newOutfitSelectionAR = 0.0f;
	float m_newOverallCameraFOV = 0.0f;
	float m_gameplayOriginalFOV = 0.0f;
	float m_gameplayModifiedFOV = 0.0f;
	bool m_hasGameplayFOV = false;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;

	SafetyHookMid m_overallFOVHook{};
	SafetyHookMid m_gameplayFOVHook{};
	SafetyHookMid m_movieBltHook{};

	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::uint8_t* m_moviesBltCallScanResult = nullptr;
	std::uint8_t* m_windowNameScanResult = nullptr;
	std::vector<std::uint8_t*> m_aspectRatioScansResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;

	enum ResolutionInstructionsIndex
	{
		Res1,
		Res2,
		Res3,
		Res4,
		Res5,
		Res6,
		Res7
	};

	enum AspectRatioInstructionsIndex
	{
		OutfitSelectionAR,
		AR2,
		AR3
	};

	enum CameraFOVInstructionsIndex
	{
		Overall,
		Gameplay
	};

	void OverallFOVMidHook(uintptr_t fovAddress)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(fovAddress);
		m_newOverallCameraFOV = Maths::CalculateNewFOV_DegBased(fCurrentCameraFOV, m_aspectRatioScale);
		FPU::FLD(m_newOverallCameraFOV);
	}

	void GameplayFOVMidHook(uintptr_t fovAddress)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(fovAddress);

		constexpr float epsilon = 0.001f;

		if (!m_hasGameplayFOV || std::fabs(fCurrentCameraFOV - m_gameplayModifiedFOV) > epsilon)
		{
			m_gameplayOriginalFOV = fCurrentCameraFOV;
			m_hasGameplayFOV = true;
		}

		m_gameplayModifiedFOV = m_gameplayOriginalFOV * m_fovFactor;

		FPU::FLD(m_gameplayModifiedFOV);
	}

	inline static SecretAgentBarbieFix* s_instance_ = nullptr;
};

static std::unique_ptr<SecretAgentBarbieFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	UNREFERENCED_PARAMETER(lpReserved);

	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
	{
		DisableThreadLibraryCalls(hModule);
		g_fix = std::make_unique<SecretAgentBarbieFix>(hModule);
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