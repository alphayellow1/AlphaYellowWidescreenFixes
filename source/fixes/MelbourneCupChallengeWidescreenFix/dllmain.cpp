#include "..\..\common\FixBase.hpp"

class MelbourneCupChallengeFix final : public FixBase
{
public:
	explicit MelbourneCupChallengeFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~MelbourneCupChallengeFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "MelbourneCupChallengeWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.5";
	}

	const char* TargetName() const override
	{
		return "Melbourne Cup Challenge";
	}

	InitMode GetInitMode() const override
	{
		return InitMode::Direct;
		// return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Racing.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Camera"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Misc"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Misc"], "SkipIntroLogos", m_skipIntroLogos);
		inipp::get_value(ini.sections["Shadows"], "ShadowDistanceFactor", m_shadowDistanceFactor);
		inipp::get_value(ini.sections["Shadows"], "ShadowMapResolution", m_newShadowMapResolution);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroLogos);
		spdlog_confparse(m_shadowDistanceFactor);
		spdlog_confparse(m_newShadowMapResolution);
	}

	void ApplyFix() override
	{
		m_resolutionScanResult = Memory::PatternScan(ExeModule(), "8B 0F 89 0D ?? ?? ?? ?? 8B 57");
		if (m_resolutionScanResult)
		{
			spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScanResult - (std::uint8_t*)ExeModule());

			m_resolutionHook = safetyhook::create_mid(m_resolutionScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->m_newResX = Memory::ReadMem(ctx.edi);
				s_instance_->m_newResY = Memory::ReadMem(ctx.edi + 0x4);
				s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_newResX) / static_cast<float>(s_instance_->m_newResY);
				s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / s_instance_->m_oldAspectRatio;
			});
		}
		else
		{
			spdlog::error("Failed to locate resolution instructions scan memory address.");
			return;
		}

		m_msaaResetScanResult = Memory::PatternScan(ExeModule(), "FF 51 ?? 3B C3 0F 8C");
		if (m_msaaResetScanResult)
		{
			spdlog::info("MSAA Reset Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_msaaResetScanResult - (std::uint8_t*)ExeModule());

			m_msaaResetHook = safetyhook::create_mid(m_msaaResetScanResult, [](SafetyHookContext& ctx)
			{
				auto* pPresentParameters = *reinterpret_cast<std::uint8_t**>(ctx.esp + 0x4);

				if (!pPresentParameters)
				{
					return;
				}

				const auto uiMultiSampleType = *reinterpret_cast<const std::uint32_t*>(pPresentParameters + 0x10);
				auto& uiSwapEffect = *reinterpret_cast<std::uint32_t*>(pPresentParameters + 0x14);

				// Direct3D 8 requires D3DSWAPEFFECT_DISCARD when multisampling is enabled
				if (uiMultiSampleType != 0 && uiSwapEffect == 2)
				{
					uiSwapEffect = 1;
				}
			});
		}
		else
		{
			spdlog::error("Failed to locate MSAA reset instruction memory address.");
			return;
		}

		m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? D9 44 24 ?? D8 0D ?? ?? ?? ?? D8 46", "8B 4F ?? 50 51 8B CE");
		if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
		{
			spdlog::info("Camera Aspect Ratio Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[Camera] - (std::uint8_t*)ExeModule());
			spdlog::info("HUD Aspect Ratio Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[HUD] - (std::uint8_t*)ExeModule());

			m_cameraAspectRatioHook = safetyhook::create_mid(m_aspectRatioScansResult[Camera], [](SafetyHookContext& ctx)
			{
				auto* arguments = reinterpret_cast<float*>(ctx.esp);
				float& horizontalExtent = arguments[0];
				float& verticalExtent = arguments[1];
				horizontalExtent = verticalExtent * s_instance_->m_newAspectRatio;
			});

			Memory::WriteNOPs(m_aspectRatioScansResult[HUD], 3);

			m_hudAspectRatioHook = safetyhook::create_mid(m_aspectRatioScansResult[HUD], [](SafetyHookContext& ctx)
			{
				s_instance_->m_currentHUDAspectRatio = Memory::ReadMem(ctx.edi + 0x30);
				s_instance_->m_newHUDAspectRatio = s_instance_->m_currentHUDAspectRatio * s_instance_->m_aspectRatioScale;
				ctx.ecx = std::bit_cast<uintptr_t>(s_instance_->m_newHUDAspectRatio);
			});
		}

		m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "8B 4C 24 10 50 E8 ?? ?? ?? ?? 83 7C 24 30 10 C6 84 24 0C 01 00 00 05");
		if (m_cameraFOVScanResult)
		{
			spdlog::info("Camera FOV Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

			m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
			{
				auto* framing = reinterpret_cast<ManualFramingDefinition*>(ctx.eax);
				const auto* shot = reinterpret_cast<const ShotDefinition*>(ctx.ebp);

				if (framing == nullptr || shot == nullptr || shot->name == nullptr)
				{
					return;
				}

				if (std::strcmp(shot->name, "shakyfollow") == 0)
				{
					s_instance_->m_newShakyFollowViewWidth = 0.5f * s_instance_->m_fovFactor;
					s_instance_->m_newShakyFollowViewHeight = 0.375f * s_instance_->m_fovFactor;

					framing->viewWidth = s_instance_->m_newShakyFollowViewWidth;
					framing->viewHeight = s_instance_->m_newShakyFollowViewHeight;
				}
			});
		}
		else
		{
			spdlog::error("Failed to locate camera FOV instruction memory address.");
			return;
		}

		m_shadowScansResult = Memory::PatternScan(ExeModule(), "C7 40 14 00 00 A0 41 8B 44 24 0C 8B 0D ?? ?? ?? ?? 57 52 50 50 9C 51 B8 ?? ?? ?? ?? 68 ?? ?? ?? ?? FF D0 9D 8B F6 58 68 ?? ?? ?? ?? E9 86 C6 3F FF",
		"C7 46 ?? ?? ?? ?? ?? 89 5E ?? 89 7E ?? C7 46", "8D 4C 09 ?? 89 4A ?? C3 00 00", "E8 ?? ?? ?? ?? 83 C4 ?? 83 F8 ?? 75 ?? 8B 87", "E8 ?? ?? ?? ?? 8B 86 ?? ?? ?? ?? 85 C0 75 ?? 8B 46",
		"8B 44 24 ?? 56 8B 74 24 ?? 8B 08 D9 05");
		if (Memory::AreAllSignaturesValid(m_shadowScansResult))
		{
			spdlog::info("Shadow Distance Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[ShadowDistance] - (std::uint8_t*)ExeModule());
			spdlog::info("Shadow Map Resolution Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[ShadowMapResolution] - (std::uint8_t*)ExeModule());
			spdlog::info("Shadow Filtering Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[ShadowFiltering] - (std::uint8_t*)ExeModule());
			spdlog::info("Horse Sphere Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[HorseSphere] - (std::uint8_t*)ExeModule());
			spdlog::info("Shadow Camera Position Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[ShadowCameraPosition] - (std::uint8_t*)ExeModule());
			spdlog::info("Shadow View Setter Instruction Scan: {:s}+{:X}", ExeName().c_str(), m_shadowScansResult[ShadowViewSetter] - (std::uint8_t*)ExeModule());

			if (std::isfinite(m_shadowDistanceFactor) && m_shadowDistanceFactor > 0.0f)
			{
				const float fNewShadowRadius = 20.0f * m_shadowDistanceFactor;
				Memory::Write(m_shadowScansResult[ShadowDistance] + 3, fNewShadowRadius);
			}

			if (std::has_single_bit(m_newShadowMapResolution))
			{
				const std::uint32_t uiResolutionExponent = std::countr_zero(m_newShadowMapResolution);
				Memory::Write(m_shadowScansResult[ShadowMapResolution] + 3, uiResolutionExponent);
			}
			else
			{
				spdlog::error("Invalid shadow map resolution: {}. Must be a power of two.", m_newShadowMapResolution);
			}

			Memory::PatchBytes(m_shadowScansResult[ShadowFiltering], "\x33\xC9\x90\x90");

			m_setViewWindow = reinterpret_cast<SetViewWindow>(m_shadowScansResult[ShadowViewSetter]);

			m_horseSphereHook = safetyhook::create_mid(m_shadowScansResult[HorseSphere], [](SafetyHookContext& ctx)
			{
				auto* args = reinterpret_cast<const std::uintptr_t*>(ctx.esp);

				if (!args[0] || args[0] != s_instance_->m_fitCamera || !args[1] || s_instance_->m_horseCount >= s_instance_->m_horses.size())
				{
					return;
				}

				std::memcpy(&s_instance_->m_horses[s_instance_->m_horseCount++], reinterpret_cast<const void*>(args[1]), sizeof(ShadowSphere));
			});

			m_shadowPositionHook = safetyhook::create_mid(m_shadowScansResult[ShadowCameraPosition], [](SafetyHookContext& ctx)
			{
				auto* args = reinterpret_cast<std::uintptr_t*>(ctx.esp);
				s_instance_->UpdateShadowFit(args[0], args[1]);
			});
		}

		if (m_runMultipleInstances == true)
		{
			m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "74 ?? A1 ?? ?? ?? ?? 50 FF 15 ?? ?? ?? ?? 32 C0");
			if (m_multipleInstancesCheckScanResult)
			{
				spdlog::info("Multiple Instances Check Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_multipleInstancesCheckScanResult, "\xEB");
			}
			else
			{
				spdlog::error("Failed to locate multiple instances check instruction memory address.");
				return;
			}
		}

		if (m_skipIntroLogos == true)
		{
			m_skipIntroLogosScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A ?? E8 ?? ?? ?? ?? 8B 4E", "E8 ?? ?? ?? ?? 33 FF 57 E8",
			"FF 25 ?? ?? ?? ?? E9 ?? ?? ?? ?? 08 EB", "89 0E 89 46 ?? 5E", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 1C 8B 54 24 2C 53 33 DB 8B C2 56 C7 44 24 20 0F 00 00 00 89 5C 24 1C 88 5C 24 0C 8D 70 01 8A 08 40 3A CB 75 F9 2B C6 50 52 8D 4C 24 10 E8 ?? ?? ?? ?? 8D 44 24 08 50 89 5C 24 30 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B F0 83 7C 24 20 10 C7 44 24 2C FF FF FF FF 72 0D 8B 4C 24 0C 51 E8 ?? ?? ?? ?? 83 C4 04 3B F3 C7 44 24 20 0F 00 00 00 89 5C 24 1C 88 5C 24 0C 74 1D 8B 54 24 44 8B 44 24 40 8B 4C 24 3C 52 8B 54 24 3C 50 51 52 56 E8 ?? ?? ?? ?? 83 C4 14 8B 4C 24 24 5E 5B 64 89 0D 00 00 00 00 83 C4 28 C3",
			"56 8D 4F ?? E8 ?? ?? ?? ?? 83 F8", "50 8B 10 FF 52 ?? 8B F0");
			if (Memory::AreAllSignaturesValid(m_skipIntroLogosScansResult) == true)
			{
				spdlog::info("First Copyright Screen Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[Copyright1] - (uint8_t*)ExeModule());
				spdlog::info("Second Copyright Screen Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[Copyright2] - (uint8_t*)ExeModule());
				spdlog::info("Intro Logo Node Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[IntroImagesNode] - (uint8_t*)ExeModule());
				spdlog::info("Intro Logo Timer Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[IntroImagesTimer] - (uint8_t*)ExeModule());
				spdlog::info("Intro Logo Fade Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[IntroImagesFade] - (uint8_t*)ExeModule());
				spdlog::info("Intro Logo Sound Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[IntroImagesSound] - (std::uint8_t*)ExeModule());
				spdlog::info("Intro Logo Rendering Instruction Scan: Address is {:s}+{:x}", Memory::GetModuleName(ExeModule()), m_skipIntroLogosScansResult[IntroImagesRendering] - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_skipIntroLogosScansResult[Copyright1], 5);
				Memory::WriteNOPs(m_skipIntroLogosScansResult[Copyright2], 5);

				m_introImagesNodeHook = safetyhook::create_mid(m_skipIntroLogosScansResult[IntroImagesNode], [](SafetyHookContext& ctx)
				{
					const char* szNode = *reinterpret_cast<const char* const*>(ctx.esp + 0x4);

					if (!szNode)
					{
						return;
					}

					if (std::strcmp(szNode, "NodeTruBluSplash") == 0)
					{
						s_instance_->m_bIntroImagesActive = true;
						s_instance_->m_ullPreviousTime = 0;
					}
					else if (std::strcmp(szNode, "NodeTitle") == 0 || std::strcmp(szNode, "NodeTitle2") == 0 || std::strcmp(szNode, "NodeMainMenu") == 0 || std::strcmp(szNode, "NodeExit") == 0)
					{
						s_instance_->m_bIntroImagesActive = false;
						s_instance_->m_bHideStartupRendering = false;
					}
				});

				m_introImagesTimerHook = safetyhook::create_mid(m_skipIntroLogosScansResult[IntroImagesTimer], [](SafetyHookContext& ctx)
				{
					const std::uint64_t ullCurrentTime = (static_cast<std::uint64_t>(ctx.eax) << 32) | static_cast<std::uint32_t>(ctx.ecx);

					if (s_instance_->m_bIntroImagesActive && s_instance_->m_ullPreviousTime != 0)
					{
						const std::uint64_t ullDeltaTime = ullCurrentTime - s_instance_->m_ullPreviousTime;

						if (ullDeltaTime <= 1000000ULL)
						{
							s_instance_->m_ullTimeOffset += ullDeltaTime * (m_ullIntroSpeedFactor - 1);
						}
					}

					s_instance_->m_ullPreviousTime = ullCurrentTime;
					const std::uint64_t ullNewTime = ullCurrentTime + s_instance_->m_ullTimeOffset;
					ctx.ecx = static_cast<std::uint32_t>(ullNewTime);
					ctx.eax = static_cast<std::uint32_t>(ullNewTime >> 32);
				});

				m_introImagesFadeHook = safetyhook::create_mid(m_skipIntroLogosScansResult[IntroImagesFade], [](SafetyHookContext& ctx)
				{
					if (!s_instance_->m_bIntroImagesActive)
					{
						return;
					}

					const char* szObject = *reinterpret_cast<const char* const*>(ctx.esp + 0x04);

					if (!szObject)
					{
						return;
					}

					if (std::strstr(szObject, "Splash\\Logo"))
					{
						*reinterpret_cast<float*>(ctx.esp + 0x8) = 0.0f;
						*reinterpret_cast<float*>(ctx.esp + 0xC) = 0.0f;
					}
				});

				m_introImagesSoundHook = safetyhook::create_mid(m_skipIntroLogosScansResult[IntroImagesSound], [](SafetyHookContext& ctx)
				{
					if (!s_instance_->m_bIntroImagesActive)
					{
						return;
					}

					const char* szSound = reinterpret_cast<const char*>(ctx.esi);

					if (!szSound)
					{
						return;
					}

					if (std::strcmp(szSound, "TRUBLU") == 0 || std::strcmp(szSound, "SIDHE") == 0)
					{
						ctx.eip = (uintptr_t)s_instance_->m_skipIntroLogosScansResult[IntroImagesSound] + 28;
					}
				});

				m_introImagesRenderingHook = safetyhook::create_mid(m_skipIntroLogosScansResult[IntroImagesRendering], [](SafetyHookContext& ctx)
				{
					if (!s_instance_->m_bHideStartupRendering)
					{
						return;
					}

					void* pDevice = reinterpret_cast<void*>(ctx.eax);

					if (!pDevice)
					{
						return;
					}

					auto** pVTable = *reinterpret_cast<void***>(pDevice);
					using ClearFn = HRESULT(__stdcall*)(void*, DWORD, const void*, DWORD, DWORD, float, DWORD);
					auto Clear = reinterpret_cast<ClearFn>(pVTable[36]);
					Clear(pDevice, 0, nullptr, 0x00000001, 0xFF000000, 1.0f, 0);
				});
			}
		}

		m_fmodDllModule = Memory::GetHandle("fmod.dll");
		m_fmodDllModuleName = Memory::GetModuleName(m_fmodDllModule);

		m_threadTerminationScanResult = Memory::PatternScan(m_fmodDllModule, "E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 59 89 98 68");
		if (m_threadTerminationScanResult)
		{
			spdlog::info("Thread Termination Instruction Scan: Address is {:s}+{:x}", m_fmodDllModuleName, m_threadTerminationScanResult - (uint8_t*)m_fmodDllModule);

			Memory::WriteNOPs(m_threadTerminationScanResult, 5);
		}
		else
		{
			spdlog::error("Failed to locate thread termination instruction memory address.");
			return;
		}
	}

private:
	using SetViewWindow = void* (__cdecl*)(void*, const float*);
	SetViewWindow m_setViewWindow = nullptr;
	struct ShadowPoint { float x, y, z; };
	struct ShadowSphere { ShadowPoint center; float radius; };
	static_assert(sizeof(ShadowSphere) == 16);
	std::array<ShadowSphere, 64> m_horses{};
	std::size_t m_horseCount = 0;
	std::uintptr_t m_fitCamera = 0;
	float m_originalWindow = 0, m_lastWindow = 0, m_lastFar = 0;
	ShadowPoint m_fitTarget{};
	SafetyHookMid m_horseSphereHook{}, m_shadowPositionHook{};

	HMODULE m_fmodDllModule = nullptr;
	std::string m_fmodDllModuleName = "";

	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr std::uint64_t m_ullIntroSpeedFactor = 50;

	bool m_runMultipleInstances = false;
	bool m_skipIntroLogos = false;
	bool m_bHideStartupRendering = true;

	float m_shadowDistanceFactor = 1.0f;
	std::uint32_t m_newShadowMapResolution = 2048;

	bool m_bIntroImagesActive = false;
	std::uint64_t m_ullPreviousTime = 0;
	std::uint64_t m_ullTimeOffset = 0;

	std::uint8_t* m_resolutionScanResult = nullptr;
	std::uint8_t* m_msaaResetScanResult = nullptr;
	std::vector<std::uint8_t*> m_aspectRatioScansResult{};
	std::uint8_t* m_cameraFOVScanResult = nullptr;
	std::uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::vector<std::uint8_t*> m_skipIntroLogosScansResult{};
	std::uint8_t* m_threadTerminationScanResult = nullptr;
	std::vector<std::uint8_t*> m_shadowScansResult{};

	float m_currentHUDAspectRatio = 0.0f;
	float m_newHUDAspectRatio = 0.0f;

	float m_newShakyFollowViewWidth = 0.0f;
	float m_newShakyFollowViewHeight = 0.0f;

	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_msaaResetHook{};
	SafetyHookMid m_cameraAspectRatioHook{};
	SafetyHookMid m_hudAspectRatioHook{};
	SafetyHookMid m_cameraFOVHook{};
	SafetyHookMid m_introImagesNodeHook{};
	SafetyHookMid m_introImagesTimerHook{};
	SafetyHookMid m_introImagesFadeHook{};
	SafetyHookMid m_introImagesSoundHook{};
	SafetyHookMid m_introImagesRenderingHook{};

	struct ManualFramingDefinition
	{
		std::byte unknown00[0x18];
		std::int32_t viewMode;
		float viewWidth;
		float viewHeight;
		std::int32_t nearClipMode;
		float nearClip;
		float maxHorizontalFov;
		float maxHorizontalTan;
		float lookFactor;
	};

	struct ShotDefinition
	{
		const char* name;
	};

	enum AspectRatioInstructionsIndex
	{
		Camera,
		HUD
	};

	enum IntroLogosScans
	{
		Copyright1,
		Copyright2,
		IntroImagesNode,
		IntroImagesTimer,
		IntroImagesFade,
		IntroImagesSound,
		IntroImagesRendering
	};

	enum ShadowScans
	{
		ShadowDistance,
		ShadowMapResolution,
		ShadowFiltering,
		HorseSphere,
		ShadowCameraPosition,
		ShadowViewSetter
	};

	void UpdateShadowFit(std::uintptr_t camera, std::uintptr_t& target)
	{
		const auto count = m_horseCount;
		m_horseCount = 0;

		if (!camera || !target || *reinterpret_cast<const int*>(camera + 0x14) != 2)
		{
			return;
		}

		const auto frame = *reinterpret_cast<const std::uintptr_t*>(camera + 4);
		const float window = *reinterpret_cast<const float*>(camera + 0x68);
		const float farPlane = *reinterpret_cast<const float*>(camera + 0x84);

		if (!frame || !std::isfinite(window) || window <= 0 || window != *reinterpret_cast<const float*>(camera + 0x6C))
		{
			return;
		}

		if (camera != m_fitCamera || farPlane != m_lastFar || window != m_lastWindow)
		{
			m_fitCamera = camera;
			m_lastFar = farPlane;
			m_originalWindow = m_lastWindow = window;
			return;
		}

		const auto setWidth = [&](float halfWidth)
		{
			if (halfWidth == window)
			{
				return;
			}
			const float view[2] = { halfWidth, halfWidth };
			m_setViewWindow(reinterpret_cast<void*>(camera), view);
			m_lastWindow = halfWidth;
		};
		if (!count || count >= m_horses.size())
		{
			setWidth(m_originalWindow);
			return;
		}

		const auto origin = *reinterpret_cast<const ShadowPoint*>(target);
		const auto right = *reinterpret_cast<const ShadowPoint*>(frame + 0x10);
		const auto up = *reinterpret_cast<const ShadowPoint*>(frame + 0x20);
		float minX = 1e30f, minY = 1e30f, maxX = -1e30f, maxY = -1e30f;
		for (std::size_t i = 0; i < count; ++i)
		{
			const auto& [p, r] = m_horses[i];
			const auto project = [&](const ShadowPoint& axis)
			{
				return (p.x - origin.x) * axis.x + (p.y - origin.y) * axis.y + (p.z - origin.z) * axis.z;
			};
			const float x = project(right), y = project(up);
			if (!std::isfinite(x) || !std::isfinite(y) || !(r > 0 && r < 100))
			{
				setWidth(m_originalWindow);
				return;
			}
			minX = (std::min)(minX, x - r);
			maxX = (std::max)(maxX, x + r);
			minY = (std::min)(minY, y - r);
			maxY = (std::max)(maxY, y + r);
		}

		const float span = (std::max)(maxX - minX, maxY - minY);
		const float halfWidth = (std::max)(16.0f, (std::max)(span * 0.6f + 3.0f, window * 0.98f));
		if (halfWidth >= m_originalWindow)
		{
			setWidth(m_originalWindow);
			return;
		}
		const float dx = (minX + maxX) * 0.5f, dy = (minY + maxY) * 0.5f;
		m_fitTarget = { origin.x + right.x * dx + up.x * dy,
			origin.y + right.y * dx + up.y * dy, origin.z + right.z * dx + up.z * dy };
		setWidth(halfWidth);
		target = reinterpret_cast<std::uintptr_t>(&m_fitTarget);
	}

	inline static MelbourneCupChallengeFix* s_instance_ = nullptr;
};

static std::unique_ptr<MelbourneCupChallengeFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<MelbourneCupChallengeFix>(hModule);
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