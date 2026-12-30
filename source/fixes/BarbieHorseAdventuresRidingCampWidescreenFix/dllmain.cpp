#include "..\..\common\FixBase.hpp"

class BarbieRidingCampFix final : public FixBase
{
public:
	explicit BarbieRidingCampFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~BarbieRidingCampFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "BarbieHorseAdventuresRidingCampWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.4";
	}

	const char* TargetName() const override
	{
		return "Barbie Horse Adventures: Riding Camp";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::Direct;
		// return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "PXGameStudioRuntime2008.exe");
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

		m_resolutionScanResult = Memory::PatternScan(ExeModule(), "B8 ?? ?? ?? ?? 89 3D");
		if (m_resolutionScanResult)
		{
			spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScanResult - (std::uint8_t*)ExeModule());

			// 800x600 fallback (lower res)
			Memory::Write(m_resolutionScanResult + 1, m_newResX);
			Memory::Write(m_resolutionScanResult + 26, m_newResY);

			// 1024x768 fallback (higher res)
			Memory::Write(m_resolutionScanResult + 45, m_newResX);
			Memory::Write(m_resolutionScanResult + 50, m_newResY);
		}
		else
		{
			spdlog::error("Failed to locate resolution instructions scan memory address.");
			return;
		}

		m_binkVideosScanResult = Memory::PatternScan(ExeModule(), "D9 E8 83 EC ?? 83 7E");
		if (m_binkVideosScanResult)
		{
			spdlog::info("Bink Videos Rect Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_binkVideosScanResult - (std::uint8_t*)ExeModule());

			m_binkVideosRectHook = safetyhook::create_mid(m_binkVideosScanResult, [](SafetyHookContext& ctx)
			{
				const float videoWidth = static_cast<float>(*reinterpret_cast<std::uint32_t*>(ctx.eax));
				const float videoHeight = static_cast<float>(*reinterpret_cast<std::uint32_t*>(ctx.eax + 0x4));

				if (videoWidth <= 0.0f || videoHeight <= 0.0f || s_instance_->m_newResX <= 0 || s_instance_->m_newResY <= 0)
				{
					return;
				}

				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);

				const float screenAspectRatio = screenWidth / screenHeight;

				const float videoAspectRatio = screenAspectRatio > 1.5f ? 16.0f / 9.0f : videoWidth / videoHeight;

				const float displayWidth = (std::min)(screenWidth, screenHeight * videoAspectRatio);
				const float displayHeight = (std::min)(screenHeight, screenWidth / videoAspectRatio);

				const float scaleX = displayWidth / videoWidth;
				const float scaleY = displayHeight / videoHeight;

				const float offsetX = (screenWidth - displayWidth) * 0.5f;
				const float offsetY = (screenHeight - displayHeight) * 0.5f;

				*reinterpret_cast<float*>(ctx.esp + 0x4) = scaleX;
				*reinterpret_cast<float*>(ctx.esp + 0x8) = scaleY;
				*reinterpret_cast<float*>(ctx.esp + 0xC) = offsetY;
				*reinterpret_cast<float*>(ctx.esp + 0x10) = offsetX;
			});
		}
		else
		{
			spdlog::error("Failed to locate bink videos rect instruction scan memory address.");
			return;
		}

		m_imagesScanResult = Memory::PatternScan(ExeModule(), "D9 EE D9 54 24 ?? D9 1C 24 FF D0 D9 44 24");
		if (m_imagesScanResult)
		{
			spdlog::info("Images Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_imagesScanResult - (std::uint8_t*)ExeModule());

			Memory::PatchBytes(m_imagesScanResult + 11, "\xD9\xE8\x90\x90");
			Memory::WriteNOPs(m_imagesScanResult, 9);

			m_imagesHook = safetyhook::create_mid(m_imagesScanResult, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				const float correctedWidth = screenHeight * m_oldAspectRatio;
				const float offsetX = (screenWidth - correctedWidth) * 0.5f;

				*reinterpret_cast<float*>(ctx.esp) = offsetX;
				*reinterpret_cast<float*>(ctx.esp + 0x4) = 0.0f;
			});
		}
		else
		{
			spdlog::error("Failed to locate images instruction scan memory address.");
			return;
		}

		m_aspectRatioScanResult = Memory::PatternScan(ExeModule(), "D9 40 ?? D8 4C 24 ?? D9 5C 24 ?? D9 44 24 ?? D9 5C 24 ?? D9 40 ?? D9 1C 24 50 E8 ?? ?? ?? ?? 83 C4 ?? 5E");
		if (m_aspectRatioScanResult)
		{
			spdlog::info("Aspect Ratio Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScanResult - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_aspectRatioScanResult, 3);

			m_aspectRatioHook = safetyhook::create_mid(m_aspectRatioScanResult, [](SafetyHookContext& ctx)
			{
				FPU::FLD(s_instance_->m_newAspectRatio);
			});
		}
		else
		{
			spdlog::error("Failed to locate aspect ratio instruction memory address.");
			return;
		}

		m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "D9 47 ?? D9 58 ?? D9 44 24");
		if (m_cameraFOVScanResult)
		{
			spdlog::info("Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScanResult, 3);

			m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_currentCameraFOV = Memory::ReadMem(ctx.edi + 0x7C);
				s_instance_->m_newCameraFOV = s_instance_->m_currentCameraFOV * s_instance_->m_fovFactor;
				FPU::FLD(s_instance_->m_newCameraFOV);
			});
		}
		else
		{
			spdlog::error("Failed to locate camera FOV instruction memory address.");
			return;
		}

		if (m_runMultipleInstances == true)
		{
			m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "74 ?? 8D 8C 24 ?? ?? ?? ?? E8");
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
			m_skipIntroVideosScansResult = Memory::PatternScan(ExeModule(), "55 8B EC 83 E4 ?? 81 EC ?? ?? ?? ?? A1 ?? ?? ?? ?? 33 C4 89 84 24 ?? ?? ?? ?? 56",
			"8B 4B ?? 85 C9 74 ?? D9 EE D8 51 ?? DF E0 F6 C4 ?? 7A ?? 8B 13 8B 82 ?? ?? ?? ?? 83 EC ?? D9 5C 24 ?? D9 41 ?? 8B CB D9 1C 24 6A ?? 68 ?? ?? ?? ?? 53 FF D0 50 BA ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 5B",
			"8B 4B ?? 85 C9 0F 84 ?? ?? ?? ?? D9 EE D8 51 ?? DF E0 F6 C4 ?? 0F 8A ?? ?? ?? ?? D8 51 ?? DF E0 D9 E8 F6 C4 ?? 7B ?? D8 51 ?? DF E0 F6 C4 ?? 7A ?? D9 59");
			if (Memory::AreAllSignaturesValid(m_skipIntroVideosScansResult) == true)
			{
				spdlog::info("Skip Intro Videos Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[BinkVideos] - (std::uint8_t*)ExeModule());
				spdlog::info("Copyright Delay Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[CopyrightDelay] - (std::uint8_t*)ExeModule());
				spdlog::info("Copyright Fade Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScansResult[CopyrightFade] - (std::uint8_t*)ExeModule());

				m_skipIntroVideosHook = safetyhook::create_inline(m_skipIntroVideosScansResult[BinkVideos], SkipIntroVideosInlineHook);

				m_copyrightFadeHook = safetyhook::create_mid(m_skipIntroVideosScansResult[CopyrightFade] + 3, [](SafetyHookContext& ctx)
				{
					if (s_instance_->m_copyrightObject != 0 && ctx.ebx == s_instance_->m_copyrightObject)
					{
						ctx.ecx = 0;

						s_instance_->m_copyrightObject = 0;

						spdlog::info("Copyright screen fade skipped.");
					}
				});

				m_copyrightDelayHook = safetyhook::create_mid(m_skipIntroVideosScansResult[CopyrightDelay] + 3, [](SafetyHookContext& ctx)
				{
					if (s_instance_->m_copyrightSkipped || !ctx.ecx)
					{
						return;
					}

					const float actionStartDelay = *reinterpret_cast<float*>(ctx.ecx + 0x4);
					const float actionStartTime = *reinterpret_cast<float*>(ctx.ecx + 0x8);
					const float actionStopDelay = *reinterpret_cast<float*>(ctx.ecx + 0xC);
					const float actionStopTime = *reinterpret_cast<float*>(ctx.ecx + 0x10);
					const float actionKillDelay = *reinterpret_cast<float*>(ctx.ecx + 0x14);
					const float actionKillTime = *reinterpret_cast<float*>(ctx.ecx + 0x18);

					if (actionStartDelay == 0.0f && actionStartTime == 0.0f && actionStopDelay == 5.0f && actionStopTime == 0.5f && actionKillDelay == 0.0f && actionKillTime == 0.0f)
					{
						s_instance_->m_copyrightObject = ctx.ebx;
						s_instance_->m_copyrightSkipped = true;
						ctx.ecx = 0;
					}
				});
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;
	bool m_copyrightSkipped = false;	

	float m_currentCameraFOV = 0.0f;

	uintptr_t m_copyrightObject = 0;

	SafetyHookMid m_binkVideosRectHook{};
	SafetyHookMid m_aspectRatioHook{};
	SafetyHookMid m_cameraFOVHook{};
	SafetyHookMid m_imagesHook{};
	inline static SafetyHookInline m_skipIntroVideosHook{};
	SafetyHookMid m_copyrightFadeHook{};
	SafetyHookMid m_copyrightDelayHook{};

	uint8_t* m_resolutionScanResult = nullptr;
	uint8_t* m_binkVideosScanResult = nullptr;
	uint8_t* m_imagesScanResult = nullptr;
	uint8_t* m_aspectRatioScanResult = nullptr;
	uint8_t* m_cameraFOVScanResult = nullptr;
	uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::vector<uint8_t*> m_skipIntroVideosScansResult{};

	static bool IsIntroVideo(const char* path)
	{
		if (!path)
		{
			return false;
		}

		const char* filename = path;

		for (const char* p = path; *p; ++p)
		{
			if (*p == '\\' || *p == '/')
			{
				filename = p + 1;
			}
		}

		static constexpr const char* introVideos[] =
		{
			"acti.bik",
			"acti_wide.bik",
			"mattel.bik",
			"mattel_wide.bik",
			"pixeltales.bik",
			"pixeltales_wide.bik"
		};

		for (const char* video : introVideos)
		{
			if (_stricmp(filename, video) == 0)
			{
				return true;
			}
		}

		return false;
	}

	static int __fastcall SkipIntroVideosInlineHook(const char* filename)
	{
		if (IsIntroVideo(filename))
		{
			spdlog::info("Skipping intro video: {}", filename);

			return 1;
		}

		return m_skipIntroVideosHook.fastcall<int>(filename);
	}

	enum SkipIntroVideosIndices
	{
		BinkVideos,
		CopyrightDelay,
		CopyrightFade
	};

	inline static BarbieRidingCampFix* s_instance_ = nullptr;
};

static std::unique_ptr<BarbieRidingCampFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<BarbieRidingCampFix>(hModule);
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