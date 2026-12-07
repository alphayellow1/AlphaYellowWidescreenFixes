#include "..\..\common\FixBase.hpp"
#include "..\..\common\DllNotificationWatcher.cpp"
#include <ddraw.h>

class SanityAikensArtifactFix final : public FixBase
{
public:
	explicit SanityAikensArtifactFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~SanityAikensArtifactFix() override
	{
		if (m_gameWatcher)
		{
			m_gameWatcher->Stop();
			m_gameWatcher.reset();
		}

		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "SanityAikensArtifactWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.8.5";
	}

	const char* TargetName() const override
	{
		return "Sanity: Aiken's Artifact";
	}

	InitMode GetInitMode() const override
	{
		if (Util::stringcmp_caseless(ExeName(), "Sanity.exe"))
		{
			return InitMode::Direct;
		}

		if (Util::stringcmp_caseless(ExeName(), "client.dll"))
		{
			return InitMode::WorkerThread;
		}
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Sanity.exe") ||
		Util::stringcmp_caseless(exeName, "client.dll");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		inipp::get_value(ini.sections["Settings"], "RemoveCutsceneBlackBars", m_removeCutsceneBlackBars);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
		spdlog_confparse(m_removeCutsceneBlackBars);
	}

	void ApplyFix() override
	{
		if (Util::stringcmp_caseless(ExeName(), "client.dll"))
		{
			m_resolutionScansResult = Memory::PatternScan(ExeModule(), "8B 48 ?? 89 0D ?? ?? ?? ?? 8B 50", "8B 55 ?? 51 55");
			if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
			{
				spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[WidthHeight] - (std::uint8_t*)ExeModule());
				spdlog::info("Bink Video Rect Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[BinkVideoRect] - (std::uint8_t*)ExeModule());

				m_resolutionHook = safetyhook::create_mid(m_resolutionScansResult[WidthHeight], [](SafetyHookContext& ctx)
				{
					s_instance_->ResolutionMidHook(ctx);
				});

				m_binkVideoRectHook = safetyhook::create_mid(m_resolutionScansResult[BinkVideoRect], [](SafetyHookContext & ctx)
				{
					const auto bink = *reinterpret_cast<std::uintptr_t*>(ctx.esi + 0x18);

					if (!bink)
					{
						return;
					}

					const auto videoWidth = *reinterpret_cast<std::uint32_t*>(bink);
					const auto videoHeight = *reinterpret_cast<std::uint32_t*>(bink + 0x4);

					if (!videoWidth || !videoHeight)
					{
						return;
					}

					auto* const destinationRect = reinterpret_cast<RECT*>(ctx.esp + 0x30);
					const std::int32_t screenWidth = destinationRect->right - destinationRect->left;
					const std::int32_t screenHeight = destinationRect->bottom - destinationRect->top;

					if (screenWidth <= 0 || screenHeight <= 0)
					{
						return;
					}

					const auto scaledWidth = static_cast<std::int32_t>((static_cast<std::uint64_t>(screenHeight) * videoWidth) / videoHeight);
					const auto left = (screenWidth - scaledWidth) / 2;

					auto* const backBuffer = reinterpret_cast<IDirectDrawSurface*>(ctx.ebp);

					if (backBuffer)
					{
						DDBLTFX bltFx{};
						bltFx.dwSize = sizeof(bltFx);
						bltFx.dwFillColor = 0;
						backBuffer->Blt(nullptr, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &bltFx);
					}

					destinationRect->left = left;
					destinationRect->top = 0;
					destinationRect->right = left + scaledWidth;
					destinationRect->bottom = screenHeight;
				});
			}

			InitializeDLL();

			m_interfaceManagerPointerScanResult = Memory::PatternScan(m_clientShellDllModule, "A1 ?? ?? ?? ?? 8A 80 ?? ?? ?? ?? 3C ?? 0F 84");
			if (m_interfaceManagerPointerScanResult)
			{
				spdlog::info("Interface Manager Pointer Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_interfaceManagerPointerScanResult - (std::uint8_t*)m_clientShellDllModule);

				s_instance_->g_interfaceManagerPointer = Memory::GetPointerFromAddress(m_interfaceManagerPointerScanResult + 1, Memory::PointerMode::Absolute);
			}
			else
			{
				spdlog::error("Failed to locate interface manager pointer memory address.");
				return;
			}

			m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "8B B0 ?? ?? ?? ?? 89 B4 24 ?? ?? ?? ?? 8B B0 ?? ?? ?? ?? 89 B4 24",
			"D9 80 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D8 2D ?? ?? ?? ?? D9 F2 DD D8 DD DA");
			if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
			{
				spdlog::info("Camera HFOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
				spdlog::info("Camera VFOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] + 13 - (std::uint8_t*)ExeModule());
				spdlog::info("Camera HFOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
				spdlog::info("Camera VFOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] + 58 - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_cameraFOVScansResult[FOV1], 6);

				m_cameraHFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
				{
					s_instance_->m_currentCameraHFOV = Memory::ReadMem(ctx.eax + 0x154);
					s_instance_->m_currentCameraVFOV = Memory::ReadMem(ctx.eax + 0x158);

					s_instance_->UpdateFovFactor();

					if (s_instance_->m_currentCameraHFOV == s_instance_->m_defaultCameraHFOV && Maths::isClose(s_instance_->m_currentCameraVFOV, s_instance_->m_defaultCameraHFOV))
					{
						s_instance_->m_newCameraHFOV = Maths::CalculateNewHFOV_RadBased(s_instance_->m_currentCameraHFOV, s_instance_->m_aspectRatioScale);
					}
					else
					{
						s_instance_->m_newCameraHFOV = Maths::CalculateNewHFOV_RadBased(s_instance_->m_currentCameraHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_effectiveFovFactor);
					}

					ctx.esi = std::bit_cast<uintptr_t>(s_instance_->m_newCameraHFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[FOV1] + 13, 6);

				m_cameraVFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1] + 13, [](SafetyHookContext& ctx)
				{
					s_instance_->m_currentCameraHFOV = Memory::ReadMem(ctx.eax + 0x154);
					s_instance_->m_currentCameraVFOV = Memory::ReadMem(ctx.eax + 0x158);

					s_instance_->UpdateFovFactor();

					if (s_instance_->m_currentCameraHFOV == s_instance_->m_defaultCameraHFOV && Maths::isClose(s_instance_->m_currentCameraVFOV, s_instance_->m_defaultCameraHFOV))
					{
						s_instance_->m_newCameraVFOV = s_instance_->m_currentCameraVFOV; // Main/Pause Menu VFOV
					}
					else
					{
						s_instance_->m_newCameraVFOV = Maths::CalculateNewVFOV_RadBased(s_instance_->m_currentCameraVFOV * s_instance_->m_aspectRatioScale, s_instance_->m_effectiveFovFactor);
					}

					ctx.esi = std::bit_cast<uintptr_t>(s_instance_->m_newCameraVFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[FOV2], 6);

				m_cameraHFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
				{
					FPU::FLD(s_instance_->m_newCameraHFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[FOV2] + 58, 6);

				m_cameraVFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2] + 58, [](SafetyHookContext& ctx)
				{
					FPU::FLD(s_instance_->m_newCameraVFOV);
				});
			}

			m_cameraDrawDistanceScanResult = Memory::PatternScan(ExeModule(), "8B 0D ?? ?? ?? ?? 89 94 24");
			if (m_cameraDrawDistanceScanResult)
			{
				spdlog::info("Camera Draw Distance Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraDrawDistanceScanResult - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_cameraDrawDistanceScanResult, 6);

				// This fixes the camera clipping at far distances
				m_cameraDrawDistanceHook = safetyhook::create_mid(m_cameraDrawDistanceScanResult, [](SafetyHookContext& ctx)
				{					
					ctx.ecx = std::bit_cast<uintptr_t>(m_newCameraDrawDistance);
				});
			}
			else
			{
				spdlog::info("Failed to locate camera draw distance instruction memory address.");
				return;
			}

			Memory::WriteNOPs((uint8_t*)m_clientShellDllModule + 0x4B8AA, 2);

			if (m_skipIntroVideos == true)
			{
				m_skipIntroVideosScanResult = Memory::PatternScan(m_clientShellDllModule, "A1 ?? ?? ?? ?? 68 ?? ?? ?? ?? FF 90 ?? ?? ?? ?? 83 C4 ?? 85 C0 0F 84");
				if (m_skipIntroVideosScanResult)
				{
					spdlog::info("Intro Videos Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)m_clientShellDllModule);

					if (*(m_skipIntroVideosScanResult - 16) == 0x0F && *(m_skipIntroVideosScanResult - 15) == 0x84)
					{
						const auto jeOffset = *reinterpret_cast<std::int32_t*>(m_skipIntroVideosScanResult - 14);
						s_instance_->m_skipIntroVideosTargetAddress = reinterpret_cast<std::uintptr_t>(m_skipIntroVideosScanResult - 10) + jeOffset;
					}
					else
					{
						s_instance_->m_skipIntroVideosTargetAddress = reinterpret_cast<std::uintptr_t>(s_instance_->m_clientShellDllModule) + 0x2B84C;
					}

					m_skipIntroVideosHook = safetyhook::create_mid(m_skipIntroVideosScanResult, [](SafetyHookContext& ctx)
					{
						ctx.eip = s_instance_->m_skipIntroVideosTargetAddress;
					});
				}
				else
				{
					spdlog::error("Failed to locate skip intro videos instruction memory address.");
					return;
				}
			}

			if (m_removeCutsceneBlackBars == true)
			{
				m_windowDrawScanResult = Memory::PatternScan(m_clientShellDllModule, "83 EC 0C 56 8B F1 8B 46 60 85 C0 0F 84 ?? ?? ?? ?? 8B 06 FF 50 48");
				if (m_windowDrawScanResult)
				{
					spdlog::info("Window Draw Function: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_windowDrawScanResult - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));

					m_windowDrawHook = safetyhook::create_inline(m_windowDrawScanResult, reinterpret_cast<void*>(&WindowDrawHook));

					m_originalWindowDraw = m_windowDrawHook.original<WindowDrawFunction>();
				}
				else
				{
					spdlog::error("Failed to locate window draw function.");
					return;
				}
			}
		}

		if (Util::stringcmp_caseless(ExeName(), "Sanity.exe"))
		{
			if (m_runMultipleInstances == true)
			{
				m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "74 ?? 89 35 ?? ?? ?? ?? 8D 94 24");
				if (m_multipleInstancesCheckScanResult)
				{
					spdlog::info("Multiple Instances Check Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

					Memory::WriteNOPs(m_multipleInstancesCheckScanResult, 2);
				}
				else
				{
					spdlog::error("Failed to locate multiple instances check instruction memory address.");
					return;
				}
			}
		}

		m_gameWatcher = std::make_unique<DllNotificationWatcher>(
			// OnLoad
			[this](HMODULE module)
			{
				const std::string moduleName = Memory::GetModuleName(module);

				if (Util::stringcmp_caseless(moduleName, "d3d.ren"))
				{
					spdlog::info("{:s} loaded.", moduleName.c_str());

					m_bitDepthCheckScanResult = Memory::PatternScan(module, "0F 85 ?? ?? ?? ?? C7 04 24");
					if (m_bitDepthCheckScanResult)
					{
						spdlog::info("Bit Depth Check Instruction: Address is {:s}+{:x}", moduleName.c_str(), m_bitDepthCheckScanResult - (std::uint8_t*)module);

						Memory::WriteNOPs(m_bitDepthCheckScanResult, 6);
					}
					else
					{
						spdlog::error("Failed to locate bit depth check instruction memory address.");
						return;
					}
				}
			},
			// OnUnload
			[this](HMODULE module)
			{
				const std::string moduleName = Memory::GetModuleName(module);

				if (Util::stringcmp_caseless(moduleName, "d3d.ren"))
				{
					spdlog::info("{:s} unloaded.", moduleName.c_str());
				}
			});

		if (!m_gameWatcher->Start())
		{
			spdlog::error("DllNotificationWatcher failed. NTSTATUS=0x{:08X}, Win32Error={}.", static_cast<unsigned long>(m_gameWatcher->LastNtStatus()), m_gameWatcher->LastWin32Error());
			m_gameWatcher.reset();
			return;
		}
	}

private:
	HMODULE m_clientShellDllModule = nullptr;
	std::string m_clientShellDllModuleName = "";

	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_defaultCameraHFOV = 1.5707963705062866f; // 90 degrees in radians
	static constexpr float m_newCameraDrawDistance = 10000.0f;

	float m_currentCameraHFOV = 0.0f;
	float m_currentCameraVFOV = 0.0f;
	float m_newCameraHFOV = 0.0f;
	float m_newCameraVFOV = 0.0f;
	float m_currentCameraHFOV2 = 0.0f;
	float m_newCameraHFOV2 = 0.0f;
	float m_currentCameraVFOV2 = 0.0f;
	float m_newCameraVFOV2 = 0.0f;
	float m_effectiveFovFactor = 0.0f;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;
	bool m_removeCutsceneBlackBars = false;

	uint8_t m_letterboxState = 0;
	uintptr_t g_interfaceManagerPointer = 0;
	uintptr_t g_interfaceManagerAddress = 0;
	uintptr_t m_skipIntroVideosTargetAddress = 0;

	using WindowDrawFunction = std::int32_t(__thiscall*)(void* self, std::uintptr_t argument);

	SafetyHookInline m_windowDrawHook{};
	WindowDrawFunction m_originalWindowDraw = nullptr;

	static std::int32_t __fastcall WindowDrawHook(void* self, void*, std::uintptr_t argument)
	{
		if (s_instance_->g_interfaceManagerPointer)
		{
			s_instance_->GetInterfaceManagerAddress();
		}			

		if (s_instance_->g_interfaceManagerAddress)
		{
			const auto object = reinterpret_cast<std::uintptr_t>(self);
			const auto topLetterbox = s_instance_->g_interfaceManagerAddress + 0xE8C4;
			const auto bottomLetterbox = s_instance_->g_interfaceManagerAddress + 0xEA18;

			if (object == topLetterbox || object == bottomLetterbox)
			{
				return 1;
			}
		}

		return s_instance_->m_originalWindowDraw(self, argument);
	}

	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::vector<std::uint8_t*> m_cutsceneBlackBarsScansResult{};
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;
	std::uint8_t* m_bitDepthCheckScanResult = nullptr;
	std::uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::uint8_t* m_windowDrawScanResult = nullptr;
	std::uint8_t* m_cameraDrawDistanceScanResult = nullptr;
	std::uint8_t* m_interfaceManagerPointerScanResult = nullptr;

	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_binkVideoRectHook{};
	SafetyHookMid m_skipIntroVideosHook{};
	SafetyHookMid m_cameraHFOV1Hook{};
	SafetyHookMid m_cameraVFOV1Hook{};
	SafetyHookMid m_cameraHFOV2Hook{};
	SafetyHookMid m_cameraVFOV2Hook{};
	SafetyHookMid m_cameraDrawDistanceHook{};

	enum ResolutionInstructionsIndex
	{
		WidthHeight,
		BinkVideoRect
	};

	enum CameraFOVInstructionsIndex
	{
		FOV1,
		FOV2,
		FOV3
	};

	enum SkipIntroVideosInstructionsIndex
	{
		IntroVideos,
		SplashScreen
	};

	enum CameraDrawDistanceInstructionsIndex
	{
		DrawDistance,
		BlackFog
	};

	void ResolutionMidHook(SafetyHookContext& ctx)
	{
		m_newResX = Memory::ReadMem(ctx.eax + 0x34);
		m_newResY = Memory::ReadMem(ctx.eax + 0x38);
		m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
		m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
	}

	void InitializeDLL()
	{
		m_clientShellDllModule = Memory::GetHandle("cshell.dll");
		m_clientShellDllModuleName = Memory::GetModuleName(m_clientShellDllModule);
	}

	void GetInterfaceManagerAddress()
	{
		g_interfaceManagerAddress = *reinterpret_cast<const std::uintptr_t*>(g_interfaceManagerPointer);
	}

	void UpdateFovFactor() noexcept
	{
		if (!g_interfaceManagerPointer)
		{
			m_letterboxState = 0;
			m_effectiveFovFactor = m_fovFactor;
			return;
		}

		GetInterfaceManagerAddress();

		if (!g_interfaceManagerAddress)
		{
			m_letterboxState = 0;
			m_effectiveFovFactor = m_fovFactor;
			return;
		}

		constexpr std::uintptr_t topLetterboxOffset = 0xE8C4;
		constexpr std::uintptr_t bottomLetterboxOffset = 0xEA18;
		constexpr std::uintptr_t fadeDurationOffset = 0x148;
		constexpr std::uintptr_t targetAlphaOffset = 0x150;

		const auto topLetterbox = g_interfaceManagerAddress + topLetterboxOffset;
		const auto bottomLetterbox = g_interfaceManagerAddress + bottomLetterboxOffset;

		m_letterboxState = *reinterpret_cast<const std::uint8_t*>(g_interfaceManagerAddress + 0xEB6C);

		const float topFadeDuration = *reinterpret_cast<const float*>(topLetterbox + fadeDurationOffset);
		const float bottomFadeDuration = *reinterpret_cast<const float*>(bottomLetterbox + fadeDurationOffset);
		const std::int32_t topTargetAlpha = *reinterpret_cast<const std::int32_t*>(topLetterbox + targetAlphaOffset);
		const std::int32_t bottomTargetAlpha = *reinterpret_cast<const std::int32_t*>(bottomLetterbox + targetAlphaOffset);
		const bool topTransitionActive = topFadeDuration > 0.0f;
		const bool bottomTransitionActive = bottomFadeDuration > 0.0f;
		const bool transitionActive = topTransitionActive || bottomTransitionActive;

		bool cutsceneFovActive;

		if (transitionActive)
		{
			const bool topFadingIn = topTransitionActive && topTargetAlpha != 0;
			const bool bottomFadingIn = bottomTransitionActive && bottomTargetAlpha != 0;
			cutsceneFovActive = topFadingIn || bottomFadingIn;
		}
		else
		{
			cutsceneFovActive = m_letterboxState != 0;
		}

		m_effectiveFovFactor = cutsceneFovActive ? 1.0f : m_fovFactor;
	}

	std::unique_ptr<DllNotificationWatcher> m_gameWatcher;

	inline static SanityAikensArtifactFix* s_instance_ = nullptr;
};

static std::unique_ptr<SanityAikensArtifactFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<SanityAikensArtifactFix>(hModule);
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