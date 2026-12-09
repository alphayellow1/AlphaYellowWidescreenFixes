#include "..\..\common\FixBase.hpp"

class ArchangelFix final : public FixBase
{
public:
	explicit ArchangelFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~ArchangelFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "ArchangelWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.1.1";
	}

	const char* TargetName() const override
	{
		return "Archangel";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "game.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		spdlog_confparse(m_fovFactor);
	}

    void ApplyFix() override
    {
        m_resolutionListUnlockScanResult = Memory::PatternScan(ExeModule(), "0F 84 ?? ?? ?? ?? 8B BC 24 ?? ?? ?? ?? 8B 8C");
        if (m_resolutionListUnlockScanResult)
        {
			spdlog::info("Resolution List Unlock Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionListUnlockScanResult - (std::uint8_t*)ExeModule());

            Memory::WriteNOPs(m_resolutionListUnlockScanResult, 6);
            Memory::WriteNOPs(m_resolutionListUnlockScanResult + 40, 6);
            Memory::PatchBytes(m_resolutionListUnlockScanResult + 48, "\xE9\x67\x00\x00\x00\x90");
        }
        else
        {
            spdlog::error("Failed to locate resolution list unlock scan memory address.");
            return;
        }

        m_cutsceneTriggerScanResult = Memory::PatternScan(ExeModule(), "8A 44 24 04 83 EC 0C 84 C0 56 8B F1 0F 84 ?? ?? ?? ??");
        if (m_cutsceneTriggerScanResult)
        {
            spdlog::info("Cutscene Bars State Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cutsceneTriggerScanResult + 9 - reinterpret_cast<std::uint8_t*>(ExeModule()));

            m_cutsceneTriggerHook = safetyhook::create_mid(m_cutsceneTriggerScanResult + 9, [](SafetyHookContext& ctx)
            {
                s_instance_->m_cutsceneBarsObject = static_cast<std::uintptr_t>(ctx.ecx);
            });
        }
        else
        {
            spdlog::error("Failed to locate cutscene bars trigger function.");
            return;
        }

        m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "D9 81 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? 8A");
        if (m_cameraFOVScanResult)
        {
            spdlog::info("Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - reinterpret_cast<std::uint8_t*>(ExeModule()));

            Memory::WriteNOPs(m_cameraFOVScanResult, 6);

            m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
            {
                const float currentCameraFOV = Memory::ReadMem(ctx.ecx + 0xD4);
                std::int32_t cutsceneBarsState = 0;

                if (s_instance_->m_cutsceneBarsObject != 0)
                {
                   cutsceneBarsState = *reinterpret_cast<const std::int32_t*>(s_instance_->m_cutsceneBarsObject + 0xFE0);
                }

                const bool isCutscene = cutsceneBarsState == 5 || cutsceneBarsState == 6;
                const float currentFOVFactor = isCutscene ? 1.0f : s_instance_->m_fovFactor;
                s_instance_->m_newCameraFOV = currentCameraFOV * currentFOVFactor;

                FPU::FLD(s_instance_->m_newCameraFOV);
            });
        }
        else
        {
            spdlog::error("Failed to locate camera FOV instruction memory address.");
            return;
        }
    }

private:
    std::uint8_t* m_resolutionListUnlockScanResult = nullptr;
    std::uint8_t* m_cutsceneTriggerScanResult = nullptr;
    std::uint8_t* m_cameraFOVScanResult = nullptr;

    SafetyHookMid m_cutsceneTriggerHook{};
    SafetyHookMid m_cameraFOVHook{};

    std::uintptr_t m_cutsceneBarsObject = 0;

    inline static ArchangelFix* s_instance_ = nullptr;
};

static std::unique_ptr<ArchangelFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<ArchangelFix>(hModule);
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