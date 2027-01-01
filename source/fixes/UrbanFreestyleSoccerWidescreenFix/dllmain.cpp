#include "..\..\common\FixBase.hpp"

#include <unordered_map>

using Byte = std::uint8_t;
using Word = std::uint32_t;
using NoArgs = void(__cdecl*)();
using WithObject = void(__cdecl*)(Byte*);
static_assert(sizeof(void*) == 4);

// Independent timestamps keep nested screens from consuming each other's time.
struct Clock
{
    std::int64_t last, remainder;

    constexpr Clock() noexcept : last(0), remainder(0) {}

    Word Advance(Word hz, Word initial = 0, bool restart = false) noexcept
    {
        LARGE_INTEGER now{}, frequency{};

        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0 || !QueryPerformanceCounter(&now) || !hz)
        {
            last = remainder = 0;
            return 1;
        }

        const auto elapsed = now.QuadPart - last;
        const bool first = last == 0;
        last = now.QuadPart;

        if (first || restart || elapsed < 0 || elapsed > frequency.QuadPart / 4)
        {
            remainder = 0;
            return initial;
        }

        const auto total = elapsed * static_cast<std::int64_t>(hz) + remainder;
        remainder = total % frequency.QuadPart;
        const auto steps = total / frequency.QuadPart;
        return steps > 8 ? 8u : static_cast<Word>(steps);
    }
};

static inline Clock matchClock, menuClock, pauseClock, titleClock, saveClock, loadClock, profileClock;
static inline Clock testClock, confirmClock;
static inline Word matchLeft{}, menuSteps = 1, pauseSteps = 1;
static inline Word* simulationHz{}, * idleFrames{}, * repeatLimit{}, * held{}, * previous{};
static inline Word* saveFrames{}, * loadFrames{}, * profileFrames{}, * testFrames{}, * testTail{}, * testDone{}, * confirmFrames{};
static inline Byte* exitFlag{}, * matchObject{}, * matchBody{}, * matchDraw{};
static inline Byte* scrollContinue{}, * buttons{}, * titleDraw{}, * pauseMode{}, * pauseContinue{};
static inline Byte* darkDone{}, * lightDone{}, * darkMore{}, * lightMore{}, * confirmDone{};
static inline Byte* saveStore{}, * loadStore{}, * profileStore{}, * originalInput{};
static inline float* scrollZero{};
static inline WithObject runMenu{};
static inline NoArgs moveList{}, movePanels{};
static inline bool inMenu{};

static void __cdecl ScheduleMatch(Byte* match)
{
    matchLeft = matchClock.Advance(*simulationHz, 1, *reinterpret_cast<Word*>(match + 0x40) == 0);
}

static __declspec(naked) void MatchStartHook()
{
    __asm
    {
        pushfd
        pushad
        push esi
        call ScheduleMatch
        add esp, 4
        popad
        popfd
        cmp matchLeft, 0
        je drawOnly
        mov ecx, matchObject
        jmp dword ptr[matchBody]
        drawOnly:
        jmp dword ptr[matchDraw]
    }
}

static __declspec(naked) void MatchFinishHook()
{
    __asm
    {
        mov edi, 24h
        cmp matchLeft, 1
        jbe finish
        dec matchLeft
        cmp[esi + 1Ch], edi
        je finish
        mov eax, exitFlag
        cmp byte ptr[eax], 0
        jne finish
        mov ecx, matchObject
        jmp dword ptr[matchBody]
        finish:
        jmp dword ptr[matchDraw]
    }
}

static inline float frontendTimeScale = 1.0f;
static inline std::int64_t frontendLastCounter{};

static inline double frontendFadeRemainder{};
static inline int frontendFadeStep = 4;

static float CalculateFrontendTimeScale()
{
    LARGE_INTEGER now{}, frequency{};

    if (!QueryPerformanceCounter(&now) || !QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0)
    {
        return 1.0f;
    }

    const auto elapsed = now.QuadPart - frontendLastCounter;
    frontendLastCounter = now.QuadPart;

    if (elapsed <= 0 || elapsed > frequency.QuadPart / 4)
    {
        return 1.0f;
    }

    return static_cast<float>(static_cast<double>(elapsed) * 50.0 / static_cast<double>(frequency.QuadPart));
}

static void __cdecl MenuHook(Byte* menu)
{
    const auto oldSteps = menuSteps;
    const auto oldScale = frontendTimeScale;
    const auto oldFadeStep = frontendFadeStep;
    const auto wasActive = inMenu;

    frontendTimeScale = CalculateFrontendTimeScale();
    menuSteps = menuClock.Advance(50, 1);

    const double scaledFadeStep = 4.0 * frontendTimeScale + frontendFadeRemainder;

    frontendFadeStep = static_cast<int>(scaledFadeStep);
    frontendFadeRemainder = scaledFadeStep - frontendFadeStep;

    inMenu = true;
    runMenu(menu);
    inMenu = wasActive;

    menuSteps = oldSteps;
    frontendTimeScale = oldScale;
    frontendFadeStep = oldFadeStep;
}

static void __cdecl MotionHook()
{
    for (Word i = 0; i < menuSteps; ++i)
    {
        moveList();
    }
}

// ST(0) holds the signed displacement, keep the original clamp and ScrollEnd event
static __declspec(naked) void ScrollHook()
{
    __asm
    {
        fmul dword ptr[frontendTimeScale]
        mov eax, scrollZero
        fcom dword ptr[eax]
        jmp dword ptr[scrollContinue]
    }
}

static __declspec(naked) void IdleHook()
{
    __asm
    {
        push eax
        push ecx
        mov eax, menuSteps
        mov ecx, idleFrames
        add[ecx], eax
        pop ecx
        pop eax
        ret
    }
}

// Preserve taps and allow at most one repeat per poll.
static void __cdecl FilterDirections(Word* input)
{
    constexpr Word masks[] = { 4, 8, 1, 2 };
    const Word limit = *repeatLimit;
    for (int i = 0; i < 4; ++i)
    {
        const Word bit = masks[i];
        if (!(*input & *previous & bit))
        {
            held[i] = 0;
            continue;
        }
        const Word ticks = held[i] + menuSteps;
        if (ticks <= limit)
        {
            held[i] = ticks;
            *input &= ~bit;
        }
        else
        {
            const Word carry = ticks - limit - 1;
            held[i] = carry <= limit ? carry : 0;
        }
    }
}

static __declspec(naked) void InputHook()
{
    __asm
    {
        cmp byte ptr[inMenu], 0
        je unfiltered
        mov eax, repeatLimit
        cmp dword ptr[eax], 0
        jle unfiltered
        mov eax, [esp + 4]
        push esi
        xor esi, esi
        push edi
        mov edi, [eax]
        push eax
        call FilterDirections
        pop eax
        jmp dword ptr[buttons]
        unfiltered:
        jmp dword ptr[originalInput]
    }
}

static inline Word __cdecl TitleTicks() { return titleClock.Advance(30); }

static __declspec(naked) void TitleHook()
{
    __asm
    {
        add esp, 0Ch
        call TitleTicks
        add[esp + 14h], eax
        cmp dword ptr[esp + 14h], 30
        jb titleReady
        sub dword ptr[esp + 14h], 30
        cmp bl, 1
        setne bl
        titleReady :
        jmp dword ptr[titleDraw]
    }
}

static void __cdecl SchedulePause() { pauseSteps = pauseClock.Advance(40); }

static __declspec(naked) void PauseHook()
{
    __asm
    {
        pushfd
        pushad
        call SchedulePause
        popad
        popfd

        push edx
        mov edx, pauseMode
        mov al, [edx]
        pop edx

        jmp dword ptr[pauseContinue]
    }
}

static void __cdecl PanelHook()
{
    for (Word i = 0; i < pauseSteps; ++i)
    {
        movePanels();
    }
}

// Incoming ZF selects the fade direction. Leave DL intact for completion.
static __declspec(naked) void OpacityHook()
{
    __asm
    {
        jne lighten
        mov eax, pauseSteps
        lea ecx, [ecx + eax * 4]
        cmp ecx, 192
        jge darkLimit
        mov eax, ecx
        jmp dword ptr[darkMore]
        darkLimit:
        jmp dword ptr[darkDone]
            lighten :
            mov eax, pauseSteps
            shl eax, 2
            sub ecx, eax
            jle lightLimit
            mov eax, ecx
            jmp dword ptr[lightMore]
            lightLimit:
        jmp dword ptr[lightDone]
    }
}

// Keep the original save/load operations and message selection.
static inline Word __cdecl SaveValue() { return *saveFrames + saveClock.Advance(30); }
static inline Word __cdecl LoadValue() { return *loadFrames + loadClock.Advance(30); }
static inline Word __cdecl ProfileValue() { return *profileFrames + profileClock.Advance(30); }

static __declspec(naked) void SaveHook()
{
    __asm
    {
        call SaveValue
        jmp dword ptr[saveStore]
    }
}

static __declspec(naked) void LoadHook()
{
    __asm
    {
        call LoadValue
        pop esi
        jmp dword ptr[loadStore]
    }
}

static __declspec(naked) void ProfileHook()
{
    __asm
    {
        call ProfileValue
        jmp dword ptr[profileStore]
    }
}

static void __cdecl RefreshTestHook(Byte*)
{
    const auto ticks = testClock.Advance(50);
    for (Word i = 0; i < ticks; ++i)
    {
        if (*testFrames < 50)
            ++*testFrames;
        else if (++*testTail >= 3)
        {
            *testDone = 1;
            break;
        }
    }
}

