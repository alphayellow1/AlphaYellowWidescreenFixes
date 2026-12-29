#include "..\..\common\FixBase.hpp"

class TwentyFiveToLifeFix final : public FixBase
{
public:
	explicit TwentyFiveToLifeFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~TwentyFiveToLifeFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "25ToLifeWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.3";
	}

	const char* TargetName() const override
	{
		return "25 To Life";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::Direct;
		// return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "TTL.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "HipfireFOVFactor", m_hipfireFOVFactor);
		inipp::get_value(ini.sections["Settings"], "ZoomFactor", m_zoomFactor);
		inipp::get_value(ini.sections["Settings"], "ZoomSpeedFactor", m_zoomSpeedFactor);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		inipp::get_value(ini.sections["Settings"], "HUDMode", m_hudMode);		
		spdlog_confparse(m_hipfireFOVFactor);
		spdlog_confparse(m_zoomFactor);
		spdlog_confparse(m_zoomSpeedFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
		spdlog_confparse(m_hudMode);
	}

	void ApplyFix() override
	{
		m_resolutionScanResult = Memory::PatternScan(ExeModule(), "8B 4C 24 ?? 8B 54 24 ?? 89 0D");
		if (m_resolutionScanResult)
		{
			spdlog::info("Resolution Globals Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScanResult - (std::uint8_t*)ExeModule());

			m_resolutionGlobalsHook = safetyhook::create_mid(m_resolutionScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = Memory::ReadMem(ctx.esp + 0x8);
				s_instance_->m_newResY = Memory::ReadMem(ctx.esp + 0xC);
				s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_newResX) / static_cast<float>(s_instance_->m_newResY);
				s_instance_->m_aspectRatioScale = static_cast<float>(s_instance_->m_newAspectRatio) / static_cast<float>(m_oldAspectRatio);
				s_instance_->m_hudOffset = 320.0f * (s_instance_->m_aspectRatioScale - 1.0f);
				s_instance_->m_newHUDScale = 2.0f / s_instance_->m_aspectRatioScale;
				Memory::Write(s_instance_->m_hudScansResult[Scale] + 1, s_instance_->m_newHUDScale);
			});
		}
		else
		{
			spdlog::error("Failed to locate run resolution globals scan memory address.");
			return;
		}

		m_videosAspectRatioScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? 8B 5C 24 ?? 53", "E8 ?? ?? ?? ?? 8B 7C 24 ?? 53 57",
		"E8 ?? ?? ?? ?? 56 57 E8 ?? ?? ?? ?? 6A ?? 6A ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4", "E8 ?? ?? ?? ?? 83 C4 ?? 5F 5E 5B E9");
		if (Memory::AreAllSignaturesValid(m_videosAspectRatioScansResult) == true)
		{
			spdlog::info("Video Top Left Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videosAspectRatioScansResult[TopLeft] - (std::uint8_t*)ExeModule());
			spdlog::info("Video Bottom Left Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videosAspectRatioScansResult[BottomLeft] - (std::uint8_t*)ExeModule());
			spdlog::info("Video Bottom Right Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videosAspectRatioScansResult[BottomRight] - (std::uint8_t*)ExeModule());
			spdlog::info("Video Top Right Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videosAspectRatioScansResult[TopRight] - (std::uint8_t*)ExeModule());

			m_videoTopLeftHook = safetyhook::create_mid(m_videosAspectRatioScansResult[TopLeft], [](SafetyHookContext& ctx)
			{
				*reinterpret_cast<float*>(ctx.esp) = (1.0f - (1.0f / s_instance_->m_aspectRatioScale)) * 0.5f;
			});

			m_videoBottomLeftHook = safetyhook::create_mid(m_videosAspectRatioScansResult[BottomLeft], [](SafetyHookContext& ctx)
			{
				*reinterpret_cast<float*>(ctx.esp) = (1.0f - (1.0f / s_instance_->m_aspectRatioScale)) * 0.5f;
			});

			m_videoBottomRightHook = safetyhook::create_mid(m_videosAspectRatioScansResult[BottomRight], [](SafetyHookContext& ctx)
			{
				*reinterpret_cast<float*>(ctx.esp) = (1.0f + (1.0f / s_instance_->m_aspectRatioScale)) * 0.5f;
			});

			m_videoTopRightHook = safetyhook::create_mid(m_videosAspectRatioScansResult[TopRight], [](SafetyHookContext& ctx)
			{
				*reinterpret_cast<float*>(ctx.esp) = (1.0f + (1.0f / s_instance_->m_aspectRatioScale)) * 0.5f;
			});
		}

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "8B 48 ?? 6A ?? 51 8B CE 68",
		"D8 48 ?? 6A ?? 51 8B CE D9 1C ?? E8 ?? ?? ?? ?? 8B 4C 24 ?? 51 8B CE E8 ?? ?? ?? ?? 5E C2 ?? ?? CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC FF 25",
		"8B 42 ?? 8B 16 8B 3D", "8B 48 ?? A1 ?? ?? ?? ?? 51");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Hipfire Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Hipfire] - (std::uint8_t*)ExeModule());
			spdlog::info("Zoom Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Zoom] - (std::uint8_t*)ExeModule());
			spdlog::info("Zoom In Speed Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[ZoomInSpeed] - (std::uint8_t*)ExeModule());
			spdlog::info("Zoom Out Speed Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[ZoomOutSpeed] - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScansResult, Hipfire, Zoom, 0, 3);

			m_hipfireFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Hipfire], [](SafetyHookContext& ctx)
			{
				s_instance_->m_currentHipfireFOV = Memory::ReadMem(ctx.eax + 0x1C);
				s_instance_->m_newHipfireFOV = s_instance_->m_currentHipfireFOV * s_instance_->m_hipfireFOVFactor;
				ctx.ecx = std::bit_cast<uintptr_t>(s_instance_->m_newHipfireFOV);
			});

			m_zoomFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Zoom], [](SafetyHookContext& ctx)
			{
				s_instance_->m_currentZoomFOV = Memory::ReadMem(ctx.eax + 0x1C);
				s_instance_->m_newZoomFOV = s_instance_->m_currentZoomFOV / s_instance_->m_zoomFactor;
				FPU::FMUL(s_instance_->m_newZoomFOV);
			});

			m_zoomInSpeedHook = safetyhook::create_mid(m_cameraFOVScansResult[ZoomInSpeed] + 3, [](SafetyHookContext& ctx)
			{
				ctx.eax = std::bit_cast<std::uint32_t>(std::bit_cast<float>(ctx.eax) / s_instance_->m_zoomSpeedFactor);
			});

			m_zoomOutSpeedHook = safetyhook::create_mid(m_cameraFOVScansResult[ZoomOutSpeed] + 3, [](SafetyHookContext& ctx)
			{
				ctx.ecx = std::bit_cast<std::uint32_t>(std::bit_cast<float>(ctx.ecx) / s_instance_->m_zoomSpeedFactor);
			});
		}

		m_hudScansResult = Memory::PatternScan(ExeModule(),
		"68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? E8",
		"6A ?? 68 ?? ?? ?? ?? 64 A1 ?? ?? ?? ?? 50 64 89 25 ?? ?? ?? ?? 51 56 8B F1 89 74 24 ?? E8 ?? ?? ?? ?? 33 C0 C7 06",
		"8B 17 6A ?? 8B CF C6 44 24 ?? ?? FF 92 ?? ?? ?? ?? 8B 4C 24 ?? 5F 8B C6 5E 64 89 0D ?? ?? ?? ?? 83 C4 ?? C2 ?? ?? CC CC CC CC CC CC CC",
		"89 41 ?? 89 51 ?? C2 ?? ?? CC CC CC CC CC CC CC CC CC CC CC CC CC CC CC 8B 41 ?? 8B 54 24 ?? 89 02 8B 41 ?? 8B 4C 24 ?? 89 01 C2 ?? ?? CC CC CC CC CC CC CC CC CC CC CC 8B 44 24 ?? 89 41",
		"8D 5F ?? 56 8B CB E8", "8B 48 ?? 85 C9 74 ?? F6 40", "E8 ?? ?? ?? ?? B0 ?? 83 C4 ?? 88 44 24");
		if (Memory::AreAllSignaturesValid(m_hudScansResult) == true)
		{
			spdlog::info("HUD Scale Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[Scale] - (std::uint8_t*)ExeModule());
			spdlog::info("Sprite Constructor: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[SpriteConstructor] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Root Sprite Return: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[HUDRootReturn] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Offset Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[HUDOffset] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Song Sprite Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[HUDSongSprite] - (std::uint8_t*)ExeModule());
			spdlog::info("Fullscreen Overlays Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[FullscreenOverlays] - (std::uint8_t*)ExeModule());
			spdlog::info("Loading Screen Projection Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[Loadscreen] - (std::uint8_t*)ExeModule());

			m_spriteConstructorHook = safetyhook::create_mid(m_hudScansResult[SpriteConstructor], [](SafetyHookContext& ctx)
			{
				auto& sprites = s_instance_->m_hudSprites;
				sprites.erase(ctx.ecx);

				if (*reinterpret_cast<uintptr_t*>(ctx.esp) == reinterpret_cast<uintptr_t>(s_instance_->m_hudScansResult[HUDRootReturn]))
				{
					const char* hudName = reinterpret_cast<const char*>(ctx.ecx - 0x2C);
					sprites[ctx.ecx] = std::string(hudName, strnlen_s(hudName, 32));
				}
			});

			m_hudOffsetHook = safetyhook::create_mid(m_hudScansResult[HUDOffset], [](SafetyHookContext& ctx)
			{
				if (s_instance_->m_hudMode != 1)
				{
					return;
				}

				const auto& sprites = s_instance_->m_hudSprites;
				const auto it = sprites.find(ctx.ecx);

				if (it == sprites.end())
				{
					return;
				}

				const std::string& hudName = it->second;
				float newX = std::bit_cast<float>(ctx.eax);

				if (Util::stringcmp_caseless(hudName, "health") || Util::stringcmp_caseless(hudName, "radar") || Util::stringcmp_caseless(hudName, "song"))
				{
					newX -= s_instance_->m_hudOffset;
				}
				else if (Util::stringcmp_caseless(hudName, "weapon") || Util::stringcmp_caseless(hudName, "lobbed"))
				{
					newX += s_instance_->m_hudOffset;
				}

				ctx.eax = std::bit_cast<uintptr_t>(newX);
			});

			m_hudSongSpriteHook = safetyhook::create_mid(m_hudScansResult[HUDSongSprite], [](SafetyHookContext& ctx)
			{
				const uintptr_t rootSprite = ctx.edi + 0x30;
				s_instance_->m_hudSprites[rootSprite] = "song";
			});

			m_fullscreenOverlayHook = safetyhook::create_mid(m_hudScansResult[FullscreenOverlays], [](SafetyHookContext& ctx)
			{
				const uintptr_t texture = *reinterpret_cast<uintptr_t*>(ctx.eax + 0x10);

				if (texture != 0)
				{
					return;
				}

				float& x1 = *reinterpret_cast<float*>(ctx.edi - 0x30);
				float& x2 = *reinterpret_cast<float*>(ctx.edi - 0x24);
				float& x3 = *reinterpret_cast<float*>(ctx.edi - 0x18);
				float& x4 = *reinterpret_cast<float*>(ctx.edi - 0x0C);
				const float minX = (std::min)({ x1, x2, x3, x4 });
				const float maxX = (std::max)({ x1, x2, x3, x4 });

				if (minX <= 0.001f && maxX >= 0.999f && minX >= -0.05f && maxX <= 1.05f)
				{
					x1 = (x1 - 0.5f) * s_instance_->m_aspectRatioScale + 0.5f;
					x2 = (x2 - 0.5f) * s_instance_->m_aspectRatioScale + 0.5f;
					x3 = (x3 - 0.5f) * s_instance_->m_aspectRatioScale + 0.5f;
					x4 = (x4 - 0.5f) * s_instance_->m_aspectRatioScale + 0.5f;
				}
			});

			m_loadingScreenHook = safetyhook::create_mid(m_hudScansResult[Loadscreen], [](SafetyHookContext& ctx)
			{
				const float newProjectionWidth = 4.05f * s_instance_->m_aspectRatioScale;
				*reinterpret_cast<float*>(ctx.esp) = -newProjectionWidth;
				*reinterpret_cast<float*>(ctx.esp + 0x4) = newProjectionWidth;
			});
		}

		if (m_runMultipleInstances == true)
		{
			m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "0F 84 ?? ?? ?? ?? FF D7");
			if (m_multipleInstancesCheckScanResult)
			{
				spdlog::info("Multiple Instances Check Scan: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_multipleInstancesCheckScanResult, 6);
				Memory::WriteNOPs(m_multipleInstancesCheckScanResult + 11, 6);
			}
			else
			{
				spdlog::error("Failed to locate multiple instances check scan memory address.");
				return;
			}
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "6A ?? 68 ?? ?? ?? ?? 8D 4C 24 ?? C6 44 24");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScanResult, "\xE9\x80\x00\x00\x00\x90\x90");
			}
			else
			{
				spdlog::error("Failed to locate skip intro videos scan memory address.");
				return;
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	float m_newHUDScale = 1.0f;
	float m_hudOffset = 1.0f;
	int m_hudMode = 1;
	float m_hipfireFOVFactor = 1.0f;
	float m_zoomFactor = 1.0f;
	float m_currentHipfireFOV = 1.0f;
	float m_currentZoomFOV = 1.0f;
	float m_newHipfireFOV = 1.0f;
	float m_newZoomFOV = 1.0f;	
	float m_zoomSpeedFactor = 1.0f;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;

	std::vector<std::uint8_t*> m_hudScansResult{};
	std::unordered_map<uintptr_t, std::string> m_hudSprites{};
	uintptr_t m_briefingImageSprite = 0;

	SafetyHookMid m_resolutionGlobalsHook{};
	SafetyHookMid m_videoTopLeftHook{};
	SafetyHookMid m_videoBottomLeftHook{};
	SafetyHookMid m_videoBottomRightHook{};
	SafetyHookMid m_videoTopRightHook{};
	SafetyHookMid m_spriteConstructorHook{};
	SafetyHookMid m_hudOffsetHook{};
	SafetyHookMid m_hudSongSpriteHook{};
	SafetyHookMid m_fullscreenOverlayHook{};
	SafetyHookMid m_briefingImageSpriteHook{};
	SafetyHookMid m_briefingImageScaleHook{};
	SafetyHookMid m_loadingScreenHook{};
	SafetyHookMid m_hipfireFOVHook{};
	SafetyHookMid m_zoomFOVHook{};
	SafetyHookMid m_zoomInSpeedHook{};
	SafetyHookMid m_zoomOutSpeedHook{};

	std::uint8_t* m_resolutionScanResult = nullptr;
	std::vector<std::uint8_t*> m_videosAspectRatioScansResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::uint8_t* m_zoomInSpeedScanResult = nullptr;
	std::uint8_t* m_zoomOutSpeedScanResult = nullptr;
	std::uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;

	enum VideoInstructionsIndices
	{
		TopLeft,
		BottomLeft,
		BottomRight,
		TopRight
	};

	enum HUDInstructionsIndices
	{
		Scale,
		SpriteConstructor,
		HUDRootReturn,
		HUDOffset,
		HUDSongSprite,
		FullscreenOverlays,
		Loadscreen
	};

	enum BriefingImageInstructionsIndices
	{
		BriefingImageSprite,
		BriefingImageScale
	};

	enum CameraFOVInstructionsIndices
	{
		Hipfire,
		Zoom,
		ZoomInSpeed,
		ZoomOutSpeed
	};

	inline static TwentyFiveToLifeFix* s_instance_ = nullptr;
};

static std::unique_ptr<TwentyFiveToLifeFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<TwentyFiveToLifeFix>(hModule);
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