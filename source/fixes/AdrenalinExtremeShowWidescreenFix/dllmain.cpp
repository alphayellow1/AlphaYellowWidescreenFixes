#include "..\..\common\FixBase.hpp"
#include <set>

class AdrenalinExtremeShowFix final : public FixBase
{
public:
	explicit AdrenalinExtremeShowFix(HMODULE selfModule) : FixBase(selfModule)
	{
		s_instance_ = this;
	}

	~AdrenalinExtremeShowFix() override
	{
		if (s_instance_ == this)
		{
			s_instance_ = nullptr;
		}
	}

protected:
	const char* FixName() const override
	{
		return "AdrenalinExtremeShowWidescreenFix";
	}

	const char* FixVersion() const override
	{
		return "1.7";
	}

	const char* TargetName() const override
	{
		return "Adrenalin: Extreme Show";
	}

	InitMode GetInitMode() const override
	{
		// return InitMode::Direct;
		return InitMode::WorkerThread;
		// return InitMode::ExportedOnly;
	}

	bool IsCompatibleExecutable(const std::string& exeName) const override
	{
		return Util::stringcmp_caseless(exeName, "Launcher.exe") ||
		Util::stringcmp_caseless(exeName, "Adrenalin.exe");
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
		if (Util::stringcmp_caseless(ExeName(), "Launcher.exe"))
		{
			m_launcherResolutionListScanResult = Memory::PatternScan(ExeModule(), "8B 8D ?? ?? ?? ?? 8B 1D");
			if (m_launcherResolutionListScanResult)
			{
				spdlog::info("Launcher Resolution List Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_launcherResolutionListScanResult - (std::uint8_t*)ExeModule());

				m_launcherResolutionListHook = safetyhook::create_mid(m_launcherResolutionListScanResult + 132, [](SafetyHookContext& ctx)
				{
					const HWND comboBox = *reinterpret_cast<HWND*>(ctx.ebp + 0x8C);

					std::set<std::pair<DWORD, DWORD>> resolutions;
					DEVMODEW mode{};
					mode.dmSize = sizeof(DEVMODEW);

					for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &mode); ++i)
					{
						resolutions.emplace(mode.dmPelsWidth, mode.dmPelsHeight);
					}

					if (resolutions.empty())
					{
						return;
					}

					SendMessageW(comboBox, CB_RESETCONTENT, 0, 0);

					for (const auto& [width, height] : resolutions)
					{
						const std::wstring resolution = std::to_wstring(width) + L" x " + std::to_wstring(height);
						SendMessageW(comboBox, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(resolution.c_str()));
					}
				});
			}
			else
			{
				spdlog::error("Failed to find launcher resolution list instruction scan memory address.");
				return;
			}

			m_launcherResolutionScrollbarScanResult = Memory::PatternScan(ExeModule(), "FF 15 ?? ?? ?? ?? 8B 4D ?? 83 C1");
			if (m_launcherResolutionScrollbarScanResult)
			{
				spdlog::info("Launcher Resolution Scrollbar Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_launcherResolutionScrollbarScanResult - (std::uint8_t*)ExeModule());

				m_launcherResolutionScrollbarHook = safetyhook::create_mid(m_launcherResolutionScrollbarScanResult, [](SafetyHookContext& ctx)
				{
					auto* dialogTemplate = reinterpret_cast<std::uint8_t*>(ctx.esi);

					if (!dialogTemplate)
					{
						return;
					}

					if (*reinterpret_cast<uint32_t*>(dialogTemplate) == 0xFFFF0001 &&
						*reinterpret_cast<uint16_t*>(dialogTemplate + 0x10) == 15 &&
						*reinterpret_cast<uint32_t*>(dialogTemplate + 0x48) == 0x50010403 &&
						*reinterpret_cast<uint32_t*>(dialogTemplate + 0x54) == 1002 &&
						*reinterpret_cast<uint32_t*>(dialogTemplate + 0x58) == 0x0085FFFF)
					{
						Memory::PatchBytes(dialogTemplate + 0x4A, "\x21");
					}
				});
			}
			else
			{
				spdlog::error("Failed to find launcher resolution scrollbar instruction scan memory address.");
				return;
			}
		}

		if (Util::stringcmp_caseless(ExeName(), "Adrenalin.exe"))
		{
			m_resolutionScansResult = Memory::PatternScan(ExeModule(), "89 5D ?? 89 1D ?? ?? ?? ?? 89 45", "81 FB ?? ?? ?? ?? 7F ?? 3D");
			if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
			{
				spdlog::info("Resolution Instructions Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[Globals] - (std::uint8_t*)ExeModule());
				spdlog::info("Resolution Limit: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResLimit] - (std::uint8_t*)ExeModule());

				m_resolutionGlobalsHook = safetyhook::create_mid(m_resolutionScansResult[Globals], [](SafetyHookContext& ctx)
				{
					s_instance_->m_currentWidth = Memory::ReadRegister(ctx.ebx);
					s_instance_->m_currentHeight = Memory::ReadRegister(ctx.eax);
					s_instance_->m_newAspectRatio = static_cast<float>(s_instance_->m_currentWidth) / static_cast<float>(s_instance_->m_currentHeight);
					s_instance_->m_aspectRatioScale = s_instance_->m_newAspectRatio / s_instance_->m_oldAspectRatio;
				});

				Memory::Write(m_resolutionScansResult[ResLimit] + 2, 16384);
				Memory::Write(m_resolutionScansResult[ResLimit] + 9, 16384);
			}

			m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D8 F9 D9 1C ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? DE F9 D9 5C 24 ?? 89 6C 24",
			"D9 05 ?? ?? ?? ?? D8 F9 D9 1C ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? DE F9 D9 5C 24 ?? 89 44 24", "D8 05 ?? ?? ?? ?? DB 44 24 ?? DE C9 D9 5C 24 ?? D9 44 24 ?? DB 5C 24 ?? 8B 44 24",
			"D9 05 ?? ?? ?? ?? D8 F9 D9 1C ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? DE F9 D9 5C 24 ?? 89 54 24");
			if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
			{
				spdlog::info("Aspect Ratio Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR1] - (std::uint8_t*)ExeModule());
				spdlog::info("Aspect Ratio Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR2] - (std::uint8_t*)ExeModule());
				spdlog::info("Aspect Ratio Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR3] - (std::uint8_t*)ExeModule());
				spdlog::info("Aspect Ratio Instruction 4: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR4] - (std::uint8_t*)ExeModule());

				Memory::WriteNOPs(m_aspectRatioScansResult, AR1, AR4, 0, 6);

				m_aspectRatio1Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR1], [](SafetyHookContext& ctx)
				{
					s_instance_->AspectRatioInstructionsMidHook(FLD);
				});

				m_aspectRatio2Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR2], [](SafetyHookContext& ctx)
				{
					s_instance_->AspectRatioInstructionsMidHook(FLD);
				});

				m_aspectRatio3Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR3], [](SafetyHookContext& ctx)
				{
					s_instance_->AspectRatioInstructionsMidHook(FADD);
				});

				m_aspectRatio4Hook = safetyhook::create_mid(m_aspectRatioScansResult[AR4], [](SafetyHookContext& ctx)
				{
					s_instance_->AspectRatioInstructionsMidHook(FLD);
				});
			}

			m_movieRectScansResult = Memory::PatternScan(ExeModule(), "89 74 24 ?? 89 54 24 ?? 89 54 24",
			"89 54 24 ?? 89 54 24 ?? 89 44 24 ?? 89 54 24 ?? 89 54 24 ?? 89 44 24 ?? E8 ?? ?? ?? ?? 33 C9");
			if (Memory::AreAllSignaturesValid(m_movieRectScansResult))
			{
				// processRender+85 pushes E3DCOLOR by value before calling T_setcolor
				const auto gui = m_movieRectScansResult[Gui];
				const auto movieTex = VideoCallTarget(m_movieRectScansResult[Movie] + 16);
				const auto guiTex = VideoCallTarget(gui + 24);

				if (movieTex && movieTex == guiTex && gui[-0x61] == 0xFF && gui[-0x60] == 0x34 && gui[-0x5F] == 0x24)
				{
					s_setVideoColor = reinterpret_cast<SetVideoColorFn>(VideoCallTarget(gui - 0x5E));
					s_drawVideoTexture = reinterpret_cast<DrawVideoTextureFn>(guiTex);
				}

				m_movieHook = safetyhook::create_mid(m_movieRectScansResult[Movie], [](SafetyHookContext& ctx)
				{
					s_inVideo = true;

					if (!ctx.ecx || !ctx.ebp)
					{
						return;
					}

					FitVideoRect(ctx.esp, static_cast<float>(*reinterpret_cast<int*>(ctx.esp + 0x4C)), static_cast<float>(*reinterpret_cast<int*>(ctx.esp + 0x50)), PictureAspect(ctx.ebp));
				});

				m_guiVideoHook = safetyhook::create_mid(m_movieRectScansResult[Gui], [](SafetyHookContext& ctx)
				{
					s_inVideo = true;

					if (!ctx.edi || !s_instance_)
					{
						return;
					}

					const auto player = *reinterpret_cast<uint32_t*>(ctx.edi + 0x1B0);
					if (player)
					{
						s_instance_->FitGuiVideo(ctx.esp, PictureAspect(player), ctx.ecx != 0);
					}
				});
			}

			m_hudScansResult = Memory::PatternScan(ExeModule(), "6A ?? 68 ?? ?? ?? ?? 6A ?? 6A ?? FF 90 ?? ?? ?? ?? 85 C0",
			"C7 04 24 ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? DB 44 24 ?? D8 F9 D9 5C 24 ?? DB 44 24 ?? DE F9 D9 5C 24 ?? 89 54 24 ?? 89 44 24 ?? 89 44 24 ?? 89 54 24 ?? E8 ?? ?? ?? ?? D9 05",
			"8D 45 ?? 6A ?? 50 FF 52 ?? 8D 45 ?? 89 45 ?? C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? 8B 45 ?? 83 F8 ?? 74 ?? 50 8B 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? E8",
			"57 56 55 53 81 EC ?? ?? ?? ?? 8B D9 E8", "D9 05 ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D8 E1 D9 C9 D8 EB D8 05 ?? ?? ?? ?? DE F1 D8 0D ?? ?? ?? ?? DE C1 D9 1D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D8 E1",
			"6A ?? 68 ?? ?? ?? ?? 6A ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 5B 5D 5E 5F C2", "E8 ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? 8D 4C 24 ?? E8", "33 FF 57 50 53", "50 8B 44 24 ?? 50 53 55 57");
			if (Memory::AreAllSignaturesValid(m_hudScansResult) == true)
			{
				spdlog::info("HUD Startup Quad Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[StartupQuad] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD Progress Label Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[ProgressLabel] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD GUI Dispatch Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[GuiDispatch] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD Minimap Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[Minimap] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD GUI Rect Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[GuiRect] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD GUI Quad Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[GuiQuad] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD Loading Begin Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[LoadingBegin] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD Set Viewport Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[SetViewport] - (std::uint8_t*)ExeModule());
				spdlog::info("HUD Restore Viewport Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_hudScansResult[RestoreViewport] - (std::uint8_t*)ExeModule());

				const auto cache = VideoCallTarget(m_hudScansResult[GuiRect] + 0x62);
				s_getHudCar = reinterpret_cast<HudCarFn>(VideoCallTarget(m_hudScansResult[Minimap] + 12));
				s_guiViewport = reinterpret_cast<const float*>(*reinterpret_cast<uint32_t*>(m_hudScansResult[GuiRect] + 2));
				s_setGuiColor = reinterpret_cast<SetGuiColorFn>(VideoCallTarget(m_hudScansResult[LoadingBegin] + 0x11));
				s_drawGuiBox = reinterpret_cast<DrawGuiBoxFn>(VideoCallTarget(m_hudScansResult[GuiRect] + 0xBB));

				const auto base = reinterpret_cast<std::uintptr_t>(ExeModule());
				m_realWidth = reinterpret_cast<ScreenDimensionFn>(base + 0x1F2DE4);
				m_realHeight = reinterpret_cast<ScreenDimensionFn>(base + 0x1F2DF4);

				m_startupQuadHook = safetyhook::create_mid(m_hudScansResult[StartupQuad] + 11, [](SafetyHookContext& ctx)
				{
					auto* args = reinterpret_cast<std::uintptr_t*>(ctx.esp);
					if (args[0] != 5 || args[1] != 2 || !args[2] || args[3] != sizeof(StartupVertex))
					{
						return;
					}

					const int w = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x40));
					const int h = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x44));
					float sx, sy;

					if (!LoadingScale(w, h, sx, sy))
					{
						return;
					}

					static thread_local StartupVertex vertices[4];
					std::memcpy(vertices, reinterpret_cast<const void*>(args[2]), sizeof(vertices));
					for (auto& vertex : vertices)
					{
						vertex.x *= sx;
						vertex.y *= sy;
					}
					args[2] = reinterpret_cast<std::uintptr_t>(vertices);
				});

