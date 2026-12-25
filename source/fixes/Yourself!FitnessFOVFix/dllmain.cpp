#include "..\..\common\FixBase.hpp"

class YourselfFitnessFix final : public FixBase
{
public:
	explicit YourselfFitnessFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~YourselfFitnessFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "Yourself!FitnessFOVFix";
	}

	const char* FixVersion() const override
	{
		return "1.4.2";
	}

	const char* TargetName() const override
	{
		return "Yourself!Fitness";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "fitness_pc.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_skipIntroVideos);
	}

	void ApplyFix() override
	{
		m_resolutionScansResult = Memory::PatternScan(ExeModule(), "8B 41 ?? 57 8D 79", "8B 44 24 ?? 8B 54 24 ?? 89 41 ?? 89 51");
		if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
		{
			spdlog::info("Resolution Instructions 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res1] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Res2] - (std::uint8_t*)ExeModule());

			m_resolution1Hook = safetyhook::create_mid(m_resolutionScansResult[Res1], [](SafetyHookContext& ctx)
			{
				int& iCurrentWidth = Memory::ReadMem((uintptr_t)s_instance_->ExeModule() + 0x16E004);
				int& iCurrentHeight = Memory::ReadMem((uintptr_t)s_instance_->ExeModule() + 0x16E008);
				s_instance_->m_newAspectRatio = static_cast<float>(iCurrentWidth) / static_cast<float>(iCurrentHeight);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
				s_instance_->m_resolution1Hook.disable();
			});

			m_resolution2Hook = safetyhook::create_mid(m_resolutionScansResult[Res2], [](SafetyHookContext& ctx)
			{
				int& iCurrentWidth = Memory::ReadMem(ctx.esp + 0x4);
				int& iCurrentHeight = Memory::ReadMem(ctx.esp + 0x8);
				s_instance_->m_newAspectRatio = static_cast<float>(iCurrentWidth) / static_cast<float>(iCurrentHeight);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
			});
		}

		m_aspectRatioScanResult = Memory::PatternScan(ExeModule(), "D8 0D ?? ?? ?? ?? 8B 54 24 ?? 89 0C");
		if (m_aspectRatioScanResult)
		{
			spdlog::info("Aspect Ratio Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScanResult - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_aspectRatioScanResult, 6);

			m_aspectRatioHook = safetyhook::create_mid(m_aspectRatioScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newAspectRatio2 = 0.75f / s_instance_->m_aspectRatioScale;
				FPU::FMUL(s_instance_->m_newAspectRatio2);
			});
		}
		else
		{
			spdlog::error("Failed to locate aspect ratio instruction memory address.");
			return;
		}

		m_binkDllModule = Memory::GetHandle("binkw32.dll");		
		if (m_binkDllModule)
		{
			m_binkVideoRectScanResult = Memory::PatternScan(m_binkDllModule, "FF 15 ?? ?? ?? ?? 8B 84 24 B4 00 00 00");
			if (m_binkVideoRectScanResult)
			{
				spdlog::info("Bink StretchBlt Call: Address is binkw32.dll+{:x}", m_binkVideoRectScanResult - (std::uint8_t*)m_binkDllModule);

				m_stretchBltHook = safetyhook::create_mid(m_binkVideoRectScanResult, [](SafetyHookContext& ctx)
				{
					const int iWidth = Memory::ReadMem(reinterpret_cast<uintptr_t>(s_instance_->ExeModule()) + 0x16E004);
					const int iHeight = Memory::ReadMem(reinterpret_cast<uintptr_t>(s_instance_->ExeModule()) + 0x16E008);
					const int iDestWidth = static_cast<int>(static_cast<float>(iHeight) * m_oldAspectRatio);

					// RECT: left, top, right, bottom
					*reinterpret_cast<int*>(ctx.esp + 0x4) = (iWidth - iDestWidth) / 2;
					*reinterpret_cast<int*>(ctx.esp + 0x8) = 0;
					*reinterpret_cast<int*>(ctx.esp + 0xC) = iDestWidth;
					*reinterpret_cast<int*>(ctx.esp + 0x10) = iHeight;
				});
			}
			else
			{
				spdlog::error("Failed to locate bink's StretchBlt call.");
				return;
			}
		}		

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "DD 05 ?? ?? ?? ?? 53", "DD 05 ?? ?? ?? ?? D9 F2", "DD 05 ?? ?? ?? ?? 8B 0D", "DD 05 ?? ?? ?? ?? A1");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV3] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 4: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV4] - (std::uint8_t*)ExeModule());

			m_cameraFOV1Address = Memory::GetPointerFromAddress(m_cameraFOVScansResult[FOV1] + 2, Memory::PointerMode::Absolute);
			m_cameraFOV2Address = Memory::GetPointerFromAddress(m_cameraFOVScansResult[FOV3] + 2, Memory::PointerMode::Absolute);

			Memory::WriteNOPs(m_cameraFOVScansResult, FOV1, FOV4, 0, 6);

			m_cameraFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(s_instance_->m_cameraFOV1Address);
			});

			m_cameraFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(s_instance_->m_cameraFOV1Address);
			});

			m_cameraFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV3], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(s_instance_->m_cameraFOV2Address);
			});

			m_cameraFOV4Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV4], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(s_instance_->m_cameraFOV1Address, s_instance_->m_fovFactor);
			});
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScansResult = Memory::PatternScan(ExeModule(), "0F 84 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? E9 ?? ?? ?? ?? E8",
			"0F 84 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? E9 ?? ?? ?? ?? A1", "E8 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A ?? E8",
			"72 ?? 38 1D ?? ?? ?? ?? 0F 84");
			if (Memory::AreAllSignaturesValid(m_skipIntroVideosScansResult) == true)
			{
				spdlog::info("Skip Intro Videos Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[RDLogoPlayback] - (std::uint8_t*)ExeModule());
				spdlog::info("Skip Intro Videos Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[YFIntroPlayback] - (std::uint8_t*)ExeModule());
				spdlog::info("Skip Intro Videos Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[DisclaimerDisplay] - (std::uint8_t*)ExeModule());
				spdlog::info("Skip Intro Videos Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[IntroDelayLoop] - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScansResult[RDLogoPlayback], "\xE9\xB9\x01\x00\x00\x90");
				Memory::PatchBytes(m_skipIntroVideosScansResult[YFIntroPlayback], "\xE9\x45\x01\x00\x00\x90");
				Memory::WriteNOPs(m_skipIntroVideosScansResult[DisclaimerDisplay], 5);
				Memory::WriteNOPs(m_skipIntroVideosScansResult[IntroDelayLoop], 2);
			}
		}		
	}

private:
	HMODULE m_binkDllModule = nullptr;

	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_skipIntroVideos = false;

	enum ResolutionInstructionsIndices
	{
		Res1,
		Res2
	};

	enum CameraFOVInstructionsIndices
	{
		FOV1,
		FOV2,
		FOV3,
		FOV4
	};

	enum LogoInstructionsIndices
	{
		RDLogoPlayback,
		YFIntroPlayback,
		DisclaimerDisplay,
		IntroDelayLoop
	};

	SafetyHookMid m_resolution1Hook{};
	SafetyHookMid m_resolution2Hook{};
	SafetyHookMid m_aspectRatioHook{};
	SafetyHookMid m_stretchBltHook{};
	SafetyHookMid m_cameraFOV1Hook{};
	SafetyHookMid m_cameraFOV2Hook{};
	SafetyHookMid m_cameraFOV3Hook{};
	SafetyHookMid m_cameraFOV4Hook{};	

	double m_fovFactor = 0.0;
	double m_newCameraFOV = 0.0;
	uintptr_t m_cameraFOV1Address;
	uintptr_t m_cameraFOV2Address;

	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::uint8_t* m_aspectRatioScanResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::uint8_t* m_binkVideoRectScanResult{};
	std::vector<std::uint8_t*> m_skipIntroVideosScansResult{};

	void CameraFOVMidHook(uintptr_t FOVAddress, double fovFactor = 1.0)
	{
		double& dCurrentCameraFOV = Memory::ReadMem(FOVAddress);
		m_newCameraFOV = Maths::CalculateNewFOV_RadBased(dCurrentCameraFOV, m_aspectRatioScale, Maths::AngleMode::HalfAngle) * fovFactor;
		FPU::FLD(m_newCameraFOV);
	}

	inline static YourselfFitnessFix* s_instance_ = nullptr;
};

static std::unique_ptr<YourselfFitnessFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);

			g_fix = std::make_unique<YourselfFitnessFix>(hModule);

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