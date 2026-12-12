#include "..\..\common\FixBase.hpp"
#include <set>

class GotchaExtremePaintballFix final : public FixBase
{
public:
	explicit GotchaExtremePaintballFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~GotchaExtremePaintballFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "GotchaExtremePaintballWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.2.1";
	}

	const char* TargetName() const override
	{
		return "Gotcha: Extreme Paintball";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::Direct;
		// return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Gotcha.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "HipfireFOVFactor", m_hipfireFOVFactor);
		inipp::get_value(ini.sections["Settings"], "ZoomFOVFactor", m_zoomFOVFactor);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		spdlog_confparse(m_hipfireFOVFactor);
		spdlog_confparse(m_zoomFOVFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
	}

	void ApplyFix() override
	{
		PatchResolutionListToSystemModes();

		m_vision71DllModule = Memory::GetHandle("vision71.dll");
		m_vision71DllModuleName = Memory::GetModuleName(m_vision71DllModule);

		m_resolutionScanResult = Memory::PatternScan(m_vision71DllModule, "8B 5C 24 ?? 55 8B 6C 24 ?? 8D 04 2A");
		if (m_resolutionScanResult)
		{
			spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", m_vision71DllModuleName.c_str(), m_resolutionScanResult - (std::uint8_t*)m_vision71DllModule);

			m_resolutionWidthHook = safetyhook::create_mid(m_resolutionScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = Memory::ReadMem(ctx.esp + 0xC);
			});

			m_resolutionHeightHook = safetyhook::create_mid(m_resolutionScanResult + 38, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResY = Memory::ReadMem(ctx.esp + 0x1C);

				s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_newResX) / static_cast<float>(s_instance_->m_newResY);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
				s_instance_->WriteStaticFOV();
			});
		}

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "B8 ?? ?? ?? ?? 89 86 ?? ?? ?? ?? 89 86 ?? ?? ?? ?? 89 86 ?? ?? ?? ?? 89 9E",
		"8B 80 ?? ?? ?? ?? 89 86 ?? ?? ?? ?? 89 8E");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Hipfire Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Hipfire] - (std::uint8_t*)ExeModule());
			spdlog::info("Zoom FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[Zoom] - (std::uint8_t*)ExeModule());			

			Memory::WriteNOPs(m_cameraFOVScansResult[Zoom], 6);

			m_zoomFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Zoom], [](SafetyHookContext& ctx)
			{
				float& fCurrentZoomFOV = Memory::ReadMem(ctx.eax + 0x3A8);
				s_instance_->m_newZoomFOV = Maths::CalculateNewFOV_DegBased(fCurrentZoomFOV, s_instance_->m_aspectRatioScale) / s_instance_->m_zoomFOVFactor;
				ctx.eax = std::bit_cast<uintptr_t>(s_instance_->m_newZoomFOV);
			});
		}

		m_videoAspectRatioScansResult = Memory::PatternScan(ExeModule(), "8B 4E ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? A1", "6A ?? 6A ?? 8B C8 E8 ?? ?? ?? ?? 68",
		"8B 4E ?? 85 C9 74 ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? D9 1C 24 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? D9 1C 24 8B 4E ?? E8 ?? ?? ?? ?? 8B 4E ?? 68");
		if (Memory::AreAllSignaturesValid(m_videoAspectRatioScansResult) == true)
		{
			spdlog::info("Video Screen Mask Instructions: Address is {:s}+{:x}", ExeName().c_str(), m_videoAspectRatioScansResult[ScreenMask] - (std::uint8_t*)ExeModule());
			spdlog::info("Menu Video Size Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videoAspectRatioScansResult[MenuVideo] - (std::uint8_t*)ExeModule());
			spdlog::info("Menu Video Update Instructions: Address is {:s}+{:x}", ExeName().c_str(), m_videoAspectRatioScansResult[VideoUpdate] - (std::uint8_t*)ExeModule());

			m_videoPositionHook = safetyhook::create_mid(m_videoAspectRatioScansResult[ScreenMask] + 7, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				const float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;
				const float videoX = (screenWidth - videoWidth) * 0.5f;
				const float videoY = (screenHeight - videoHeight) * 0.5f;

				Memory::Write(ctx.esp, videoX);
				Memory::Write(ctx.esp + 4, videoY);
			});

			m_videoSizeHook = safetyhook::create_mid(m_videoAspectRatioScansResult[ScreenMask] + 28, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				const float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;

				Memory::Write(ctx.esp, videoWidth);
				Memory::Write(ctx.esp + 4, videoHeight);
			});

			m_menuVideoPositionHook = safetyhook::create_mid(m_videoAspectRatioScansResult[MenuVideo] + 6, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				constexpr float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;
				const float videoX = (screenWidth - videoWidth) * 0.5f;
				const float videoY = (screenHeight - videoHeight) * 0.5f;

				Memory::Write(ctx.esp, videoX);
				Memory::Write(ctx.esp + 4, videoY);
			});

			m_menuVideoSizeHook = safetyhook::create_mid(m_videoAspectRatioScansResult[MenuVideo] + 40, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				constexpr float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;

				Memory::Write(ctx.esp, videoWidth);
				Memory::Write(ctx.esp + 4, videoHeight);
			});

			m_menuVideoUpdatePositionHook = safetyhook::create_mid(m_videoAspectRatioScansResult[VideoUpdate] + 11, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				constexpr float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;
				const float videoX = (screenWidth - videoWidth) * 0.5f;
				const float videoY = (screenHeight - videoHeight) * 0.5f;

				Memory::Write(ctx.esp, videoX);
				Memory::Write(ctx.esp + 4, videoY);
			});

			m_menuVideoUpdateSizeHook = safetyhook::create_mid(m_videoAspectRatioScansResult[VideoUpdate] + 45, [](SafetyHookContext& ctx)
			{
				const float screenWidth = static_cast<float>(s_instance_->m_newResX);
				const float screenHeight = static_cast<float>(s_instance_->m_newResY);
				constexpr float videoAspect = 4.0f / 3.0f;
				const float videoWidth = std::min(screenWidth, screenHeight * videoAspect);
				const float videoHeight = videoWidth / videoAspect;

				Memory::Write(ctx.esp, videoWidth);
				Memory::Write(ctx.esp + 4, videoHeight);
			});
		}

		if (m_runMultipleInstances == true)
		{
			m_runMultipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "74 ?? 6A ?? FF 15 ?? ?? ?? ?? A1");
			if (m_runMultipleInstancesCheckScanResult)
			{
				spdlog::info("Multiple Instance Check Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_runMultipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_runMultipleInstancesCheckScanResult, "\xEB");
			}
			else
			{
				spdlog::error("Failed to locate multiple instance check instruction memory address.");
				return;
			}
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "C6 47 ?? ?? C6 47 ?? ?? C6 47 ?? ?? FF 50");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScanResult + 3, "\x00");
			}
			else
			{
				spdlog::error("Failed to locate skip intro videos instruction memory address.");
				return;
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_originalHipfireFOV = 90.0f;

	HMODULE m_vision71DllModule = nullptr;
	std::string m_vision71DllModuleName = "";

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;

	SafetyHookMid m_resolutionWidthHook{};
	SafetyHookMid m_resolutionHeightHook{};
	SafetyHookMid m_zoomFOVHook{};
	SafetyHookMid m_videoPositionHook{};
	SafetyHookMid m_videoSizeHook{};
	SafetyHookMid m_menuVideoPositionHook{};
	SafetyHookMid m_menuVideoSizeHook{};
	SafetyHookMid m_menuVideoUpdatePositionHook{};
	SafetyHookMid m_menuVideoUpdateSizeHook{};

	std::uint8_t* m_resolutionScanResult = nullptr;
	std::uint8_t* m_videoScreenMaskScanResult = nullptr;
	std::uint8_t* m_runMultipleInstancesCheckScanResult = nullptr;
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;
	std::uint8_t* m_menuVideoUpdateScanResult = nullptr;
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::vector<std::uint8_t*> m_videoAspectRatioScansResult{};

	float m_hipfireFOVFactor = 0.0f;
	float m_zoomFOVFactor = 0.0f;

	float m_newHipfireFOV = 0.0f;
	float m_newZoomFOV = 0.0f;

	enum VideoAspectRatioInstructionsIndex
	{
		ScreenMask,
		MenuVideo,
		VideoUpdate
	};

	enum CameraFOVInstructionsIndex
	{
		Hipfire,
		Zoom
	};

	struct ResolutionEntry
	{
		uint32_t Width;
		uint32_t Height;
	};

	std::vector<ResolutionEntry> gResolutionTable;

	std::vector<ResolutionEntry> GetAvailableDisplayResolutions()
	{
		std::set<std::pair<uint32_t, uint32_t>> uniqueResolutions;

		DEVMODEW devMode{};
		devMode.dmSize = sizeof(devMode);

		for (DWORD modeIndex = 0; EnumDisplaySettingsW(nullptr, modeIndex, &devMode); ++modeIndex)
		{
			uint32_t width = static_cast<uint32_t>(devMode.dmPelsWidth);
			uint32_t height = static_cast<uint32_t>(devMode.dmPelsHeight);

			uniqueResolutions.insert({ width, height });

			ZeroMemory(&devMode, sizeof(devMode));
			devMode.dmSize = sizeof(devMode);
		}

		std::vector<ResolutionEntry> result;
		result.reserve(uniqueResolutions.size());

		for (const auto& [width, height] : uniqueResolutions)
		{
			result.push_back({ width, height });
		}

		std::sort(result.begin(), result.end(), [](const ResolutionEntry& a, const ResolutionEntry& b)
		{
			if (a.Width != b.Width)
			{
				return a.Width < b.Width;
			}

			return a.Height < b.Height;
		});

		return result;
	}

	void PatchResolutionListToSystemModes()
	{
		gResolutionTable = GetAvailableDisplayResolutions();

		if (gResolutionTable.empty())
		{
			spdlog::error("No display resolutions were found.");
			return;
		}

		if (gResolutionTable.size() > 127)
		{
			spdlog::warn("Resolution count {} is too high for existing cmp eax, imm8 loop. Clamping to 127.", gResolutionTable.size());

			gResolutionTable.resize(127);
		}

		const uintptr_t tableStart = reinterpret_cast<uintptr_t>(gResolutionTable.data());
		const uintptr_t tableEnd = tableStart + (gResolutionTable.size() * sizeof(ResolutionEntry));

		if (tableStart > 0xFFFFFFFF || tableEnd > 0xFFFFFFFF)
		{
			spdlog::error("Resolution table address does not fit in 32-bit immediate. Start=0x{:X}, End=0x{:X}", tableStart, tableEnd);

			return;
		}

		const uint32_t tableStart32 = static_cast<uint32_t>(tableStart);
		const uint32_t tableHeight32 = static_cast<uint32_t>(tableStart + offsetof(ResolutionEntry, Height));
		const uint32_t tableEnd32 = static_cast<uint32_t>(tableEnd);
		const uint8_t resolutionCount8 = static_cast<uint8_t>(gResolutionTable.size());

		std::uint8_t* resolutionLoopStartScan = Memory::PatternScan(ExeModule(), "BF ?? ?? ?? ?? BB 15 00 00 00 8B FF 8B 4F 04 8B 17");

		if (!resolutionLoopStartScan)
		{
			spdlog::error("Failed to locate resolution loop start instruction.");
			return;
		}

		spdlog::info("Resolution loop start instruction: Address is {:s}+{:x}", ExeName().c_str(), resolutionLoopStartScan - reinterpret_cast<std::uint8_t*>(ExeModule()));

		Memory::Write(resolutionLoopStartScan + 1, tableStart32);

		std::uint8_t* resolutionLoopEndScan = Memory::PatternScan(ExeModule(), "83 C7 08 81 FF ?? ?? ?? ?? 7C BF");

		if (!resolutionLoopEndScan)
		{
			spdlog::error("Failed to locate resolution loop end instruction.");
			return;
		}

		spdlog::info("Resolution loop end instruction: Address is {:s}+{:x}", ExeName().c_str(), resolutionLoopEndScan - reinterpret_cast<std::uint8_t*>(ExeModule()));

		Memory::Write(resolutionLoopEndScan + 5, tableEnd32);

		std::uint8_t* applyResolutionLookupScan = Memory::PatternScan(ExeModule(), "8D 34 C5 ?? ?? ?? ?? 8B 06 3B C1");

		if (!applyResolutionLookupScan)
		{
			spdlog::error("Failed to locate Apply resolution lookup.");
			return;
		}

		spdlog::info("Apply resolution lookup: Address is {:s}+{:x}", ExeName().c_str(), applyResolutionLookupScan - reinterpret_cast<std::uint8_t*>(ExeModule()));

		Memory::Write(applyResolutionLookupScan + 3, tableStart32);

		std::uint8_t* currentResolutionLookupScan = Memory::PatternScan(ExeModule(), "39 0C C5 ?? ?? ?? ?? 75 09 39 14 C5 ?? ?? ?? ?? 74 08 40 83 F8 ?? 7C E8");

		if (!currentResolutionLookupScan)
		{
			spdlog::error("Failed to locate current resolution lookup.");
			return;
		}

		spdlog::info("Current resolution lookup: Address is {:s}+{:x}", ExeName().c_str(), currentResolutionLookupScan - reinterpret_cast<std::uint8_t*>(ExeModule()));

		Memory::Write(currentResolutionLookupScan + 3, tableStart32);
		Memory::Write(currentResolutionLookupScan + 12, tableHeight32);
		Memory::Write(currentResolutionLookupScan + 21, resolutionCount8);
	}

	void WriteStaticFOV()
	{
		m_newHipfireFOV = Maths::CalculateNewFOV_DegBased(m_originalHipfireFOV, m_aspectRatioScale) * m_hipfireFOVFactor;
		Memory::Write(m_cameraFOVScansResult[Hipfire] + 1, m_newHipfireFOV);
	}

	inline static GotchaExtremePaintballFix* s_instance_ = nullptr;
};

static std::unique_ptr<GotchaExtremePaintballFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<GotchaExtremePaintballFix>(hModule);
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