				m_progressEndHook = safetyhook::create_mid(m_hudScansResult[ProgressLabel] + 0x122, [](SafetyHookContext&) { s_progressDraw = false; });

				m_progressLabelHook = safetyhook::create_mid(m_hudScansResult[ProgressLabel] + 0x33, [](SafetyHookContext& ctx)
				{
					s_progressDraw = true;
					const int w = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x2C));
					const int h = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x30));
					float sx, sy;

					if (!LoadingScale(w, h, sx, sy))
					{
						return;
					}

					auto* r = reinterpret_cast<float*>(ctx.esp);

					for (int i = 0; i < 4; i += 2)
					{
						if (sx != 1.0f) r[i] = 320.0f + (r[i] - 320.0f) * sx;
						if (sy != 1.0f) r[i + 1] = 240.0f + (r[i + 1] - 240.0f) * sy;
					}
					static thread_local bool logged = false;

					if (!logged)
					{
						logged = true;
						spdlog::info("[Loading] Progress overlay {}x{} scale=({}, {})", w, h, sx, sy);
					}
				});

				m_progressTrackHook = safetyhook::create_mid(m_hudScansResult[ProgressLabel] + 145, [](SafetyHookContext& ctx)
				{
					s_progressDraw = true;
					const int w = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x2C));
					const int h = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x30));
					float sx, sy;

					if (!LoadingScale(w, h, sx, sy))
					{
						return;
					}

					auto* r = reinterpret_cast<float*>(ctx.esp);

					for (int i = 0; i < 4; i += 2)
					{
						if (sx != 1.0f) r[i] = 320.0f + (r[i] - 320.0f) * sx;
						if (sy != 1.0f) r[i + 1] = 240.0f + (r[i + 1] - 240.0f) * sy;
					}
				});

				m_progressFillHook = safetyhook::create_mid(m_hudScansResult[ProgressLabel] + 0x10D, [](SafetyHookContext& ctx)
				{
					s_progressDraw = true;
					const int w = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x2C));
					const int h = static_cast<int>(*reinterpret_cast<uint32_t*>(ctx.esp + 0x30));
					float sx, sy;

					if (!LoadingScale(w, h, sx, sy))
					{
						return;
					}

					auto* r = reinterpret_cast<float*>(ctx.esp);

					for (int i = 0; i < 4; i += 2)
					{
						if (sx != 1.0f) r[i] = 320.0f + (r[i] - 320.0f) * sx;
						if (sy != 1.0f) r[i + 1] = 240.0f + (r[i + 1] - 240.0f) * sy;
					}
				});

				m_hudEndHook = safetyhook::create_mid(m_hudScansResult[GuiDispatch] + 9, [](SafetyHookContext&)
				{
					s_inGui = false;
					s_inVideo = false;
				});

				m_videoEndHook = safetyhook::create_mid(m_movieRectScansResult[Gui] + 29, [](SafetyHookContext&)
				{
					s_inVideo = false;
				});

				m_movieEndHook = safetyhook::create_mid(m_movieRectScansResult[Movie] + 21, [](SafetyHookContext&)
				{
					s_inVideo = false;
				});

				m_hudVerticesHook = safetyhook::create_mid(reinterpret_cast<void*>(cache), [](SafetyHookContext& ctx)
				{
					if (!s_instance_ || s_inVideo || s_progressDraw || s_drawingBackdrop)
					{
						return;
					}

					auto* args = reinterpret_cast<std::uintptr_t*>(ctx.esp);
					const auto* src = reinterpret_cast<const HudVertex*>(args[1]);
					const int count = static_cast<int>(args[2]);
					const bool car = !s_loading && s_getHudCar() != nullptr;

					if (!car && !s_loading && s_correctedViewport)
					{
						return;
					}

					const float vw = s_guiViewport[2] - s_guiViewport[0];
					const float vh = s_guiViewport[3] - s_guiViewport[1];

					const float rw = !car && s_instance_->m_realWidth ? s_instance_->m_realWidth() : 0.0f;
					const float rh = !car && s_instance_->m_realHeight ? s_instance_->m_realHeight() : 0.0f;

					auto valid = [](float w, float h)
					{
						return w >= 320 && h >= 200 && w <= 32768 && h <= 32768;
					};

					float width = car ? static_cast<float>(s_instance_->m_currentWidth) : rw;
					float height = car ? static_cast<float>(s_instance_->m_currentHeight) : rh;

					if (!valid(width, height))
					{
						width = vw;
						height = vh;
					}

					if (!valid(width, height))
					{
						width = static_cast<float>(s_instance_->m_currentWidth);
						height = static_cast<float>(s_instance_->m_currentHeight);
					}

					if (!src || count <= 0 || count > 4096 || !valid(width, height))
					{
						return;
					}

					static thread_local HudVertex scratch[4096];

					if (!FitHudBatch(scratch, src, count, width, height))
					{
						return;
					}

					args[1] = reinterpret_cast<std::uintptr_t>(scratch);
				});

				m_hudBeginHook = safetyhook::create_mid(m_hudScansResult[GuiDispatch], [](SafetyHookContext&)
				{
					s_inVideo = false;
					s_inGui = true;
					static thread_local bool seen = false;

					if (!seen)
					{
						seen = true;
					}
				});

				m_loadingEndHook = safetyhook::create_mid(m_hudScansResult[LoadingBegin] + 1133, [](SafetyHookContext&)
				{
					s_loading = false;
				});

				m_loadingBeginHook = safetyhook::create_mid(m_hudScansResult[LoadingBegin], [](SafetyHookContext& ctx)
				{
					const auto* v = reinterpret_cast<const float*>(ctx.edi);

					if (!v || !(v[2] > v[0] && v[3] > v[1]))
					{
						return;
					}
				
					s_drawingBackdrop = true;
					const std::uint32_t black = 0xFF000000u;
					s_setGuiColor(black);
					s_drawGuiBox(v[0], v[1], v[2], v[3]);
					s_drawingBackdrop = false;
					s_loading = true;
					static thread_local bool seen = false;
					if (!seen)
					{
						seen = true;
					}
				});

				m_setViewportHook = safetyhook::create_mid(m_hudScansResult[SetViewport] + 7, [](SafetyHookContext& ctx)
				{
					s_correctedViewport = false;

					if (s_loading || s_inVideo || s_progressDraw || s_drawingBackdrop)
					{
						return;
					}

					if (s_getHudCar && s_getHudCar())
					{
						return;
					}

					if (!s_instance_->m_realWidth || !s_instance_->m_realHeight)
					{
						return;
					}

					const float width = s_instance_->m_realWidth();
					const float height = s_instance_->m_realHeight();

					if (!(width > 0.0f && height > 0.0f))
					{
						return;
					}

					auto* args = reinterpret_cast<int*>(ctx.esp);

					const float x = static_cast<float>(args[0]);
					const float y = static_cast<float>(args[1]);
					const float w = static_cast<float>(args[2]);
					const float h = static_cast<float>(args[3]);

					if (!(w > 0.0f && h > 0.0f))
					{
						return;
					}

					if (x <= 1.0f && y <= 1.0f && w >= width - 1.0f && h >= height - 1.0f)
					{
						return;
					}

					const float aspect = width / height;
					const float ratio = aspect / m_oldAspectRatio;

					if (std::fabs(ratio - 1.0f) < 0.0001f)
					{
						return;
					}

					const float sx = ratio > 1.0f ? 1.0f / ratio : 1.0f;
					const float sy = ratio < 1.0f ? ratio : 1.0f;

					const float offsetX = width * (1.0f - sx) * 0.5f;
					const float offsetY = height * (1.0f - sy) * 0.5f;

					const int left = static_cast<int>(std::lround(offsetX + x * sx));
					const int top = static_cast<int>(std::lround(offsetY + y * sy));
					const int right = static_cast<int>(std::lround(offsetX + (x + w) * sx));
					const int bottom = static_cast<int>(std::lround(offsetY + (y + h) * sy));

					if (right <= left || bottom <= top || left < 0 || top < 0 || right > width || bottom > height)
					{
						return;
					}

					args[0] = left;
					args[1] = top;
					args[2] = right - left;
					args[3] = bottom - top;

					s_correctedViewport = true;
				});

				m_restoreViewportHook = safetyhook::create_mid(m_hudScansResult[RestoreViewport] + 9, [](SafetyHookContext& ctx)
				{
					s_correctedViewport = false;

					if (s_loading || s_inVideo || s_progressDraw || s_drawingBackdrop)
					{
						return;
					}

					if (s_getHudCar && s_getHudCar())
					{
						return;
					}

					if (!s_instance_->m_realWidth || !s_instance_->m_realHeight)
					{
						return;
					}

					const float width = s_instance_->m_realWidth();
					const float height = s_instance_->m_realHeight();

					if (!(width > 0.0f && height > 0.0f))
					{
						return;
					}

					auto* args = reinterpret_cast<int*>(ctx.esp);

					const float x = static_cast<float>(args[0]);
					const float y = static_cast<float>(args[1]);
					const float w = static_cast<float>(args[2]);
					const float h = static_cast<float>(args[3]);

					if (!(w > 0.0f && h > 0.0f))
					{
						return;
					}

					if (x <= 1.0f && y <= 1.0f && w >= width - 1.0f && h >= height - 1.0f)
					{
						return;
					}

					const float aspect = width / height;
					const float ratio = aspect / m_oldAspectRatio;

					if (std::fabs(ratio - 1.0f) < 0.0001f)
					{
						return;
					}

					const float sx = ratio > 1.0f ? 1.0f / ratio : 1.0f;
					const float sy = ratio < 1.0f ? ratio : 1.0f;

					const float offsetX = width * (1.0f - sx) * 0.5f;
					const float offsetY = height * (1.0f - sy) * 0.5f;

					const int left = static_cast<int>(std::lround(offsetX + x * sx));
					const int top = static_cast<int>(std::lround(offsetY + y * sy));
					const int right = static_cast<int>(std::lround(offsetX + (x + w) * sx));
					const int bottom = static_cast<int>(std::lround(offsetY + (y + h) * sy));

					if (right <= left || bottom <= top || left < 0 || top < 0 || right > width || bottom > height)
					{
						return;
					}

					args[0] = left;
					args[1] = top;
					args[2] = right - left;
					args[3] = bottom - top;

					s_correctedViewport = true;
				});
		}

		m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "D9 87 ?? ?? ?? ?? D9 87 ?? ?? ?? ?? D8 E1 DE CA DE C1 D9 15 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? DE F1 D9 1C ?? E8 ?? ?? ?? ?? 59 D9 1D ?? ?? ?? ?? C7 87",
		"8B 81 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? D8 B1 ?? ?? ?? ?? D9 1C ?? E8 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? 59 C3 56", "8B 87 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? D8 B7 ?? ?? ?? ?? D9 1C ?? E8 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? 83 C4 ?? 5F C3 83 C4",
		"8B 83 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? D8 B3 ?? ?? ?? ?? D9 1C ?? E8 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? C7 83", "D9 87 ?? ?? ?? ?? D9 87 ?? ?? ?? ?? D8 E1 DE CA DE C1 D9 15 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? DE F1 D9 1C ?? E8 ?? ?? ?? ?? 59 D9 1D ?? ?? ?? ?? 81 C4",
		"8B 81 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? D8 B1 ?? ?? ?? ?? D9 1C ?? E8 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? 59 C3 53 83 EC", "8B 85 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05", "8B 85 ?? ?? ?? ?? 57 A3", "8B 87 ?? ?? ?? ?? A3",
		"8B 81 ?? ?? ?? ?? A3 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? D8 B1 ?? ?? ?? ?? D9 1C ?? E8 ?? ?? ?? ?? D9 1D ?? ?? ?? ?? 59 C3 53 81 EC ?? ?? ?? ?? 8B D9 8B 4B ?? 85 C9 0F 84 ?? ?? ?? ?? 8B 01 8D 54 24",
		"D9 87 ?? ?? ?? ?? D8 E1 DE CA DE C1 D9 15 ?? ?? ?? ?? DD 05 ?? ?? ?? ?? DE F1 D9 1C 24 E8 ?? ?? ?? ?? 59 D9 1D ?? ?? ?? ?? 81 C4");
		if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
		{
			// These instructions are located in the following functions: ChaseCamera3::switch_to, ChaseCamera3::act, FixedReplayCamera::switch_to, ChaseCamera2::switch_to, AnimatedCamera::switch_to, FPSJeepCamera::switch_to, CMcarctrl::act
			spdlog::info("Camera FOV Instruction 1: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 2: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 3: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV3] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 4: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV4] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 5: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV5] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 6: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV6] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 7: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV7] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 8: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV8] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 9: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV9] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 10: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV10] - (std::uint8_t*)ExeModule());
			spdlog::info("Camera FOV Instruction 11: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV11] - (std::uint8_t*)ExeModule());

			Memory::WriteNOPs(m_cameraFOVScansResult, FOV1, FOV11, 0, 6);

			m_cameraFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0x90, FLD, ctx);
			});

			m_cameraFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ecx + 0x90, EAX, ctx);
			});

			m_cameraFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV3], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0x90, EAX, ctx);
			});

			m_cameraFOV4Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV4], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ebx + 0x120, EAX, ctx);
			});

			m_cameraFOV5Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV5], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0x90, FLD, ctx);
			});

			m_cameraFOV6Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV6], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ecx + 0x90, EAX, ctx);
			});

			m_cameraFOV7Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV7], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ebp + 0x90, EAX, ctx);
			});

			m_cameraFOV8Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV8], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ebp - 0xAC, EAX, ctx);
			});

			m_cameraFOV9Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV9], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0x90, EAX, ctx);
			});

			m_cameraFOV10Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV10], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.ecx + 0x90, EAX, ctx);
			});

			m_cameraFOV11Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV11], [](SafetyHookContext& ctx)
			{
				s_instance_->CameraFOVMidHook(ctx.edi + 0xC0, FLD, ctx);
			});
		}

		if (m_skipIntroVideos == true)
		{
			m_skipIntroVideosScanResult = Memory::PatternScan(ExeModule(), "75 ?? 33 C0 8B 0D");
			if (m_skipIntroVideosScanResult)
			{
				spdlog::info("Skip Intro Videos Check Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideosScanResult - (std::uint8_t*)ExeModule());

				Memory::PatchBytes(m_skipIntroVideosScanResult, "\xEB");
			}
			else
			{
				spdlog::error("Failed to locate skip intro videos check instruction memory address.");
				return;
			}
		}
		}
	}

