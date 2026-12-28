#include "..\..\common\FixBase.hpp"
#include "..\..\common\DllNotificationWatcher.cpp"

class PowerdromeFix final : public FixBase
{
public:
	explicit PowerdromeFix(HMODULE selfModule) : FixBase(selfModule), m_selfModule(selfModule)
	{
		s_instance_ = this;
	}

	~PowerdromeFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

	static bool ReadRunMultipleInstances(HMODULE selfModule)
	{
		wchar_t iniPath[MAX_PATH]{};

		const DWORD length = GetModuleFileNameW(selfModule, iniPath, MAX_PATH);

		if (length == 0 || length >= MAX_PATH)
		{
			return false;
		}

		wchar_t* extension = wcsrchr(iniPath, L'.');

		if (!extension)
		{
			return false;
		}

		wcscpy_s(extension, MAX_PATH - (extension - iniPath), L".ini");

		wchar_t enabledValue[32]{};
		wchar_t multipleInstancesValue[32]{};

		GetPrivateProfileStringW(L"Fix", L"Enabled", L"false", enabledValue, _countof(enabledValue), iniPath);
		GetPrivateProfileStringW(L"Settings", L"RunMultipleInstances", L"false", multipleInstancesValue, _countof(multipleInstancesValue), iniPath);

		auto IsTrue = [](const wchar_t* value)
		{
			return _wcsicmp(value, L"true") == 0 || _wcsicmp(value, L"yes") == 0 ||	_wcsicmp(value, L"on") == 0 || wcscmp(value, L"1") == 0;
		};

		return IsTrue(enabledValue) && IsTrue(multipleInstancesValue);
	}

protected:
	const char* FixName() const override
	{
		return "PowerdromeWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.3";
	}

