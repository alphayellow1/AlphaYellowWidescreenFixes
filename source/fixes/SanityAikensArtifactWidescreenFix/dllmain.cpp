#include "..\..\common\FixBase.hpp"
#include "..\..\common\DllNotificationWatcher.cpp"
#include <ddraw.h>
#include <discord_rpc.h>
#include <condition_variable>

class SanityAikensArtifactFix final : public FixBase
{
public:
	explicit SanityAikensArtifactFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~SanityAikensArtifactFix() override
	{
		ShutdownDiscordRichPresence();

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
		return "1.8.7";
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
		inipp::get_value(ini.sections["Settings"], "EnableDiscordRichPresence", m_enableDiscordRichPresence);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_runMultipleInstances);
		spdlog_confparse(m_skipIntroVideos);
		spdlog_confparse(m_removeCutsceneBlackBars);
		spdlog_confparse(m_enableDiscordRichPresence);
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

				m_binkVideoRectHook = safetyhook::create_mid(m_resolutionScansResult[BinkVideoRect], [](SafetyHookContext& ctx)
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

			if (m_enableDiscordRichPresence == true)
			{
				m_playerResourcesUpdateScansResult = Memory::PatternScan(m_clientShellDllModule, "89 B1 ?? ?? ?? ?? 99", "8B 0D ?? ?? ?? ?? 53 55 8B 6C 24",
				"8B 44 24 ?? 53 55 56 8B F1 57 8B C8");
				if (Memory::AreAllSignaturesValid(m_playerResourcesUpdateScansResult) == true)
				{
					spdlog::info("Health Update Instruction 1: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_playerResourcesUpdateScansResult[Health1] - (std::uint8_t*)m_clientShellDllModule);
					spdlog::info("Health Update Instruction 2: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_playerResourcesUpdateScansResult[Health2] - (std::uint8_t*)m_clientShellDllModule);
					spdlog::info("Mana Update Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_playerResourcesUpdateScansResult[Mana] - (std::uint8_t*)m_clientShellDllModule);

					m_healthUpdate1Hook = safetyhook::create_mid(m_playerResourcesUpdateScansResult[Health1] + 6, [](SafetyHookContext& ctx)
					{
						s_instance_->RequestDiscordPresenceUpdate();
					});

					m_healthUpdate2Hook = safetyhook::create_mid(m_playerResourcesUpdateScansResult[Health2] + 0x198, [](SafetyHookContext& ctx)
					{
						s_instance_->RequestDiscordPresenceUpdate();
					});

					m_manaSetterHook = safetyhook::create_mid(m_playerResourcesUpdateScansResult[Mana], [](SafetyHookContext& ctx)
					{
						if (ctx.ecx)
						{
							const auto previous = s_instance_->m_manaResourcePointer.exchange(ctx.ecx, std::memory_order_relaxed);

							if (previous != ctx.ecx)
							{
								s_instance_->RequestDiscordPresenceUpdate();
							}
						}
					});

					m_manaSetterValueHook = safetyhook::create_mid(m_playerResourcesUpdateScansResult[Mana] + 0x46, [](SafetyHookContext& ctx)
					{
						s_instance_->RequestDiscordPresenceUpdate();
					});
				}

				InitializeDiscordRichPresence();

				m_shellManagerPointerScanResult = Memory::PatternScan(m_clientShellDllModule, "A1 ?? ?? ?? ?? 8B 80 ?? ?? ?? ?? 83 F8 ?? 74 ?? 83 F8 ?? 75 ?? 8B CE");
				if (m_shellManagerPointerScanResult)
				{
					spdlog::info("Shell Manager Pointer Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_shellManagerPointerScanResult - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));

					m_shellManagerPointer = Memory::GetPointerFromAddress(m_shellManagerPointerScanResult + 1, Memory::PointerMode::Absolute);
				}
				else
				{
					spdlog::error("Failed to locate shell manager pointer memory address.");
					return;
				}

				m_levelNameScansResult = Memory::PatternScan(m_clientShellDllModule, "8B 30 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B 78 ?? A1 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 8B 90 ?? ?? ?? ?? A1",
				"8B 30 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B 78 ?? A1 ?? ?? ?? ?? 8B 88 ?? ?? ?? ?? 8B 90 ?? ?? ?? ?? 03 F9 8B 0D");
				if (Memory::AreAllSignaturesValid(m_levelNameScansResult) == true)
				{
					spdlog::info("Singleplayer Level Name Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_levelNameScansResult[Singleplayer] - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));
					spdlog::info("Multiplayer Level Name Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_levelNameScansResult[Multiplayer] - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));

					m_singleplayerLevelNameHook = safetyhook::create_mid(m_levelNameScansResult[Singleplayer], [](SafetyHookContext& ctx)
					{
						s_instance_->CaptureSingleplayerLevelName(ctx);
					});

					m_multiplayerLevelNameHook = safetyhook::create_mid(m_levelNameScansResult[Multiplayer], [](SafetyHookContext& ctx)
					{
						s_instance_->CaptureMultiplayerLevelName(ctx);
					});
				}

				m_multiplayerInfoScansResult = Memory::PatternScan(m_clientShellDllModule, "50 8D 4C 24 3C E8 ?? ?? ?? ?? 8D 4C 24 7C",
				"50 8D 4C 24 ?? E8 ?? ?? ?? ?? 8D 4C 24 ?? C6 84 24 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 44 24 ?? 8B 40");
				if (Memory::AreAllSignaturesValid(m_multiplayerInfoScansResult))
				{
					spdlog::info("Multiplayer Nickname Instruction: Address is {:s}+{:x}",m_clientShellDllModuleName.c_str(), m_multiplayerInfoScansResult[Nickname] - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));
					spdlog::info("Hosted Server Name Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_multiplayerInfoScansResult[ServerName] - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));

					m_nicknameHook = safetyhook::create_mid(m_multiplayerInfoScansResult[Nickname], [](SafetyHookContext& ctx)
					{
						s_instance_->CaptureNickname(ctx);
					});

					m_serverNameHook = safetyhook::create_mid(m_multiplayerInfoScansResult[ServerName], [](SafetyHookContext& ctx)
					{
						s_instance_->CaptureServerName(ctx);
					});
				}

				m_multiplayerPlayerCountScansResult = Memory::PatternScan(ExeModule(), "8B F1 C7 44 24 ?? ?? ?? ?? ?? 8B 7C 24", m_clientShellDllModule, "68 ?? ?? ?? ?? 8D 4C 24 ?? 89 84 24");
				if (Memory::AreAllSignaturesValid(m_multiplayerPlayerCountScansResult) == true)
				{
					spdlog::info("Multiplayer Player Count Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_multiplayerPlayerCountScansResult[PlayerCount] - reinterpret_cast<std::uint8_t*>(ExeModule()));
					spdlog::info("Maximum Player Count Instruction: Address is {:s}+{:x}", m_clientShellDllModuleName.c_str(), m_multiplayerPlayerCountScansResult[MaxPlayerCount] - reinterpret_cast<std::uint8_t*>(m_clientShellDllModule));
					
					m_multiplayerPlayerCountHook = safetyhook::create_mid(m_multiplayerPlayerCountScansResult[PlayerCount], [](SafetyHookContext& ctx)
					{
						s_instance_->m_dplayDriverPointer.store(ctx.ecx, std::memory_order_relaxed);
					});

					m_maximumPlayerCountHook = safetyhook::create_mid(m_multiplayerPlayerCountScansResult[MaxPlayerCount], [](SafetyHookContext& ctx)
					{
						const auto maximumPlayers = static_cast<std::uint32_t>(ctx.eax);

						if (maximumPlayers == 0 || maximumPlayers > 64)
						{
							return;
						}

						const auto previous = s_instance_->m_maximumPlayerCount.exchange(maximumPlayers, std::memory_order_relaxed);

						if (previous != maximumPlayers)
						{
							s_instance_->RequestDiscordPresenceUpdate();
						}
					});
				}
			}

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
	bool m_enableDiscordRichPresence = false;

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
	std::vector<std::uint8_t*> m_levelNameScansResult{};
	std::vector<std::uint8_t*> m_playerResourcesUpdateScansResult{};
	std::vector<std::uint8_t*> m_multiplayerInfoScansResult{};
	std::vector<std::uint8_t*> m_multiplayerPlayerCountScansResult{};
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;
	std::uint8_t* m_bitDepthCheckScanResult = nullptr;
	std::uint8_t* m_multipleInstancesCheckScanResult = nullptr;
	std::uint8_t* m_windowDrawScanResult = nullptr;
	std::uint8_t* m_cameraDrawDistanceScanResult = nullptr;
	std::uint8_t* m_interfaceManagerPointerScanResult = nullptr;
	std::uint8_t* m_healthSetterScanResult = nullptr;
	std::uint8_t* m_manaSetterFunctionScanResult = nullptr;
	std::uint8_t* m_multiplayerPlayerCountScanResult = nullptr;

	SafetyHookMid m_resolutionHook{};
	SafetyHookMid m_binkVideoRectHook{};
	SafetyHookMid m_skipIntroVideosHook{};
	SafetyHookMid m_cameraHFOV1Hook{};
	SafetyHookMid m_cameraVFOV1Hook{};
	SafetyHookMid m_cameraHFOV2Hook{};
	SafetyHookMid m_cameraVFOV2Hook{};
	SafetyHookMid m_cameraDrawDistanceHook{};
	SafetyHookMid m_singleplayerLevelNameHook{};
	SafetyHookMid m_multiplayerLevelNameHook{};
	SafetyHookMid m_nicknameHook{};
	SafetyHookMid m_serverNameHook{};
	SafetyHookMid m_multiplayerPlayerCountHook{};	
	SafetyHookMid m_maximumPlayerCountHook{};

	std::atomic_uint32_t m_maximumPlayerCount{ 0 };
	std::atomic<std::uintptr_t> m_dplayDriverPointer{ 0 };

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

		const auto phoneState = *reinterpret_cast<const std::uint32_t*>(g_interfaceManagerAddress + 0x728);

		const bool phoneCallActive = phoneState == 1;

		if (cutsceneFovActive || phoneCallActive)
		{
			m_effectiveFovFactor = 1.0f;
		}
		else
		{
			m_effectiveFovFactor = m_fovFactor;
		}
	}

	enum class ShellState : std::int32_t
	{
		Null = 0,
		Menu = 1,
		Base = 2,
		SinglePlay = 3,
		MultiPlay = 4
	};

	enum LevelNamesScansIndexes
	{
		Singleplayer,
		Multiplayer
	};

	enum PlayerResourcesUpdateScansIndexes
	{
		Health1,
		Health2,
		Mana
	};

	enum MultiplayerInfoScansIndexes
	{
		Nickname,
		ServerName
	};

	enum MultiplayerPlayerCountScansIndexes
	{
		PlayerCount,
		MaxPlayerCount
	};

	std::mutex m_multiplayerInfoMutex;
	std::string m_currentNickname;
	std::string m_currentServerName;

	struct MultiplayerInfo
	{
		std::string nickname;
		std::string serverName;
	};

	MultiplayerInfo GetMultiplayerInfo()
	{
		std::scoped_lock lock(m_multiplayerInfoMutex);

		return
		{
			m_currentNickname,
			m_currentServerName
		};
	}

	static constexpr const char* m_discordApplicationId = "1580256507767947286";

	static constexpr const char* m_discordLargeImageKey = "sanity";

	std::uint8_t* m_shellManagerPointerScanResult = nullptr;

	std::uintptr_t m_shellManagerPointer = 0;

	SafetyHookMid m_healthUpdate1Hook{};
	SafetyHookMid m_healthUpdate2Hook{};
	SafetyHookMid m_manaSetterHook{};
	SafetyHookMid m_manaSetterValueHook{};

	std::atomic<std::uintptr_t> m_manaResourcePointer{ 0 };

	std::atomic_bool m_discordRunning = false;
	std::atomic_bool m_discordInitialized = false;
	std::thread m_discordThread;

	std::mutex m_levelNameMutex;
	std::string m_currentLevelName;

	std::int64_t m_discordStartTimestamp = 0;

	void CaptureSingleplayerLevelName(const SafetyHookContext& ctx)
	{
		if (!ctx.esp)
		{
			return;
		}

		const auto levelNamePointer = *reinterpret_cast<const std::uintptr_t*>(ctx.esp + 0x1C);

		if (!levelNamePointer)
		{
			return;
		}

		const auto* levelName = reinterpret_cast<const char*>(levelNamePointer);

		if (!levelName || levelName[0] == '\0')
		{
			return;
		}

		std::string mapName = levelName;

		const auto separator = mapName.find_last_of("\\/");
		if (separator != std::string::npos)
		{
			mapName.erase(0, separator + 1);
		}

		const auto extension = mapName.find_last_of('.');
		if (extension != std::string::npos)
		{
			mapName.erase(extension);
		}

		std::scoped_lock lock(m_levelNameMutex);

		if (m_currentLevelName != mapName)
		{
			m_currentLevelName = mapName;
			RequestDiscordPresenceUpdate();
		}
	}

	void CaptureMultiplayerLevelName(const SafetyHookContext& ctx)
	{
		if (!ctx.esp)
		{
			return;
		}

		const auto levelNamePointer = *reinterpret_cast<const std::uintptr_t*>(ctx.esp + 0x04);

		if (!levelNamePointer)
		{
			return;
		}

		const auto* levelName = reinterpret_cast<const char*>(levelNamePointer);

		if (!levelName || levelName[0] == '\0')
		{
			return;
		}

		std::string mapName = levelName;

		const auto separator = mapName.find_last_of("\\/");
		if (separator != std::string::npos)
		{
			mapName.erase(0, separator + 1);
		}

		const auto extension = mapName.find_last_of('.');
		if (extension != std::string::npos)
		{
			mapName.erase(extension);
		}

		std::scoped_lock lock(m_levelNameMutex);

		if (m_currentLevelName != mapName)
		{
			m_currentLevelName = mapName;
			RequestDiscordPresenceUpdate();
		}
	}

	static const char* GetGameString(const std::uintptr_t stringObject) noexcept
	{
		if (!stringObject)
		{
			return nullptr;
		}

		const auto textPointer = *reinterpret_cast<const std::uintptr_t*>(stringObject);

		if (!textPointer)
		{
			return nullptr;
		}

		return reinterpret_cast<const char*>(textPointer);
	}

	void CaptureNickname(const SafetyHookContext& ctx)
	{
		const char* const nickname = GetGameString(ctx.eax);

		if (!nickname || nickname[0] == '\0')
		{
			return;
		}

		bool changed = false;
		std::string capturedNickname;

		{
			std::scoped_lock lock(m_multiplayerInfoMutex);

			if (m_currentNickname != nickname)
			{
				m_currentNickname = nickname;
				capturedNickname = m_currentNickname;
				changed = true;
			}
		}

		if (changed)
		{
			RequestDiscordPresenceUpdate();
		}
	}

	void CaptureServerName(const SafetyHookContext& ctx)
	{
		const char* const serverName = GetGameString(ctx.eax);

		if (!serverName || serverName[0] == '\0')
		{
			return;
		}

		bool changed = false;
		std::string capturedServerName;

		{
			std::scoped_lock lock(m_multiplayerInfoMutex);

			if (m_currentServerName != serverName)
			{
				m_currentServerName = serverName;
				capturedServerName = m_currentServerName;
				changed = true;
			}
		}

		if (changed)
		{
			RequestDiscordPresenceUpdate();
		}
	}

	ShellState GetShellState() const noexcept
	{
		if (!m_shellManagerPointer)
		{
			return ShellState::Null;
		}

		const auto shellManager =
			*reinterpret_cast<const std::uintptr_t*>(
				m_shellManagerPointer);

		if (!shellManager)
		{
			return ShellState::Null;
		}

		const auto state = *reinterpret_cast<const std::int32_t*>(shellManager + 0x18C);

		if (state < static_cast<std::int32_t>(ShellState::Null) || state > static_cast<std::int32_t>(ShellState::MultiPlay))
		{
			return ShellState::Null;
		}

		return static_cast<ShellState>(state);
	}

	std::string GetCurrentLevelName()
	{
		std::scoped_lock lock(m_levelNameMutex);
		return m_currentLevelName;
	}

	bool ReadResourceValues(std::uintptr_t resource, std::int32_t& current, std::int32_t& maximum) const noexcept
	{
		if (!resource)
		{
			return false;
		}

		current = Memory::ReadMem(resource + 0x94);
		maximum = Memory::ReadMem(resource + 0x98);

		return true;
	}

	mutable std::atomic_bool m_hasPlayerHealthInitialized{ false };

	std::string GetPlayerResourceStatus() const
	{
		std::string status;

		if (m_clientShellDllModule)
		{
			const auto playerPointerAddress = reinterpret_cast<std::uintptr_t>(m_clientShellDllModule) + 0xF934C;

			const std::uintptr_t player = Memory::ReadMem(playerPointerAddress);
			std::int32_t currentHealth = 0;
			std::int32_t maxHealth = 0;			

			if (player && ReadResourceValues(player + 0x1AC, currentHealth, maxHealth) && maxHealth > 0)
			{
				if (currentHealth > 0)
				{
					m_hasPlayerHealthInitialized.store(true, std::memory_order_relaxed);
				}

				if (m_hasPlayerHealthInitialized.load(std::memory_order_relaxed))
				{
					status = "Health: " + std::to_string(currentHealth) + "/" + std::to_string(maxHealth);
				}
			}
		}

		const auto manaResource = m_manaResourcePointer.load(std::memory_order_relaxed);
		std::int32_t currentMana = 0;
		std::int32_t maxMana = 0;

		if (ReadResourceValues(manaResource, currentMana, maxMana))
		{
			if (!status.empty())
			{
				status += " | ";
			}

			status += "Mana: " + std::to_string(currentMana) + "/" + std::to_string(maxMana);
		}

		return status;
	}

	bool GetCurrentMultiplayerPlayerCount(std::uint32_t& currentPlayers) const noexcept
	{
		const auto driver = m_dplayDriverPointer.load(std::memory_order_relaxed);

		if (!driver)
		{
			return false;
		}

		const auto playerArray = Memory::ReadMem(driver + 0x1174);

		const std::uint32_t remotePlayers = Memory::ReadMem(driver + 0x1178);

		if (remotePlayers > 63)
		{
			return false;
		}

		if (remotePlayers > 0 && !playerArray)
		{
			return false;
		}

		currentPlayers = remotePlayers + 1;
		return true;
	}

	std::mutex m_discordWakeMutex;
	std::condition_variable m_discordWakeCondition;
	std::atomic_bool m_presenceDirty{ true };

	void RequestDiscordPresenceUpdate()
	{
		{
			std::lock_guard lock(m_discordWakeMutex);
			m_presenceDirty.store(true, std::memory_order_relaxed);
		}

		m_discordWakeCondition.notify_one();
	}

	static void DiscordReadyCallback(const DiscordUser* user)
	{
		if (!user)
		{
			return;
		}

		spdlog::info("Discord Rich Presence connected as {:s}.", user->username ? user->username : "Unknown user");
	}

	static void DiscordDisconnectedCallback(int errorCode, const char* message)
	{
		spdlog::warn("Discord Rich Presence disconnected. Error: {:d}, message: {:s}", errorCode, message ? message : "No message");
	}

	static void DiscordErrorCallback(int errorCode, const char* message)
	{
		spdlog::error("Discord Rich Presence error. Error: {:d}, message: {:s}", errorCode, message ? message : "No message");
	}

	void InitializeDiscordRichPresence()
	{
		if (m_discordInitialized.exchange(true))
		{
			return;
		}

		if (std::strcmp(m_discordApplicationId, "REPLACE_WITH_YOUR_DISCORD_APPLICATION_ID") == 0)
		{
			spdlog::warn("Discord Rich Presence is disabled because no application ID has been configured.");
			m_discordInitialized = false;
			return;
		}

		DiscordEventHandlers handlers{};
		handlers.ready = &DiscordReadyCallback;
		handlers.disconnected = &DiscordDisconnectedCallback;
		handlers.errored = &DiscordErrorCallback;

		Discord_Initialize(m_discordApplicationId, &handlers, 0, nullptr);

		m_discordStartTimestamp = static_cast<std::int64_t>(std::time(nullptr));

		m_discordRunning = true;

		m_discordThread = std::thread([this]()
		{
			DiscordThread();
		});

		spdlog::info("Discord Rich Presence initialized.");
	}

	void DiscordThread()
	{
		ShellState lastShellState = ShellState::Null;
		ShellState lastGameplayMode = ShellState::Null;
		std::uint32_t lastPlayerCount = std::numeric_limits<std::uint32_t>::max();

		while (m_discordRunning.load())
		{
			Discord_RunCallbacks();

			const ShellState currentShellState = GetShellState();

			const bool isGameplayMode = currentShellState == ShellState::SinglePlay || currentShellState == ShellState::MultiPlay;

			if (isGameplayMode && currentShellState != lastGameplayMode)
			{
				lastGameplayMode = currentShellState;
				m_discordStartTimestamp = static_cast<std::int64_t>(std::time(nullptr));
				m_presenceDirty.store(true, std::memory_order_relaxed);
			}

			if (currentShellState != lastShellState)
			{
				lastShellState = currentShellState;

				m_presenceDirty.store(true, std::memory_order_relaxed);
			}

			if (currentShellState == ShellState::MultiPlay)
			{
				std::uint32_t currentPlayerCount = 0;

				if (GetCurrentMultiplayerPlayerCount(currentPlayerCount) && currentPlayerCount != lastPlayerCount)
				{
					lastPlayerCount = currentPlayerCount;
					m_presenceDirty.store(true, std::memory_order_relaxed);
				}
			}
			else
			{
				lastPlayerCount = std::numeric_limits<std::uint32_t>::max();
			}

			if (m_presenceDirty.exchange(false, std::memory_order_relaxed))
			{
				UpdateDiscordPresence();
			}

			std::unique_lock lock(m_discordWakeMutex);

			m_discordWakeCondition.wait_for(lock, std::chrono::milliseconds(500), [this]()
			{
				return !m_discordRunning.load() || m_presenceDirty.load(std::memory_order_relaxed);
			});
		}
	}

	void UpdateDiscordPresence()
	{
		if (!m_discordInitialized.load())
		{
			return;
		}

		const ShellState shellState = GetShellState();
		const std::string levelName = GetCurrentLevelName();

		DiscordRichPresence presence{};
		presence.startTimestamp = m_discordStartTimestamp;
		presence.largeImageKey = m_discordLargeImageKey;
		presence.largeImageText = "Sanity: Aiken's Artifact";
		presence.instance = 0;

		std::string presenceState;

		switch (shellState)
		{
			case ShellState::SinglePlay:
			{
				presence.details = "Playing singleplayer";

				if (!levelName.empty())
				{
					presenceState = "Level: " + levelName;
				}

				break;
			}

			case ShellState::MultiPlay:
			{
				const MultiplayerInfo multiplayerInfo = GetMultiplayerInfo();

				presence.details = "Playing multiplayer";

				std::uint32_t currentPlayers = 1;

				GetCurrentMultiplayerPlayerCount(currentPlayers);

				const std::uint32_t maximumPlayers = m_maximumPlayerCount.load(std::memory_order_relaxed);

				if (!multiplayerInfo.serverName.empty())
				{
					presenceState = "Servername: " + multiplayerInfo.serverName;
				}
				else
				{
					presenceState = "Servername: Unknown";
				}

				presenceState += " (" + std::to_string(currentPlayers);

				if (maximumPlayers > 0 && currentPlayers <= maximumPlayers)
				{
					presenceState += "/" + std::to_string(maximumPlayers);
				}

				presenceState += " players)";

				if (!levelName.empty())
				{
					presenceState += " | Map: " + levelName;
				}

				if (!multiplayerInfo.nickname.empty())
				{
					presenceState += " | Nickname: " + multiplayerInfo.nickname;
				}

				break;
			}

			case ShellState::Menu:
			{
				presence.details = "In the menus";
				presenceState = levelName.empty() ? "Main menu" : "Game paused";
				break;
			}

			case ShellState::Base:
			{
				presence.details = "Loading";
				presenceState = levelName;
				break;
			}

			case ShellState::Null:
			default:
			{
				presence.details = "Starting the game";
				break;
			}
		}

		if (shellState == ShellState::SinglePlay || shellState == ShellState::MultiPlay)
		{
			const std::string resourceStatus =
				GetPlayerResourceStatus();

			if (!resourceStatus.empty())
			{
				if (!presenceState.empty())
				{
					presenceState += " | ";
				}

				presenceState += resourceStatus;
			}
		}

		constexpr std::size_t maximumStateLength = 127;

		if (presenceState.size() > maximumStateLength)
		{
			presenceState.resize(maximumStateLength);
		}

		presence.state = presenceState.empty() ? nullptr : presenceState.c_str();

		Discord_UpdatePresence(&presence);
	}

	void ShutdownDiscordRichPresence()
	{
		m_discordRunning = false;
		m_discordWakeCondition.notify_all();

		if (m_discordThread.joinable())
		{
			m_discordThread.join();
		}

		if (m_discordInitialized.exchange(false))
		{
			Discord_ClearPresence();
			Discord_Shutdown();

			spdlog::info("Discord Rich Presence shut down.");
		}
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