private:
	static constexpr float m_oldAspectRatio = 4.0f / 3.0f;

	bool m_skipIntroVideos = false;

	uint32_t m_currentWidth = 0;
	uint32_t m_currentHeight = 0;

	SafetyHookMid m_resolutionGlobalsHook{};
	SafetyHookMid m_launcherResolutionListHook{};
	SafetyHookMid m_launcherResolutionScrollbarHook{};
	SafetyHookMid m_aspectRatio1Hook{};
	SafetyHookMid m_aspectRatio2Hook{};
	SafetyHookMid m_aspectRatio3Hook{};
	SafetyHookMid m_aspectRatio4Hook{};
	SafetyHookMid m_movieHook{};
	SafetyHookMid m_guiVideoHook{};
	SafetyHookMid m_setViewportHook{};
	SafetyHookMid m_restoreViewportHook{};
	SafetyHookMid m_cameraFOV1Hook{};
	SafetyHookMid m_cameraFOV2Hook{};
	SafetyHookMid m_cameraFOV3Hook{};
	SafetyHookMid m_cameraFOV4Hook{};
	SafetyHookMid m_cameraFOV5Hook{};
	SafetyHookMid m_cameraFOV6Hook{};
	SafetyHookMid m_cameraFOV7Hook{};
	SafetyHookMid m_cameraFOV8Hook{};
	SafetyHookMid m_cameraFOV9Hook{};
	SafetyHookMid m_cameraFOV10Hook{};
	SafetyHookMid m_cameraFOV11Hook{};
	SafetyHookMid m_startupQuadHook{};
	SafetyHookMid m_progressLabelHook{};
	SafetyHookMid m_progressTrackHook{};
	SafetyHookMid m_progressFillHook{};
	SafetyHookMid m_progressEndHook{};
	SafetyHookMid m_hudBeginHook{};
	SafetyHookMid m_hudEndHook{};
	SafetyHookMid m_movieEndHook{};
	SafetyHookMid m_videoEndHook{};
	SafetyHookMid m_hudVerticesHook{};
	SafetyHookMid m_loadingBeginHook{};
	SafetyHookMid m_loadingEndHook{};

	uint8_t* m_launcherResolutionListScanResult = nullptr;
	std::vector<uint8_t*> m_resolutionScansResult{};
	uint8_t* m_resolutionLimitScanResult{};
	uint8_t* m_launcherResolutionScrollbarScanResult{};
	uint8_t* m_skipIntroVideosScanResult = nullptr;
	std::vector<uint8_t*> m_aspectRatioScansResult{};
	std::vector<uint8_t*> m_cameraFOVScansResult{};
	std::vector<uint8_t*> m_movieRectScansResult{};
	std::vector<uint8_t*> m_hudScansResult{};

	inline static thread_local bool s_correctedViewport = false;

	enum ResolutionInstructionsIndices
	{
		Globals,
		ResLimit
	};

	enum HUDInstructionsIndices
	{
		StartupQuad,
		ProgressLabel,
		GuiDispatch,
		Minimap,
		GuiRect,
		GuiQuad,
		LoadingBegin,
		SetViewport,
		RestoreViewport
	};

	enum MovieRectInstructionsIndices
	{
		Movie,
		Gui
	};

	enum AspectRatioInstructionsIndices
	{
		AR1,
		AR2,
		AR3,
		AR4
	};

	enum CameraFOVInstructionsIndices
	{
		FOV1,
		FOV2,
		FOV3,
		FOV4,
		FOV5,
		FOV6,
		FOV7,
		FOV8,
		FOV9,
		FOV10,
		FOV11,
	};

	enum DestInstruction
	{
		FLD,
		FADD,
		EAX
	};

	// The single four-byte colour is pushed and callee-cleaned
	// T_tex receives its texture in ECX and all ten floats on the stack
	using SetVideoColorFn = void(__stdcall*)(std::uint32_t);
	using DrawVideoTextureFn = void(__fastcall*)(void*, float, float, float, float, float, float, float, float, float, float);
	inline static SetVideoColorFn s_setVideoColor = nullptr;
	inline static DrawVideoTextureFn s_drawVideoTexture = nullptr;

	static std::uintptr_t VideoCallTarget(const std::uint8_t* call) noexcept
	{
		if (*call != 0xE8)
		{
			return 0;
		}

		std::int32_t displacement;
		std::memcpy(&displacement, call + 1, sizeof(displacement));
		return reinterpret_cast<std::uintptr_t>(call + 5) + displacement;
	}

	static float PictureAspect(std::uintptr_t player) noexcept
	{
		const uint32_t w = *reinterpret_cast<uint32_t*>(player + 0x1E0);
		const uint32_t h = *reinterpret_cast<uint32_t*>(player + 0x1E4);

		if (!w || !h || w > 65535 || h > 65535)
		{
			return m_oldAspectRatio;
		}

		return static_cast<float>(w) / static_cast<float>(h);
	}

	static bool MapPreview(float* r, float outputAspect) noexcept
	{
		if (!(outputAspect > 0.0f) || !std::isfinite(outputAspect) || !(r[2] > r[0] && r[3] > r[1]))
		{
			return false;
		}

		if (r[0] <= 1.0f && r[1] <= 1.0f && r[2] >= 639.0f && r[3] >= 479.0f)
		{
			return false;
		}

		const float sx = outputAspect > m_oldAspectRatio ? m_oldAspectRatio / outputAspect : 1.0f;
		const float sy = outputAspect < m_oldAspectRatio ? outputAspect / m_oldAspectRatio : 1.0f;

		for (int i = 0; i < 4; i += 2)
		{
			r[i] = 320.0f + (r[i] - 320.0f) * sx;
			r[i + 1] = 240.0f + (r[i + 1] - 240.0f) * sy;
		}

		return true;
	}

	void FitGuiVideo(std::uintptr_t stack, float pictureAspect, bool hasFrame) const
	{
		const float vw = *reinterpret_cast<const float*>(stack + 0x2C);
		const float vh = *reinterpret_cast<const float*>(stack + 0x30);

		if (!(vw > 0 && vh > 0))
		{
			return;
		}

		if (m_hudVerticesHook)
		{
			float outputAspect = vw / vh;

			if (m_realWidth && m_realHeight)
			{
				const float width = m_realWidth(), height = m_realHeight();

				if (width >= 320 && height >= 200 && width <= 32768 && height <= 32768)
				{
					outputAspect = width / height;
				}
			}
			if (MapPreview(reinterpret_cast<float*>(stack), outputAspect))
			{
				FitVideoRect(stack, outputAspect * 1080.0f, 1080.0f, pictureAspect, false);
				const auto* r = reinterpret_cast<const float*>(stack);
				return;
			}
		}

		if (hasFrame)
		{
			FitVideoRect(stack, vw, vh, pictureAspect);
		}
	}

	static void FitVideoRect(std::uintptr_t stack, float outputW, float outputH, float aspect, bool drawBackdrop = true) noexcept
	{
		float r[4];
		std::memcpy(r, reinterpret_cast<const void*>(stack), sizeof(r));
		const float w = r[2] - r[0], h = r[3] - r[1];

		if (!(w > 0 && h > 0 && outputW > 0 && outputH > 0 && aspect > 0))
		{
			return;
		}

		const float boxAspect = (w * outputW / 640.0f) / (h * outputH / 480.0f);

		if (!std::isfinite(boxAspect) || boxAspect <= 0 || std::fabs(boxAspect - aspect) < 0.00001f)
		{
			return;
		}

		if (drawBackdrop && s_setVideoColor && s_drawVideoTexture)
		{
			s_setVideoColor(0xFF000000u);
			s_drawVideoTexture(nullptr, r[0], r[1], r[2], r[3], 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f);
			s_setVideoColor(0xFFFFFFFFu);
		}

		if (boxAspect > aspect)
		{
			const float inset = 0.5f * w * (1.0f - aspect / boxAspect);
			r[0] += inset;
			r[2] -= inset;
		}
		else
		{
			const float inset = 0.5f * h * (1.0f - boxAspect / aspect);
			r[1] += inset;
			r[3] -= inset;
		}
		std::memcpy(reinterpret_cast<void*>(stack), r, sizeof(r));
	}

	struct StartupVertex { float x, y, z, u, v; };
	static_assert(sizeof(StartupVertex) == 20);
	inline static thread_local bool s_progressDraw = false;

	static bool LoadingScale(int width, int height, float& sx, float& sy)
	{
		if (width <= 0 || height <= 0 || width > 32768 || height > 32768)
		{
			return false;
		}

		const float ratio = static_cast<float>(width) / height;
		sx = ratio > m_oldAspectRatio ? m_oldAspectRatio / ratio : 1.0f;
		sy = ratio < m_oldAspectRatio ? ratio / m_oldAspectRatio : 1.0f;
		return true;
	}

	struct HudVertex
	{
		float x, y;
		std::uint32_t color;
		float u, v;
	};
	static_assert(sizeof(HudVertex) == 0x14);

	using ScreenDimensionFn = float(__fastcall*)();
	ScreenDimensionFn m_realWidth{}, m_realHeight{};
	using HudCarFn = void* (__fastcall*)();
	inline static HudCarFn s_getHudCar = nullptr;
	inline static const float* s_guiViewport = nullptr;
	inline static thread_local bool s_inGui = false;
	inline static thread_local bool s_inVideo = false;

	using SetGuiColorFn = void(__fastcall*)(const std::uint32_t&);
	using DrawGuiBoxFn = void(__fastcall*)(float, float, float, float);
	inline static SetGuiColorFn s_setGuiColor{};
	inline static DrawGuiBoxFn s_drawGuiBox{};
	inline static thread_local bool s_loading = false;
	inline static thread_local bool s_drawingBackdrop = false;

	static bool FitHudBatch(HudVertex* out, const HudVertex* src, int count, float width, float height) noexcept
	{
		if (!src || count <= 0 || count > 4096 || !(width > 0 && height > 0))
		{
			return false;
		}

		const float ratio = width / (height * m_oldAspectRatio);

		if (std::fabs(ratio - 1.0f) < 0.0001f)
		{
			return false;
		}

		float minX = src[0].x, maxX = minX, minY = src[0].y, maxY = minY;

		for (int i = 0; i < count; ++i)
		{
			const float x = src[i].x, y = src[i].y;

			if (!std::isfinite(x) || !std::isfinite(y))
			{
				return false;
			}

			if (x < minX) minX = x;
			if (x > maxX) maxX = x;
			if (y < minY) minY = y;
			if (y > maxY) maxY = y;
		}

		if (!s_loading && minX <= -0.995f && maxX >= 0.995f && minY <= -0.995f && maxY >= 0.995f)
		{
			return false;
		}

		const float sx = ratio > 1.0f ? 1.0f / ratio : 1.0f;
		const float sy = ratio < 1.0f ? ratio : 1.0f;

		for (int i = 0; i < count; ++i)
		{
			out[i] = src[i];
			out[i].x *= sx;
			out[i].y *= sy;
		}

		return true;
	}

	void AspectRatioInstructionsMidHook(DestInstruction destInstruction)
	{
		switch (destInstruction)
		{
			case FLD:
			{
				FPU::FLD(m_aspectRatioScale);
				break;
			}

			case FADD:
			{
				FPU::FADD(m_aspectRatioScale);
				break;
			}
		}
	}

	void CameraFOVMidHook(uintptr_t SourceAddress, DestInstruction destInstruction, SafetyHookContext& ctx)
	{
		float& fCurrentCameraFOV = Memory::ReadMem(SourceAddress);

		m_newCameraFOV = fCurrentCameraFOV / m_fovFactor;

		switch (destInstruction)
		{
			case FLD:
			{
				FPU::FLD(m_newCameraFOV);
				break;
			}

			case EAX:
			{
				ctx.eax = std::bit_cast<uintptr_t>(m_newCameraFOV);
				break;
			}
		}
	}

	inline static AdrenalinExtremeShowFix* s_instance_ = nullptr;
};

static std::unique_ptr<AdrenalinExtremeShowFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	switch (ul_reason_for_call)
	{
		case DLL_PROCESS_ATTACH:
		{
			DisableThreadLibraryCalls(hModule);
			g_fix = std::make_unique<AdrenalinExtremeShowFix>(hModule);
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