#include "..\..\common\FixBase.hpp"
#include <ddraw.h>

class ExtremeBikerFix final : public FixBase
{
public:
	explicit ExtremeBikerFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~ExtremeBikerFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "EdgarTorronterasExtremeBikerWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.3";
	}

	const char* TargetName() const override
	{
		return "Edgar Torronteras' eXtreme Biker";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::WorkerThread;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "E-Biker.exe");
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
		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "68 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B 0D", "68 ?? ?? ?? ?? 51 C7 05");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			Log::Scan("Menu Camera FOV", m_cameraFOVScansResult[Menu]);
			Log::Scan("Races Camera FOV", m_cameraFOVScansResult[Races]);
		}

		m_resolutionScansResult = Memory::PatternScan(ExeModule(), "0F 82 ?? ?? ?? ?? 3D ?? ?? ?? ?? 0F 87 ?? ?? ?? ?? 81 F9", "8B 74 24 ?? 8B 7C 24 ?? 8B D6");
		if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
		{
			Log::Scan("Resolution List Unlock", m_resolutionScansResult[ResListUnlock]);
			Log::Scan("Resolution Instructions", m_resolutionScansResult[ResWidthHeight]);

			for (int offset : {0, 11, 23, 35, 56, 77})
			{
				Memory::WriteNOPs(m_resolutionScansResult[ResListUnlock] + offset, 6);
			}

			m_resolutionHook = safetyhook::create_mid(m_resolutionScansResult[ResWidthHeight], [](SafetyHookContext& ctx)
			{
				const int width = Memory::ReadMem(ctx.esp + 0xC);
				const int height = Memory::ReadMem(ctx.esp + 0x10);
				s_instance_->m_newResX = width;
				s_instance_->m_newResY = height;
				s_instance_->m_newAspectRatio = static_cast<float>(width) / static_cast<float>(height);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
				s_instance_->WriteFOV();

				if (s_instance_->m_menuHorizontalAddress)
				{
					const float multiplier = (1.0f / 640.0f) * (m_oldAspectRatio / s_instance_->m_newAspectRatio);
					Memory::Write(s_instance_->m_menuHorizontalAddress, multiplier);
				}
			});
		}

		m_binkVideoScanResult = Memory::PatternScan(ExeModule(), "52 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D");
		if (m_binkVideoScanResult)
		{
			Log::Scan("Bink Video Rect", m_binkVideoScanResult);

			m_binkVideoRectHook = safetyhook::create_mid(m_binkVideoScanResult + 6, [](SafetyHookContext& ctx)
			{
				const auto binkHandle = *reinterpret_cast<std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(s_instance_->ExeModule()) + 0x2FF548);

				if (!binkHandle)
				{
					return;
				}

				const auto videoWidth = *reinterpret_cast<uint32_t*>(binkHandle);
				const auto videoHeight = *reinterpret_cast<uint32_t*>(binkHandle + 0x04);

				if (!videoWidth || !videoHeight)
				{
					return;
				}

				const float videoAspectRatio = static_cast<float>(videoWidth) / static_cast<float>(videoHeight);

				auto& destinationRect = s_videoRect;

				destinationRect[0] = 0.0f;
				destinationRect[1] = 0.0f;
				destinationRect[2] = 1.0f;
				destinationRect[3] = 1.0f;

				if (s_instance_->m_newAspectRatio > videoAspectRatio)
				{
					const float width = videoAspectRatio / s_instance_->m_newAspectRatio;
					destinationRect[0] = (1.0f - width) * 0.5f;
					destinationRect[2] = 1.0f - destinationRect[0];
				}
				else if (s_instance_->m_newAspectRatio < videoAspectRatio)
				{
					const float height = s_instance_->m_newAspectRatio / videoAspectRatio;
					destinationRect[1] = (1.0f - height) * 0.5f;
					destinationRect[3] = 1.0f - destinationRect[1];
				}

				*reinterpret_cast<float**>(ctx.esp + 0x8) = destinationRect;
			});
		}
		else
		{
			spdlog::error("Bink Video: Pattern scan failed.");
		}

		m_hudScansResult = Memory::PatternScan(ExeModule(),
			"D8 0D ?? ?? ?? ?? C7 01 00 00 00 3F D9 51 F0 D9 59 F8",
			"E8 ?? ?? ?? ?? 8B 8E 04 01 00 00 53 68 9A 02 00 00",
			"DB 05 ?? ?? ?? ?? A1 ?? ?? ?? ?? 8B 51 18 56 83 C0 20",
			"A1 ?? ?? ?? ?? 56 85 D2 0F 84 ?? ?? ?? ?? 3B 15",
			"85 DB 74 0B 8B D3 8D 4C 24 1C E8",
			"8D 4C 24 08 E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 85 C9 74 05",
			"8B 44 24 ?? 8B 4C 24 ?? 8B 54 24 ?? 50 51 52",
			"A1 ?? ?? ?? ?? 8B 40 0C 85 C0 74 06 8D 4C 24 24 FF D0 A1",
			"8B 04 AD ?? ?? ?? ?? 50 8B 11 FF 52 10 8B D3 8D 4C 24 14",
			"A1 ?? ?? ?? ?? 83 EC 20 85 C0 74 10 8B 0D ?? ?? ?? ??",
			"6A 00 68 00 00 00 01 56 8B 42 34 8B 97 88 00 00 00 52 53 8B 08 50 FF 51 14",
			"B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? A1 ?? ?? ?? ?? 50 8B 11 FF 52 10 D9 05",
			"C7 05 ?? ?? ?? ?? ?? ?? ?? ?? B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 33 C0 81 C4 D8 00 00 00 C3",
			"8B 94 24 F4 00 00 00 8B 82 E4 02 00 00 85 C0 0F 84",
			"8B 8C 24 F4 00 00 00 8B 81 CC 02 00 00 85 C0 0F 84",
			"EB 05 BB 02 00 00 00 A1 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B 0D",
			"83 3D ?? ?? ?? ?? 08 75 ?? E8 ?? ?? ?? ?? 48",
			"8B 0D ?? ?? ?? ?? A1 ?? ?? ?? ?? 3B CB C7 05 ?? ?? ?? ?? ?? ?? ?? ?? A3");
		if (Memory::AreAllSignaturesValid(m_hudScansResult) == true)
		{
			Log::Scan("Menu Horizontal Multiplier", m_hudScansResult[MenuHorizontal]);
			Log::Scan("Countdown", m_hudScansResult[Countdown]);
			Log::Scan("Menu Single Rectangle", m_hudScansResult[SingleQuad]);
			Log::Scan("Menu Rectangle Batch", m_hudScansResult[QuadBatch]);
			Log::Scan("Menu Rendering Start", m_hudScansResult[MenuStart]);
			Log::Scan("Menu Rendering End", m_hudScansResult[MenuEnd]);
			Log::Scan("Track Preview Rect", m_hudScansResult[TrackPreview]);
			Log::Scan("Menu State", m_hudScansResult[MenuState]);
			Log::Scan("Menu Fonts", m_hudScansResult[MenuFonts]);
			Log::Scan("Loading Image", m_hudScansResult[LoadingImage]);
			Log::Scan("Menu and Loading Backgrounds", m_hudScansResult[BackgroundBlit]);
			Log::Scan("Race HUD Start", m_hudScansResult[RaceStart]);
			Log::Scan("Race HUD End", m_hudScansResult[RaceEnd]);
			Log::Scan("Race HUD Text A", m_hudScansResult[RaceTextA]);
			Log::Scan("Race HUD Text B", m_hudScansResult[RaceTextB]);
			Log::Scan("Race HUD Indicator", m_hudScansResult[RaceIndicator]);
			Log::Scan("Race State", m_hudScansResult[RaceState]);
			Log::Scan("Menu Descriptor", m_hudScansResult[MenuDescriptor]);

			// Return addresses after the first and last draw calls.
			m_raceFirst = reinterpret_cast<std::uintptr_t>(m_hudScansResult[RaceStart] + 10);
			m_raceLast = reinterpret_cast<std::uintptr_t>(m_hudScansResult[RaceEnd] + 20);

			m_menuHorizontalAddress = Memory::GetPointerFromAddress(
				m_hudScansResult[MenuHorizontal] + 2, Memory::PointerMode::Absolute);

			m_singleHook = safetyhook::create_mid(m_hudScansResult[SingleQuad], [](SafetyHookContext& ctx)
				{
					s_instance_->AdjustHUD(ctx, 1);
				});

			m_batchHook = safetyhook::create_mid(m_hudScansResult[QuadBatch], [](SafetyHookContext& ctx)
				{
					s_instance_->AdjustHUD(ctx, ctx.edx);
				});

			m_countdownHook = safetyhook::create_mid(m_hudScansResult[Countdown], [](SafetyHookContext& ctx)
				{
					if (!ctx.ecx || s_instance_->m_newAspectRatio <= m_oldAspectRatio)
					{
						return;
					}

					const float scale = m_oldAspectRatio / s_instance_->m_newAspectRatio;

					static thread_local float countdownQuad[7];

					std::memcpy(countdownQuad, reinterpret_cast<const void*>(ctx.ecx), sizeof(countdownQuad));

					countdownQuad[0] = 0.5f + (countdownQuad[0] - 0.5f) * scale;
					countdownQuad[2] = 0.5f + (countdownQuad[2] - 0.5f) * scale;

					ctx.ecx = reinterpret_cast<std::uintptr_t>(countdownQuad);
				});

			m_trackPreviewHook = safetyhook::create_mid(m_hudScansResult[TrackPreview], [](SafetyHookContext& ctx)
				{
					const auto* originalRect = *reinterpret_cast<const float**>(ctx.esp + 0xC);

					const auto image = *reinterpret_cast<const std::uintptr_t*>(ctx.esp + 4);
					if (!originalRect || originalRect == s_videoRect ||
						s_instance_->IsBackground(image) || s_instance_->IsProgressBar(image))
					{
						return;
					}

					const float aspectRatio = s_instance_->m_newAspectRatio;

					if (aspectRatio <= m_oldAspectRatio)
					{
						return;
					}

					const float scale = m_oldAspectRatio / aspectRatio;

					static thread_local float destinationRect[4];

					destinationRect[0] = 0.5f + (originalRect[0] - 0.5f) * scale;
					destinationRect[1] = originalRect[1];
					destinationRect[2] = 0.5f + (originalRect[2] - 0.5f) * scale;
					destinationRect[3] = originalRect[3];

					*reinterpret_cast<float**>(ctx.esp + 0xC) = destinationRect;
				});

			const auto state = Memory::GetPointerFromAddress(m_hudScansResult[MenuState] + 1, Memory::PointerMode::Absolute);
			const auto fonts = Memory::GetPointerFromAddress(m_hudScansResult[MenuFonts] + 3, Memory::PointerMode::Absolute);
			const auto loading = Memory::GetPointerFromAddress(m_hudScansResult[LoadingImage] + 1, Memory::PointerMode::Absolute);

			if (state && fonts - state == 0x78 && loading - fonts == 0x1BC)
			{
				m_backgroundHook = safetyhook::create_mid(m_hudScansResult[BackgroundBlit], [](SafetyHookContext& ctx)
				{
					s_instance_->CenterBackground(ctx);
				});

				m_menuSlot = state - 4;
				m_fontSlots = fonts;
				m_loadingSlot = loading;
			}

			m_raceState = *reinterpret_cast<int**>(m_hudScansResult[RaceState] + 2);
			m_menuDescriptor = *reinterpret_cast<std::uintptr_t**>(m_hudScansResult[MenuDescriptor] + 15);
		}

		m_terrainRenderingScanResult = Memory::PatternScan(ExeModule(), "74 ?? 8B 0D ?? ?? ?? ?? 8B F3");
		if (m_terrainRenderingScanResult)
		{
			Log::Scan("Terrain Rendering", m_terrainRenderingScanResult);

			Memory::PatchBytes(m_terrainRenderingScanResult, "\xEB");
		}
		else
		{
			spdlog::error("Terrain Rendering: Pattern scan failed.");
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? BE");
			if (m_skipIntroVideosScanResult)
			{
				Log::Scan("Skip Intro Videos", m_skipIntroVideosScanResult);

				for (int offset : {0, 10, 20})
				{
					Memory::WriteNOPs(m_skipIntroVideosScanResult + offset, 5);
				}
			}
			else
			{
				spdlog::error("Skip intro videos scan failed.");
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_originalMenuFOV = 60.0f;
	static constexpr float m_originalRacesFOV = 90.0f;

	bool m_skipIntroVideos = false;
	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_binkVideoRectHook{};
	SafetyHookMid m_countdownHook{};
	SafetyHookMid m_trackPreviewHook{};
	SafetyHookMid m_backgroundHook{};
	std::uintptr_t m_menuSlot = 0, m_fontSlots = 0, m_loadingSlot = 0;
	inline static thread_local float s_videoRect[4]{};
	SafetyHookMid m_singleHook{};
	SafetyHookMid m_batchHook{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::vector<std::uint8_t*> m_hudScansResult{};
	std::uint8_t* m_binkVideoScanResult = nullptr;
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;
	std::uint8_t* m_terrainRenderingScanResult = nullptr;
	float m_newMenuFOV = 0.0f;
	float m_newRacesFOV = 0.0f;

	std::uintptr_t m_raceFirst = 0, m_raceLast = 0;
	std::uintptr_t m_menuHorizontalAddress = 0;

	static inline int* m_raceState = nullptr;
	static inline std::uintptr_t* m_menuDescriptor = nullptr;

	enum ResolutionInstructionsIndices
	{
		ResListUnlock,
		ResWidthHeight
	};

	enum CameraFOVInstructionsScansIndices
	{
		Menu,
		Races
	};

	enum HUDInstructionsIndices
	{
		MenuHorizontal,
		Countdown,
		SingleQuad,
		QuadBatch,
		MenuStart,
		MenuEnd,
		TrackPreview,
		MenuState,
		MenuFonts,
		LoadingImage,
		BackgroundBlit,
		RaceStart,
		RaceEnd,
		RaceTextA,
		RaceTextB,
		RaceIndicator,
		RaceState,
		MenuDescriptor
	};

	void WriteFOV()
	{
		m_newMenuFOV = Maths::CalculateNewFOV_DegBased(m_originalMenuFOV, m_aspectRatioScale);
		m_newRacesFOV = Maths::CalculateNewFOV_DegBased(m_originalRacesFOV, m_aspectRatioScale) * m_fovFactor;
		Memory::Write(m_cameraFOVScansResult[Menu] + 1, m_newMenuFOV);
		Memory::Write(m_cameraFOVScansResult[Races] + 1, m_newRacesFOV);
	}

	bool IsBackground(std::uintptr_t image) const
	{
		if (!image || !m_loadingSlot)
		{
			return false;
		}

		const auto* loading = reinterpret_cast<const std::uint32_t*>(m_loadingSlot);
		const auto* fonts = reinterpret_cast<const std::uint32_t*>(m_fontSlots);
		const auto* menu = reinterpret_cast<const std::uint32_t*>(m_menuSlot);

		return image == *menu || image == *loading || std::find(fonts + 8, fonts + 11, image) != fonts + 11 || std::find(fonts + 14, fonts + 22, image) != fonts + 22;
	}

	bool IsProgressBar(std::uintptr_t image) const
	{
		return image && m_loadingSlot && image == reinterpret_cast<const std::uint32_t*>(m_loadingSlot)[2];
	}

	bool IsPauseMenu() const
	{
		return m_raceState && m_menuDescriptor && *reinterpret_cast<int*>(m_raceState) == 8 && *reinterpret_cast<int*>(m_menuDescriptor) != 0;
	}

	void CenterBackground(SafetyHookContext& ctx)
	{
		const LONG w = m_newResX, h = m_newResY;

		if (w <= 0 || h <= 0 || w > 65536 || h > 65536 || 3 * w <= 4 * h)
		{
			return;
		}

		const bool bar = IsProgressBar(ctx.edi);

		if (!bar && !IsBackground(ctx.edi))
		{
			return;
		}

		if (bar && !ctx.ebx)
		{
			return;
		}

		if (IsPauseMenu())
		{
			const uintptr_t raceBackground = Memory::ReadMem(reinterpret_cast<std::uintptr_t>(ExeModule()) + 0x302748);

			if (raceBackground && ctx.edi == raceBackground)
			{
				return;
			}
		}

		const LONG width = (4 * h + 1) / 3;
		const LONG left = (w - width) / 2;
		const LONG right = left + width;
		static thread_local RECT dest;

		if (ctx.ebx)
		{
			dest = *reinterpret_cast<const RECT*>(ctx.ebx);
			if (bar || dest.left || dest.top || dest.right != w || dest.bottom != h)
			{
				dest.left = left + static_cast<LONG>(std::int64_t(dest.left) * width / w);
				dest.right = left + static_cast<LONG>(std::int64_t(dest.right) * width / w);
				ctx.ebx = reinterpret_cast<std::uintptr_t>(&dest);
				return;
			}
		}

		if (!ctx.edx)
		{
			return;
		}

		auto* surface = *reinterpret_cast<IDirectDrawSurface**>(ctx.edx + 0x34);

		if (!surface)
		{
			return;
		}

		DDBLTFX fx{};
		fx.dwSize = sizeof(fx);
		fx.dwFillColor = 0;
		RECT bars[] = { { 0, 0, left, h },{ right, 0, w, h } };

		for (auto& rect : bars)
		{
			if (rect.right > rect.left)
			{
				surface->Blt(&rect, nullptr, nullptr, DDBLT_WAIT | DDBLT_COLORFILL, &fx);
			}
		}

		dest = { left, 0, right, h };
		ctx.ebx = reinterpret_cast<std::uintptr_t>(&dest);
	}

	void AdjustHUD(SafetyHookContext& ctx, unsigned count)
	{
		if (!ctx.ecx || !count || count > 256 || !(m_newAspectRatio > 0.0f)) return;

		const auto caller = *reinterpret_cast<const std::uintptr_t*>(ctx.esp);
		const bool menu = caller >= reinterpret_cast<std::uintptr_t>(m_hudScansResult[MenuStart]) && caller <= reinterpret_cast<std::uintptr_t>(m_hudScansResult[MenuEnd] + 9);
		const bool race = m_raceFirst && caller >= m_raceFirst && caller <= m_raceLast;
		
		if (!menu && !race)
		{
			return;
		}

		const float scale = m_oldAspectRatio / m_newAspectRatio;
		if (scale == 1.0f)
		{
			return;
		}

		static thread_local float quads[256][7];
		std::memcpy(quads, reinterpret_cast<const void*>(ctx.ecx), count * sizeof(quads[0]));

		if (menu)
		{
			const float offset = (1.0f - scale) * 0.5f;

			for (unsigned i = 0; i < count; ++i)
			{
				quads[i][0] += offset;
				quads[i][2] += offset;
			}
		}
		else
		{
			const auto* ret = reinterpret_cast<const std::uint8_t*>(caller);
			const bool text = ret == m_hudScansResult[RaceTextA] || ret == m_hudScansResult[RaceTextB];
			const bool indicator = ret == m_hudScansResult[RaceIndicator];
			float left = 1.0f, right = 0.0f;

			for (unsigned i = 0; i < count; ++i)
			{
				auto& q = quads[i];

				if (text || indicator)
				{
					const float width = q[2] - q[0];
					q[0] /= scale;
					q[2] = text ? q[0] + width : q[2] / scale;
				}

				if (q[0] < left)
				{
					left = q[0];
				}

				if (q[2] > right)
				{
					right = q[2];
				}
			}

			const float center = (left + right) * 0.5f;
			const float anchor = center < 0.4f ? 0.0f : (center > 0.6f ? 1.0f : 0.5f);

			for (unsigned i = 0; i < count; ++i)
			{
				quads[i][0] = anchor + (quads[i][0] - anchor) * scale;
				quads[i][2] = anchor + (quads[i][2] - anchor) * scale;
			}
		}
		ctx.ecx = reinterpret_cast<std::uintptr_t>(quads);
	}

	inline static ExtremeBikerFix* s_instance_ = nullptr;
};

static std::unique_ptr<ExtremeBikerFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID)
{
	switch (reason)
	{
		case DLL_PROCESS_ATTACH:
		{
			g_fix = std::make_unique<ExtremeBikerFix>(hModule);
			g_fix->Start();
			break;
		}

		case DLL_PROCESS_DETACH:
		{
			g_fix->Shutdown();
			g_fix.reset();
			break;
		}
	}
	return TRUE;
}