static inline Byte* __cdecl UpdateConfirmation(Byte* widget)
{
    Byte* data = reinterpret_cast<Byte*>(widget + 0x94);
    auto& seconds = *reinterpret_cast<int*>(data + 0x1C);

    if (seconds <= 0)
    {
        return nullptr;
    }

    *confirmFrames += confirmClock.Advance(50);

    if (*confirmFrames < 50)
    {
        return nullptr;
    }

    *confirmFrames -= 50;

    if (--seconds != 0)
    {
        return nullptr;
    }

    *confirmFrames = 0;
    return data;
}

static __declspec(naked) void ConfirmationHook()
{
    __asm
    {
        push dword ptr[esp + 4]
        call UpdateConfirmation
        add esp, 4
        test eax, eax
        jz waiting
        jmp dword ptr[confirmDone]
        waiting:
        ret
    }
}

static inline Byte* idleReturn{};
static __declspec(naked) void IdleMidBridge()
{
    __asm
    {
        push dword ptr[idleReturn]
        jmp IdleHook
    }
}

static inline Byte* inputReturn{};
static __declspec(naked) void InputMidBridge()
{
    __asm
    {
        push dword ptr[inputReturn]
        jmp InputHook
    }
}

static inline Byte* menuReturn{};
static __declspec(naked) void MenuMidBridge()
{
    __asm
    {
        push dword ptr[menuReturn]
        jmp MenuHook
    }
}

static inline Byte* panel1Return{};
static __declspec(naked) void Panel1MidBridge()
{
    __asm
    {
        push dword ptr[panel1Return]
        jmp PanelHook
    }
}

static inline Byte* panel2Return{};
static __declspec(naked) void Panel2MidBridge()
{
    __asm
    {
        push dword ptr[panel2Return]
        jmp PanelHook
    }
}


class UrbanFreestyleSoccerFix final : public FixBase
{
public:
    explicit UrbanFreestyleSoccerFix(HMODULE selfModule) : FixBase(selfModule)
    {
        s_instance_ = this;
    }

    ~UrbanFreestyleSoccerFix() override
    {
        ResetFrameRateHooks();

        if (s_instance_ == this)
        {
            s_instance_ = nullptr;
        }
    }

protected:
    const char* FixName() const override
    {
        return "UrbanFreestyleSoccerWidescreenFix";
    }

    const char* FixVersion() const override
    {
        return "1.4.1";
    }

    const char* TargetName() const override
    {
        return "Urban Freestyle Soccer";
    }

    InitMode GetInitMode() const override
    {
        return InitMode::Direct;
    }

    bool IsCompatibleExecutable(const std::string& exeName) const override
    {
        return Util::stringcmp_caseless(exeName, "PlayUFS.exe");
    }

    void ParseFixConfig(inipp::Ini<char>& ini) override
    {
        inipp::get_value(ini.sections["Camera"], "FOVFactor", m_fovFactor);
        inipp::get_value(ini.sections["Misc"], "RunMultipleInstances", m_runMultipleInstances);
        inipp::get_value(ini.sections["Misc"], "SkipIntroVideos", m_skipIntroVideos);
        inipp::get_value(ini.sections["Misc"], "DisableDemoMode", m_disableDemoMode);
        inipp::get_value(ini.sections["Graphics"], "ShadowMapResolution", m_newShadowMapResolution);
        inipp::get_value(ini.sections["Graphics"], "FPSLimit", m_newFrameRateLimit);
        inipp::get_value(ini.sections["Graphics"], "RefreshRate", m_newRefreshRate);
        spdlog_confparse(m_fovFactor);
        spdlog_confparse(m_runMultipleInstances);
        spdlog_confparse(m_skipIntroVideos);
        spdlog_confparse(m_disableDemoMode);
        spdlog_confparse(m_newShadowMapResolution);
        spdlog_confparse(m_newFrameRateLimit);
        spdlog_confparse(m_newRefreshRate);
    }

    void ApplyFix() override
    {
        m_resolutionScansResult = Memory::PatternScan(ExeModule(), "C7 06 ?? ?? ?? ?? 8B 87 ?? ?? ?? ?? 83 C4", "E8 ?? ?? ?? ?? 8B D8 33 D2", "8B 82 ?? ?? ?? ?? 6A ?? 8D 4C 24", "56 81 C9 ?? ?? ?? ?? 57",
        "52 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B 4C 24", "8B 88 ?? ?? ?? ?? 33 DB 83 F9", "89 96 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 85 C0 0F 85 ?? ?? ?? ?? C7 86", "0F B7 15 ?? ?? ?? ?? 66 8B 35",
        "C6 05 ?? ?? ?? ?? ?? 8A 0D", "66 C7 05 ?? ?? ?? ?? ?? ?? 66 C7 05");
        if (Memory::AreAllSignaturesValid(m_resolutionScansResult) == true)
        {
            spdlog::info("Resolution Menu Reset Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMenuReset] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Enumeration Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionEnumeration] + 5 - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Menu Populate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMenuPopulate] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Draw Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionDraw] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Measure Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionMeasure] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Apply Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionApply] + 6 - (std::uint8_t*)ExeModule());
            spdlog::info("Refresh Rate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[RefreshRate] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Dimensions Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionDimensions] - (std::uint8_t*)ExeModule());
            spdlog::info("Resolution Index Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[ResolutionIndex] - (std::uint8_t*)ExeModule());
            spdlog::info("Default Resolution Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_resolutionScansResult[DefaultResolution] - (std::uint8_t*)ExeModule());

            config = Memory::GetPointerFromAddress<std::uint8_t*>(m_resolutionScansResult[ResolutionDimensions] + 3, Memory::PointerMode::Absolute);
            savedIndex = Memory::GetPointerFromAddress<std::uint8_t*>(m_resolutionScansResult[ResolutionIndex] + 2, Memory::PointerMode::Absolute);
            getModes = reinterpret_cast<GetModes>(Memory::GetAbsolute(m_resolutionScansResult[ResolutionEnumeration] + 1));

            m_resolutionResetHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMenuReset], [](SafetyHookContext& ctx)
            {
                OnResolutionMenuReset(ctx);
            });

            m_resolutionEnumerationHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionEnumeration] + 5, [](SafetyHookContext& ctx)
            {
                OnResolutionEnumeration(ctx);
            });

            m_resolutionPopulateHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMenuPopulate], [](SafetyHookContext& ctx)
            {
                OnResolutionMenuPopulate(ctx);
            });

