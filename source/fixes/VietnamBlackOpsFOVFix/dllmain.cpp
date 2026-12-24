#include "..\..\common\FixBase.hpp"

class VietnamBlackOpsFix final : public FixBase
{
public:
	explicit VietnamBlackOpsFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~VietnamBlackOpsFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "VietnamBlackOpsFOVFix";
	}

	const char* FixVersion() const override
	{
		return "1.6.1";
	}

	const char* TargetName() const override
	{
		return "Vietnam: Black Ops";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "BlackOps.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "ZoomFactor", m_zoomFactor);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_zoomFactor);
	}

	void ApplyFix() override
	{
		m_resolutionScanResult = Memory::PatternScan(ExeModule(), "8B 48 ?? 89 0D ?? ?? ?? ?? 8B 50");
		if (m_resolutionScanResult)
		{
			spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScanResult - (std::uint8_t*)ExeModule());

			m_resolutionHook = safetyhook::create_mid(m_resolutionScanResult, [](SafetyHookContext& ctx)
			{
				s_instance_->ResolutionMidHook(ctx);
			});
		}
		else
		{
			spdlog::info("Failed to locate resolution instruction memory address.");
			return;
		}

		InitializeDLL();

		m_cameraFOVScansResult = Memory::PatternScan(m_clientShellDllModule, "8B 4C 24 ?? 8B 54 24 ?? 51 52", "D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 75 ?? D9 44 24 ?? D8 64 24",
		"C7 44 24 ?? ?? ?? ?? ?? 88 9E", "8B 4C 24 ?? 8B 96 ?? ?? ?? ?? D8 4C 24", "51 52 50 FF 97 ?? ?? ?? ?? 83 C4", "0F 84 ?? ?? ?? ?? 8B 96 ?? ?? ?? ?? 8D 44 24", "DA 74 24 ?? D9 44 24 ?? D8 D9 DF E0 F6 C4 ?? 75",
		"DA 74 24 ?? D9 44 24 ?? D8 D9 DF E0 F6 C4 ?? 74", "D8 4C 24 ?? DA 74 24 ?? 8A 44 24", "0F 85 ?? ?? ?? ?? 8D 44 24 ?? 8D 4C 24", "D8 8E ?? ?? ?? ?? DA 74 24", "D8 8E ?? ?? ?? ?? D8 25", "D8 25 ?? ?? ?? ?? DA 74 24", "D8 0D ?? ?? ?? ?? D9 86 ?? ?? ?? ?? D8 1D",
		ExeModule(), "C3 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 8b 4C 24 ?? 85 C9 0F 84");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Initial] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Zoom Camera FOV Instruction 1: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Zoom1] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Zoom Camera FOV Instruction 2: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Zoom2] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Sniper Camera FOV Update Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[SniperUpdate] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera FOV Update Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Underwater] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera VFOV Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterVFOV] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera HFOV Upper Threshold Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterHighThreshold] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera HFOV Lower Threshold Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterLowThreshold] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera Zoom Baseline Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomBaseline] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Sniper Zoom Check Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomCheck] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera Zoom Upper Threshold Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomHighThreshold] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera Zoom Lower Threshold Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomLowThreshold] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera Zoom Lower Threshold Restore Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomLowThresholdRestore] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Underwater Camera Zoom Speed Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[UnderwaterZoomSpeed] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Camera FOV Getter Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOVGetter] - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScansResult[Initial], 8);

			m_initialCameraFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Initial], [](SafetyHookContext& ctx)
			{
				s_instance_->m_currentCameraHFOV = Memory::ReadMem(ctx.esp + 0x18);
				s_instance_->m_currentCameraVFOV = Memory::ReadMem(ctx.esp + 0x14);

				s_instance_->m_newCameraHFOV = Maths::CalculateNewHFOV_RadBased(s_instance_->m_currentCameraHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_fovFactor);
				s_instance_->m_newCameraVFOV = Maths::CalculateNewVFOV_RadBased(s_instance_->m_currentCameraVFOV, s_instance_->m_fovFactor);

				ctx.edx = std::bit_cast<uintptr_t>(s_instance_->m_newCameraHFOV);
				ctx.ecx = std::bit_cast<uintptr_t>(s_instance_->m_newCameraVFOV);
			});

			m_newZoomedFOV = m_defaultZoomedFOV / s_instance_->m_zoomFactor;

			m_zoomedFOVAddress = Memory::GetPointerFromAddress(m_cameraFOVScansResult[Zoom1] + 2, Memory::PointerMode::Absolute);

			Memory::Write(m_zoomedFOVAddress, m_newZoomedFOV);

			Memory::Write(m_cameraFOVScansResult[Zoom2] + 4, m_newZoomedFOV);

			m_sniperCameraFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[SniperUpdate] + 26, [](SafetyHookContext& ctx)
			{
				const float currentHFOV = std::bit_cast<float>(static_cast<std::uint32_t>(ctx.ecx));
				s_instance_->m_currentSniperRawHFOV = currentHFOV;
				const float newHFOV = Maths::CalculateNewHFOV_RadBased(currentHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_fovFactor);
				const float originalVFOV = currentHFOV / s_instance_->m_oldAspectRatio;				
				const float newVFOV = Maths::CalculateNewVFOV_RadBased(originalVFOV, s_instance_->m_fovFactor);

				ctx.ecx = std::bit_cast<std::uint32_t>(newHFOV);
				ctx.eax = std::bit_cast<std::uint32_t>(newVFOV);
			});

			m_underwaterCameraFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[Underwater], [](SafetyHookContext& ctx)
			{
				const float currentHFOV = std::bit_cast<float>(static_cast<uint32_t>(ctx.edx));
				const float currentVFOV = std::bit_cast<float>(static_cast<uint32_t>(ctx.ecx));
				const float newHFOV = Maths::CalculateNewHFOV_RadBased(currentHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_fovFactor);
				const float newVFOV = Maths::CalculateNewVFOV_RadBased(currentVFOV, s_instance_->m_fovFactor);

				ctx.edx = std::bit_cast<uint32_t>(newHFOV);
				ctx.ecx = std::bit_cast<uint32_t>(newVFOV);
			});

			m_underwaterVFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterVFOV], [](SafetyHookContext& ctx)
			{
				const float currentVFOV = Memory::ReadMem(ctx.esp + 0xC);
				const float correctedVFOV = currentVFOV * s_instance_->m_aspectRatioScale;
				Memory::Write(ctx.esp + 0xC, correctedVFOV);
			});

			m_underwaterUpperThresholdHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterHighThreshold], [](SafetyHookContext& ctx)
			{
				if (s_instance_->m_underwaterHFOVModified)
				{
					Memory::Write(ctx.esi + 0x140, s_instance_->m_originalUnderwaterHFOV);
					s_instance_->m_underwaterHFOVModified = false;
				}

				const int correctedWidth = static_cast<int>(s_instance_->m_newResY * s_instance_->m_oldAspectRatio);

				Memory::Write(ctx.esp + 0x20, correctedWidth);
			});

			m_underwaterLowerThresholdHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterLowThreshold], [](SafetyHookContext& ctx)
			{
				const uintptr_t amplitudeAddress = reinterpret_cast<uintptr_t>(s_instance_->m_clientShellDllModule) + 0x55094;
				Memory::Write(amplitudeAddress, 40.0f);
				const int correctedWidth = static_cast<int>(s_instance_->m_newResY * s_instance_->m_oldAspectRatio);
				Memory::Write(ctx.esp + 0x20, correctedWidth);
			});

			m_underwaterZoomBaselineHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterZoomBaseline], [](SafetyHookContext& ctx)
			{
				const bool sniperZoomActive = *reinterpret_cast<std::uint8_t*>(ctx.esi + 0x144) != 0;

				if (!sniperZoomActive)
				{
					return;
				}

				const float sniperHFOV = s_instance_->GetUnderwaterSniperHFOV();

				if (!std::isfinite(sniperHFOV) || sniperHFOV <= 0.0f)
				{
					return;
				}

				Memory::Write(ctx.esp + 0x20, sniperHFOV);
			});

			Memory::WriteNOPs(m_cameraFOVScansResult[UnderwaterZoomCheck], 6);

			m_underwaterUpperZoomThresholdHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterZoomHighThreshold], [](SafetyHookContext& ctx)
			{
				if (*reinterpret_cast<std::uint8_t*>(ctx.esi + 0x144) == 0)
				{
					return;
				}

				const float sniperHFOV = s_instance_->GetUnderwaterSniperHFOV();

				if (!std::isfinite(sniperHFOV) || sniperHFOV <= 0.0f)
				{
					return;
				}

				s_instance_->m_originalUnderwaterHFOV = Memory::ReadMem(ctx.esi + 0x140);

				s_instance_->m_underwaterHFOVModified = true;

				Memory::Write(ctx.esi + 0x140, sniperHFOV);
			});

			m_underwaterLowerZoomThresholdHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterZoomLowThreshold], [](SafetyHookContext& ctx)
			{
				if (*reinterpret_cast<std::uint8_t*>(ctx.esi + 0x144) == 0)
				{
					return;
				}

				const float sniperHFOV = s_instance_->GetUnderwaterSniperHFOV();

				if (!std::isfinite(sniperHFOV) || sniperHFOV <= 0.0f)
				{
					return;
				}

				s_instance_->m_originalUnderwaterHFOV = Memory::ReadMem(ctx.esi + 0x140);

				s_instance_->m_underwaterHFOVModified = true;

				Memory::Write(ctx.esi + 0x140, sniperHFOV);
			});

			m_underwaterLowerThresholdRestoreHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterZoomLowThresholdRestore], [](SafetyHookContext& ctx)
			{
				if (s_instance_->m_underwaterHFOVModified)
				{
					Memory::Write(ctx.esi + 0x140, s_instance_->m_originalUnderwaterHFOV);

					s_instance_->m_underwaterHFOVModified = false;
				}

				const bool sniperZoomActive = *reinterpret_cast<std::uint8_t*>(ctx.esi + 0x144) != 0;

				if (!sniperZoomActive)
				{
					return;
				}

				const float sniperHFOV = s_instance_->GetUnderwaterSniperHFOV();

				if (!std::isfinite(sniperHFOV) || sniperHFOV <= 0.0f)
				{
					return;
				}

				const float scaledAmplitude = 40.0f * (sniperHFOV / s_instance_->m_defaultCameraHFOV);
				const uintptr_t amplitudeAddress = reinterpret_cast<uintptr_t>(s_instance_->m_clientShellDllModule) + 0x55094;

				Memory::Write(amplitudeAddress, scaledAmplitude);
			});

			Memory::WriteNOPs(m_cameraFOVScansResult[UnderwaterZoomSpeed], 6);

			m_underwaterZoomSpeedHook = safetyhook::create_mid(m_cameraFOVScansResult[UnderwaterZoomSpeed], [](SafetyHookContext& ctx)
			{
				const float originalSpeed = Memory::ReadMem(reinterpret_cast<uintptr_t>(s_instance_->m_clientShellDllModule) + 0x55098);

				float speed = originalSpeed;

				if (*reinterpret_cast<std::uint8_t*>(ctx.esi + 0x144) != 0)
				{
					const float sniperHFOV = s_instance_->GetUnderwaterSniperHFOV();

					if (std::isfinite(sniperHFOV) && sniperHFOV > 0.0f)
					{
						speed *= sniperHFOV / s_instance_->m_defaultCameraHFOV;
					}
				}

				FPU::FMUL(speed);
			});

			m_cameraFOVGetterHook = safetyhook::create_mid(m_cameraFOVScansResult[FOVGetter], [](SafetyHookContext& ctx)
			{
				const uintptr_t returnAddress = Memory::ReadMem(ctx.esp);

				if (returnAddress != (uintptr_t)s_instance_->m_clientShellDllModule + 0x39932 &&
					returnAddress != (uintptr_t)s_instance_->m_clientShellDllModule + 0x3A875)
				{
					return;
				}

				const uintptr_t hfovOutput = Memory::ReadMem(ctx.esp + 0x8);
				const uintptr_t vfovOutput = Memory::ReadMem(ctx.esp + 0xC);

				if (!hfovOutput || !vfovOutput)
				{
					return;
				}

				const float correctedHFOV = Memory::ReadMem(hfovOutput);
				const float correctedVFOV = Memory::ReadMem(vfovOutput);

				const float originalHFOV = 2.0f * std::atan(std::tan(correctedHFOV * 0.5f) / (s_instance_->m_aspectRatioScale * s_instance_->m_fovFactor));
				const float originalVFOV = 2.0f * std::atan(std::tan(correctedVFOV * 0.5f) / s_instance_->m_fovFactor);

				Memory::Write(hfovOutput, originalHFOV);
				Memory::Write(vfovOutput, originalVFOV);
			});			
		}
	}

