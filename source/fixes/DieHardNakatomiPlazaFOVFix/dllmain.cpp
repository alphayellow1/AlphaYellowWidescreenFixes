#include "..\..\common\FixBase.hpp"

class DieHardNakatomiPlazaFix final : public FixBase
{
	public:
		explicit DieHardNakatomiPlazaFix(HMODULE selfModule) : FixBase(selfModule)
		{
			s_instance_ = this;
		}

		~DieHardNakatomiPlazaFix() override
		{
			if (s_instance_ == this)
			{
				s_instance_ = nullptr;
			}
		}

	protected:
		const char* FixName() const override
		{
			return "DieHardNakatomiPlazaFOVFix";
		}

		const char* FixVersion() const override
		{
			return "1.5.2";
		}

		const char* TargetName() const override
		{
			return "Die Hard: Nakatomi Plaza";
		}

		InitMode GetInitMode() const override
		{
			// return InitMode::Direct;
			return InitMode::WorkerThread;
			// return InitMode::ExportedOnly;
		}

		bool IsCompatibleExecutable(const std::string& exeName) const override
		{
			return Util::stringcmp_caseless(exeName, "lithtech.exe");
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
			InitializeDLL();

			m_aspectRatioScanResult = Memory::PatternScan(m_clientShellDllModule, "D8 0D ?? ?? ?? ?? D9 5C 24 ?? D9 1C 24");
			if (m_aspectRatioScanResult)
			{
				spdlog::info("Aspect Ratio Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_aspectRatioScanResult - (std::uint8_t*)m_clientShellDllModule);

				m_aspectRatioAddress = Memory::GetPointerFromAddress(m_aspectRatioScanResult + 2, Memory::PointerMode::Absolute);
			}
			else
			{
				spdlog::info("Failed to locate aspect ratio instruction memory address.");
				return;
			}

			m_resolutionScansResult = Memory::PatternScan(ExeModule(), "8B 48 ?? 89 0D ?? ?? ?? ?? 8B 48", m_clientShellDllModule, "C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? E8",
			"BF ?? ?? ?? ?? BE ?? ?? ?? ?? 89 BD");
			if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
			{
				spdlog::info("Resolution Globals Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Globals] - (std::uint8_t*)ExeModule());
				spdlog::info("Resolution Startup 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Startup1] - (std::uint8_t*)ExeModule());
				spdlog::info("Resolution Startup 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Startup2] - (std::uint8_t*)ExeModule());

				m_resolutionGlobalsHook = safetyhook::create_mid(m_resolutionScansResult[Globals], [](SafetyHookContext& ctx)
				{
					s_instance_->ResolutionMidHook(ctx);
				});

				GetAutoexecCfgResolution();
				
				Memory::WriteNOPs(m_resolutionScansResult[Startup1], 14);

				m_resolutionStartup1Hook = safetyhook::create_mid(m_resolutionScansResult[Startup1], [](SafetyHookContext& ctx)
				{
					*reinterpret_cast<int*>(ctx.ebp - 0x14) = s_instance_->m_newResX;
					*reinterpret_cast<int*>(ctx.ebp - 0x10) = s_instance_->m_newResY;
				});

				Memory::WriteNOPs(m_resolutionScansResult[Startup2], 10);

				m_resolutionStartup2Hook = safetyhook::create_mid(m_resolutionScansResult[Startup2], [](SafetyHookContext& ctx)
				{
					ctx.edi = std::bit_cast<uintptr_t>(s_instance_->m_newResX);
					ctx.esi = std::bit_cast<uintptr_t>(s_instance_->m_newResY);
				});
			}

			m_cameraFOVScansResult = Memory::PatternScan(
				ExeModule(), "8B 81 ?? ?? ?? ?? 89 45 ?? 8B 81 ?? ?? ?? ?? 89 45 ?? 74", "8B 81 ?? ?? ?? ?? 89 45 ?? 74",
				m_clientShellDllModule, "D9 05 ?? ?? ?? ?? D9 1C 24 FF B6", "D8 3D ?? ?? ?? ?? 50",
				"D9 05 ?? ?? ?? ?? D9 1C 24 FF 76", "D9 05 ?? ?? ?? ?? 83 C4 ?? A1");
			if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
			{
				spdlog::info("General Camera HFOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[GeneralHFOV] - (std::uint8_t*)ExeModule());
				spdlog::info("General Camera VFOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[GeneralVFOV] - (std::uint8_t*)ExeModule());
				spdlog::info("Aim Camera HFOV Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[AimHFOV] - (std::uint8_t*)m_clientShellDllModule);
				spdlog::info("Aim Camera VFOV Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[AimVFOV] - (std::uint8_t*)m_clientShellDllModule);
				spdlog::info("Pause Menu Elements HFOV Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[PauseMenuHFOV] - (std::uint8_t*)m_clientShellDllModule);
				spdlog::info("Pause Menu Elements VFOV Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_cameraFOVScansResult[PauseMenuVFOV] - (std::uint8_t*)m_clientShellDllModule);

				Memory::WriteNOPs(m_cameraFOVScansResult[GeneralHFOV], 6);

				m_generalCameraHFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[GeneralHFOV], [](SafetyHookContext& ctx)
				{
					bool bLetterboxActive{};

					if (s_instance_->TryGetLetterboxState(bLetterboxActive))
					{
						s_instance_->m_effectiveFovFactor = bLetterboxActive ? 1.0f : s_instance_->m_fovFactor;
					}

					float& fCurrentCameraHFOV = Memory::ReadMem(ctx.ecx + 0x198);

					s_instance_->m_newCameraHFOV = Maths::CalculateNewHFOV_RadBased(fCurrentCameraHFOV, s_instance_->m_aspectRatioScale, s_instance_->m_effectiveFovFactor);

					ctx.eax = std::bit_cast<uintptr_t>(s_instance_->m_newCameraHFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[GeneralVFOV], 6);

				m_generalCameraVFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[GeneralVFOV], [](SafetyHookContext& ctx)
				{
					bool bLetterboxActive{};

					if (s_instance_->TryGetLetterboxState(bLetterboxActive))
					{
						s_instance_->m_effectiveFovFactor = bLetterboxActive ? 1.0f : s_instance_->m_fovFactor;
					}

					float& fCurrentCameraVFOV = Memory::ReadMem(ctx.ecx + 0x19C);

					s_instance_->m_newCameraVFOV = Maths::CalculateNewVFOV_RadBased(fCurrentCameraVFOV * s_instance_->m_aspectRatioScale, s_instance_->m_effectiveFovFactor);

					ctx.eax = std::bit_cast<uintptr_t>(s_instance_->m_newCameraVFOV);
				});

				m_newAimFOV = Maths::CalculateNewHFOV_RadBased(m_originalAimFOV, 1.0f, 1.0f / s_instance_->m_fovFactor / m_zoomFactor);

				Memory::WriteNOPs(m_cameraFOVScansResult[AimHFOV], 6);

				m_aimHFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[AimHFOV], [](SafetyHookContext& ctx)
				{						
					FPU::FLD(s_instance_->m_newAimFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[AimVFOV], 6);

				m_aimVFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[AimVFOV], [](SafetyHookContext& ctx)
				{
					FPU::FDIVR(s_instance_->m_newAimFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[PauseMenuHFOV], 6);

				m_pauseMenuHFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[PauseMenuHFOV], [](SafetyHookContext& ctx)
				{
					s_instance_->m_newPauseMenuHFOV = Maths::CalculateNewHFOV_RadBased(s_instance_->m_originalMenuHFOV, 1.0f / s_instance_->m_aspectRatioScale, 1.0f / s_instance_->m_fovFactor);
					FPU::FLD(s_instance_->m_newPauseMenuHFOV);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[PauseMenuVFOV], 6);

				m_pauseMenuVFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[PauseMenuVFOV], [](SafetyHookContext& ctx)
				{
					s_instance_->m_newPauseMenuVFOV = Maths::CalculateNewVFOV_RadBased(s_instance_->m_originalMenuVFOV / s_instance_->m_aspectRatioScale, 1.0f / s_instance_->m_fovFactor);
					FPU::FLD(s_instance_->m_newPauseMenuVFOV);
				});
			}
		}

	private:
		HMODULE m_clientShellDllModule = nullptr;
		std::string m_clientShellDllModuleName = "";

		static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
		static constexpr float m_originalAimFOV = 0.4363323152f;
		static constexpr float m_originalMenuHFOV = 1.570000052f;
		static constexpr float m_originalMenuVFOV = 1.169999957f;

		std::vector<std::uint8_t*> m_resolutionScansResult{};
		std::uint8_t* m_aspectRatioScanResult = nullptr;
		std::vector<std::uint8_t*> m_cameraFOVScansResult{};
		std::uint8_t* m_binkCopyScanResult = nullptr;

		SafetyHookMid m_resolutionGlobalsHook{};
		SafetyHookMid m_resolutionStartup1Hook{};
		SafetyHookMid m_resolutionStartup2Hook{};
		SafetyHookMid m_generalCameraHFOVHook{};
		SafetyHookMid m_generalCameraVFOVHook{};
		SafetyHookMid m_aimHFOVHook{};
		SafetyHookMid m_aimVFOVHook{};
		SafetyHookMid m_pauseMenuHFOVHook{};
		SafetyHookMid m_pauseMenuVFOVHook{};

		uintptr_t m_aspectRatioAddress = 0;
		float m_newCameraHFOV = 0.0f;
		float m_newCameraVFOV = 0.0f;
		float m_fovFactor = 1.0f;
		float m_effectiveFovFactor = 1.0f;
		float m_newAimFOV = 0.0f;
		float m_zoomFactor = 0.0f;
		float m_newPauseMenuHFOV = 0.0f;
		float m_newPauseMenuVFOV = 0.0f;

		enum ResolutionInstructionsIndex
		{
			Globals,
			Startup1,
			Startup2
		};

		enum CameraFOVInstructionsIndex
		{
			GeneralHFOV,
			GeneralVFOV,
			AimHFOV,
			AimVFOV,
			PauseMenuHFOV,
			PauseMenuVFOV
		};

		void ResolutionMidHook(SafetyHookContext & ctx)
		{
			m_newResX = Memory::ReadMem(ctx.eax + 0x4C);
			m_newResY = Memory::ReadMem(ctx.eax + 0x50);
			m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
			m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
			m_newAspectRatio2 = 1 / (640.0f * m_aspectRatioScale);
			Memory::Write(m_aspectRatioAddress, m_newAspectRatio2);
		}

		void InitializeDLL()
		{
			m_clientShellDllModule = Memory::GetHandle("cshell.dll");
			m_clientShellDllModuleName = Memory::GetModuleName(m_clientShellDllModule);
		}

		bool TryGetLetterboxState(bool& state) const
		{
			if (!m_clientShellDllModule)
			{
				return false;
			}

			const auto cshellBase = reinterpret_cast<std::uintptr_t>(m_clientShellDllModule);
			const auto interfaceObject = *reinterpret_cast<const std::uintptr_t*>(cshellBase + 0x7B448);

			if (!interfaceObject)
			{
				return false;
			}

			state = *reinterpret_cast<const bool*>(interfaceObject + 0x265C4) != false;

			return true;
		}

		void GetAutoexecCfgResolution()
		{
			char executablePath[MAX_PATH]{};

			if (!GetModuleFileNameA(nullptr, executablePath, static_cast<DWORD>(std::size(executablePath))))
			{
				return;
			}

			const auto autoexecPath = std::filesystem::path(executablePath).parent_path() / "autoexec.cfg";

			std::ifstream file(autoexecPath);

			if (!file)
			{
				spdlog::error("Failed to open {}", autoexecPath.string());
				return;
			}

			int configWidth = 0;
			int configHeight = 0;

			std::string line;

			while (std::getline(file, line))
			{
				std::istringstream parser(line);

				std::string key;
				std::string value;

				if (!(parser >> std::quoted(key) >> std::quoted(value)))
				{
					continue;
				}

				if (Util::stringcmp_caseless(key, "screenwidth"))
				{
					configWidth = std::stoi(value);
				}
				else if (Util::stringcmp_caseless(key, "screenheight"))
				{
					configHeight = std::stoi(value);
				}
			}

			if (configWidth <= 0 || configHeight <= 0)
			{
				spdlog::error("Could not read the resolution from autoexec.cfg.");
				return;
			}

			m_newResX = configWidth;
			m_newResY = configHeight;
		}

		inline static DieHardNakatomiPlazaFix* s_instance_ = nullptr;
};

static std::unique_ptr<DieHardNakatomiPlazaFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<DieHardNakatomiPlazaFix>(hModule);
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