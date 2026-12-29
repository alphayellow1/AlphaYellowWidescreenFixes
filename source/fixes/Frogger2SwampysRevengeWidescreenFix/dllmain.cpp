#include "..\..\common\FixBase.hpp"

class Frogger2Fix final : public FixBase
{
public:
	explicit Frogger2Fix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~Frogger2Fix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "Frogger2SwampysRevengeWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.5";
	}

	const char* TargetName() const override
	{
		return "Frogger 2: Swampy's Revenge";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Frogger2(1).exe");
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
		m_resolutionScansResult = Memory::PatternScan(ExeModule(), "BB ?? ?? ?? ?? 8B 16", "8B 8C 24 ?? ?? ?? ?? 8B 94 24",
		"A1 ?? ?? ?? ?? 33 F6 56", "A1 ?? ?? ?? ?? 81 EC ?? ?? ?? ?? 53");
		if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
		{
			spdlog::info("Resolution List Unlock Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ListUnlock] - (std::uint8_t*)ExeModule());
			spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[WidthHeight] - (std::uint8_t*)ExeModule());
			spdlog::info("Bink Video Rectangle Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[BinkVideoRect] - (std::uint8_t*)ExeModule());
			spdlog::info("Bink Video Handle Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[BinkVideoHandle] - (std::uint8_t*)ExeModule());

			Memory::PatchBytes(m_resolutionScansResult[ListUnlock] + 1, "\x01");
			Memory::PatchBytes(m_resolutionScansResult[ListUnlock] + 57, "\x00");
			
			m_resolutionHook = safetyhook::create_mid(m_resolutionScansResult[WidthHeight], [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = Memory::ReadMem(ctx.esp + 0x88);
				s_instance_->m_newResY = Memory::ReadMem(ctx.esp + 0x8C);
				s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_newResX) / static_cast<float>(s_instance_->m_newResY);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
			});

			m_binkVideoRectHook = safetyhook::create_mid(m_resolutionScansResult[BinkVideoRect], [](SafetyHookContext & ctx)
			{
				const uintptr_t binkHandleAddress = Memory::GetPointerFromAddress(s_instance_->m_resolutionScansResult[BinkVideoHandle] + 1, Memory::PointerMode::Absolute);
				const uintptr_t binkHandle = Memory::ReadMem(binkHandleAddress);

				if (binkHandle == 0 || s_instance_->m_newResX <= 0 || s_instance_->m_newResY <= 0)
				{
					return;
				}

				const std::int32_t screenWidth = s_instance_->m_newResX;
				const std::int32_t screenHeight = s_instance_->m_newResY;

				const std::uint32_t videoWidth = Memory::ReadMem(binkHandle);
				const std::uint32_t videoHeight = Memory::ReadMem(binkHandle + 0x4);

				std::int32_t drawWidth = 0;
				std::int32_t drawHeight = 0;

				if (static_cast<std::int64_t>(screenWidth) * videoHeight <=static_cast<std::int64_t>(screenHeight) * videoWidth)
				{
					drawWidth = screenWidth;
					drawHeight = static_cast<std::int32_t>(static_cast<std::int64_t>(drawWidth) * videoHeight / videoWidth);
				}
				else
				{
					drawHeight = screenHeight;
					drawWidth = static_cast<std::int32_t>(static_cast<std::int64_t>(drawHeight) * videoWidth / videoHeight);
				}

				RECT& destinationRect = Memory::ReadMem(ctx.esp + 0x10);
				destinationRect.left = (screenWidth - drawWidth) / 2;
				destinationRect.top = (screenHeight - drawHeight) / 2;
				destinationRect.right = destinationRect.left + drawWidth;
				destinationRect.bottom = destinationRect.top + drawHeight;
			});
		}

		m_hudScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? 83 C4 ?? EB ?? DB 44 24", "E8 ?? ?? ?? ?? 83 C4 ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? A1",
		"66 83 7E ?? ?? 74 ?? 0F BF 44 24", "F6 46 ?? ?? 0F 84 ?? ?? ?? ?? 33 C0", "8B 0D ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? 89 4C 24 ?? DF 6C 24 ?? 0F BF 56", "56 68 ?? ?? ?? ?? 6A ?? 51",
		"E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 85 C0 74 ?? E8", "A1 ?? ?? ?? ?? 33 C9 89 4C 24 1C BE FE FF FF FF 8D 50 02 3B D6 89 74 24 18");
		if (Memory::AreAllSignaturesValid(m_hudScansResult))
		{
			spdlog::info("HUD Overlay Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[Overlay] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Rotated Overlay Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[RotatedOverlay] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Text Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[Text] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Text Visibility Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[TextVisibility] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Text Width Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[TextWidth] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Backdrop Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[Backdrop] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Loading Bar Instruction Scan: Address is {:s}+{:X}", ExeName(), m_hudScansResult[LoadingBar] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Scrolling Background instruction found at {}+{:X}", ExeName(), m_hudScansResult[ScrollingBackground] - (std::uint8_t*)ExeModule());

			m_hudOverlayHook = safetyhook::create_mid(m_hudScansResult[Overlay], [](SafetyHookContext& ctx)
			{
				const float hudWidth = s_instance_->m_newResY * (4.0f / 3.0f);
				const float hudScale = hudWidth / s_instance_->m_newResX;
				const float hudOffset = (s_instance_->m_newResX - hudWidth) / 2.0f;

				float& x = *reinterpret_cast<float*>(ctx.esp);
				float& width = *reinterpret_cast<float*>(ctx.esp + 0xC);

				x = x * hudScale + hudOffset;
				width *= hudScale;
			});

			m_hudRotatedOverlayHook = safetyhook::create_mid(m_hudScansResult[RotatedOverlay], [](SafetyHookContext& ctx)
			{
				const float hudWidth = s_instance_->m_newResY * (4.0f / 3.0f);
				const float hudScale = hudWidth / s_instance_->m_newResX;
				const float hudOffset = (s_instance_->m_newResX - hudWidth) / 2.0f;

				float& x = *reinterpret_cast<float*>(ctx.esp);
				float& width = *reinterpret_cast<float*>(ctx.esp + 0xC);

				x = x * hudScale + hudOffset;
				width *= hudScale;
			});

			m_hudTextHook = safetyhook::create_mid(m_hudScansResult[Text], [](SafetyHookContext& ctx)
			{
				if (s_instance_->m_newResX <= 0 || s_instance_->m_newResY <= 0)
				{
					return;
				}

				const float hudWidth = s_instance_->m_newResY * m_oldAspectRatio;
				const float hudScale = hudWidth / s_instance_->m_newResX;
				const float hudOffset = (s_instance_->m_newResX - hudWidth) / 2.0f;

				float& fontScale = *reinterpret_cast<float*>(ctx.esp + 0x10);
				std::int32_t& x = *reinterpret_cast<std::int32_t*>(ctx.esp + 0x14);

				const auto currentX = *reinterpret_cast<std::int16_t*>(ctx.esi + 0x06);
				const auto targetX = *reinterpret_cast<std::int16_t*>(ctx.esi + 0x0A);

				const bool horizontalScrolling = currentX != targetX;
				const bool outsideScreen = currentX < 0 || currentX > 4095;

				fontScale *= hudScale;

				if (!horizontalScrolling && !outsideScreen)
				{
					x = static_cast<std::int32_t>(std::lround(x * hudScale + hudOffset));
				}
			});

			auto* exeBase = reinterpret_cast<std::uint8_t*>(ExeModule());

			m_hudTextSkipAddress = reinterpret_cast<std::uintptr_t>(exeBase + 0x33254);

			m_hudTextVisibilityHook = safetyhook::create_mid(m_hudScansResult[TextVisibility], [](SafetyHookContext& ctx)
			{
				const auto currentX = *reinterpret_cast<std::int16_t*>(ctx.esi + 0x06);
				const auto targetX = *reinterpret_cast<std::int16_t*>(ctx.esi + 0x0A);
				const auto scrollState = *reinterpret_cast<std::uint32_t*>(ctx.esi + 0x14);

				if (scrollState == 0 && currentX == targetX && (targetX < 0 || targetX > 4095))
				{
					ctx.eip = s_instance_->m_hudTextSkipAddress;
				}
			});

			m_hudTextWidthHook = safetyhook::create_mid(m_hudScansResult[TextWidth] + 0x6, [](SafetyHookContext& ctx)
			{
				ctx.ecx = static_cast<std::uint32_t>(std::lround(s_instance_->m_newResY * (4.0f / 3.0f)));
			});

			m_hudBackdropHook = safetyhook::create_mid(m_hudScansResult[Backdrop] + 0xB, [](SafetyHookContext& ctx)
			{
				const float hudWidth = s_instance_->m_newResY * (4.0f / 3.0f);
				const float hudOffset = (s_instance_->m_newResX - hudWidth) / 2.0f;

				static thread_local RECT backdropRect{};

				backdropRect.left = static_cast<LONG>(std::lround(hudOffset));
				backdropRect.top = 0;
				backdropRect.right = static_cast<LONG>(std::lround(hudOffset + hudWidth));
				backdropRect.bottom = static_cast<LONG>(s_instance_->m_newResY);

				*reinterpret_cast<RECT**>(ctx.esp) = &backdropRect;
			});

			m_hudLoadingBarHook = safetyhook::create_mid(m_hudScansResult[LoadingBar], [](SafetyHookContext& ctx)
			{
				const float hudWidth = s_instance_->m_newResY * (4.0f / 3.0f);
				const float hudScale = hudWidth / s_instance_->m_newResX;
				const float hudOffset = (s_instance_->m_newResX - hudWidth) / 2.0f;

				ctx.edi = static_cast<std::uint32_t>(std::lround(ctx.edi * hudScale + hudOffset));
				ctx.esi = static_cast<std::uint32_t>(std::lround(ctx.esi * hudScale + hudOffset));
			});

			m_hudScrollingBackgroundWidthHook = safetyhook::create_mid(m_hudScansResult[ScrollingBackground], [](SafetyHookContext& ctx)
			{
				float& backgroundWidth = *reinterpret_cast<float*>(ctx.esp + 0x10);
				backgroundWidth = s_instance_->m_newResY * (4.0f / 3.0f);
			});

			m_hudScrollingBackgroundColumnsHook = safetyhook::create_mid(m_hudScansResult[ScrollingBackground] + 328, [](SafetyHookContext& ctx)
			{
				const float aspectRatioScale = (static_cast<float>(s_instance_->m_newResX) / s_instance_->m_newResY) / (4.0f / 3.0f);
				ctx.esi = static_cast<std::uint32_t>(std::ceil(ctx.esi * aspectRatioScale));
			});

			m_hudScrollingBackgroundSpeedHook = safetyhook::create_mid(m_hudScansResult[ScrollingBackground] + 352, [](SafetyHookContext& ctx)
			{
				ctx.eax = static_cast<std::uint32_t>(std::lround(s_instance_->m_newResY * (4.0f / 3.0f)));
			});
		}

		m_cullingChecksScansResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D9 E0 D8 1E", "D9 05 ?? ?? ?? ?? D9 E0 D8 5A",
		"D9 05 ?? ?? ?? ?? D9 E0 D8 9A ?? ?? ?? ?? DF E0 F6 C4 ?? 0F 84 ?? ?? ?? ?? D9 82 ?? ?? ?? ?? D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 0F 84 ?? ?? ?? ?? D9 05",
		"D9 05 ?? ?? ?? ?? D9 E0 D8 9A ?? ?? ?? ?? DF E0 F6 C4 ?? 0F 84 ?? ?? ?? ?? D9 82 ?? ?? ?? ?? D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 0F 84 ?? ?? ?? ?? D9 82",
		"B8 ?? ?? ?? ?? 5B 81 C4 ?? ?? ?? ?? C3 5F 5E 5D 33 C0 5B 81 C4 ?? ?? ?? ?? C3 90 90 90 90 90 90 90 90 90 90 90 90 90 81 EC",
		"75 ?? D9 44 24 ?? D8 44 24", "74 ?? A1 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B 0D", "0F 85 ?? ?? ?? ?? 8B 48");
		if (Memory::AreAllSignaturesValid(m_cullingChecksScansResult) == true)
		{
			spdlog::info("Landscape Polygon Culling 1 Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[LandscapePolygonCulling1] - (std::uint8_t*)ExeModule());
			spdlog::info("Landscape Polygon Culling 2 Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[LandscapePolygonCulling2] - (std::uint8_t*)ExeModule());
			spdlog::info("Landscape Polygon Culling 3 Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[LandscapePolygonCulling3] - (std::uint8_t*)ExeModule());
			spdlog::info("Landscape Polygon Culling 4 Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[LandscapePolygonCulling4] - (std::uint8_t*)ExeModule());
			spdlog::info("Actor Culling Result Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[ActorCullingResult] - (std::uint8_t*)ExeModule());
			spdlog::info("Actor Culling Branch Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[ActorCullingBranch] - (std::uint8_t*)ExeModule());
			spdlog::info("Actor Visibility Check Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[ActorVisibilityCheck] - (std::uint8_t*)ExeModule());
			spdlog::info("Actor Rejection Check Scan: Address is {:s}+{:X}", ExeName(), m_cullingChecksScansResult[ActorRejectionCheck] - (std::uint8_t*)ExeModule());

			// Landscape polygon culling
			Memory::PatchBytes(m_cullingChecksScansResult[LandscapePolygonCulling1], "\xEB\x44");
			Memory::PatchBytes(m_cullingChecksScansResult[LandscapePolygonCulling2], "\xEB\x48");
			Memory::PatchBytes(m_cullingChecksScansResult[LandscapePolygonCulling3], "\xEB\x56");
			Memory::PatchBytes(m_cullingChecksScansResult[LandscapePolygonCulling4], "\xEB\x60");

			// Actor culling
			Memory::PatchBytes(m_cullingChecksScansResult[ActorCullingResult], "\xB8\x00\x00\x00\x00");
			Memory::PatchBytes(m_cullingChecksScansResult[ActorCullingBranch], "\xE9\x76\x01\x00\x00");
			Memory::PatchBytes(m_cullingChecksScansResult[ActorVisibilityCheck], "\xEB\x0D");
			Memory::WriteNOPs(m_cullingChecksScansResult[ActorRejectionCheck], 6);
		}

		m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "C7 05 ?? ?? ?? ?? ?? ?? ?? ?? D9 1D");
		if (m_cameraFOVScanResult)
		{
			spdlog::info("Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

			m_cameraFOVAddress = Memory::GetPointerFromAddress(m_cameraFOVScanResult + 2, Memory::PointerMode::Absolute);

			Memory::WriteNOPs(m_cameraFOVScanResult, 10);

			m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newCameraFOV = (uint32_t)((m_originalCameraFOV / s_instance_->m_aspectRatioScale) / s_instance_->m_fovFactor);

				Memory::Write(s_instance_->m_cameraFOVAddress, s_instance_->m_newCameraFOV);
			});
		}
		else
		{
			spdlog::error("Failed to locate camera FOV instruction memory address.");
			return;
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "6A ?? E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 83 C4 ?? 85 C0 75 ?? 6A ?? E8 ?? ?? ?? ?? A1");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScanResult, "\xEB\x2E");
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
	static constexpr uint32_t m_originalCameraFOV = 450;

	bool m_skipIntroVideos = true;

	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::uint8_t* m_cameraFOVScanResult{};
	std::uint8_t* m_skipIntroVideosScanResult{};
	std::vector<std::uint8_t*> m_hudScansResult{};
	std::vector<std::uint8_t*> m_cullingChecksScansResult{};

	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_cameraFOVHook{};
	SafetyHookMid m_binkVideoRectHook{};
	SafetyHookMid m_hudOverlayHook{};
	SafetyHookMid m_hudRotatedOverlayHook{};
	SafetyHookMid m_hudTextHook{};
	SafetyHookMid m_hudTextVisibilityHook{};
	SafetyHookMid m_hudTextWidthHook{};
	SafetyHookMid m_hudBackdropHook{};
	SafetyHookMid m_hudLoadingBarHook{};
	SafetyHookMid m_hudScrollingBackgroundWidthHook{};
	SafetyHookMid m_hudScrollingBackgroundColumnsHook{};
	SafetyHookMid m_hudScrollingBackgroundSpeedHook{};

	uintptr_t m_cameraFOVAddress = 0;
	uintptr_t m_hudTextSkipAddress = 0;
	uint32_t m_newCameraFOV = 0;

	enum ResolutionListsIndices
	{
		ListUnlock,
		WidthHeight,
		BinkVideoRect,
		BinkVideoHandle
	};

	enum HUDInstructionsIndices
	{
		Overlay,
		RotatedOverlay,
		Text,
		TextVisibility,
		TextWidth,
		Backdrop,
		LoadingBar,
		ScrollingBackground
	};

	enum CullingChecksIndices
	{
		LandscapePolygonCulling1,
		LandscapePolygonCulling2,
		LandscapePolygonCulling3,
		LandscapePolygonCulling4,
		ActorCullingResult,
		ActorCullingBranch,
		ActorVisibilityCheck,
		ActorRejectionCheck
	};
	
	inline static Frogger2Fix* s_instance_ = nullptr;
};

static std::unique_ptr<Frogger2Fix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<Frogger2Fix>(hModule);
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