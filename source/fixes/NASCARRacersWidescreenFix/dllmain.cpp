#include "..\..\common\FixBase.hpp"

class NascarRacersFix final : public FixBase
{
public:
	explicit NascarRacersFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~NascarRacersFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "NASCARRacersWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.2";
	}

	const char* TargetName() const override
	{
		return "NASCAR Racers";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "launch.exe") ||
		Util::stringcmp_caseless(exeName, "nascarDX7.exe");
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
		if (Util::stringcmp_caseless(ExeName(), "launch.exe"))
		{
			m_resolutionListUnlockScanResult = Memory::PatternScan(ExeModule(), "83 7D ?? ?? 0F 85 ?? ?? ?? ?? 8B 93");
			if (m_resolutionListUnlockScanResult)
			{
				spdlog::info("Resolution List Unlock Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionListUnlockScanResult - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_resolutionListUnlockScanResult, 120);
				Memory::PatchBytes(m_resolutionListUnlockScanResult, "\x8B\x4D\x00\x8B\x45\x04");
			}
			else
			{
				spdlog::info("Cannot locate the resolution list unlock scan memory address.");
				return;
			}
		}

		if (Util::stringcmp_caseless(ExeName(), "nascarDX7.exe"))
		{
			m_videoRectScanResult = Memory::PatternScan(ExeModule(), "8B 86 ?? ?? ?? ?? 6A ?? 8B 50");
			if (m_videoRectScanResult)
			{
				spdlog::info("Videos Rect Scan Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_videoRectScanResult - (std::uint8_t*)ExeModule());

				m_videoRectHook = safetyhook::create_mid(m_videoRectScanResult, [](SafetyHookContext& ctx)
				{
					if (ctx.ebx != 0)
					{
						return;
					}

					static thread_local RECT videoRect{};
					const int screenWidth = static_cast<int>(ctx.ebp);
					int& destinationHeight = *reinterpret_cast<int*>(ctx.esp + 0x18);
					const int screenHeight = destinationHeight;

					if (screenWidth <= 0 || screenHeight <= 0)
					{
						return;
					}

					const float aspectRatio = static_cast<float>(screenWidth) / screenHeight;
					int videoWidth = screenWidth;
					int videoHeight = screenHeight;

					if (aspectRatio > m_oldAspectRatio)
					{
						videoWidth = static_cast<int>(std::lround(screenHeight * m_oldAspectRatio));
					}
					else if (aspectRatio < m_oldAspectRatio)
					{
						videoHeight = static_cast<int>(std::lround(screenWidth / m_oldAspectRatio));
					}

					videoRect.left = (screenWidth - videoWidth) / 2;
					videoRect.top = (screenHeight - videoHeight) / 2;
					videoRect.right = videoRect.left + videoWidth;
					videoRect.bottom = videoRect.top + videoHeight;

					HDC hdc = *reinterpret_cast<HDC*>(ctx.edi);

					if (hdc)
					{
						// Left pillarbox
						if (videoRect.left > 0)
						{
							PatBlt(hdc, 0, 0, videoRect.left, screenHeight, BLACKNESS);
						}

						// Right pillarbox
						if (videoRect.right < screenWidth)
						{
							PatBlt(hdc, videoRect.right, 0, screenWidth - videoRect.right, screenHeight, BLACKNESS);
						}

						// Top letterbox
						if (videoRect.top > 0)
						{
							PatBlt(hdc, 0, 0, screenWidth, videoRect.top, BLACKNESS);
						}

						// Bottom letterbox
						if (videoRect.bottom < screenHeight)
						{
							PatBlt(hdc, 0, videoRect.bottom, screenWidth, screenHeight - videoRect.bottom, BLACKNESS);
						}
					}

					ctx.ebx = reinterpret_cast<std::uintptr_t>(&videoRect);
					ctx.ebp = videoWidth;
					destinationHeight = videoHeight;
				});
			}
			else
			{
				spdlog::error("Failed to locate videos rect instruction memory address.");
				return;
			}

			m_displayScanResult = Memory::PatternScan(ExeModule(), "A1 ?? ?? ?? ?? 56 33 F6 8B 48");
			if (m_displayScanResult)
			{
				spdlog::info("Display Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_displayScanResult - (std::uint8_t*)ExeModule());

				m_displayOffset = Memory::GetPointerFromAddress(m_displayScanResult + 1, Memory::PointerMode::Absolute);
			}
			else
			{
				spdlog::error("Failed to locate display instruction memory address.");
				return;
			}

			m_hudScanResult = Memory::PatternScan(ExeModule(), "8B 74 24 ?? 39 7E");
			if (m_hudScanResult && m_displayOffset)
			{
				spdlog::info("HUD Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_hudScanResult - (std::uint8_t*)ExeModule());

				m_hudHook = safetyhook::create_mid(m_hudScanResult, [](SafetyHookContext& ctx)
				{
					const auto display = *reinterpret_cast<std::uintptr_t*>(s_instance_->m_displayOffset);

					if (!display || !ctx.ebx)
					{
						return;
					}

					const float screenWidth = static_cast<float>(*reinterpret_cast<std::uint32_t*>(display + 0xC));
					const float screenHeight = static_cast<float>(*reinterpret_cast<std::uint32_t*>(display + 0x10));

					if (screenWidth <= 0.0f || screenHeight <= 0.0f)
					{
						return;
					}

					const float aspectRatio = screenWidth / screenHeight;
					const float hudScale = m_oldAspectRatio / aspectRatio;
					const float hudOffset = (screenWidth - screenWidth * hudScale) * 0.5f;

					for (std::uintptr_t i = 0; i < 4; ++i)
					{
						float& x = *reinterpret_cast<float*>(ctx.ebx + i * 0x20);
						x = x * hudScale + hudOffset;
					}
				});
			}
			else
			{
				spdlog::error("Failed to initialize HUD correction.");
				return;
			}

			m_imagesScanResult = Memory::PatternScan(ExeModule(), "FF 15 ?? ?? ?? ?? 8B 44 24 ?? 8B 16");
			if (m_imagesScanResult)
			{
				spdlog::info("Images Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_imagesScanResult - (std::uint8_t*)ExeModule());

				m_imagesHook = safetyhook::create_mid(m_imagesScanResult, [](SafetyHookContext& ctx)
				{
					s_instance_->ImagesMidHook(ctx);
				});
			}
			else
			{
				spdlog::error("Failed to locate images instruction memory address.");
				return;
			}

			m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "D8 04 8D ?? ?? ?? ?? E9");
			if (m_cameraFOVScanResult)
			{
				spdlog::info("Camera FOV Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

				m_cameraFOVOffset = Memory::GetPointerFromAddress(m_cameraFOVScanResult + 3, Memory::PointerMode::Absolute);

				Memory::WriteNOPs(m_cameraFOVScanResult, 7);

				m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVInstructionsMidHook(ctx.ecx * 0x4 + s_instance_->m_cameraFOVOffset);
				});
			}
			else
			{
				spdlog::error("Failed to locate camera FOV instruction memory address.");
				return;
			}

			m_keyboardCooperativeLevelScanResult = Memory::PatternScan(ExeModule(), "6A ?? 55 50 8B 08");
			if (m_keyboardCooperativeLevelScanResult)
			{
				spdlog::info("Keyboard Cooperative Level Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_keyboardCooperativeLevelScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_keyboardCooperativeLevelScanResult + 1, "\x06");
			}
			else
			{
				spdlog::error("Failed to locate keyboard cooperative level instruction memory address.");
				return;
			}

			if (m_skipIntroVideos == true)
			{
				m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "0F 85 ?? ?? ?? ?? 33 C0 8A 88");
				if (m_skipIntroVideosScanResult)
				{
					spdlog::info("Skip Intro Videos Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

					Memory::PatchBytes(m_skipIntroVideosScanResult, "\xE9\x1D\x01\x00\x00\x90");
				}
				else
				{
					spdlog::error("Failed to locate skip intro videos instruction memory address.");
					return;
				}
			}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_skipIntroVideos = false;

	SafetyHookMid m_videoRectHook{};
	SafetyHookMid m_hudHook{};
	SafetyHookMid m_imagesHook{};
	SafetyHookMid m_cameraFOVHook{};

	uint8_t* m_resolutionListUnlockScanResult = nullptr;
	uint8_t* m_videoRectScanResult = nullptr;
	uint8_t* m_displayScanResult = nullptr;
	uint8_t* m_hudScanResult = nullptr;
	uint8_t* m_imagesScanResult = nullptr;
	uint8_t* m_cameraFOVScanResult = nullptr;
	uint8_t* m_skipIntroVideosScanResult = nullptr;
	uint8_t* m_keyboardCooperativeLevelScanResult = nullptr;

	uintptr_t m_cameraFOVOffset = 0;
	uintptr_t m_displayOffset = 0;

	void ImagesMidHook(SafetyHookContext& ctx)
	{
		auto* stack = reinterpret_cast<std::uintptr_t*>(ctx.esp);

		HDC destinationDC = reinterpret_cast<HDC>(stack[0]);
		HDC sourceDC = reinterpret_cast<HDC>(stack[5]);

		const int originalX = static_cast<int>(stack[1]);
		const int originalY = static_cast<int>(stack[2]);

		const int bitmapWidth = static_cast<int>(stack[3]);
		const int bitmapHeight = static_cast<int>(stack[4]);

		const int screenWidth = *reinterpret_cast<int*>(ctx.esp + 0x5C);
		const int screenHeight = *reinterpret_cast<int*>(ctx.esp + 0x58);

		if (!destinationDC || !sourceDC || screenWidth <= 0 || screenHeight <= 0 || bitmapWidth <= 0 || bitmapHeight <= 0)
		{
			return;
		}

		const float baseWidth = screenWidth >= 640 ? 640.0f : 320.0f;
		const float baseHeight = screenWidth >= 640 ? 480.0f : 240.0f;

		const float scale = (std::min)(static_cast<float>(screenWidth) / baseWidth, static_cast<float>(screenHeight) / baseHeight);

		const float offsetX = (screenWidth - baseWidth * scale) * 0.5f;
		const float offsetY = (screenHeight - baseHeight * scale) * 0.5f;

		const int originalOffsetX = (screenWidth - static_cast<int>(baseWidth)) / 2;
		const int originalOffsetY = (screenHeight - static_cast<int>(baseHeight)) / 2;

		const int newX = static_cast<int>(std::lround((originalX - originalOffsetX) * scale + offsetX));
		const int newY = static_cast<int>(std::lround((originalY - originalOffsetY) * scale + offsetY));

		const int newWidth = static_cast<int>(std::lround(bitmapWidth * scale));
		const int newHeight = static_cast<int>(std::lround(bitmapHeight * scale));

		const int oldStretchMode = SetStretchBltMode(destinationDC, COLORONCOLOR);

		const BOOL success = StretchBlt(destinationDC, newX, newY, newWidth, newHeight, sourceDC, static_cast<int>(stack[6]), static_cast<int>(stack[7]),
			bitmapWidth, bitmapHeight, SRCCOPY);

		if (oldStretchMode != 0)
		{
			SetStretchBltMode(destinationDC, oldStretchMode);
		}

		if (success)
		{
			stack[8] = 0x00AA0029; // DSTCOPY
		}
	}

	void CameraFOVInstructionsMidHook(uintptr_t SourceAddress)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(SourceAddress);
		m_newCameraFOV = fCurrentCameraFOV * m_fovFactor;
		FPU::FADD(m_newCameraFOV);
	}

	inline static NascarRacersFix* s_instance_ = nullptr;
};

static std::unique_ptr<NascarRacersFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	UNREFERENCED_PARAMETER(lpReserved);

	switch (ul_reason_for_call)
	{
	case DLL_PROCESS_ATTACH:
	{
		DisableThreadLibraryCalls(hModule);
		g_fix = std::make_unique<NascarRacersFix>(hModule);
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