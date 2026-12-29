#include "..\..\common\FixBase.hpp"
#include <ddraw.h>

class NicktoonsRacingFix final : public FixBase
{
public:
	explicit NicktoonsRacingFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~NicktoonsRacingFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "NicktoonsRacingWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.2";
	}

	const char* TargetName() const override
	{
		return "Nicktoons Racing";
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
		Util::stringcmp_caseless(exeName, "toonsDX7.exe");
	}

	void ParseFixConfig(inipp::Ini<char>& ini) override
	{
		inipp::get_value(ini.sections["Settings"], "FOVFactor", m_fovFactor);
		spdlog_confparse(m_fovFactor);
	}

	void ApplyFix() override
	{
		if (Util::stringcmp_caseless(ExeName(), "launch.exe"))
		{
			m_resolutionListUnlockScanResult = Memory::PatternScan(ExeModule(), "83 7B ?? ?? 0F 85 ?? ?? ?? ?? 8B B5");
			if (m_resolutionListUnlockScanResult)
			{
				spdlog::info("Resolution List Unlock Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionListUnlockScanResult - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_resolutionListUnlockScanResult, 317);
				Memory::PatchBytes(m_resolutionListUnlockScanResult, "\x8B\x0B\x8B\x43\x04");
			}
			else
			{
				spdlog::info("Failed to locate the resolution list unlock scan memory address.");
				return;
			}
		}

		if (Util::stringcmp_caseless(ExeName(), "toonsDX7.exe"))
		{
			m_videoRectScanResult = Memory::PatternScan(ExeModule(), "8B 86 ?? ?? ?? ?? 6A ?? 8B 48");
			if (m_videoRectScanResult)
			{
				spdlog::info("Videos Rect Scan Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_videoRectScanResult - (std::uint8_t*)ExeModule());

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

			m_hudScanResult = Memory::PatternScan(ExeModule(), "89 9E ?? ?? ?? ?? 89 ?? ?? ?? ?? ?? 89 8E");
			if (m_hudScanResult)
			{
				spdlog::info("HUD Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScanResult - (std::uint8_t*)ExeModule());

				m_hudHook = safetyhook::create_mid(m_hudScanResult, [](SafetyHookContext& ctx)
				{
					const auto display = *reinterpret_cast<std::uintptr_t*>(reinterpret_cast<std::uintptr_t>(s_instance_->ExeModule()) + 0x41FDF0);

					if (!display)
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
						float& x = *reinterpret_cast<float*>(ctx.esi + 0x28 + i * 0x20);
						x = x * hudScale + hudOffset;
					}
				});
			}
			else
			{
				spdlog::error("Failed to locate HUD instruction memory address.");
				return;
			}

			m_copyrightImageScanResult = Memory::PatternScan(ExeModule(), "FF 51 ?? 5E 83 C4");
			if (m_copyrightImageScanResult)
			{
				spdlog::info("Copyright Image Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_copyrightImageScanResult - (std::uint8_t*)ExeModule());

				m_copyrightImageHook = safetyhook::create_mid(m_copyrightImageScanResult, [](SafetyHookContext& ctx)
				{
					s_instance_->ImageRectMidHook(ctx);
				});
			}
			else
			{
				spdlog::error("Failed to locate copyright image instruction memory address.");
				return;
			}

			m_titleScreenImageScanResult = Memory::PatternScan(ExeModule(), "FF 52 ?? 8B 4E");
			if (m_titleScreenImageScanResult)
			{
				spdlog::info("Title Screen Image Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_titleScreenImageScanResult - (std::uint8_t*)ExeModule());

				m_titleScreenImageHook = safetyhook::create_mid(m_titleScreenImageScanResult, [](SafetyHookContext& ctx)
				{
					s_instance_->ImageRectMidHook(ctx);
				});
			}
			else
			{
				spdlog::error("Failed to locate title screen image instruction memory address.");
				return;
			}

			m_cameraFOVScanResult = Memory::PatternScan(ExeModule(), "D9 04 95 ?? ?? ?? ?? D8 04 85");
			if (m_cameraFOVScanResult)
			{
				spdlog::info("Camera FOV Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScanResult - (std::uint8_t*)ExeModule());

				m_cameraFOVOffset = Memory::GetPointerFromAddress(m_cameraFOVScanResult + 3, Memory::PointerMode::Absolute);

				Memory::WriteNOPs(m_cameraFOVScanResult, 7);

				m_cameraFOVHook = safetyhook::create_mid(m_cameraFOVScanResult, [](SafetyHookContext& ctx)
				{
					s_instance_->CameraFOVInstructionsMidHook(ctx.edx * 0x4 + s_instance_->m_cameraFOVOffset);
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
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	SafetyHookMid m_videoRectHook{};
	SafetyHookMid m_hudHook{};
	SafetyHookMid m_copyrightImageHook{};
	SafetyHookMid m_titleScreenImageHook{};
	SafetyHookMid m_cameraFOVHook{};

	uintptr_t m_cameraFOVOffset = 0;

	std::uint8_t* m_resolutionListUnlockScanResult = nullptr;
	std::uint8_t* m_videoRectScanResult = nullptr;
	std::uint8_t* m_hudScanResult = nullptr;
	std::uint8_t* m_copyrightImageScanResult = nullptr;
	std::uint8_t* m_titleScreenImageScanResult = nullptr;
	std::uint8_t* m_cameraFOVScanResult = nullptr;
	std::uint8_t* m_keyboardCooperativeLevelScanResult = nullptr;

	void ImageRectMidHook(SafetyHookContext& ctx)
	{
		auto* destinationSurface = *reinterpret_cast<IDirectDrawSurface7**>(ctx.esp);

		if (!destinationSurface)
		{
			return;
		}

		DDSURFACEDESC2 surfaceDesc{};
		surfaceDesc.dwSize = sizeof(surfaceDesc);

		if (FAILED(destinationSurface->GetSurfaceDesc(&surfaceDesc)))
		{
			return;
		}

		const int screenWidth = static_cast<int>(surfaceDesc.dwWidth);
		const int screenHeight = static_cast<int>(surfaceDesc.dwHeight);

		if (screenWidth <= 0 || screenHeight <= 0)
		{
			return;
		}

		const float aspectRatio = static_cast<float>(screenWidth) / screenHeight;

		int imageWidth = screenWidth;
		int imageHeight = screenHeight;

		if (aspectRatio > m_oldAspectRatio)
		{
			imageWidth = static_cast<int>(std::lround(screenHeight * m_oldAspectRatio));
		}
		else if (aspectRatio < m_oldAspectRatio)
		{
			imageHeight = static_cast<int>(std::lround(screenWidth / m_oldAspectRatio));
		}
		else
		{
			return;
		}

		static thread_local RECT imageRect{};

		imageRect.left = (screenWidth - imageWidth) / 2;
		imageRect.top = (screenHeight - imageHeight) / 2;
		imageRect.right = imageRect.left + imageWidth;
		imageRect.bottom = imageRect.top + imageHeight;

		DDBLTFX bltFX{};
		bltFX.dwSize = sizeof(bltFX);
		bltFX.dwFillColor = 0;

		const auto ClearRect = [&](LONG left, LONG top, LONG right, LONG bottom)
			{
				if (right <= left || bottom <= top)
				{
					return;
				}

				RECT rect{ left, top, right, bottom };

				destinationSurface->Blt(&rect, nullptr, nullptr, DDBLT_COLORFILL | DDBLT_WAIT, &bltFX);
			};

		// Left pillarbox
		ClearRect(0, 0, imageRect.left, screenHeight);

		// Right pillarbox
		ClearRect(imageRect.right, 0, screenWidth, screenHeight);

		// Top letterbox
		ClearRect(0, 0, screenWidth, imageRect.top);

		// Bottom letterbox
		ClearRect(0, imageRect.bottom, screenWidth, screenHeight);

		// Replace the original null destination rectangle.
		*reinterpret_cast<RECT**>(ctx.esp + 0x4) = &imageRect;
	}

	void CameraFOVInstructionsMidHook(uintptr_t SourceAddress)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(SourceAddress);
		m_newCameraFOV = fCurrentCameraFOV * m_fovFactor;
		FPU::FLD(m_newCameraFOV);
	}

	inline static NicktoonsRacingFix* s_instance_ = nullptr;
};

static std::unique_ptr<NicktoonsRacingFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<NicktoonsRacingFix>(hModule);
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