private:
	HMODULE m_clientShellDllModule = nullptr;
	std::string m_clientShellDllModuleName = "";

	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_defaultCameraHFOV = 1.5707963705062866f; // 90 degrees in radians
	static constexpr float m_defaultCameraVFOV = 1.1780972480773926f; // 67.5 degrees in radians
	static constexpr float m_defaultZoomedFOV = 0.174532935f; // 10 degrees in radians

	std::uint8_t* m_resolutionScanResult = nullptr;
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};

	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_initialCameraFOVHook{};
	SafetyHookMid m_unzoomedFOVHook{};
	SafetyHookMid m_sniperCameraFOVHook{};
	SafetyHookMid m_cameraFOVGetterHook{};
	SafetyHookMid m_underwaterCameraFOVHook{};
	SafetyHookMid m_underwaterVFOVHook{};
	SafetyHookMid m_underwaterUpperThresholdHook{};
	SafetyHookMid m_underwaterLowerThresholdHook{};
	SafetyHookMid m_underwaterZoomBaselineHook{};
	SafetyHookMid m_underwaterUpperZoomThresholdHook{};
	SafetyHookMid m_underwaterLowerZoomThresholdHook{};
	SafetyHookMid m_underwaterLowerThresholdRestoreHook{};
	SafetyHookMid m_underwaterZoomAmplitudeHook{};
	SafetyHookMid m_underwaterZoomSpeedHook{};

	float m_currentCameraHFOV = 1.0f;
	float m_currentCameraVFOV = 1.0f;
	float m_newCameraHFOV = 1.0f;
	float m_newCameraVFOV = 1.0f;
	float m_newZoomedFOV = 1.0f;
	float m_newSniperHFOV = 1.0f;
	float m_newSniperVFOV = 1.0f;
	float m_currentSniperRawHFOV = 0.0f;

	float m_originalUnderwaterHFOV = 0.0f;
	bool m_underwaterHFOVModified = false;

	float m_zoomFactor = 1.0f;

	uintptr_t m_zoomedFOVAddress = 0;
	
	enum CameraFOVInstructionsIndex
	{
		Initial,
		Zoom1,
		Zoom2,
		SniperUpdate,
		Underwater,
		UnderwaterVFOV,
		UnderwaterHighThreshold,
		UnderwaterLowThreshold,
		UnderwaterZoomBaseline,
		UnderwaterZoomCheck,
		UnderwaterZoomHighThreshold,
		UnderwaterZoomLowThreshold,
		UnderwaterZoomLowThresholdRestore,
		UnderwaterZoomSpeed,
		FOVGetter
	};

	void ResolutionMidHook(SafetyHookContext& ctx)
	{
		m_newResX = Memory::ReadMem(ctx.eax + 0x34);
		m_newResY = Memory::ReadMem(ctx.eax + 0x38);
		m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
		m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
	}

	float GetUnderwaterSniperHFOV() const
	{
		if (m_currentSniperRawHFOV > 0.0f && std::isfinite(m_currentSniperRawHFOV))
		{
			return std::max(m_currentSniperRawHFOV, m_newZoomedFOV);
		}

		return m_newZoomedFOV;
	}

	void InitializeDLL()
	{
		m_clientShellDllModule = Memory::GetHandle("cshell.dll");
		m_clientShellDllModuleName = Memory::GetModuleName(m_clientShellDllModule);
	}

	inline static VietnamBlackOpsFix* s_instance_ = nullptr;
};

static std::unique_ptr<VietnamBlackOpsFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<VietnamBlackOpsFix>(hModule);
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