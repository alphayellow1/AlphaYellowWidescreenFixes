#include "..\..\common\FixBase.hpp"
#include <ddraw.h>

class ChampionshipBassFix final : public FixBase
{
public:
	explicit ChampionshipBassFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~ChampionshipBassFix() override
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

		wchar_t value[32]{};

		GetPrivateProfileStringW(L"Settings", L"RunMultipleInstances", L"false", value, _countof(value), iniPath);

		return _wcsicmp(value, L"true") == 0 || _wcsicmp(value, L"yes") == 0 || _wcsicmp(value, L"on") == 0 || wcscmp(value, L"1") == 0;
	}

protected:
	const char* FixName() const override
	{
		return "ChampionshipBassWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.0";
	}

	const char* TargetName() const override
	{
		return "Championship Bass";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "ChampionshipBass.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "Width", m_newResX);
		inipp::get_value(ini.sections["Settings"], "Height", m_newResY);
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		inipp::get_value(ini.sections["Settings"], "SkipIntroVideos", m_skipIntroVideos);
		inipp::get_value(ini.sections["Settings"], "RunMultipleInstances", m_runMultipleInstances);

		FallbackToDesktopResolution(m_newResX, m_newResY);

		spdlog_confparse(m_newResX);
		spdlog_confparse(m_newResY);
		spdlog_confparse(m_fovFactor);
		spdlog_confparse(m_skipIntroVideos);
		spdlog_confparse(m_runMultipleInstances);
	}

	void ApplyFix() override
	{
		m_newAspectRatio = static_cast<float>(m_newResX) / static_cast<float>(m_newResY);
		m_aspectRatioScale = m_newAspectRatio / m_oldAspectRatio;

		InitializeDLLs();

		m_resolutionScansResult = Memory::PatternScan(ExeModule(), "C7 84 24 ?? ?? ?? ?? ?? ?? ?? ?? C7 84 24 ?? ?? ?? ?? ?? ?? ?? ?? C7 84 24",
		"C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? 8B 11 8d 45 ?? 50 89 75", m_inGameGUIDllModule, "68 ?? ?? ?? ?? 51 6A", "8B 44 24 ?? 8B 4C 24 ?? 50 68", m_eagleDllModule,
		"C7 86 ?? ?? ?? ?? ?? ?? ?? ?? C6 07");
		if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
		{
			spdlog::info("Renderer Resolution Instructions 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[RendererRes1] - (std::uint8_t*)ExeModule());
			spdlog::info("Renderer Resolution Instructions 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[RendererRes2] - (std::uint8_t*)ExeModule());
			spdlog::info("Direct3D 7 Viewport Width Instruction Scan: Address is {:s}+{:x}", m_inGameGUIDllModuleName.c_str(), m_resolutionScansResult[D3D7ViewportWidth] - (std::uint8_t*)m_inGameGUIDllModule);
			spdlog::info("Direct3D 7 Viewport Height Instruction Scan: Address is {:s}+{:x}", m_inGameGUIDllModuleName.c_str(), m_resolutionScansResult[D3D7ViewportHeight] - (std::uint8_t*)m_inGameGUIDllModule);
			spdlog::info("Instance Init Resolution Instructions Scan: Address is {:s}+{:x}", m_eagleDllModuleName.c_str(), m_resolutionScansResult[InstanceInit] - (std::uint8_t*)m_eagleDllModule);

			Memory::Write(m_resolutionScansResult[RendererRes1] + 7, m_newResX);
			Memory::Write(m_resolutionScansResult[RendererRes1] + 18, m_newResY);
			Memory::Write(m_resolutionScansResult[RendererRes2] + 3, m_newResX);
			Memory::Write(m_resolutionScansResult[RendererRes2] + 10, m_newResY);
			Memory::Write(m_resolutionScansResult[D3D7ViewportWidth] + 1, m_newResX);

			Memory::WriteNOPs(m_resolutionScansResult[D3D7ViewportHeight], 4);
			
			m_direct3D7ViewportHeightHook = safetyhook::create_mid(m_resolutionScansResult[D3D7ViewportHeight], [](SafetyHookContext& ctx)
			{
				ctx.eax = std::bit_cast<uintptr_t>(s_instance_->m_newResY);
			});

			Memory::Write(m_resolutionScansResult[InstanceInit] + 6, m_newResX);
			Memory::Write(m_resolutionScansResult[InstanceInit] + 19, m_newResY);
		}

		m_videoRectHook = safetyhook::create_mid(reinterpret_cast<std::uintptr_t>(m_eagleDllModule) + 0x56AE6, [](SafetyHookContext& ctx)
		{
			auto* surface = reinterpret_cast<IDirectDrawSurface7*>(*reinterpret_cast<std::uintptr_t*>(ctx.esp));
			auto* destRect = reinterpret_cast<RECT*>(*reinterpret_cast<std::uintptr_t*>(ctx.esp + 0x4));

			if (!surface || !destRect)
			{
				return;
			}

			const std::int32_t screenWidth = s_instance_->m_newResX;
			const std::int32_t screenHeight = s_instance_->m_newResY;

			if (screenWidth <= 0 || screenHeight <= 0)
			{
				return;
			}

			constexpr float movieAspectRatio = 4.0f / 3.0f;
			const float screenAspectRatio = static_cast<float>(screenWidth) / screenHeight;

			if (screenAspectRatio > movieAspectRatio)
			{
				const std::int32_t videoWidth = static_cast<std::int32_t>(screenHeight * movieAspectRatio);

				destRect->left = (screenWidth - videoWidth) / 2;
				destRect->top = 0;
				destRect->right = destRect->left + videoWidth;
				destRect->bottom = screenHeight;
			}
			else
			{
				const std::int32_t videoHeight = static_cast<std::int32_t>(screenWidth / movieAspectRatio);

				destRect->left = 0;
				destRect->top = (screenHeight - videoHeight) / 2;
				destRect->right = screenWidth;
				destRect->bottom = destRect->top + videoHeight;
			}

			s_instance_->ClearMovieBackground(surface, *destRect);
		});

		m_cameraFOVScansResult = Memory::PatternScan(m_fishDllModule, "D8 0D ?? ?? ?? ?? C6 40", ExeModule(), "D8 0D ?? ?? ?? ?? 2B CA",
		m_auroraDllModule, "8B 44 24 ?? C6 41 ?? ?? 89 41 ?? C2 ?? ?? 90 90 8A 44 24");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", m_fishDllModuleName.c_str(), m_cameraFOVScansResult[FishFOV1] - (std::uint8_t*)m_fishDllModule);
			spdlog::info("Camera FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FishFOV2] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Setter Instruction: Address is {:s}+{:x}", m_auroraDllModuleName.c_str(), m_cameraFOVScansResult[SetFOV] - (std::uint8_t*)m_auroraDllModule);

			m_newCameraFOV = m_originalCameraFOV * m_fovFactor;

			Memory::Write(m_cameraFOVScansResult[FishFOV1] + 2, &m_newCameraFOV);
			Memory::Write(m_cameraFOVScansResult[FishFOV1] + 57, &m_newCameraFOV);
			Memory::Write(m_cameraFOVScansResult[FishFOV2] + 2, &m_newCameraFOV);

			Memory::WriteNOPs(m_cameraFOVScansResult[SetFOV], 4);

			m_cameraFOVSetterHook = safetyhook::create_mid(m_cameraFOVScansResult[SetFOV], [](SafetyHookContext& ctx)
			{
				float& m_currentCameraFOV = *reinterpret_cast<float*>(ctx.esp + 0x4);
				s_instance_->m_newGeneralFOV = m_currentCameraFOV * s_instance_->m_fovFactor;
				ctx.eax = std::bit_cast<uintptr_t>(s_instance_->m_newGeneralFOV);
			});
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "74 ?? 8A 44 24");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScanResult, "\xEB");
			}
			else
			{
				spdlog::error("Failed to locate skip intro videos memory address.");
				return;
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;
	static constexpr float m_originalCameraFOV = 45.0f;

	bool m_skipIntroVideos = false;
	bool m_runMultipleInstances = false;

	std::vector<std::uint8_t*> m_resolutionScansResult{};
	std::vector<std::uint8_t*> m_cameraFOVScansResult{};
	std::vector<std::uint8_t*> m_hudScansResult{};
	std::uint8_t* m_skipIntroVideosScanResult = nullptr;

	float m_newGeneralFOV = 0.0f;

	SafetyHookMid m_videoRectHook{};
	SafetyHookMid m_cameraFOVSetterHook{};
	SafetyHookMid m_direct3D7ViewportHeightHook{};
	SafetyHookMid m_hudRootHook{};
	SafetyHookMid m_hudPositionHook{};

	std::uintptr_t m_hudRootWindow = 0;

	enum ResolutionInstructionsIndex
	{
		RendererRes1,
		RendererRes2,
		D3D7ViewportWidth,
		D3D7ViewportHeight,
		InstanceInit
	};

	enum CameraFOVInstructionsIndex
	{
		FishFOV1,
		FishFOV2,
		SetFOV
	};

	enum HUDInstructionsIndex
	{
		Root,
		Position
	};

	HMODULE m_auroraDllModule = nullptr;
	std::string m_auroraDllModuleName = "";
	HMODULE m_eagleDllModule = nullptr;
	std::string m_eagleDllModuleName = "";
	HMODULE m_fishDllModule = nullptr;
	std::string m_fishDllModuleName = "";
	HMODULE m_inGameGUIDllModule = nullptr;
	std::string m_inGameGUIDllModuleName = "";

	void InitializeDLLs()
	{
		m_auroraDllModule = Memory::GetHandle("AuroraDLL.dll");
		m_auroraDllModuleName = Memory::GetModuleName(m_auroraDllModule);
		m_eagleDllModule = Memory::GetHandle("!NEagleDLL.dll");
		m_eagleDllModuleName = Memory::GetModuleName(m_eagleDllModule);
		m_fishDllModule = Memory::GetHandle("Fish.dll");
		m_fishDllModuleName = Memory::GetModuleName(m_fishDllModule);
		m_inGameGUIDllModule = Memory::GetHandle("InGameGUI.dll");
		m_inGameGUIDllModuleName = Memory::GetModuleName(m_inGameGUIDllModule);
	}

	void ClearMovieBackground(IDirectDrawSurface7* surface, const RECT& movieRect)
	{
		if (!surface)
		{
			return;
		}

		const LONG screenWidth = static_cast<LONG>(m_newResX);
		const LONG screenHeight = static_cast<LONG>(m_newResY);

		DDBLTFX fx{};
		fx.dwSize = sizeof(fx);
		fx.dwFillColor = 0;

		auto fillBlack = [&](RECT rect)
		{
			if (rect.right <= rect.left || rect.bottom <= rect.top)
			{
				return;
			}

			surface->Blt(&rect, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &fx);
		};

		fillBlack({ 0, 0, movieRect.left, screenHeight });
		fillBlack({ movieRect.right, 0, screenWidth, screenHeight });
		fillBlack({ movieRect.left, 0, movieRect.right, movieRect.top });
		fillBlack({ movieRect.left, movieRect.bottom, movieRect.right, screenHeight });
	}

	inline static ChampionshipBassFix* s_instance_ = nullptr;
};

static std::unique_ptr<ChampionshipBassFix> g_fix;
static HMODULE g_selfModule = nullptr;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			if (ChampionshipBassFix::ReadRunMultipleInstances(hModule) == true)
			{
				HMODULE EagleDll = Memory::GetHandle("!NEagleDLL.dll");
				auto m_multipleInstancesCheckScanResult = Memory::PatternScan(EagleDll, "75 ?? 8B 16 8B CE FF 52 ?? 6A");
				if (m_multipleInstancesCheckScanResult)
				{
					Memory::PatchBytes(m_multipleInstancesCheckScanResult, "\xEB");
				}
			}

			g_fix = std::make_unique<ChampionshipBassFix>(hModule);
			g_fix->Start();
			DisableThreadLibraryCalls(hModule);		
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