	const char* TargetName() const override
	{
		return "Powerdrome";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Powerdrome.exe") ||
		Util::stringcmp_caseless(exeName, "Flux.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
	}

	void ApplyFix() override
	{
		if (Util::stringcmp_caseless(ExeName(), "Powerdrome.exe"))
		{
			if (m_runMultipleInstances == true)
			{
				m_createProcessScansResult = Memory::PatternScan(ExeModule(), "89 B4 24 ?? ?? ?? ?? FF 15", "39 74 24 ?? 74");
				if (Memory::AreAllSignaturesValid(m_createProcessScansResult) == true)
				{
					spdlog::info("Create Process Flags Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_createProcessScansResult[Flags] - (std::uint8_t*)ExeModule());
					spdlog::info("Create Process Success Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_createProcessScansResult[Success] - (std::uint8_t*)ExeModule());

					m_createProcessFlagsHook = safetyhook::create_mid(m_createProcessScansResult[Flags], [](SafetyHookContext& ctx)
					{
						auto* stack = reinterpret_cast<uint32_t*>(ctx.esp);
						const char* commandLine = reinterpret_cast<const char*>(stack[1]);

						if (commandLine && _strnicmp(commandLine, "flux.exe", 8) == 0)
						{
							stack[5] |= CREATE_SUSPENDED;
						}
					});

					m_createProcessSuccessHook = safetyhook::create_mid(m_createProcessScansResult[Success], [](SafetyHookContext& ctx)
					{
						const char* commandLine = *reinterpret_cast<const char**>(ctx.esp + 0x60);

						if (!commandLine || _strnicmp(commandLine, "flux.exe", 8) != 0)
						{
							return;
						}

						auto* processInfo = reinterpret_cast<PROCESS_INFORMATION*>(ctx.esp + 0x8);
						HANDLE hProcess = processInfo->hProcess;
						HANDLE hThread = processInfo->hThread;
						s_instance_->PatchFluxExe(hProcess);
						const DWORD result = ResumeThread(hThread);
						const DWORD waitResult = WaitForSingleObject(hProcess, 0);
					});
				}				
			}
		}

		if (Util::stringcmp_caseless(ExeName(), "Flux.exe"))
		{
			m_powerdromeDllModule = Memory::GetHandle("Powerdrome.dll");
			m_fGraphicsDX9DllModule = Memory::GetHandle("FGraphicsDeviceDX9.dll");
			m_powerdromeDllModuleName = Memory::GetModuleName(m_powerdromeDllModule);
			m_fGraphicsDX9DllModuleName = Memory::GetModuleName(m_fGraphicsDX9DllModule);

			if (m_skipIntroVideos == true)
			{
				// Located in pcLogoScreen::Start
				m_skipIntroVideosScanResult = Memory::PatternScan(m_powerdromeDllModule, "68 ?? ?? ?? ?? 8D 4C 24 ?? FF 15 ?? ?? ?? ?? 8B 74 24 ?? 6A ?? 6A ?? 6A ?? 8D 44 24 ?? 50 8B CE E8 ?? ?? ?? ?? 8D 4C 24 ?? FF 15 ?? ?? ?? ?? 68");
				if (m_skipIntroVideosScanResult)
				{
					spdlog::info("Skip Intro Videos Instruction Scan: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)m_powerdromeDllModule);

					Memory::PatchBytes(m_skipIntroVideosScanResult, "\xE9\xAB\x00\x00\x00");
				}
				else
				{
					spdlog::error("Failed to locate the skip intro videos instruction.");
					return;
				}
			}

			// Located in piWidget::SetVideoMode and fcGraphicsDeviceDX9::SetFullscreenMode
			m_resolutionScansResult = Memory::PatternScan(m_powerdromeDllModule, "89 0D ?? ?? ?? ?? A3 ?? ?? ?? ?? D1 E9",
			m_fGraphicsDX9DllModule, "8B F3 8D 7C 24 ?? F3 A5 8A 8D");
			if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
			{
				spdlog::info("Resolution Globals Instructions Scan: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_resolutionScansResult[Globals] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Startup Resolution Instructions Scan: Address is {:s}+{:x}", m_fGraphicsDX9DllModuleName.c_str(), m_resolutionScansResult[Startup] - (std::uint8_t*)m_fGraphicsDX9DllModule);

				m_resolutionHook = safetyhook::create_mid(m_resolutionScansResult[Globals], [](SafetyHookContext& ctx)
				{
					s_instance_->m_newResX = Memory::ReadRegister(ctx.ecx);
					s_instance_->m_newResY = Memory::ReadRegister(ctx.eax);
					s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_newResX) / static_cast<float>(s_instance_->m_newResY);
					s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / m_oldAspectRatio;
				});

				m_preferredResX = Screen::GetDesktopResolutionWidth();
				m_preferredResY = Screen::GetDesktopResolutionHeight();

				FileIO::BinaryFile pdsFile;
				const std::filesystem::path savesDirectory = pdsFile.ResolveFromExecutable("saves");
				if (std::filesystem::is_directory(savesDirectory))
				{
					for (const auto& entry : std::filesystem::directory_iterator(savesDirectory))
					{
						if (entry.is_regular_file() && _wcsicmp(entry.path().extension().c_str(), L".pds") == 0)
						{
							pdsFile.Open(entry.path(), FileIO::OpenMode::Read);
							m_preferredResX = pdsFile.Read<std::uint32_t>(0x36A1);
							m_preferredResY = pdsFile.Read<std::uint32_t>(0x36A5);
							break;
						}
					}
				}

				m_startupResolutionHook = safetyhook::create_mid(m_resolutionScansResult[Startup], [](SafetyHookContext& ctx)
				{
					const auto* mode = reinterpret_cast<const std::uint32_t*>(ctx.ebx);

					if (!mode)
					{
						return;
					}					

					if (mode[0] == 1024 && mode[1] == 768)
					{
						static thread_local std::uint32_t preferredMode[11]{};
						std::memcpy(preferredMode, mode, sizeof(preferredMode));
						preferredMode[0] = s_instance_->m_preferredResX;
						preferredMode[1] = s_instance_->m_preferredResY;
						ctx.ebx = reinterpret_cast<std::uintptr_t>(preferredMode);
					}
				});
			}

			// Located in the following functions: piCameraItem::FactorGlanceIntoMatrix, pcTrackDollyCam::StaticClass, pcGeneratedCam::MakeCamera, pcFixedCam::MakeCamera, pcDollyCam::MakeCamera, pcCutsceneCam::StaticClass, pcCameraItem::StaticClass
			m_cameraFOVScansResult = Memory::PatternScan(m_powerdromeDllModule, "8B 54 24 ?? D8 07", "8B 44 24 ?? D8 44 24 ?? 50", "8B 4C 24 ?? D8 44 24 ?? 51", "8B 4D ?? 51 8B 4C 24", "D8 05 ?? ?? ?? ?? D9 1C ?? 51 8B 8C 24",
			"8B 44 24 ?? 50 8D 4C 24 ?? 51 8B 8C 24 ?? ?? ?? ?? 8D 54 24 ?? 52 8D 44 24 ?? 50 FF 15 ?? ?? ?? ?? 81 C4 ?? ?? ?? ?? C2 ?? ?? D9 44 24 ?? D9 44 24 ?? D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 75 ?? DD D8 C7 44 24 ?? ?? ?? ?? ?? EB ?? 90 90 90 90 90 90 90 90 90 90 83 EC",
			"8B 44 24 ?? 50 8D 4C 24 ?? 51 8B 8C 24 ?? ?? ?? ?? 8D 54 24 ?? 52 8D 44 24 ?? 50 FF 15 ?? ?? ?? ?? 81 C4 ?? ?? ?? ?? C2 ?? ?? D9 44 24 ?? D9 44 24 ?? D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 75 ?? DD D8 C7 44 24 ?? ?? ?? ?? ?? EB ?? 90 90 90 90 90 90 90 90 90 90 90",
			"8B 44 24 ?? 50 8D 4C 24 ?? 51 8B 8C 24 ?? ?? ?? ?? 8D 54 24 ?? 52 8D 44 24 ?? 50 FF 15 ?? ?? ?? ?? 81 C4 ?? ?? ?? ?? C2 ?? ?? D9 44 24 ?? D9 44 24 ?? D8 1D ?? ?? ?? ?? DF E0 F6 C4 ?? 75 ?? DD D8 C7 44 24 ?? ?? ?? ?? ?? EB ?? 90 90 90 90 90 90 90 90 90 90 A1");
			if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
			{
				spdlog::info("Main Menu Camera FOV Instruction: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[MainMenu] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Cutscenes Camera FOV Instruction 1: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Cutscenes1] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Cutscenes Camera FOV Instruction 2: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Cutscenes2] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Cutscenes Camera FOV Instruction 3: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Cutscenes3] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Gameplay Camera FOV Instruction 1: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Gameplay1] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Gameplay Camera FOV Instruction 2: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Gameplay2] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Gameplay Camera FOV Instruction 3: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Gameplay3] - (std::uint8_t*)m_powerdromeDllModule);
				spdlog::info("Gameplay Camera FOV Instruction 4: Address is {:s}+{:x}", m_powerdromeDllModuleName.c_str(), m_cameraFOVScansResult[Gameplay4] - (std::uint8_t*)m_powerdromeDllModule);

				Memory::WriteNOPs(m_cameraFOVScansResult[MainMenu], 4);

				m_mainMenuFOVHook = safetyhook::create_mid(m_cameraFOVScansResult[MainMenu], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x54, 1.0f, EDX, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Cutscenes1], 4);

				m_cutscenesFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[Cutscenes1], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x2C, 1.0f, EAX, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Cutscenes2], 4);

				m_cutscenesFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[Cutscenes2], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x4, 1.0f, ECX, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Cutscenes3], 3);

				m_cutscenesFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[Cutscenes3], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.ebp + 0x34, 1.0f, ECX, ctx);
				});

				m_gameplayFOV1Address = Memory::GetPointerFromAddress(m_cameraFOVScansResult[Gameplay1] + 2, Memory::PointerMode::Absolute);

				Memory::WriteNOPs(m_cameraFOVScansResult[Gameplay1], 6);

				m_gameplayFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[Gameplay1], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(s_instance_->m_gameplayFOV1Address, s_instance_->m_fovFactor, FADD, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Gameplay2], 4);

				m_gameplayFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[Gameplay2], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x14, s_instance_->m_fovFactor, EAX, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Gameplay3], 4);

				m_gameplayFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[Gameplay3], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x4, s_instance_->m_fovFactor, EAX, ctx);
				});

				Memory::WriteNOPs(m_cameraFOVScansResult[Gameplay4], 4);

				m_gameplayFOV4Hook = safetyhook::create_mid(m_cameraFOVScansResult[Gameplay4], [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVMidHook(ctx.esp + 0x10, s_instance_->m_fovFactor, EAX, ctx);
				});
			}
			
			m_gameWatcher = std::make_unique<DllNotificationWatcher>(
				// OnLoad
				[this](HMODULE module)
				{
					const std::string moduleName = Memory::GetModuleName(module);
					
					if (Util::stringcmp_caseless(moduleName, "FMovieDeviceBink.dll"))
					{
						spdlog::info("{:s} loaded.", moduleName.c_str());

						// Located in fcMovieBink::Render
						m_binkVideoRectScanResult = Memory::PatternScan(module, "DB 46 ?? 68 ?? ?? ?? ?? 83 EC");
						if (m_binkVideoRectScanResult)
						{
							spdlog::info("Bink Video Rect Instruction Scan: Address is {:s}+{:x}", moduleName.c_str(), m_binkVideoRectScanResult - (std::uint8_t*)module);

							m_binkVideoRectHook = safetyhook::create_mid(m_binkVideoRectScanResult, [](SafetyHookContext& ctx)
							{
								auto& videoX = *reinterpret_cast<std::int32_t*>(ctx.esi + 0x14);
								auto& videoY = *reinterpret_cast<std::int32_t*>(ctx.esi + 0x18);
								auto& videoWidth = *reinterpret_cast<std::int32_t*>(ctx.esi + 0x1C);
								auto& videoHeight = *reinterpret_cast<std::int32_t*>(ctx.esi + 0x20);

								if (videoWidth <= 0 || videoHeight <= 0)
								{
									return;
								}

								const float aspectRatio = static_cast<float>(videoWidth) / static_cast<float>(videoHeight);

								if (aspectRatio > m_oldAspectRatio)
								{
									const int newWidth = static_cast<int>(std::round(videoHeight * m_oldAspectRatio));
									videoX += (videoWidth - newWidth) / 2;
									videoWidth = newWidth;
								}
								else if (aspectRatio < m_oldAspectRatio)
								{
									const int newHeight = static_cast<int>(std::round(videoWidth / m_oldAspectRatio));
									videoY += (videoHeight - newHeight) / 2;
									videoHeight = newHeight;
								}
							});
						}
						else
						{
							spdlog::error("Failed to locate the Bink video rect instruction scan memory address.");
							return;
						}
					}
				},
				// OnUnload
				[this](HMODULE module)
				{
					const std::string moduleName = Memory::GetModuleName(module);

					if (Util::stringcmp_caseless(moduleName, "FMovieDeviceBink.dll"))
					{
						spdlog::info("{:s} unloaded.", moduleName.c_str());
						m_binkVideoRectHook = {};
						m_binkVideoRectScanResult = nullptr;
					}
				});

			if (!m_gameWatcher->Start())
			{
				spdlog::error("DllNotificationWatcher failed. NTSTATUS=0x{:08X}, Win32Error={}.", static_cast<unsigned long>(m_gameWatcher->LastNtStatus()), m_gameWatcher->LastWin32Error());
				m_gameWatcher.reset();
				return;
			}
		}
	}

