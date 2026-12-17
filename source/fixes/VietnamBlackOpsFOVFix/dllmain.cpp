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
		return "1.6";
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
		"C7 44 24 ?? ?? ?? ?? ?? 88 9E", "8B 4C 24 ?? 8B 96 ?? ?? ?? ?? D8 4C 24", ExeModule(), "C3 90 90 90 90 90 90 90 90 90 90 90 90 90 90 90 8b 4C 24 ?? 85 C9 0F 84");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Initial] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Zoom Camera FOV Instruction 1: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Zoom1] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Zoom Camera FOV Instruction 2: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[Zoom2] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Sniper Camera FOV Update Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[SniperUpdate] - (std::uint8_t*)m_clientShellDllModule);
			spdlog::info("Sniper Camera Getter FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[SniperGetter] - (std::uint8_t*)ExeModule());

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
				const float newHFOV = Maths::CalculateNewHFOV_RadBased(currentHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_fovFactor);
				const float originalVFOV = currentHFOV / s_instance_->m_oldAspectRatio;				
				const float newVFOV = Maths::CalculateNewVFOV_RadBased(originalVFOV, s_instance_->m_fovFactor);

				ctx.ecx = std::bit_cast<std::uint32_t>(newHFOV);
				ctx.eax = std::bit_cast<std::uint32_t>(newVFOV);
			});

			m_sniperCameraFOVGetterHook = safetyhook::create_mid(m_cameraFOVScansResult[SniperGetter], [](SafetyHookContext& ctx)
			{
				const uintptr_t returnAddress = Memory::ReadMem(ctx.esp);

				if (returnAddress != reinterpret_cast<uintptr_t>(s_instance_->m_clientShellDllModule) + 0x39932)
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
	SafetyHookMid m_sniperCameraFOVGetterHook{};

	float m_currentCameraHFOV = 1.0f;
	float m_currentCameraVFOV = 1.0f;
	float m_newCameraHFOV = 1.0f;
	float m_newCameraVFOV = 1.0f;
	float m_newZoomedFOV = 1.0f;
	float m_newSniperHFOV = 1.0f;
	float m_newSniperVFOV = 1.0f;

	float m_zoomFactor = 1.0f;

	uintptr_t m_zoomedFOVAddress = 0;
	
	enum CameraFOVInstructionsIndex
	{
		Initial,
		Zoom1,
		Zoom2,
		SniperUpdate,
		SniperGetter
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