            m_resolutionDrawHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionDraw], [](SafetyHookContext& ctx)
            {
                OnResolutionDraw(ctx);
            });

            m_resolutionMeasureHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionMeasure], [](SafetyHookContext& ctx)
            {
                OnResolutionMeasure(ctx);
            });

            m_resolutionApplyHook = safetyhook::create_mid(m_resolutionScansResult[ResolutionApply] + 6, [](SafetyHookContext& ctx)
            {
                OnResolutionApply(ctx);
            });

            m_refreshRateHook = safetyhook::create_mid(m_resolutionScansResult[RefreshRate], [](SafetyHookContext& ctx)
            {
                OnRefreshRate(ctx);
            });

            Memory::WriteNOPs(m_resolutionScansResult[DefaultResolution], 18);

            m_defaultResolutionHook = safetyhook::create_mid(m_resolutionScansResult[DefaultResolution], [](SafetyHookContext& ctx)
            {
                if (!config)
                {
                    return;
                }

                const U w = Screen::GetDesktopResolutionWidth();
                const U h = Screen::GetDesktopResolutionHeight();

                *reinterpret_cast<std::uint16_t*>(config) = static_cast<std::uint16_t>(w);
                *reinterpret_cast<std::uint16_t*>(config + 2) = static_cast<std::uint16_t>(h);

                char* label = reinterpret_cast<char*>(config + 4);

                std::memset(label, 0, 20);
                std::snprintf(label, 20, "%ux%u", w, h);
            });
        }

        m_frontendScansResult = Memory::PatternScan(ExeModule(), "C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 83 C4 ?? 5F",
        "C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? C7 44 24 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4 ?? 8B CE", "D8 4C B4 ?? D8 44 24 ?? D9 54 24 ?? D9 05",
        "8D 44 24 ?? 68 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 6A ?? 68 ?? ?? ?? ?? E8", "6A 48 05 ?? ?? ?? ?? 50 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A 00 68", "83 7E ?? ?? 75 ?? E8 ?? ?? ?? ?? 83 7E",
        "51 56 E8 ?? ?? ?? ?? 8B 74 24", "8B 44 24 ?? 85 C0 74 ?? 8B 4C 24 ?? 83 F9 ?? 7E ?? 8B 54 24", "8D 4C 24 ?? 51 E8 ?? ?? ?? ?? 8B 55", "E8 ?? ?? ?? ?? 0F BF 46 ?? 03 F8",
        "D9 5C 24 ?? E8 ?? ?? ?? ?? 83 C4 ?? 5E 83 C4 ?? C3 90", "6A ?? 6A ?? 56 E8 ?? ?? ?? ?? 83 C4 ?? E8", "D9 44 24 ?? D8 05 ?? ?? ?? ?? B8",
        "D9 44 24 ?? D8 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 1C 24 6A ?? E8 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B 44 24", "D9 44 24 ?? D8 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 1C 24 68",
        "e8 ?? ?? ?? ?? d9 05 ?? ?? ?? ?? d8 0d ?? ?? ?? ?? 83 c4 ?? 4e", "e8 ?? ?? ?? ?? 83 c4 ?? d9 44 24 ?? 4e");
        if (Memory::AreAllSignaturesValid(m_frontendScansResult) == true)
        {
            spdlog::info("Frontend Mode 1 Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendMode1] + 32 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Mode 2 Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendMode2] + 32 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Border Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendBorder] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Startup Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendStartup] + 15 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Profile Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendProfile] + 18 - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Black Borders Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendBlackBorders] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Get Screen Rectangle Function Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendGetScreenRect] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Draw Rectangle Function Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[FrontendDrawRectangle] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Clip Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenClip] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Tile Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenTile] - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Renderer Return Address: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenRendererReturn] + 9 - (std::uint8_t*)ExeModule());
            spdlog::info("Legal Screen Caller Return Address: Address is {:s}+{:x}", ExeName().c_str(), m_frontendScansResult[LegalScreenCallerReturn] + 10 - (std::uint8_t*)ExeModule());
            spdlog::info("Loading Screen Progress Bar Instruction Scan: Address is {:s}+{:X}", ExeName().c_str(), m_frontendScansResult[LoadingProgressBar] - (std::uint8_t*)ExeModule());
            spdlog::info("Loading Screen Graphics Instruction Scan: Address is {:s}+{:X}", ExeName().c_str(), m_frontendScansResult[LoadingGraphics] - (std::uint8_t*)ExeModule());
            spdlog::info("Loading Screen Text Instruction Scan: Address is {:s}+{:X}", ExeName().c_str(), m_frontendScansResult[LoadingText] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Team Logos Instruction 1 Scan: Address is {:s}+{:X}", ExeName().c_str(), m_frontendScansResult[TeamLogo1] - (std::uint8_t*)ExeModule());
            spdlog::info("Frontend Team Logos Instruction 2 Scan: Address is {:s}+{:X}", ExeName().c_str(), m_frontendScansResult[TeamLogo2] - (std::uint8_t*)ExeModule());

            const auto pModeFunction1 = Memory::GetAbsolute(m_frontendScansResult[FrontendMode1] + 33);
            const auto pModeFunction2 = Memory::GetAbsolute(m_frontendScansResult[FrontendMode2] + 33);

            m_frontendMode1Hook = safetyhook::create_mid(m_frontendScansResult[FrontendMode1] + 32, [](SafetyHookContext& ctx)
            {
                OnMenuRequest(ctx);
            });

            m_frontendMode2Hook = safetyhook::create_mid(m_frontendScansResult[FrontendMode2] + 32, [](SafetyHookContext& ctx)
            {
                OnMenuRequest(ctx);
            });

            m_frontendStartupHook = safetyhook::create_mid(m_frontendScansResult[FrontendStartup] + 15, [](SafetyHookContext& ctx)
            {
                OnDefaultMode(ctx);
            });

            m_frontendProfileHook = safetyhook::create_mid(m_frontendScansResult[FrontendProfile] + 18, [](SafetyHookContext& ctx)
            {
                OnProfileLoaded(ctx);
            });

            Memory::WriteNOPs(m_frontendScansResult[FrontendBorder] + 4, 4);
            Memory::WriteNOPs(m_frontendScansResult[FrontendBorder] + 22, 4);

            m_getScreenRect = reinterpret_cast<GetScreenRectFn>(m_frontendScansResult[FrontendGetScreenRect]);
            m_drawRectangle = reinterpret_cast<DrawRectangleFn>(m_frontendScansResult[FrontendDrawRectangle]);

            m_frontendBlackBordersHook = safetyhook::create_mid(m_frontendScansResult[FrontendBlackBorders], [](SafetyHookContext& ctx)
            {
                if (*reinterpret_cast<std::uint32_t*>(ctx.esi + 0xC) == 0)
                {
                    s_instance_->DrawFrontendBlackBorders();
                }
            });

            m_legalScreenRendererReturn = reinterpret_cast<std::uintptr_t>(m_frontendScansResult[LegalScreenRendererReturn] + 9);
            m_legalScreenCallerReturn = reinterpret_cast<std::uintptr_t>(m_frontendScansResult[LegalScreenCallerReturn] + 10);

            m_legalScreenClipHook = safetyhook::create_mid(m_frontendScansResult[LegalScreenClip], [](SafetyHookContext& ctx)
            {
                if (!s_instance_->IsLegalScreen(ctx))
                {
                    return;
                }

                auto& rect = *reinterpret_cast<FrontendRect*>(ctx.esp + 0x20);
                s_instance_->ScaleLegalScreenRect(rect);
            });

            m_legalScreenTileHook = safetyhook::create_mid(m_frontendScansResult[LegalScreenTile], [](SafetyHookContext& ctx)
            {
                if (!s_instance_->IsLegalScreen(ctx))
                {
                    return;
                }

                auto* rect = *reinterpret_cast<FrontendRect**>(ctx.esp + 0x4);

                if (rect)
                {
                    s_instance_->ScaleLegalScreenRect(*rect);
                }
            });

            Memory::PatchBytes(m_frontendScansResult[LoadingProgressBar], "\xD9\xEE\x90\x90");
            Memory::PatchBytes(m_frontendScansResult[LoadingGraphics], "\xD9\xEE\x90\x90");
            Memory::PatchBytes(m_frontendScansResult[LoadingGraphics] + 86, "\xD9\xEE\x90\x90");
            Memory::PatchBytes(m_frontendScansResult[LoadingText], "\xD9\xEE\x90\x90");

            m_frontendTeamLogo1Hook = safetyhook::create_mid(m_frontendScansResult[TeamLogo1], [](SafetyHookContext& ctx)
            {
                s_instance_->TeamLogoMidHook(ctx);
            });

            m_frontendTeamLogo2Hook = safetyhook::create_mid(m_frontendScansResult[TeamLogo2], [](SafetyHookContext& ctx)
            {
                s_instance_->TeamLogoMidHook(ctx);
            });
        }

        m_fmvScanResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? D9 05 ?? ?? ?? ?? D9 E0");
        if (m_fmvScanResult)
        {
            spdlog::info("FMV Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_fmvScanResult - (std::uint8_t*)ExeModule());

            m_fmvOffsets = Memory::GetPointerFromAddress<float*>(m_fmvScanResult + 36, Memory::PointerMode::Absolute);
            m_fmvProjection = Memory::GetPointerFromAddress<float*>(m_fmvScanResult + 49, Memory::PointerMode::Absolute);

            m_fmvHook = safetyhook::create_mid(m_fmvScanResult, [](SafetyHookContext& ctx)
                {
                    const float fVideoWidth = (float)*reinterpret_cast<std::uint32_t*>(ctx.esi + 0x184);
                    const float fVideoHeight = (float)*reinterpret_cast<std::uint32_t*>(ctx.esi + 0x188);
                    const float fDivisor = (float)*reinterpret_cast<std::int32_t*>(ctx.esi + 0x170);

                    const float fScreenWidth = std::abs(s_instance_->m_fmvProjection[2]) * 2.0f;
                    const float fScreenHeight = std::abs(s_instance_->m_fmvProjection[3]) * 2.0f;

                    if (fVideoWidth <= 0.0f || fVideoHeight <= 0.0f || fDivisor <= 0.0f || fScreenWidth <= 0.0f || fScreenHeight <= 0.0f)
                    {
                        return;
                    }

                    const float fNewVideoWidth = (std::min)(fScreenWidth, fScreenHeight * (4.0f / 3.0f));
                    const float fNewVideoHeight = fNewVideoWidth / (4.0f / 3.0f);

                    const float fScaleX = (fNewVideoWidth / fVideoWidth) * (fDivisor / 640.0f);
                    const float fScaleY = (fNewVideoHeight / fVideoHeight) * (fDivisor / 640.0f);

                    for (int i = 0; i < 4; i++)
                    {
                        float& fCurrentX = *reinterpret_cast<float*>(ctx.ebp - 0x78 + i * 0x18);
                        float& fCurrentY = *reinterpret_cast<float*>(ctx.ebp - 0x74 + i * 0x18);

                        fCurrentX = (fCurrentX - 320.0f) * fScaleX - s_instance_->m_fmvOffsets[0] - s_instance_->m_fmvProjection[0];
                        fCurrentY = (fCurrentY - 240.0f) * fScaleY - s_instance_->m_fmvOffsets[1] - s_instance_->m_fmvProjection[1];
                    }
                });
        }
        else
        {
            spdlog::error("Failed to locate FMV instruction memory address.");
            return;
        }

        m_aspectRatioScansResult = Memory::PatternScan(ExeModule(), "C7 86 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 86 ?? ?? ?? ?? ?? ?? ?? ?? 8B 83",
        "C7 05 ?? ?? ?? ?? ?? ?? ?? ?? EB ?? C7 05 ?? ?? ?? ?? ?? ?? ?? ?? A0");
        if (Memory::AreAllSignaturesValid(m_aspectRatioScansResult) == true)
        {
            spdlog::info("Aspect Ratio Instruction 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR1] - (std::uint8_t*)ExeModule());
            spdlog::info("Aspect Ratio Instruction 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_aspectRatioScansResult[AR2] - (std::uint8_t*)ExeModule());

            Memory::WriteNOPs(m_aspectRatioScansResult[AR1], 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR1] + 12, 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR2], 10);
            Memory::WriteNOPs(m_aspectRatioScansResult[AR2] + 12, 10);

            m_aspectRatioHook1 = safetyhook::create_mid(m_aspectRatioScansResult[AR1], [](SafetyHookContext& ctx)
                {
                    s_instance_->AspectRatioMidHook(ctx.esi + 0xC4);
                });

            m_aspectRatioHook2 = safetyhook::create_mid(m_aspectRatioScansResult[AR1] + 12, [](SafetyHookContext& ctx)
                {
                    s_instance_->AspectRatioMidHook(ctx.esi + 0xC4);
                });

            m_aspectRatioHook3 = safetyhook::create_mid(m_aspectRatioScansResult[AR2], [](SafetyHookContext& ctx)
                {
                    s_instance_->AspectRatioMidHook((uintptr_t)s_instance_->ExeModule() + 0x2C73F4);
                });

            m_aspectRatioHook4 = safetyhook::create_mid(m_aspectRatioScansResult[AR2] + 12, [](SafetyHookContext& ctx)
                {
                    s_instance_->AspectRatioMidHook((uintptr_t)s_instance_->ExeModule() + 0x2C73F4);
                });
        }

        m_cameraFOVScansResult = Memory::PatternScan(ExeModule(), "DB 87 ?? ?? ?? ?? D8 0D", "DB 86 ?? ?? ?? ?? D8 0D ?? ?? ?? ?? DC 0D",
        "8B 91 C0 00 00 00 89 90 C0 00 00 00 8B 91 C4 00 00 00 89 90 C4 00 00 00");
        if (Memory::AreAllSignaturesValid(m_cameraFOVScansResult) == true)
        {
            spdlog::info("Camera FOV Instruction 1 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV1] - (std::uint8_t*)ExeModule());
            spdlog::info("Camera FOV Instruction 2 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV2] - (std::uint8_t*)ExeModule());
            spdlog::info("Camera FOV Instruction 3 Scan: Address is {:s}+{:x}", ExeName().c_str(), m_cameraFOVScansResult[FOV3] - (std::uint8_t*)ExeModule());

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV1], 6);

            m_cameraFOV1Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV1], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.edi + 0xC0, FILD, ctx);
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV2], 6);

            m_cameraFOV2Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV2], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.esi + 0xC0, FILD, ctx);
            });

            Memory::WriteNOPs(m_cameraFOVScansResult[FOV3], 6);

            m_cameraFOV3Hook = safetyhook::create_mid(m_cameraFOVScansResult[FOV3], [](SafetyHookContext& ctx)
            {
                s_instance_->CameraFOVMidHook(ctx.ecx + 0xC0, EDX, ctx);
            });
        }

        m_shadowScansResult = Memory::PatternScan(ExeModule(), "6A ?? 6A ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 C4",
        "B9 ?? ?? ?? ?? 3B F9 77", "C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? C7 45 ?? ?? ?? ?? ?? E8 ?? ?? ?? ?? 8D 45");
        if (Memory::AreAllSignaturesValid(m_shadowScansResult))
        {
            spdlog::info("Shadow map resolution Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_shadowScansResult[ShadowMapResolution] - (std::uint8_t*)ExeModule());
            spdlog::info("Shadow depth-stencil Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_shadowScansResult[ShadowDepthStencil] - (std::uint8_t*)ExeModule());
            spdlog::info("Shadow viewport Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_shadowScansResult[ShadowViewport] - (std::uint8_t*)ExeModule());

            const float halfSize = (static_cast<float>(m_newShadowMapResolution) - 2.0f) * 0.5f;

            // Shadow map resolution
            Memory::Write(m_shadowScansResult[ShadowMapResolution] + 5, m_newShadowMapResolution);
            Memory::Write(m_shadowScansResult[ShadowMapResolution] + 10, m_newShadowMapResolution);
            Memory::Write(m_shadowScansResult[ShadowMapResolution] + 53, m_newShadowMapResolution);
            Memory::Write(m_shadowScansResult[ShadowMapResolution] + 58, m_newShadowMapResolution);

            // Minimum depth-stencil surface dimensions
            Memory::Write(m_shadowScansResult[ShadowDepthStencil] + 1, m_newShadowMapResolution);

            // Shadow viewport rectangle
            Memory::Write(m_shadowScansResult[ShadowViewport] + 3, 320.0f - halfSize);
            Memory::Write(m_shadowScansResult[ShadowViewport] + 10, 240.0f - halfSize);
            Memory::Write(m_shadowScansResult[ShadowViewport] + 17, 320.0f + halfSize);
            Memory::Write(m_shadowScansResult[ShadowViewport] + 24, 240.0f + halfSize);
        }

        if (m_newFrameRateLimit > 0)
        {
            m_frameRateScansResult = Memory::PatternScan(ExeModule(), "D9 05 ?? ?? ?? ?? D8 F9", "E8 ?? ?? ?? ?? 85 C0 89 44 24 ?? DB 44 24 ?? 7D ?? D8 05 ?? ?? ?? ?? D9 1D",
            "A0 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? 8B 15", "B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 75 ?? 80 3D", "BF ?? ?? ?? ?? A1 ?? ?? ?? ?? 3B C3",
            "E8 ?? ?? ?? ?? 83 C4 ?? E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 85 C0 75", "83 BD ?? ?? ?? ?? ?? 0F 84", "83 ED ?? 32 D2", "83 C7 ?? 32 DB",
            "C7 05 ?? ?? ?? ?? ?? ?? ?? ?? 5B 83 C4 ?? E9", "D8 15 ?? ?? ?? ?? D8 01", "FF 05 ?? ?? ?? ?? A1 ?? ?? ?? ?? DB 05", "E8 ?? ?? ?? ?? 8B 46 ?? 83 C4 ?? 3B C5",
            "8B 44 24 ?? 8B 08 56 33 F6", "8B 08 F7 C1 ?? ?? ?? ?? 74 ?? F7 05 ?? ?? ?? ?? ?? ?? ?? ?? 74 ?? 81 E1 ?? ?? ?? ?? 89 08 EB ?? 89 35 ?? ?? ?? ?? 8B 08 F7 C1",
            "DB 44 24 ?? 83 C4 ?? D8 35", "A0 ?? ?? ?? ?? 53 B3", "75 ?? 83 C1 ?? 81 F9", "83 3D ?? ?? ?? ?? ?? 75 ?? FF 05", "83 3D ?? ?? ?? ?? ?? 8B 44 24",
            "A1 ?? ?? ?? ?? 40 5E A3 ?? ?? ?? ?? 5B 81 C4 ?? ?? ?? ?? C3 89 1D ?? ?? ?? ?? 88 1D ?? ?? ?? ?? 57", "A1 ?? ?? ?? ?? 5E 40 5B A3 ?? ?? ?? ?? 5F C3 89 1D ?? ?? ?? ?? 88 1D",
            "A1 ?? ?? ?? ?? 40 5E A3 ?? ?? ?? ?? 5B 81 C4 ?? ?? ?? ?? C3 89 1D ?? ?? ?? ?? 88 1D ?? ?? ?? ?? 68", "D9 01 56 D8 1A", "E8 ?? ?? ?? ?? 85 C0 75 ?? 8B 45 ?? 8B 55",
            "39 9D ?? ?? ?? ?? 8B 85");
            if (Memory::AreAllSignaturesValid(m_frameRateScansResult) == true)
            {
                spdlog::info("Frame Rate Limiter Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[FrameRateLimiter] - (std::uint8_t*)ExeModule());
                spdlog::info("Simulation Rate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[SimulationRate] - (std::uint8_t*)ExeModule());
                spdlog::info("Match Exit Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MatchExit] - (std::uint8_t*)ExeModule());
                spdlog::info("Match Begin Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MatchBegin] - (std::uint8_t*)ExeModule());
                spdlog::info("Match End Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MatchEnd] - (std::uint8_t*)ExeModule());
                spdlog::info("Menu Pass Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MenuPass] - (std::uint8_t*)ExeModule());
                spdlog::info("Widget End Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[WidgetEnd] - (std::uint8_t*)ExeModule());
                spdlog::info("Fade Out Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[FadeOut] - (std::uint8_t*)ExeModule());
                spdlog::info("Fade In Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[FadeIn] - (std::uint8_t*)ExeModule());
                spdlog::info("Menu Motion Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MenuMotion] - (std::uint8_t*)ExeModule());
                spdlog::info("Background Scroll Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[BackgroundScroll] - (std::uint8_t*)ExeModule());
                spdlog::info("Menu Idle Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MenuIdle] - (std::uint8_t*)ExeModule());
                spdlog::info("Menu Input Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[MenuInput] - (std::uint8_t*)ExeModule());
                spdlog::info("Direction Filter Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[DirectionFilter] - (std::uint8_t*)ExeModule());
                spdlog::info("Button Filter Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[ButtonFilter] - (std::uint8_t*)ExeModule());
                spdlog::info("Title Blink Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[TitleBlink] - (std::uint8_t*)ExeModule());
                spdlog::info("Pause Pass Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[PausePass] - (std::uint8_t*)ExeModule());
                spdlog::info("Pause Opacity Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[PauseOpacity] - (std::uint8_t*)ExeModule());
                spdlog::info("Refresh Test Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[RefreshTest] - (std::uint8_t*)ExeModule());
                spdlog::info("Refresh Confirm Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[RefreshConfirm] - (std::uint8_t*)ExeModule());
                spdlog::info("Save Delay Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[SaveDelay] - (std::uint8_t*)ExeModule());
                spdlog::info("Load Delay Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[LoadDelay] - (std::uint8_t*)ExeModule());
                spdlog::info("Profile Delay Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[ProfileDelay] - (std::uint8_t*)ExeModule());
                spdlog::info("Widget Coordinate Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[WidgetCoordinate] - (std::uint8_t*)ExeModule());
                spdlog::info("Widget Opacity Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[WidgetOpacity] - (std::uint8_t*)ExeModule());
                spdlog::info("Widget Visibility Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_frameRateScansResult[WidgetVisibility] - (std::uint8_t*)ExeModule());

                // Match simulation
                simulationHz = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[SimulationRate] + 35, Memory::PointerMode::Absolute);
                exitFlag = Memory::GetPointerFromAddress<Byte*>(m_frameRateScansResult[MatchExit] + 1, Memory::PointerMode::Absolute);
                matchObject = Memory::GetPointerFromAddress<Byte*>(m_frameRateScansResult[MatchBegin] + 1, Memory::PointerMode::Absolute);
                matchBody = m_frameRateScansResult[MatchBegin] + 5;
                matchDraw = m_frameRateScansResult[MatchEnd] + 5;

                // Menu simulation
                runMenu = reinterpret_cast<WithObject>(Memory::GetAbsolute(m_frameRateScansResult[MenuPass] + 1));

                // Menu motion
                moveList = reinterpret_cast<NoArgs>(Memory::GetAbsolute(m_frameRateScansResult[MenuMotion] + 15));

                // Background scrolling
                scrollZero = Memory::GetPointerFromAddress<float*>(m_frameRateScansResult[BackgroundScroll] + 2, Memory::PointerMode::Absolute);
                scrollContinue = m_frameRateScansResult[BackgroundScroll] + 6;

                // Menu idle timer
                idleFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[MenuIdle] + 2, Memory::PointerMode::Absolute);

                // Menu input
                originalInput = m_frameRateScansResult[DirectionFilter];
                previous = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[DirectionFilter] + 19, Memory::PointerMode::Absolute);
                held = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[DirectionFilter] + 28, Memory::PointerMode::Absolute);
                repeatLimit = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[DirectionFilter] + 34, Memory::PointerMode::Absolute);
                buttons = m_frameRateScansResult[ButtonFilter];

                // Title screen blinking text
                titleDraw = m_frameRateScansResult[TitleBlink] + 42;

                // Pause menu
                pauseMode = Memory::GetPointerFromAddress<Byte*>(m_frameRateScansResult[PausePass] + 1, Memory::PointerMode::Absolute);
                pauseContinue = m_frameRateScansResult[PausePass] + 5;
                movePanels = reinterpret_cast<NoArgs>(Memory::GetAbsolute(m_frameRateScansResult[PausePass] + 22));

                // Pause menu opacity
                darkMore = m_frameRateScansResult[PauseOpacity] + 15;
                darkDone = m_frameRateScansResult[PauseOpacity] + 24;
                lightMore = m_frameRateScansResult[PauseOpacity] + 37;
                lightDone = m_frameRateScansResult[PauseOpacity] + 46;

                // Refresh rate test
                testFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[RefreshTest] + 2, Memory::PointerMode::Absolute);
                testTail = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[RefreshTest] + 11, Memory::PointerMode::Absolute);
                testDone = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[RefreshTest] + 34, Memory::PointerMode::Absolute);

                // Refresh rate confirmation
                confirmFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[RefreshConfirm] + 2, Memory::PointerMode::Absolute);
                confirmDone = m_frameRateScansResult[RefreshConfirm] + 40;

                // Save message duration
                saveFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[SaveDelay] + 1, Memory::PointerMode::Absolute);
                saveStore = m_frameRateScansResult[SaveDelay] + 6;

                // Load message duration
                loadFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[LoadDelay] + 1, Memory::PointerMode::Absolute);
                loadStore = m_frameRateScansResult[LoadDelay] + 7;

                // Profile message duration
                profileFrames = Memory::GetPointerFromAddress<Word*>(m_frameRateScansResult[ProfileDelay] + 1, Memory::PointerMode::Absolute);
                profileStore = m_frameRateScansResult[ProfileDelay] + 6;

                m_frameRateMatchFinishHook = safetyhook::create_mid(m_frameRateScansResult[MatchEnd], [](SafetyHookContext& ctx)
                {
                    ctx.eip = reinterpret_cast<std::uintptr_t>(&MatchFinishHook);
                });

                m_frameRateMatchStartHook = safetyhook::create_mid(m_frameRateScansResult[MatchBegin], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&MatchStartHook);
                    });

                // Keep the original stores and completion paths for each widget.
                m_frameRateFadeOutHook = safetyhook::create_mid(m_frameRateScansResult[FadeOut], [](SafetyHookContext& ctx)
                    {
                        if (!inMenu)
                            return;

                        const int alpha = static_cast<int>(ctx.ebp) - frontendFadeStep;
                        ctx.ebp = static_cast<Word>(alpha);
                        ctx.edx &= 0xFFFFFF00u; // DL is the completion flag.
                        if (alpha > 0)
                            ctx.eax = (ctx.eax & 0xFFFFFF00u) | static_cast<Byte>(alpha);

                        // +875E6 stores AL, +875EB clamps to zero and sets DL.
                        ctx.eip = reinterpret_cast<std::uintptr_t>(
                            s_instance_->m_frameRateScansResult[FadeOut] + (alpha > 0 ? 11 : 16));
                    });

                m_frameRateFadeInHook = safetyhook::create_mid(m_frameRateScansResult[FadeIn], [](SafetyHookContext& ctx)
                {
                        if (!inMenu)
                            return;

                        ctx.edi += frontendFadeStep;
                        ctx.ebx &= 0xFFFFFF00u; // BL is the completion flag.
                        if (ctx.edi < ctx.ebp)
                            ctx.eax = (ctx.eax & 0xFFFFFF00u) | static_cast<Byte>(ctx.edi);

                        // +87523 stores AL, +87528 stores the saved target and sets BL.
                        ctx.eip = reinterpret_cast<std::uintptr_t>(s_instance_->m_frameRateScansResult[FadeIn] + (ctx.edi < ctx.ebp ? 11 : 16));
                });

                m_frameRateMotionHook = safetyhook::create_mid(m_frameRateScansResult[MenuMotion] + 0xe, [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&MotionHook);
                    });

                m_frameRateScrollHook = safetyhook::create_mid(m_frameRateScansResult[BackgroundScroll], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&ScrollHook);
                    });

                idleReturn = m_frameRateScansResult[MenuIdle] + 6;
                m_frameRateIdleHook = safetyhook::create_mid(m_frameRateScansResult[MenuIdle], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&IdleMidBridge);
                    });

                inputReturn = m_frameRateScansResult[MenuInput] + 5;
                m_frameRateInputHook = safetyhook::create_mid(m_frameRateScansResult[MenuInput], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&InputMidBridge);
                    });

                menuReturn = m_frameRateScansResult[MenuPass] + 5;
                m_frameRateMenuHook = safetyhook::create_mid(m_frameRateScansResult[MenuPass], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&MenuMidBridge);
                    });

                m_frameRateTitleHook = safetyhook::create_mid(m_frameRateScansResult[TitleBlink], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&TitleHook);
                    });

                m_frameRatePauseHook = safetyhook::create_mid(m_frameRateScansResult[PausePass], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&PauseHook);
                    });

                panel1Return = m_frameRateScansResult[PausePass] + 21 + 5;
                m_frameRatePanel1Hook = safetyhook::create_mid(m_frameRateScansResult[PausePass] + 21, [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&Panel1MidBridge);
                    });

                panel2Return = m_frameRateScansResult[PausePass] + 54 + 5;
                m_frameRatePanel2Hook = safetyhook::create_mid(m_frameRateScansResult[PausePass] + 54, [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&Panel2MidBridge);
                    });

                m_frameRateOpacityHook = safetyhook::create_mid(m_frameRateScansResult[PauseOpacity], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&OpacityHook);
                    });

                m_frameRateRefreshTestHook = safetyhook::create_mid(m_frameRateScansResult[RefreshTest], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&RefreshTestHook);
                    });

                m_frameRateConfirmationHook = safetyhook::create_mid(m_frameRateScansResult[RefreshConfirm], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&ConfirmationHook);
                    });

                m_frameRateSaveHook = safetyhook::create_mid(m_frameRateScansResult[SaveDelay], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&SaveHook);
                    });

                m_frameRateLoadHook = safetyhook::create_mid(m_frameRateScansResult[LoadDelay], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&LoadHook);
                    });

                m_frameRateProfileHook = safetyhook::create_mid(m_frameRateScansResult[ProfileDelay], [](SafetyHookContext& ctx)
                    {
                        ctx.eip = reinterpret_cast<std::uintptr_t>(&ProfileHook);
                    });

                m_frameRateWidgetCoordinateHook = safetyhook::create_mid(m_frameRateScansResult[WidgetCoordinate], [](SafetyHookContext& ctx)
                    {
                        if (!inMenu)
                            return;

                        float& fStep = *reinterpret_cast<float*>(ctx.esp + 0x4);
                        fStep *= frontendTimeScale;
                    });

                m_frameRateWidgetOpacityHook = safetyhook::create_mid(m_frameRateScansResult[WidgetOpacity], [](SafetyHookContext& ctx)
                    {
                        s_instance_->WidgetOpacityMidHook(ctx);
                    });

                m_frameRateWidgetVisibilityHook = safetyhook::create_mid(m_frameRateScansResult[WidgetVisibility], [](SafetyHookContext& ctx)
                    {
                        s_instance_->WidgetVisibilityMidHook(ctx);
                    });
                
                m_frameRateLimitFloat = static_cast<float>(m_newFrameRateLimit);

                Memory::Write(m_frameRateScansResult[FrameRateLimiter] + 2, reinterpret_cast<std::uintptr_t>(&m_frameRateLimitFloat));

                constexpr int offsets[] = { 0, 29, 39, 74, 81 };
                for (const int offset : offsets)
                {
                    Memory::PatchBytes(m_frameRateScansResult[SimulationRate] + offset, "\xB8");
                    Memory::Write(m_frameRateScansResult[SimulationRate] + offset + 1, m_newFrameRateLimit);
                }
            }            

            m_displayModeScansResult = Memory::PatternScan(ExeModule(), "81 EC ?? ?? ?? ?? 56 68", "8B 15 ?? ?? ?? ?? B8 ?? ?? ?? ?? 89 44 24",
            "8b Cf E8 ?? ?? ?? ?? 5F E9", "83 EC ?? 56 8D 44 24 ?? 68");
            if (Memory::AreAllSignaturesValid(m_displayModeScansResult))
            {
                spdlog::info("Display Mode Dispatcher Scan: Address is {:s}+{:X}", ExeName().c_str(), m_displayModeScansResult[DisplayModeDispatcher] - (std::uint8_t*)ExeModule());
                spdlog::info("Profile Display Mode Scan: Address is {:s}+{:X}", ExeName().c_str(), m_displayModeScansResult[ProfileDisplayMode] + 8 - (std::uint8_t*)ExeModule());

                m_configuredMSAA = Memory::GetPointerFromAddress<std::uint32_t*>(m_displayModeScansResult[ConfiguredMSAA] + 2, Memory::PointerMode::Absolute);
                m_getDisplayMode = reinterpret_cast<GetDisplayModeFn>(Memory::GetAbsolute(m_displayModeScansResult[GetDisplayModeCaller] + 15));
                m_setDisplayMode = reinterpret_cast<SetDisplayModeFn>(m_displayModeScansResult[DisplayModeDispatcher]);

                m_displayModeHook = safetyhook::create_mid(m_displayModeScansResult[DisplayModeDispatcher], [](SafetyHookContext& ctx)
                {
                    auto* pDisplayMode = *reinterpret_cast<std::uint32_t**>(ctx.esp + 4);

                    if (!pDisplayMode)
                    {
                        return;
                    }

                    if (s_instance_->m_newRefreshRate > 0)
                    {
                        pDisplayMode[2] = static_cast<std::uint32_t>(s_instance_->m_newRefreshRate);
                    }

                    pDisplayMode[3] = *s_instance_->m_configuredMSAA;
                });

                m_applyProfileDisplayModeHook = safetyhook::create_mid(m_displayModeScansResult[ProfileDisplayMode] + 8, [](SafetyHookContext&)
                {
                    s_instance_->ApplyProfileDisplayMode();
                });
            }
        }

        if (m_runMultipleInstances == true)
        {
            m_multipleInstancesCheckScanResult = Memory::PatternScan(ExeModule(), "75 ?? 50 FF 15 ?? ?? ?? ?? C7 05");
            if (m_multipleInstancesCheckScanResult)
            {
                spdlog::info("Multiple Instance Check Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_multipleInstancesCheckScanResult - (std::uint8_t*)ExeModule());

                Memory::PatchBytes(m_multipleInstancesCheckScanResult, "\xEB");
            }
            else
            {
                spdlog::error("Failed to locate multiple instance check instruction memory address.");
                return;
            }
        }

        if (m_skipIntroVideos == true)
        {
            m_skipIntroVideoScansResult = Memory::PatternScan(ExeModule(), "E8 ?? ?? ?? ?? 68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 6A ?? 32 DB", "72 ?? E8 ?? ?? ?? ?? E8", "0F B6 44 24 ?? 83 E8",
                "E8 ?? ?? ?? ?? 6A ?? E8 ?? ?? ?? ?? 6A ?? 6A ?? 6A ?? E8 ?? ?? ?? ?? 83 C4 ?? 5F");
            if (Memory::AreAllSignaturesValid(m_skipIntroVideoScansResult) == true)
            {
                spdlog::info("Acclaim Intro Video Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[AcclaimVid] - (std::uint8_t*)ExeModule());
                spdlog::info("Legal Screen Timer Check Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[LegalScreenTimerCheck] - (std::uint8_t*)ExeModule());
                spdlog::info("Gusto Games Image Fade/Loop Logic Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[GustoGamesLoop] - (std::uint8_t*)ExeModule());
                spdlog::info("UFIntro Video Instruction Scan: Address is {:s}+{:x}", ExeName().c_str(), m_skipIntroVideoScansResult[UFIntro] - (std::uint8_t*)ExeModule());

                Memory::WriteNOPs(m_skipIntroVideoScansResult[AcclaimVid], 5);
                Memory::WriteNOPs(m_skipIntroVideoScansResult[LegalScreenTimerCheck], 2);
                Memory::PatchBytes(m_skipIntroVideoScansResult[GustoGamesLoop], "\xE9\xAC\x00\x00\x00");
                Memory::WriteNOPs(m_skipIntroVideoScansResult[UFIntro], 5);
            }
        }

        if (m_disableDemoMode == true)
        {
            m_demoModeScansResult = Memory::PatternScan(ExeModule(), "74 ?? 8B 4C 24 ?? 8A 44 24", "75 ?? E8 ?? ?? ?? ?? 89 1D");
            if (Memory::AreAllSignaturesValid(m_demoModeScansResult) == true)
            {
                spdlog::info("Title Screen Demo Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_demoModeScansResult[TitleScreenDemo] - (std::uint8_t*)ExeModule());
                spdlog::info("Main Menu Demo Instruction: Address is {:s}+{:x}", ExeName().c_str(), m_demoModeScansResult[MainMenuDemo] - (std::uint8_t*)ExeModule());

                Memory::WriteNOPs(m_demoModeScansResult[TitleScreenDemo], 2);
                Memory::PatchBytes(m_demoModeScansResult[MainMenuDemo], "\xEB");
            }
        }
    }

private:
    bool m_runMultipleInstances = false;
    bool m_skipIntroVideos = false;
    bool m_disableDemoMode = false;

    SafetyHookMid m_resolutionResetHook{};
    SafetyHookMid m_resolutionEnumerationHook{};
    SafetyHookMid m_resolutionPopulateHook{};
    SafetyHookMid m_resolutionDrawHook{};
    SafetyHookMid m_resolutionMeasureHook{};
    SafetyHookMid m_resolutionApplyHook{};
    SafetyHookMid m_defaultResolutionHook{};
    SafetyHookMid m_refreshRateHook{};
    SafetyHookMid m_aspectRatioHook1{};
    SafetyHookMid m_aspectRatioHook2{};
    SafetyHookMid m_aspectRatioHook3{};
    SafetyHookMid m_aspectRatioHook4{};
    SafetyHookMid m_cameraFOV1Hook{};
    SafetyHookMid m_cameraFOV2Hook{};
    SafetyHookMid m_cameraFOV3Hook{};
    SafetyHookMid m_fmvHook{};
    SafetyHookMid m_frontendMode1Hook{};
    SafetyHookMid m_frontendMode2Hook{};
    SafetyHookMid m_frontendStartupHook{};
    SafetyHookMid m_frontendProfileHook{};
    SafetyHookMid m_frontendBlackBordersHook{};
    SafetyHookMid m_legalScreenClipHook{};
    SafetyHookMid m_legalScreenTileHook{};
    SafetyHookMid m_frontendTeamLogo1Hook{};
    SafetyHookMid m_frontendTeamLogo2Hook{};

    SafetyHookMid m_frameRateMatchFinishHook{};
    SafetyHookMid m_frameRateMatchStartHook{};
    SafetyHookMid m_frameRateFadeOutHook{};
    SafetyHookMid m_frameRateFadeInHook{};
    SafetyHookMid m_frameRateMotionHook{};
    SafetyHookMid m_frameRateScrollHook{};
    SafetyHookMid m_frameRateIdleHook{};
    SafetyHookMid m_frameRateInputHook{};
    SafetyHookMid m_frameRateMenuHook{};
    SafetyHookMid m_frameRateTitleHook{};
    SafetyHookMid m_frameRatePauseHook{};
    SafetyHookMid m_frameRatePanel1Hook{};
    SafetyHookMid m_frameRatePanel2Hook{};
    SafetyHookMid m_frameRateOpacityHook{};
    SafetyHookMid m_frameRateRefreshTestHook{};
    SafetyHookMid m_frameRateConfirmationHook{};
    SafetyHookMid m_frameRateSaveHook{};
    SafetyHookMid m_frameRateLoadHook{};
    SafetyHookMid m_frameRateProfileHook{};
    SafetyHookMid m_frameRateWidgetCoordinateHook{};
    SafetyHookMid m_frameRateWidgetOpacityHook{};
    SafetyHookMid m_frameRateWidgetVisibilityHook{};

    SafetyHookMid m_displayModeHook{};
    SafetyHookMid m_applyProfileDisplayModeHook{};

    std::uintptr_t m_legalScreenRendererReturn{};
    std::uintptr_t m_legalScreenCallerReturn{};

    std::vector<uint8_t*> m_resolutionScansResult{};
    std::vector<uint8_t*> m_aspectRatioScansResult{};
    std::vector<uint8_t*> m_cameraFOVScansResult{};
    uint8_t* m_multipleInstancesCheckScanResult = nullptr;
    std::vector<uint8_t*> m_skipIntroVideoScansResult{};
    uint8_t* m_fmvScanResult = nullptr;
    std::vector<std::uint8_t*> m_frontendScansResult{};
    std::vector<std::uint8_t*> m_demoModeScansResult{};
    std::vector<std::uint8_t*> m_shadowScansResult{};
    std::vector<std::uint8_t*> m_frameRateScansResult{};
    uint8_t* m_displayModeScanResult = nullptr;
    uint8_t* m_configuredMSAAScanResult = nullptr;
    std::vector<std::uint8_t*> m_displayModeScansResult{};

    float* m_fmvOffsets{};
    float* m_fmvProjection{};

    int m_newCameraFOV = 0;
    int m_newShadowMapResolution = 0;
    int m_newFrameRateLimit = 60;
    std::uint32_t* m_configuredMSAA = nullptr;
    float m_frameRateLimitFloat{};
    std::array<float, 4> m_correctedTeamLogoRect{};

    int m_newRefreshRate = 60;

    struct WidgetOpacityState
    {
        double remainder{};
        std::uint8_t lastOpacity{};
        std::uint8_t targetOpacity{};
    };

    std::unordered_map<std::uintptr_t, WidgetOpacityState> m_widgetOpacityStates{};

    enum ResolutionInstructionsIndex
    {
        ResolutionMenuReset,
        ResolutionEnumeration,
        ResolutionMenuPopulate,
        ResolutionDraw,
        ResolutionMeasure,
        ResolutionApply,
        RefreshRate,
        ResolutionDimensions,
        ResolutionIndex,
        DefaultResolution
    };

    enum AspectRatioInstructionsIndex
    {
        AR1,
        AR2
    };

    enum CameraFOVInstructionsIndex
    {
        FOV1,
        FOV2,
        FOV3
    };

    enum SkipIntroVideosInstructionsIndex
    {
        AcclaimVid,
        LegalScreenTimerCheck,
        GustoGamesLoop,
        UFIntro
    };

    enum DestInstruction
    {
        FILD,
        EDX
    };

    enum FrontendInstructionsIndex
    {
        FrontendMode1,
        FrontendMode2,
        FrontendBorder,
        FrontendStartup,
        FrontendProfile,
        FrontendBlackBorders,
        FrontendGetScreenRect,
        FrontendDrawRectangle,
        LegalScreenClip,
        LegalScreenTile,
        LegalScreenRendererReturn,
        LegalScreenCallerReturn,
        LoadingProgressBar,
        LoadingGraphics,
        LoadingText,
        TeamLogo1,
        TeamLogo2
    };

    enum DemoModeInstructionsIndex
    {
        TitleScreenDemo,
        MainMenuDemo
    };

    enum ShadowInstructionsIndex
    {
        ShadowMapResolution,
        ShadowDepthStencil,
        ShadowViewport
    };

    enum FrameRateInstructionsIndex
    {
        FrameRateLimiter,
        SimulationRate,
        MatchExit,
        MatchBegin,
        MatchEnd,
        MenuPass,
        WidgetEnd,
        FadeOut,
        FadeIn,
        MenuMotion,
        BackgroundScroll,
        MenuIdle,
        MenuInput,
        DirectionFilter,
        ButtonFilter,
        TitleBlink,
        PausePass,
        PauseOpacity,
        RefreshTest,
        RefreshConfirm,
        SaveDelay,
        LoadDelay,
        ProfileDelay,
        WidgetCoordinate,
        WidgetOpacity,
        WidgetVisibility
    };

    enum DisplayModeScans
    {
        DisplayModeDispatcher,
        ConfiguredMSAA,
        ProfileDisplayMode,
        GetDisplayModeCaller
    };

    void ApplyProfileDisplayMode()
    {
        if (!m_getDisplayMode || !m_setDisplayMode || !m_configuredMSAA)
        {
            return;
        }

        std::uint32_t mode[7]{};

        if (!m_getDisplayMode(mode, 0))
        {
            return;
        }

        const auto oldRefreshRate = mode[2];
        const auto oldMSAA = mode[3];

        if (m_newRefreshRate > 0)
        {
            mode[2] = static_cast<std::uint32_t>(m_newRefreshRate);
        }

        mode[3] = *m_configuredMSAA;

        if (mode[2] == oldRefreshRate && mode[3] == oldMSAA)
        {
            return;
        }

        m_setDisplayMode(mode);
    }

    void ResetFrameRateHooks()
    {
        m_frameRateMatchFinishHook = {};
        m_frameRateMatchStartHook = {};
        m_frameRateFadeOutHook = {};
        m_frameRateFadeInHook = {};
        m_frameRateMotionHook = {};
        m_frameRateScrollHook = {};
        m_frameRateIdleHook = {};
        m_frameRateInputHook = {};
        m_frameRateMenuHook = {};
        m_frameRateTitleHook = {};
        m_frameRatePauseHook = {};
        m_frameRatePanel1Hook = {};
        m_frameRatePanel2Hook = {};
        m_frameRateOpacityHook = {};
        m_frameRateRefreshTestHook = {};
        m_frameRateConfirmationHook = {};
        m_frameRateSaveHook = {};
        m_frameRateLoadHook = {};
        m_frameRateProfileHook = {};
        m_frameRateWidgetCoordinateHook = {};
        m_frameRateWidgetOpacityHook = {};
        m_frameRateWidgetVisibilityHook = {};
        m_widgetOpacityStates.clear();
    }

    void AspectRatioMidHook(uintptr_t address)
    {
        *reinterpret_cast<float*>(address) = m_newAspectRatio;
    }

    void CameraFOVMidHook(uintptr_t FOVAddress, DestInstruction destInstruction, SafetyHookContext& ctx)
    {
        int& iCurrentCameraFOV = Memory::ReadMem(FOVAddress);

        m_newCameraFOV = (int)(iCurrentCameraFOV * m_fovFactor);

        switch (destInstruction)
        {
        case FILD:
        {
            FPU::FILD(m_newCameraFOV);
            break;
        }

        case EDX:
        {
            ctx.edx = std::bit_cast<uintptr_t>(m_newCameraFOV);
            break;
        }
        }
    }

    using GetDisplayModeFn = bool(__cdecl*)(std::uint32_t*, int);
    using SetDisplayModeFn = bool(__cdecl*)(std::uint32_t*);

    GetDisplayModeFn m_getDisplayMode = nullptr;
    SetDisplayModeFn m_setDisplayMode = nullptr;

    // The configuration holds two adjacent WORDs followed by a 20-byte label
    float ConfiguredAspect()
    {
        const auto p = reinterpret_cast<std::uintptr_t>(config);
        const uint16_t w = Memory::ReadMem(p);
        const uint16_t h = Memory::ReadMem(p + 2);

        if (!w || !h)
        {
            return 0.0f;
        }

        m_newResX = w;
        m_newResY = h;
        m_newAspectRatio = static_cast<float>(w) / h;
        m_aspectRatioScale = m_newAspectRatio / (4.0f / 3.0f);
        return m_newAspectRatio;
    }

    using U = std::uint32_t;
    using Context = SafetyHookContext;
    struct Mode { U width, height, hz, extra[3], bits; };
    static_assert(sizeof(Mode) == 0x1C);
    using GetModes = int(__cdecl*)(Mode*, int, int);
    static inline GetModes getModes{};
    static inline Byte* config{}, * savedIndex{};
    static inline std::uintptr_t active{};
    struct Entry { U w, h; bool has60; char label[20]; };
    static inline std::array<Entry, 256> modes{};
    static inline U count{};

    static inline U FindResolution(U w, U h)
    {
        for (U i = 0; i < count; ++i)
        {
            if (modes[i].w == w && modes[i].h == h)
            {
                return i;
            }
        }

        return count;
    }

    static inline bool EnumerateResolutions()
    {
        count = 0;
        Mode page[16]{};

        for (int start = 0; start < 65536; start += 16)
        {
            const int n = getModes(page, 16, start);

            if (n < 0 || n > 16)
            {
                break;
            }

            for (int k = 0; k < n; ++k)
            {
                const auto& m = page[k];

                if (m.bits != 32 || !m.width || !m.height || m.width > 9999 || m.height > 9999)
                {
                    continue;
                }

                const U i = FindResolution(m.width, m.height);

                if (i == count)
                {
                    if (count == modes.size())
                    {
                        continue;
                    }

                    auto& e = modes[count++];
                    e = Entry{ m.width, m.height, false,{} };
                    std::snprintf(e.label, sizeof(e.label), "%ux%u", e.w, e.h);
                }

                if (m.hz == 60)
                {
                    modes[i].has60 = true;
                }
            }

            if (n < 16)
            {
                return count != 0;
            }
        }

        count = 0;
        return false;
    }

    static inline void OnResolutionMenuReset(Context&)
    {
        active = 0;
    }

    static inline void OnResolutionEnumeration(Context& c)
    {
        if (c.edi == 0 && EnumerateResolutions())
        {
            active = c.esi;
            c.eax = 0;
        }
    }

    static inline void OnResolutionMenuPopulate(Context& c)
    {
        if (!active || active != c.edx || !count)
        {
            return;
        }

        const auto p = reinterpret_cast<std::uintptr_t>(config);

        U i = FindResolution(*reinterpret_cast<std::uint16_t*>(p), *reinterpret_cast<std::uint16_t*>(p + 2));

        if (i == count)
        {
            i = 0;
        }

        std::memcpy(reinterpret_cast<void*>(active), &count, 4);
        std::memcpy(reinterpret_cast<void*>(active + 0x2F4), &i, 4);
    }

    static inline const Entry* SelectedResolution(std::uintptr_t menu)
    {
        if (!active || menu != active || *reinterpret_cast<U*>(menu) != count)
        {
            return nullptr;
        }

        const U i = *reinterpret_cast<U*>(menu + 0x2F4);
        return i < count ? &modes[i] : nullptr;
    }

    static inline void OnResolutionDraw(Context& c)
    {
        if (auto e = SelectedResolution(c.ebp))
        {
            c.esi = reinterpret_cast<std::uintptr_t>(e->label);
        }
    }

    static inline void OnResolutionMeasure(Context& c)
    {
        if (auto e = SelectedResolution(c.esi))
        {
            c.edx = reinterpret_cast<std::uintptr_t>(e->label);
        }
    }

    static inline void OnResolutionApply(Context& c)
    {
        if (auto e = SelectedResolution(c.eax))
        {
            std::memcpy(config + 4, e->label, sizeof(e->label));
            *savedIndex = static_cast<Byte>(e - modes.data());

            c.ecx = 15;
        }
    }

    void UpdateAspectRatio(U width, U height)
    {
        if (!width || !height)
        {
            return;
        }

        m_newResX = width;
        m_newResY = height;

        m_newAspectRatio = static_cast<float>(width) / height;
        m_aspectRatioScale = m_newAspectRatio / (4.0f / 3.0f);
    }

    static inline void OnRefreshRate(Context& c)
    {
        const U w = *reinterpret_cast<U*>(c.esi + 0xA8);
        const U h = *reinterpret_cast<U*>(c.esi + 0xAC);

        s_instance_->UpdateAspectRatio(w, h);

        if (c.edx != 50 || *reinterpret_cast<U*>(c.esi + 0xC8))
        {
            return;
        }

        if (w == 640 && h == 480)
        {
            return;
        }

        if (!count && !EnumerateResolutions())
        {
            return;
        }

        const U i = FindResolution(w, h);

        if (i < count && modes[i].has60)
        {
            c.edx = 60;
        }
    }

    bool ReadSavedResolution(U& width, U& height)
    {
        wchar_t path[1024]{};

        const DWORD length = GetModuleFileNameW(ExeModule(), path, 1024);

        if (!length || length >= 1024)
        {
            return false;
        }

        const auto savePath = std::filesystem::path(path).parent_path() / L"UFStyle.SAV";

        std::ifstream file(savePath, std::ios::binary);

        if (!file)
        {
            return false;
        }

        file.seekg(0x1037C, std::ios::beg);

        std::uint16_t dimensions[2]{};

        if (!file.read(reinterpret_cast<char*>(dimensions), sizeof(dimensions)))
        {
            return false;
        }

        width = dimensions[0];
        height = dimensions[1];

        if (!width || !height || width > 9999 || height > 9999)
        {
            return false;
        }

        return true;
    }

    static void OnProfileLoaded(Context&)
    {
        if (!config)
        {
            return;
        }

        const U w = *reinterpret_cast<std::uint16_t*>(config);
        const U h = *reinterpret_cast<std::uint16_t*>(config + 2);
    }

    static void OnDefaultMode(Context& ctx)
    {
        const auto p = *reinterpret_cast<U*>(ctx.esp);

        if (p != ctx.esp + 0x1C)
        {
            return;
        }

        auto& mode = *reinterpret_cast<Mode*>(static_cast<std::uintptr_t>(p));

        if (mode.width != 640 || mode.height != 480)
        {
            return;
        }

        U w{}, h{};

        if (!s_instance_->ReadSavedResolution(w, h))
        {
            w = Screen::GetDesktopResolutionWidth();
            h = Screen::GetDesktopResolutionHeight();
        }

        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);

        for (DWORD i = 0; EnumDisplaySettingsW(nullptr, i, &dm); ++i)
        {
            if (dm.dmPelsWidth != w || dm.dmPelsHeight != h || dm.dmBitsPerPel != 32)
            {
                continue;
            }

            mode.width = w;
            mode.height = h;

            return;
        }
    }

    static bool UseSavedSize(Mode& mode)
    {
        const auto p = reinterpret_cast<std::uintptr_t>(config);
        const U w = *reinterpret_cast<uint16_t*>(p);
        const U h = *reinterpret_cast<uint16_t*>(p + 2);

        if (!w || !h || w > 9999 || h > 9999)
        {
            return false;
        }

        if (!count && !EnumerateResolutions())
        {
            return false;
        }

        if (FindResolution(w, h) == count)
        {
            return false;
        }
        mode.width = w;
        mode.height = h;
        return true;
    }

    static void OnMenuRequest(SafetyHookContext& ctx)
    {
        auto* mode = reinterpret_cast<Mode*>(ctx.eax);

        if (mode && mode->width == 640 && mode->height == 480)
        {
            UseSavedSize(*mode);
        }
    }

    void RestoreFrontend()
    {
        m_frontendMode1Hook = {};
        m_frontendMode2Hook = {};
        m_frontendStartupHook = {};
        m_frontendProfileHook = {};
        m_frontendBlackBordersHook = {};
        m_legalScreenClipHook = {};
        m_legalScreenTileHook = {};

        if (m_frontendScansResult.size() > FrontendBorder && m_frontendScansResult[FrontendBorder])
        {
            Memory::PatchBytes(m_frontendScansResult[FrontendBorder] + 4, "\xD8\x44\x24\x20");
            Memory::PatchBytes(m_frontendScansResult[FrontendBorder] + 22, "\xD8\x44\x24\x24");
        }
    }

    struct FrontendRect
    {
        float left;
        float top;
        float right;
        float bottom;
    };

    struct FrontendVertex
    {
        float x;
        float y;
        std::uint32_t color;
    };

    static_assert(sizeof(FrontendVertex) == 12);

    using GetScreenRectFn = void(__cdecl*)(FrontendRect*);
    using DrawRectangleFn = void(__cdecl*)(FrontendVertex*, int, int);

    GetScreenRectFn m_getScreenRect{};
    DrawRectangleFn m_drawRectangle{};

    void DrawBlackRectangle(float left, float top, float right, float bottom)
    {
        constexpr std::uint32_t black = 0xFF000000;

        FrontendVertex vertices[4] =
        {
            { left,  top,    black },
            { right, top,    black },
            { left,  bottom, black },
            { right, bottom, black }
        };

        m_drawRectangle(vertices, 4, 3);
    }

    void DrawFrontendBlackBorders()
    {
        FrontendRect rect{};

        m_getScreenRect(&rect);

        if (rect.left < 0.0f)
        {
            DrawBlackRectangle(rect.left, rect.top, 0.0f, rect.bottom);
        }

        if (rect.right > 640.0f)
        {
            DrawBlackRectangle(640.0f, rect.top, rect.right, rect.bottom);
        }
    }

    bool IsLegalScreen(const SafetyHookContext& ctx) const
    {
        return *reinterpret_cast<const std::uintptr_t*>(ctx.ebp + 0x4) == m_legalScreenRendererReturn && *reinterpret_cast<const std::uintptr_t*>(ctx.ebp + 0x30) == m_legalScreenCallerReturn;
    }

    void ScaleLegalScreenRect(FrontendRect& rect)
    {
        FrontendRect screen{};

        m_getScreenRect(&screen);

        const float width = screen.right - screen.left;
        const float height = screen.bottom - screen.top;

        if (width <= 0.0f || height <= 0.0f)
        {
            return;
        }

        const float scale = (std::min)(width / 640.0f, height / 480.0f);

        rect.left = (rect.left - 320.0f) * scale + 320.0f;
        rect.top = (rect.top - 240.0f) * scale + 240.0f;
        rect.right = (rect.right - 320.0f) * scale + 320.0f;
        rect.bottom = (rect.bottom - 240.0f) * scale + 240.0f;
    }

    void WidgetOpacityMidHook(SafetyHookContext& ctx)
    {
        if (!inMenu)
        {
            return;
        }

        auto& currentOpacity = *reinterpret_cast<std::uint8_t*>(ctx.ecx + 0x40);
        const auto targetOpacity = static_cast<std::uint8_t>(ctx.ebx);
        const auto originalStep = *reinterpret_cast<std::int32_t*>(ctx.ecx + 0x108);

        if (originalStep <= 0)
        {
            return;
        }

        if (currentOpacity == targetOpacity)
        {
            m_widgetOpacityStates.erase(ctx.ecx);
            ctx.eax = 0;
        }
        else
        {
            auto& state = m_widgetOpacityStates[ctx.ecx];

            if (state.lastOpacity != currentOpacity || state.targetOpacity != targetOpacity)
            {
                state.remainder = 0.0;
            }

            const double scaledStep = static_cast<double>(originalStep) * frontendTimeScale + state.remainder;

            const int step = static_cast<int>((std::min)(scaledStep, 255.0));

            state.remainder = scaledStep - step;

            if (currentOpacity < targetOpacity)
            {
                currentOpacity = static_cast<std::uint8_t>((std::min)(static_cast<int>(currentOpacity) + step, static_cast<int>(targetOpacity)));
            }
            else
            {
                currentOpacity = static_cast<std::uint8_t>((std::max)(static_cast<int>(currentOpacity) - step, static_cast<int>(targetOpacity)));
            }

            state.lastOpacity = currentOpacity;
            state.targetOpacity = targetOpacity;

            ctx.eax = currentOpacity != targetOpacity ? 1u : 0u;

            if (!ctx.eax)
            {
                m_widgetOpacityStates.erase(ctx.ecx);
            }
        }

        ctx.eip = reinterpret_cast<std::uintptr_t>(m_frameRateScansResult[WidgetOpacity] + 5);
    }

    void TeamLogoMidHook(SafetyHookContext& ctx)
    {
        auto*& pRect = *reinterpret_cast<float**>(ctx.esp + 0x04);

        if (!pRect)
        {
            return;
        }

        const auto width = *reinterpret_cast<std::int32_t*>(reinterpret_cast<std::uintptr_t>(s_instance_->ExeModule()) + 0x2F0A40);
        const auto height = *reinterpret_cast<std::int32_t*>(reinterpret_cast<std::uintptr_t>(s_instance_->ExeModule()) + 0x2F0A44);

        const float offsetX = static_cast<float>((width - 640) / 2);
        const float offsetY = static_cast<float>((height - 480) / 2);

        auto& rect = s_instance_->m_correctedTeamLogoRect;

        rect[0] = pRect[0] + offsetX;
        rect[1] = pRect[1] + offsetY;
        rect[2] = pRect[2] + offsetX;
        rect[3] = pRect[3] + offsetY;

        pRect = rect.data();
    }

    void WidgetVisibilityMidHook(SafetyHookContext& ctx)
    {
        if (!inMenu)
        {
            return;
        }

        auto& counter = *reinterpret_cast<std::int32_t*>(ctx.ebp + 0x9C);
        auto& phase = *reinterpret_cast<std::int32_t*>(ctx.ebp + 0xA0);

        const auto visibleDuration = *reinterpret_cast<std::int32_t*>(ctx.ebp + 0xA4);
        const auto hiddenDuration = *reinterpret_cast<std::int32_t*>(ctx.ebp + 0xA8);

        for (Word i = 0; i < menuSteps; ++i)
        {
            const auto duration = phase == 0 ? visibleDuration : hiddenDuration;

            if (counter < duration)
            {
                ++counter;
            }
            else
            {
                phase = phase == 0 ? 1 : 0;
                counter = 0;
            }
        }

        ctx.eip = reinterpret_cast<std::uintptr_t>(m_frameRateScansResult[WidgetEnd]);
    }

    inline static UrbanFreestyleSoccerFix* s_instance_ = nullptr;
};

static std::unique_ptr<UrbanFreestyleSoccerFix> g_fix;

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
    {
        DisableThreadLibraryCalls(hModule);
        g_fix = std::make_unique<UrbanFreestyleSoccerFix>(hModule);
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