private:
	HMODULE m_selfModule = nullptr;
	HMODULE m_powerdromeDllModule = nullptr;
	std::string m_powerdromeDllModuleName = "";
	HMODULE m_fGraphicsDX9DllModule = nullptr;
	std::string m_fGraphicsDX9DllModuleName = "";

	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_runMultipleInstances = false;
	bool m_skipIntroVideos = false;

	int m_preferredResX = 0;
	int m_preferredResY = 0;

	std::vector<std::uint8_t*> m_createProcessScansResult{};
	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::uint8_t* m_binkVideoRectScanResult = nullptr;
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;

	SafetyHookMid m_createProcessFlagsHook{};
	SafetyHookMid m_createProcessSuccessHook{};
	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_startupResolutionHook{};
	SafetyHookMid m_mainMenuFOVHook{};
	SafetyHookMid m_cutscenesFOV1Hook{};
	SafetyHookMid m_cutscenesFOV2Hook{};
	SafetyHookMid m_cutscenesFOV3Hook{};
	SafetyHookMid m_gameplayFOV1Hook{};
	SafetyHookMid m_gameplayFOV2Hook{};
	SafetyHookMid m_gameplayFOV3Hook{};
	SafetyHookMid m_gameplayFOV4Hook{};
	SafetyHookMid m_binkVideoRectHook{};

	uintptr_t m_gameplayFOV1Address = 0;

	enum destInstruction
	{
		FADD,
		EAX,
		EDX,
		ECX
	};

	enum CreateProcessInstructionsIndices
	{
		Flags,
		Success
	};

	enum ResolutionInstructionsIndices
	{
		Globals,
		Startup
	};

	enum CameraFOVInstructionsIndices
	{
		MainMenu,
		Cutscenes1,
		Cutscenes2,
		Cutscenes3,
		Gameplay1,
		Gameplay2,
		Gameplay3,
		Gameplay4
	};

	void CameraFOVMidHook(uintptr_t fovAddress, float fovFactor, destInstruction DestInstruction, SafetyHookContext& ctx)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(fovAddress);

		m_newCameraFOV = Maths::CalculateNewFOV_RadBased(fCurrentCameraFOV, m_aspectRatioScale) * fovFactor;

		switch (DestInstruction)
		{
			case FADD:
			{
				FPU::FADD(m_newCameraFOV);
				break;
			}

			case EAX:
			{
				ctx.eax = std::bit_cast<uintptr_t>(m_newCameraFOV);
				break;
			}

			case EDX:
			{
				ctx.edx = std::bit_cast<uintptr_t>(m_newCameraFOV);
				break;
			}

			case ECX:
			{
				ctx.ecx = std::bit_cast<uintptr_t>(m_newCameraFOV);
				break;
			}
		}
	}

	void PatchFluxExe(HANDLE hProcess)
	{
		HMODULE remoteFluxModule = Memory::GetHandle(hProcess, "Flux.exe", 100, 5);
		const auto remoteFluxBase = reinterpret_cast<std::uintptr_t>(remoteFluxModule);

		auto multipleInstancesCheckScanResult = Memory::PatternScan(reinterpret_cast<void*>(remoteFluxBase), "75 ?? 68 ?? ?? ?? ?? 8D 4C 24", hProcess);
		if (multipleInstancesCheckScanResult)
		{
			spdlog::info("Multiple-instance check found at Flux.exe+{:X}", reinterpret_cast<std::uintptr_t>(multipleInstancesCheckScanResult) - remoteFluxBase);
			Memory::PatchBytes(multipleInstancesCheckScanResult, "\xEB", hProcess);
		}
		else
		{
			spdlog::error("Failed to locate the multiple-instance check in Flux.exe.");
			return;
		}		
	}

	std::unique_ptr<DllNotificationWatcher> m_gameWatcher;
	inline static PowerdromeFix* s_instance_ = nullptr;
};

static std::unique_ptr<PowerdromeFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			if (PowerdromeFix::ReadRunMultipleInstances(hModule) == true)
			{
				static HMODULE powerdromeExe = GetModuleHandleA("Powerdrome.exe");
				static std::vector<std::uint8_t*> m_multipleInstancesCheckScansResult{};

				if (powerdromeExe)
				{
					m_multipleInstancesCheckScansResult = Memory::PatternScan(powerdromeExe, "75 ?? FF 15 ?? ?? ?? ?? E9 ?? ?? ?? ?? 8B 1D",
					"75 ?? 56 FF D3");
					if (Memory::AreAllSignaturesValid(m_multipleInstancesCheckScansResult) == true)
					{
						Memory::PatchBytes(m_multipleInstancesCheckScansResult[0], "\xEB");
						Memory::PatchBytes(m_multipleInstancesCheckScansResult[1], "\xEB");
					}
				}				
			}

			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<PowerdromeFix>(hModule);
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