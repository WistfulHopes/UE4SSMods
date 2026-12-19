#include <algorithm>
#include <memory>
#include <stdexcept>
#include <vector>
#include <polyhook2/Detour/x64Detour.hpp>

#include "arcsys.h"
#include "bind_watcher.h"
#include "draw_utils.h"
#include "framebar.h"
#include "hitboxes.h"
#include "menu.h"
#include "sigscan.h"
#include <chrono>
#include <thread>
using namespace std::chrono_literals;

#include <DynamicOutput/DynamicOutput.hpp>
#include <Mod/CppUserModBase.hpp>
#include <UE4SSProgram.hpp>
#include <Unreal/World.hpp>
#include <UnrealDef.hpp>

#define WIN32_LEAN_AND_MEAN
#include "Windows.h"

#define STRIVEFRAMEDATA_API __declspec(dllexport)

/* Definitions */

// Enums
enum GAMEKEY_FLAG
{
    GKF_NULL = 0x0,
    GKF_UP = 0x1,
    GKF_U = 0x1,
    GKF_RIGHT = 0x2,
    GKF_R = 0x2,
    GKF_UR = 0x3,
    GKF_DOWN = 0x4,
    GKF_STK_DMASK = 0x4,
    GKF_D = 0x4,
    GKF_RD = 0x6,
    GKF_LEFT = 0x8,
    GKF_L = 0x8,
    GKF_LU = 0x9,
    GKF_STK_LRMASK = 0xA,
    GKF_DL = 0xC,
    GKF_STK_MASK = 0xF,
    GKF_LSTICK_UP = 0x10,
    GKF_LSTICK_RIGHT = 0x20,
    GKF_LSTICK_DOWN = 0x40,
    GKF_LSTICK_LEFT = 0x80,
    GKF_RSTICK_UP = 0x100,
    GKF_RSTICK_RIGHT = 0x200,
    GKF_RSTICK_DOWN = 0x400,
    GKF_RSTICK_LEFT = 0x800,
    GKF_X = 0x1000,
    GKF_Y = 0x2000,
    GKF_A = 0x4000,
    GKF_B = 0x8000,
    GKF_R1 = 0x10000,
    GKF_R2 = 0x20000,
    GKF_L1 = 0x40000,
    GKF_L2 = 0x80000,
    GKF_L3 = 0x100000,
    GKF_R3 = 0x200000,
    GKF_START = 0x400000,
    GKF_SELECT = 0x800000,
    GKF_SWALL = 0xFFF000,
};

enum RECFLG_ENUM : Unreal::uint16
{
    RECFLG_TENKEY_MASK = 0xF,
    RECFLG_flgU = 0x1,
    RECFLG_flgD = 0x2,
    RECFLG_flgL = 0x4,
    RECFLG_flgR = 0x8,
    RECFLG_1 = 0x6,
    RECFLG_2 = 0x2,
    RECFLG_3 = 0xA,
    RECFLG_4 = 0x4,
    RECFLG_5 = 0x0,
    RECFLG_6 = 0x8,
    RECFLG_7 = 0x5,
    RECFLG_8 = 0x1,
    RECFLG_9 = 0x9,
    RECFLG_A = 0x10,
    RECFLG_B = 0x20,
    RECFLG_C = 0x40,
    RECFLG_D = 0x80,
    RECFLG_E = 0x100,
    RECFLG_F = 0x200,
    RECFLG_G = 0x400,
    RECFLG_H = 0x800,
    RECFLG_I = 0x1000,
    RECFLG_J = 0x2000,
    RECFLG_K = 0x4000,
    RECFLG_SP_NET = 0x8000,
};

enum PAD_ID : Unreal::uint8
{
    PAD_ID_BEGIN = 0x0,
    PAD_ID_1CON = 0x0,
    PAD_ID_2CON = 0x1,
    PAD_ID_3CON = 0x2,
    PAD_ID_4CON = 0x3,
    PAD_ID_MAX = 0x4,
    PAD_ID_CPU = 0x4,
    PAD_ID_MAX_WITH_CPU = 0x5,
    PAD_ID_ANY = 0x6,
    PAD_ID_INVALID = 0x7,
};

// Classes
class UREDGameCommon : public Unreal::UObject
{
public:
    FIELD(0x2F3, PAD_ID, m_MainQuadrant);
};

class BattleReplayManager
{
public:
    FIELD(0x0, bool, m_Paused);
    FIELD(0x1, bool, m_StepFrame);
    FIELD(0x5, bool, m_NextSeq);
    FIELD(0x6, bool, m_ChangeSeqDisable);
    FIELD(0x7, bool, m_PrevSeq);
    FIELD(0x8, int, m_PlayScale);
};

struct ReplayHead
{
    uint32_t m_Cursor{};
    uint32_t m_Count{};
    uint32_t m_SolidPosition{};
};

struct ReplayPeer
{
    uint32_t* m_pBuffer{};
    ReplayHead m_ReadHead{};
    ReplayHead m_WriteHead{};
    uint32_t m_OperationType{};
    uint32_t m_LastPushKey{};
};

class ReplayManager_Internal
{
public:
    ARRAY_FIELD(0xD5438, ReplayPeer[6], m_ReplayBuffer);
};

// Functions
using funcAHUDPostRender_t = void (*)(void*);
using funcACamUpdateCamera_t = void (*)(void*, float);
using funcMatchStart_t = void (*)(AREDGameState_Battle*);
using funcGetGameMode_t = int (*)(UREDGameCommon*);
using funcUpdateBattle_t = void (*)(AREDGameState_Battle*, float);
using funcUpdateBattleInput_t = void (*)(asw_inputs*, RECFLG_ENUM);
using funcGameKeyToRecFlag_t = RECFLG_ENUM (*)(PAD_ID, GAMEKEY_FLAG, bool);
using funcUpdateSystem_t = void (*)(uintptr_t);
using funcUpdateReplay_t = void (*)(BattleReplayManager*);
using funcSaveBackup_t = void (*)(asw_rollback*);
using funcRollback_t = void (*)(asw_rollback*);
using funcGetReplayManager_t = uintptr_t (*)();
using funcUpdateOnPreTick_t = void (*)(AREDGameState_Battle*, float);
using funcPreRollback_t = void (*)(asw_engine*);
using funcClearRolledBack_t = void (*)(asw_rollback*);
// (bForce, bFlagOnly). Does nothing if the mapping is already active, unless forced.
using funcSetKeyMapping_t = void (*)(bool, bool);

// Hooks
void hook_AHUDPostRender(void*);
void hook_ACamUpdateCamera(void*, float);
void hook_MatchStart(AREDGameState_Battle*);
void hook_UpdateBattle(AREDGameState_Battle*, float);

// Enums
enum GAME_MODE : int32_t
{
    GAME_MODE_DEBUG_BATTLE = 0x0,
    GAME_MODE_ADVERTISE = 0x1,
    GAME_MODE_MAINTENANCEVS = 0x2,
    GAME_MODE_ARCADE = 0x3,
    GAME_MODE_MOM = 0x4,
    GAME_MODE_SPARRING = 0x5,
    GAME_MODE_VERSUS = 0x6,
    GAME_MODE_VERSUS_PREINSTALL = 0x7,
    GAME_MODE_TRAINING = 0x8,
    GAME_MODE_TOURNAMENT = 0x9,
    GAME_MODE_RANNYU_VERSUS = 0xA,
    GAME_MODE_EVENT = 0xB,
    GAME_MODE_SURVIVAL = 0xC,
    GAME_MODE_STORY = 0xD,
    GAME_MODE_MAINMENU = 0xE,
    GAME_MODE_TUTORIAL = 0xF,
    GAME_MODE_LOBBYTUTORIAL = 0x10,
    GAME_MODE_CHALLENGE = 0x11,
    GAME_MODE_KENTEI = 0x12,
    GAME_MODE_MISSION = 0x13,
    GAME_MODE_GALLERY = 0x14,
    GAME_MODE_LIBRARY = 0x15,
    GAME_MODE_NETWORK = 0x16,
    GAME_MODE_REPLAY = 0x17,
    GAME_MODE_LOBBYSUB = 0x18,
    GAME_MODE_MAINMENU_QUICK_BATTLE = 0x19,
    GAME_MODE_UNDECIDED = 0x1A,
    GAME_MODE_INVALID = 0x1B,
};

/* Utilities */

const void* vtable_hook(const void** vtable, const int index, const void* hook)
{
    DWORD old_protect;
    VirtualProtect(&vtable[index], sizeof(void*), PAGE_READWRITE, &old_protect);
    const auto* orig = vtable[index];
    vtable[index] = hook;
    VirtualProtect(&vtable[index], sizeof(void*), old_protect, &old_protect);
    return orig;
}

/* Variables */

// Functions
funcGetGameMode_t orig_GetGameMode;
funcAHUDPostRender_t orig_AHUDPostRender;
funcACamUpdateCamera_t orig_ACamUpdateCamera;
funcMatchStart_t orig_MatchStart;
funcUpdateBattle_t orig_UpdateBattle;
funcUpdateBattleInput_t orig_UpdateBattleInput;
funcGameKeyToRecFlag_t orig_GameKeyToRecFlag;
funcUpdateSystem_t orig_UpdateSystem;
funcUpdateReplay_t orig_UpdateReplay;
funcSaveBackup_t orig_SaveBackup;
funcRollback_t orig_Rollback;
funcGetReplayManager_t orig_GetReplayManager;
funcUpdateOnPreTick_t orig_UpdateOnPreTick;
funcPreRollback_t orig_PreRollback;
funcClearRolledBack_t orig_ClearRolledBackParticles;
funcClearRolledBack_t orig_ClearRolledBackPawns;
funcSetKeyMapping_t orig_SetKeyMappingToBattle;
funcSetKeyMapping_t orig_SetKeyMappingToMenu;
const bool* is_battle_key_mapping; // set by the two functions above

// State Data
UE4SSProgram* Program;

// Trackers
class StateMgr
{
    UREDGameCommon* GameCommon = nullptr;
    int last_mode = GAME_MODE_DEBUG_BATTLE;
    bool in_allowed_mode = false;
    std::vector<int> allowed_modes = {GAME_MODE_TRAINING, GAME_MODE_REPLAY, GAME_MODE_MISSION, GAME_MODE_UNDECIDED};

public:
    bool checkMode()
    {
        if (!GameCommon)
        {
            GameCommon = reinterpret_cast<UREDGameCommon*>(UObjectGlobals::FindFirstOf(FName(STR("REDGameCommon"))));
        }
        if (!GameCommon) return false;
        if (int current_mode = orig_GetGameMode(GameCommon); current_mode != last_mode)
        {
            //       RC::Output::send<LogLevel::Warning>(STR("Mode Change: {}\n"), current_mode);
            last_mode = current_mode;
            in_allowed_mode = (std::find(allowed_modes.begin(), allowed_modes.end(), current_mode) != allowed_modes.
                end());
        }
        return in_allowed_mode;
    }

    PAD_ID getMainQuadrant()
    {
        if (!GameCommon)
        {
            GameCommon = reinterpret_cast<UREDGameCommon*>(UObjectGlobals::FindFirstOf(FName(STR("REDGameCommon"))));
        }
        if (!GameCommon) return PAD_ID_INVALID;

        return GameCommon->m_MainQuadrant;
    }

    bool checkModeReplay() const
    {
        return last_mode == GAME_MODE_REPLAY;
    }

    void checkRound()
    {
        resetting = false;
        auto* events = asw_events::get();
        if (!events) return;
        auto count = events->event_count;
        count = std::min<unsigned long>(count, 10);
        for (unsigned int idx = 0; idx < count; ++idx)
        {
            auto e_type = events->events[idx].type;
            // if(e_type < 41) RC::Output::send<LogLevel::Warning>(STR("Event {}: {}\n"), idx, (int)e_type);
            if (e_type == BOM_EVENT_RESET || e_type == BOM_EVENT_DECISION)
            {
                resetting = true;
                roundActive = false;
            }
            if (e_type == BOM_EVENT_BATTLE_START)
            {
                resetting = true;
                roundActive = true;
            }
        }
    }

    bool resetting = false;
    bool matchStarted = true;
    bool roundActive = false;
} game_state;

class Keybinds
{
public:
    static const int BUTTON_COUNT = 13;

    int TOGGLE_FRAMEBAR_BUTTON = VK_F1;
    int TOGGLE_HITBOX_BUTTON = VK_F2;
    int PAUSE_BUTTON = VK_F3;
    int ADVANCE_BUTTON = VK_F4;
    int TOGGLE_MENU_BUTTON = VK_F5;

    int TOGGLE_SAVE_BUTTON = VK_F6;
    int TAKEOVER_P1_BUTTON = VK_F7;
    int TAKEOVER_P2_BUTTON = VK_F8;
    int TOGGLE_LOAD_BUTTON = VK_F9;

    int MENU_UP_BUTTON = VK_UP;
    int MENU_DOWN_BUTTON = VK_DOWN;
    int MENU_LEFT_BUTTON = VK_LEFT;
    int MENU_RIGHT_BUTTON = VK_RIGHT;

    int buttons[BUTTON_COUNT] = {
        TOGGLE_FRAMEBAR_BUTTON, TOGGLE_HITBOX_BUTTON, PAUSE_BUTTON, ADVANCE_BUTTON, TOGGLE_MENU_BUTTON,
        TOGGLE_SAVE_BUTTON, TAKEOVER_P1_BUTTON, TAKEOVER_P2_BUTTON, TOGGLE_LOAD_BUTTON,
        MENU_UP_BUTTON, MENU_DOWN_BUTTON, MENU_LEFT_BUTTON, MENU_RIGHT_BUTTON
    };

    int getButtonIndex(int input)
    {
        for (int i = 0; i < BUTTON_COUNT; i++)
        {
            if (buttons[i] == input)
            {
                return i;
            }
        }
        return -1;
    }

    bool setButtonState(int input, bool val)
    {
        int index = getButtonIndex(input);
        if (index != -1)
        {
            buttonStates[index] = val;
            return true;
        }
        else
        {
            return false;
        }
    }

    bool getButtonState(int input)
    {
        int index = getButtonIndex(input);
        if (index != -1)
        {
            return buttonStates[index];
        }
        return false;
    }

    void resetButton(int input)
    {
        int index = getButtonIndex(input);
        if (index != -1)
        {
            buttonStates[index] = false;
        }
    }

    void resetButtons()
    {
        for (int i = 0; i < BUTTON_COUNT; i++)
        {
            buttonStates[i] = false;
        }
    }

    void loadButtons()
    {
        for (int i = 0; i < BUTTON_COUNT; i++)
        {
            BindWatcherI::addToFilter(buttons[i]);
        }
    }

    void checkBinds(bool await = false)
    {
        auto inputs = BindWatcherI::getInputs(await);
        for (const auto& input : inputs)
        {
            setButtonState(input, true);
        }
    }

private:
    bool buttonStates[BUTTON_COUNT] = {};
} keybindings;

// Pauses the battle by not running its update. The rest of the game keeps running, so the window
// stays responsive and the mod's menu still works. Waiting for a key inside the update instead
// stalls the game's main thread, which the OS reports as the game having stopped responding.
class PauseManager
{
    bool isPaused = false;
    bool shouldAdvance = false;

public:
    // Whether this frame's battle update should be skipped
    bool frozen() const
    {
        return isPaused && !shouldAdvance;
    }

    void checkPause()
    {
        // A frame was let through by the last call
        shouldAdvance = false;

        if (keybindings.getButtonState(keybindings.PAUSE_BUTTON))
        {
            keybindings.resetButton(keybindings.PAUSE_BUTTON);
            isPaused = !isPaused;
        }

        if (keybindings.getButtonState(keybindings.ADVANCE_BUTTON))
        {
            keybindings.resetButton(keybindings.ADVANCE_BUTTON);
            shouldAdvance = isPaused;
        }
    }

    void reset()
    {
        isPaused = false;
        shouldAdvance = false;
    }
} pause_manager;

// Save states, built on the game's own rollback.
//
// The game keeps MaxBackupFrame snapshots in a ring. SaveBackup advances the index and then
// writes, Rollback restores the snapshot RollbackFrame slots behind the index. The last slot
// is used here, as offline modes don't otherwise save snapshots.
class SaveState
{
    int rollback_depth = 0;

    static int slot(const asw_rollback* rollback) { return rollback->MaxBackupFrame - 1; }

public:
    // Frames to freeze the battle for after loading
    int freeze_frames = 0;

    bool save() const
    {
        auto* rollback = asw_rollback::get();
        if (!rollback || rollback->MaxBackupFrame < 2) return false;

        rollback->CurrentBackupDataIndex = slot(rollback) - 1;
        orig_SaveBackup(rollback);
        return true;
    }

    bool load()
    {
        auto* rollback = asw_rollback::get();
        auto* engine = asw_engine::get();
        if (!rollback || !engine || rollback->MaxBackupFrame < 2) return false;

        const auto& backup = rollback->BackupData.GetData()[slot(rollback)];
        if (!backup.bSet) return false;

        // GameFrame restarts every round, so it can be behind the state being loaded. Nothing on
        // screen is older than the round in that case.
        const int now = engine->GameFrame;
        const int saved = backup.saved_game_frame();
        rollback_depth = std::max(1, now >= saved ? now - saved : now);

        // One slot behind index 0 is the last slot
        rollback->CurrentBackupDataIndex = 0;
        rollback->RollbackFrame = 1;
        rollback->TotalRollbackFrames = 0;
        orig_Rollback(rollback);
        rollback->RollbackFrame = 0;
        rollback->TotalRollbackFrames = 0;
        rollback_depth = 0;

        // Rollback sets aside everything spawned since the snapshot, for the same objects to pick
        // up again as the undone frames are simulated. The game discards what's left over after,
        // but only online. Here those frames never happen, and a pawn left pointing to an object
        // that no longer exists crashes the game the next time it's animated.
        orig_ClearRolledBackParticles(rollback);
        orig_ClearRolledBackPawns(rollback);

        freeze_frames = ModMenu::instance().loadDelayFrames();
        return true;
    }

    // Runs inside Rollback, once it has used RollbackFrame to pick a slot.
    //
    // From here on, the game uses RollbackFrame as the number of frames being undone, to find
    // the particles and pawns spawned since the snapshot. Left at 1, the ones spawned between saving
    // and loading would be kept and attached to whichever object now occupies their owner's slot.
    void preRollback()
    {
        if (rollback_depth <= 0) return;
        if (auto* rollback = asw_rollback::get()) rollback->RollbackFrame = rollback_depth;
    }

    void reset() { freeze_frames = 0; }
} save_state;

// Switches the keyboard to the player's battle bindings while they control a replay, which
// otherwise runs with the menu ones.
//
// The mapping is two things: a table translating keyboard keys to buttons, and a flag for which
// bindings to read those buttons with. Both have to match or buttons get mixed up. Rebuilding the
// table also releases every held key, so it has to be done once and not whenever the flag is off:
// the game flips just the flag on and off all the time to draw key icons.
class KeyMapping
{
    bool battle_table = false;
    int idle_frames = 0;

public:
    // Takes the buttons held on each pad. Which pad the keyboard or a controller ends up as depends
    // on what is connected, and only one of them is the main one, so all of them are read. Each
    // has its own bindings.
    RECFLG_ENUM convert(const uint32_t keys[PAD_ID_MAX])
    {
        idle_frames = 0;
        const bool flag = *is_battle_key_mapping;

        if (!battle_table)
        {
            battle_table = true;
            orig_SetKeyMappingToBattle(true, false);
        }
        else if (!flag) orig_SetKeyMappingToBattle(false, true);

        uint16_t result = 0;
        for (int pad = 0; pad < PAD_ID_MAX; pad++)
        {
            if (keys[pad]) result |= orig_GameKeyToRecFlag(static_cast<PAD_ID>(pad), static_cast<GAMEKEY_FLAG>(keys[pad]), false);
        }
        // Two devices can hold opposite directions
        if ((result & (RECFLG_flgU | RECFLG_flgD)) == (RECFLG_flgU | RECFLG_flgD)) result &= ~(RECFLG_flgU | RECFLG_flgD);
        if ((result & (RECFLG_flgL | RECFLG_flgR)) == (RECFLG_flgL | RECFLG_flgR)) result &= ~(RECFLG_flgL | RECFLG_flgR);

        if (!flag) orig_SetKeyMappingToMenu(false, true);
        return static_cast<RECFLG_ENUM>(result);
    }

    void restore()
    {
        if (!battle_table) return;
        battle_table = false;
        orig_SetKeyMappingToMenu(true, false);
    }

    void onSetToMenu(bool force, bool flag_only)
    {
        if (!flag_only && battle_table)
        {
            // Replays ask for the menu mapping every frame, which would normally do nothing
            if (!force) return;
            battle_table = false;
        }
        orig_SetKeyMappingToMenu(force, flag_only);
    }

    // Gives the pause menu its own bindings back, as the battle stops reading inputs during it
    void systemFrame(bool frozen_by_mod)
    {
        if (battle_table && !frozen_by_mod && ++idle_frames > 5) restore();
    }
} key_mapping;

class ReplayManager
{
    asw_inputs* analyzer{};
    ReplayHead replayHead[6]{};
    ReplayManager_Internal* manager{};

public:
    void setManager(ReplayManager_Internal* inManager)
    {
        manager = inManager;
    }

    bool isAnalyzerSame(const asw_inputs* in_analyzer) const
    {
        return analyzer == in_analyzer;
    }

    void restoreReplayHead() const
    {
        if (!game_state.checkModeReplay()) return;
        
        for (int i = 0; i < 6; i++)
        {
            manager->m_ReplayBuffer[i].m_ReadHead = replayHead[i];
        }
    }

    void rewindReplayHead() const
    {
        for (int i = 0; i < 6; i++)
        {
            auto& peer = manager->m_ReplayBuffer[i];
            if (const auto count = --peer.m_ReadHead.m_Count; count < 0x8CA0)
            {
                if (const auto cursor = peer.m_ReadHead.m_Count; peer.m_pBuffer[cursor] >> 16 < cursor)
                    peer.m_ReadHead.m_Count--;
            }
            peer.m_ReadHead.m_SolidPosition--;
        }
    }
    
    void saveBackup()
    {
        // Also hands control back to the replay
        reset();
        isTakeover = true;
        for (int i = 0; i < 6; i++)
        {
            replayHead[i] = manager->m_ReplayBuffer[i].m_ReadHead;
        }
    }

    static bool isMatchOver(const asw_engine* engine)
    {
        for (int i = 0; i < 2; i++)
        {
            const auto* player = engine->players[i].entity;
            if (!player) continue;
            switch (player->cur_cmn_action_id)
            {
            case ID_CmnActMatchWin:
            case ID_CmnActResultWin:
            case ID_CmnActResultLose:
                return true;
            default:
                break;
            }
        }
        return false;
    }

    void update()
    {
        auto* state = asw_state::get();
        auto* engine = asw_engine::get();
        if (!state || !engine) return;

        if (state->RoundCount != roundCount)
        {
            // Going back to an earlier round is a new match, such as "Replay Again"
            if (state->RoundCount < roundCount) reset();
            roundCount = state->RoundCount;
            engine->GameFrame = 0;
        }

        // Hand control back if takeover was turned off, or once the match is decided: inputs are
        // still read during the win pose, with the game's own menu for what to do next on top.
        if (!ModMenu::instance().takeoverEnabled() || isMatchOver(engine))
        {
            if (analyzer)
            {
                analyzer = nullptr;
                key_mapping.restore();
            }
            keybindings.resetButton(keybindings.TAKEOVER_P1_BUTTON);
            keybindings.resetButton(keybindings.TAKEOVER_P2_BUTTON);
        }

        if (keybindings.getButtonState(keybindings.TAKEOVER_P1_BUTTON))
        {
            keybindings.resetButton(keybindings.TAKEOVER_P1_BUTTON);
            analyzer = &engine->inputs[0];
        }

        if (keybindings.getButtonState(keybindings.TAKEOVER_P2_BUTTON))
        {
            keybindings.resetButton(keybindings.TAKEOVER_P2_BUTTON);
            analyzer = &engine->inputs[3];
        }

        if (keybindings.getButtonState(keybindings.TOGGLE_LOAD_BUTTON))
        {
            keybindings.resetButton(keybindings.TOGGLE_LOAD_BUTTON);
            if (isTakeover)
            {
                loadState = true;
            }
        }
    }

    // Loading a state can move between rounds, which shouldn't count as a new round starting
    void onStateLoaded()
    {
        if (const auto* state = asw_state::get()) roundCount = state->RoundCount;
        restoreReplayHead();
    }

    void reset()
    {
        key_mapping.restore();
        isTakeover = false;
        loadState = false;
        analyzer = nullptr;
    }

    bool isTakeover = false;
    bool loadState = false;
    int roundCount = -1;
} replay_manager;

class GAME_KeyControler
{
public:
    FIELD(0x78, uint32_t, m_PureKey);
};

class AASystemRED
{
public:
    ARRAY_FIELD(0x1F8, GAME_KeyControler*[4], m_BattleKey);
} * system_red;

class UeTracker
{
    Unreal::AActor* paused = nullptr;
    bool renderingHooked = false;
    const void** AHUD_vtable = nullptr;
    const void** ACamera_vtable = nullptr;

    void hookFuncs()
    {
        if (renderingHooked) return;
        renderingHooked = true;

        orig_AHUDPostRender = (funcAHUDPostRender_t)vtable_hook(AHUD_vtable, 214, reinterpret_cast<const void*>(&hook_AHUDPostRender));
        orig_ACamUpdateCamera = (funcACamUpdateCamera_t)vtable_hook(ACamera_vtable, 208, reinterpret_cast<const void*>(&hook_ACamUpdateCamera));
    }

    void findProp()
    {
        paused = (*UWorld::GWorld)->PersistentLevel->WorldSettings->PauserPlayerState;
    }

public:
    void setVtables(uintptr_t hud_lea, uintptr_t camera_lea)
    {
        AHUD_vtable = (const void**)get_rip_relative(hud_lea + 3);
        ACamera_vtable = (const void**)get_rip_relative(camera_lea + 3);
    }

    void reset()
    {
        paused = nullptr;
    }

    void setup()
    {
        reset();
        hookFuncs();
        findProp();
        return;
    }

    bool isUePaused()
    {
        return paused != nullptr;
    }
} tracker;

/* Hooks */

FrameBar the_bar;

void hook_MatchStart(AREDGameState_Battle* GameState)
{
    game_state.matchStarted = true;
    game_state.roundActive = false;
    pause_manager.reset();
    tracker.reset();
    save_state.reset();

    // This also runs between rounds, where the round count has already gone up. Keep control of
    // the player and the saved state then, they're only reset for a new match.
    const auto* state = asw_state::get();
    if (!state || state->RoundCount < 2) replay_manager.reset();
    
    DrawTool::instance().matchStart();
    
    orig_MatchStart(GameState);
}

void hook_AHUDPostRender(void* hud)
{
    if (!game_state.checkMode())
    {
        orig_AHUDPostRender(hud);
        return;
    }

    if (DrawTool::instance().update(hud))
    {
        auto& menu = ModMenu::instance();
        menu.draw();
        if (menu.hitboxEnabled()) drawAllBoxes();
        if (menu.barEnabled()) the_bar.draw();
    }

    orig_AHUDPostRender(hud);
}

void hook_ACamUpdateCamera(void* cam, float DeltaTime)
{
    if (!game_state.checkMode())
    {
        orig_ACamUpdateCamera(cam, DeltaTime);
        return;
    }

    orig_ACamUpdateCamera(cam, DeltaTime);
}

void hook_UpdateBattle(AREDGameState_Battle* GameState, float DeltaTime)
{
    if (!game_state.checkMode())
    {
        orig_UpdateBattle(GameState, DeltaTime);
        return;
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(ModMenu::instance().delayAmount()));

    pause_manager.checkPause();

    if (game_state.checkModeReplay()) replay_manager.update();

    ModMenu::instance().update(PressedKeys{
        keybindings.getButtonState(keybindings.TOGGLE_FRAMEBAR_BUTTON),
        keybindings.getButtonState(keybindings.TOGGLE_HITBOX_BUTTON),
        keybindings.getButtonState(keybindings.TOGGLE_MENU_BUTTON),
        keybindings.getButtonState(keybindings.MENU_UP_BUTTON),
        keybindings.getButtonState(keybindings.MENU_DOWN_BUTTON),
        keybindings.getButtonState(keybindings.MENU_RIGHT_BUTTON),
        keybindings.getButtonState(keybindings.MENU_LEFT_BUTTON)
    });
    keybindings.resetButtons();

    if (pause_manager.frozen()) return;

    if (save_state.freeze_frames > 0)
    {
        --save_state.freeze_frames;
        return;
    }

    game_state.checkRound();
    if (game_state.resetting)
    {
        the_bar.reset();
    }

    orig_UpdateBattle(GameState, DeltaTime);

    if (game_state.matchStarted)
    {
        game_state.matchStarted = false;
        tracker.setup();
    }

    if (!tracker.isUePaused() && game_state.roundActive)
    {
        the_bar.addFrame();
    }
}

void hook_UpdateBattleInput(asw_inputs* Analyzer, RECFLG_ENUM recFlag)
{
    if (!game_state.checkModeReplay() || !replay_manager.isAnalyzerSame(Analyzer))
    {
        orig_UpdateBattleInput(Analyzer, recFlag);
        return;
    }

    uint32_t keys[PAD_ID_MAX]{};
    bool has_pad = false;
    if (system_red)
    {
        for (int pad = 0; pad < PAD_ID_MAX; pad++)
        {
            if (const auto* controller = system_red->m_BattleKey[pad])
            {
                keys[pad] = controller->m_PureKey;
                has_pad = true;
            }
        }
    }
    if (!has_pad)
    {
        orig_UpdateBattleInput(Analyzer, recFlag);
        return;
    }

    orig_UpdateBattleInput(Analyzer, key_mapping.convert(keys));
}

void hook_UpdateSystem(uintptr_t System)
{
    orig_UpdateSystem(System);
    system_red = (AASystemRED*)System;
    key_mapping.systemFrame(save_state.freeze_frames > 0 || pause_manager.frozen());
}

void hook_SetKeyMappingToMenu(bool bForce, bool bFlagOnly)
{
    key_mapping.onSetToMenu(bForce, bFlagOnly);
}

void hook_UpdateReplay(BattleReplayManager* Manager)
{
    // Handles the replay viewer's own hotkeys, which overlap with attack buttons
    if (replay_manager.isAnalyzerSame(nullptr))
    {
        orig_UpdateReplay(Manager);
        return;
    }

    // Nothing else can unpause the replay if it was paused before taking over
    Manager->m_Paused = false;
    Manager->m_StepFrame = false;
}

void hook_PreRollback(asw_engine* Engine)
{
    save_state.preRollback();
    orig_PreRollback(Engine);
}

void hook_UpdateOnPreTick(AREDGameState_Battle* pThis, float DeltaSeconds)
{
    keybindings.checkBinds(false);

    if (game_state.checkMode())
    {
        const bool is_replay = game_state.checkModeReplay();

        if (!ModMenu::instance().saveStatesEnabled())
        {
            keybindings.resetButton(keybindings.TOGGLE_SAVE_BUTTON);
            keybindings.resetButton(keybindings.TOGGLE_LOAD_BUTTON);
            replay_manager.loadState = false;
        }

        if (keybindings.getButtonState(keybindings.TOGGLE_SAVE_BUTTON))
        {
            keybindings.resetButton(keybindings.TOGGLE_SAVE_BUTTON);
            if (save_state.save() && is_replay) replay_manager.saveBackup();
        }

        if (replay_manager.loadState
            || (!is_replay && keybindings.getButtonState(keybindings.TOGGLE_LOAD_BUTTON)))
        {
            keybindings.resetButton(keybindings.TOGGLE_LOAD_BUTTON);
            replay_manager.loadState = false;
            if (save_state.load()) replay_manager.onStateLoaded();
        }
    }
    else
    {
        // Don't let presses from menus or online matches carry over
        keybindings.resetButtons();
    }

    orig_UpdateOnPreTick(pThis, DeltaSeconds);
}

// Looks up functions by signature, noting which ones are missing instead of stopping at the first
class Resolver
{
    bool ok = true;

public:
    uintptr_t find(const CharType* name, const char* sig, const char* mask)
    {
        try
        {
            return sigscan::get().scan(sig, mask);
        }
        catch (const std::exception&)
        {
            Output::send<LogLevel::Error>(STR("[Strive Frame Data] Signature not found: {}\n"), name);
            ok = false;
            return 0;
        }
    }

    bool success() const { return ok; }
};

/* Mod Definition */
class StriveFrameData : public CppUserModBase
{
public:
    std::vector<std::unique_ptr<PLH::x64Detour>> detours;

    template <typename T>
    void hook(uintptr_t address, T callback, T* original)
    {
        auto detour = std::make_unique<PLH::x64Detour>(static_cast<uint64_t>(address),
                                                       reinterpret_cast<uint64_t>(callback),
                                                       reinterpret_cast<uint64_t*>(original));
        detour->hook();
        detours.push_back(std::move(detour));
    }

    StriveFrameData()
        : CppUserModBase()
    {
        ModName = STR("Strive Frame Data");
        ModVersion = STR("1.06");
        ModDescription = STR("A tool to display frame advantage.");
        ModAuthors = STR("pbozai, Sevoi");
        // Do not change this unless you want to target a UE4SS version
        // other than the one you're currently building with somehow.
        // ModIntendedSDKVersion = STR("2.6");

        Output::send<LogLevel::Verbose>(STR("Strive Frame Viewer Started\n"));
    }

    ~StriveFrameData() override
    {
    }

    auto on_update() -> void override
    {
    }

    auto on_unreal_init() -> void override
    {
        Program = &UE4SSProgram::get_program();

        // Find everything before hooking anything. A half initialized mod crashes once a match starts.
        Resolver resolver;
        const auto find = [&](auto... args) { return resolver.find(args...); };

        const auto UpdateBattle_Addr = find(STR("UpdateBattle"),
            "\x40\x53\x57\x41\x54\x41\x55\x48\x81\xEC\x88\x00\x00\x00",
            "xxxxxxxxxxxxxx");
        // https://github.com/TheLettuceClub/StriveSAMMI/blob/7292cc225bd4de2b389e92b227c1b2793609c4e1/GGSTSammi/src/dllmain.cpp#L435
        const auto MatchStart_Addr = find(STR("MatchStart"),
            "\x48\x89\x5c\x24\x10\x55\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57\x48\x8d\x6c\x24\xf0\x48\x81\xec\x10\x01\x00\x00\x0f\x29\xb4\x24",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
        const auto UpdateBattleInput_Addr = find(STR("UpdateBattleInput"),
            "\x0F\xB7\x41\x02\x44\x0F\xB7\xD2",
            "xxxxxxxx");
        const auto UpdateSystem_Addr = find(STR("UpdateSystem"),
            "\x48\x89\x5C\x24\x00\x48\x89\x74\x24\x00\x57\x48\x83\xEC\x00\x33\xDB\x48\x8B\xF1\x8B\xFB",
            "xxxx?xxxx?xxxx?xxxxxxx");
        const auto UpdateReplay_Addr = find(STR("UpdateReplay"),
            "\x40\x53\x41\x56\x48\x83\xEC\x68\x45\x32\xF6",
            "xxxxxxxxxxx");
        const auto UpdateOnPreTick_Addr = find(STR("UpdateOnPreTick"),
            "\xE8\x00\x00\x00\x00\x33\xED\xC6\x86",
            "x????xxxx");
        const auto PreRollback_Addr = find(STR("PreRollback"),
            "\x48\x89\x5C\x24\x18\x55\x41\x54\x41\x55\x41\x56\x41\x57\x48\x83\xEC\x20\x48\x8B\x05\x00\x00\x00\x00\x45\x33\xED\x48\x8B\xE9",
            "xxxxxxxxxxxxxxxxxxxxx????xxxxxx");
        const auto ClearRolledBackParticles_Addr = find(STR("ClearRolledBackParticles"),
            "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7C\x24\x18\x55\x41\x54\x41\x55\x41\x56\x41\x57\x48\x8D\x6C\x24\xC9\x48\x81\xEC\x90\x00\x00\x00\x45\x33\xE4\xC7\x45\xCB\x01\x00\x00\x00\x4C\x8D\x71\x48",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
        const auto ClearRolledBackPawns_Addr = find(STR("ClearRolledBackPawns"),
            "\x48\x89\x5C\x24\x08\x48\x89\x74\x24\x10\x48\x89\x7C\x24\x18\x4C\x89\x64\x24\x20\x55\x41\x56\x41\x57\x48\x8D\x6C\x24\xB9\x48\x81\xEC\x90\x00\x00\x00\x45\x33\xE4\xC7\x45\xDB\x01\x00\x00\x00\x4C\x8D\xB9\x38\x01\x00\x00",
            "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx");
        const auto GetGameMode_Addr = find(STR("GetGameMode"),
            "\x0F\xB6\x81\xF0\x02\x00\x00\xC3",
            "xxxxxxxx");
        const auto GameKeyToRecFlag_Addr = find(STR("GameKeyToRecFlag"),
            "\x89\x54\x24\x00\x89\x4C\x24\x00\x53\x55\x56\x57\x41\x54\x41\x55\x41\x56\x41\x57\x48\x83\xEC\x00\x8B\xFA",
            "xxx?xxx?xxxxxxxxxxxxxxx?xx");
        const auto SaveBackup_Addr = find(STR("SaveBackup"),
            "\x48\x89\x74\x24\x00\x57\x48\x83\xEC\x00\x8B\x41\x00\x48\x8B\xF9\xFF\xC0",
            "xxxx?xxxx?xx?xxxxx");
        const auto Rollback_Addr = find(STR("Rollback"),
            "\x48\x89\x5C\x24\x00\x48\x89\x6C\x24\x00\x41\x56\x48\x83\xEC\x00\x8B\x81",
            "xxxx?xxxx?xxxxx?xx");
        const auto GetReplayManager_Addr = find(STR("GetReplayManager"),
            "\x48\x8D\x05\x00\x00\x00\x00\xC3\xCC\xCC\xCC\xCC\xCC\xCC\xCC\xCC\x48\x63\xC1",
            "xxx????xxxxxxxxxxxx");
        const auto SetKeyMappingToBattle_Addr = find(STR("SetKeyMappingToBattle"),
            "\x48\x81\xEC\xC8\x00\x00\x00\x48\x8B\x05\x00\x00\x00\x00\x48\x33\xC4\x48\x89\x84\x24\x98\x00\x00\x00\x80\x3D\x00\x00\x00\x00\x00\x74",
            "xxxxxxxxxx????xxxxxxxxxxxxx????xx");
        const auto SetKeyMappingToMenu_Addr = find(STR("SetKeyMappingToMenu"),
            "\x48\x81\xEC\xB8\x00\x00\x00\x48\x8B\x05\x00\x00\x00\x00\x48\x33\xC4\x48\x89\x84\x24\x80\x00\x00\x00\x80\x3D\x00\x00\x00\x00\x00\x75",
            "xxxxxxxxxx????xxxxxxxxxxxxx????xx");
        const auto HUDVtable_Addr = find(STR("AHUD vtable"),
            "\x48\x8D\x05\x00\x00\x00\x00\xC6\x83\x18\x03", "xxx????xxxx");
        const auto CameraVtable_Addr = find(STR("APlayerCameraManager vtable"),
            "\x48\x8D\x05\x00\x00\x00\x00\x48\x89\x07\x48\x8D\x8F\x00\x00\x00\x00\xC7\x87\x00\x00\x00\x00\xFF\xFF\xFF\xFF",
            "xxx????xxxxxx????xx????xxxx");

        bool asw_ok = true;
        try
        {
            ASWInitFunctions();
        }
        catch (const std::exception&)
        {
            asw_ok = false;
        }

        if (!resolver.success() || !asw_ok)
        {
            Output::send<LogLevel::Error>(
                STR("[Strive Frame Data] This version of the game is not supported, the mod will stay disabled\n"));
            return;
        }

        orig_GetGameMode = reinterpret_cast<funcGetGameMode_t>(GetGameMode_Addr);
        orig_GameKeyToRecFlag = reinterpret_cast<funcGameKeyToRecFlag_t>(GameKeyToRecFlag_Addr);
        orig_SaveBackup = reinterpret_cast<funcSaveBackup_t>(SaveBackup_Addr);
        orig_Rollback = reinterpret_cast<funcRollback_t>(Rollback_Addr);
        orig_ClearRolledBackParticles = reinterpret_cast<funcClearRolledBack_t>(ClearRolledBackParticles_Addr);
        orig_ClearRolledBackPawns = reinterpret_cast<funcClearRolledBack_t>(ClearRolledBackPawns_Addr);
        orig_GetReplayManager = reinterpret_cast<funcGetReplayManager_t>(GetReplayManager_Addr);
        orig_SetKeyMappingToBattle = reinterpret_cast<funcSetKeyMapping_t>(SetKeyMappingToBattle_Addr);
        // cmp byte ptr [rip + offset], 0
        is_battle_key_mapping = reinterpret_cast<const bool*>(
            SetKeyMappingToBattle_Addr + 0x20 + *reinterpret_cast<const int32_t*>(SetKeyMappingToBattle_Addr + 0x1B));

        replay_manager.setManager(reinterpret_cast<ReplayManager_Internal*>(orig_GetReplayManager() - 0x8));
        tracker.setVtables(HUDVtable_Addr, CameraVtable_Addr);

        hook(UpdateBattle_Addr, &hook_UpdateBattle, &orig_UpdateBattle);
        hook(MatchStart_Addr, &hook_MatchStart, &orig_MatchStart);
        hook(UpdateBattleInput_Addr, &hook_UpdateBattleInput, &orig_UpdateBattleInput);
        hook(UpdateSystem_Addr, &hook_UpdateSystem, &orig_UpdateSystem);
        hook(UpdateReplay_Addr, &hook_UpdateReplay, &orig_UpdateReplay);
        hook(UpdateOnPreTick_Addr - 0x45, &hook_UpdateOnPreTick, &orig_UpdateOnPreTick);
        hook(PreRollback_Addr, &hook_PreRollback, &orig_PreRollback);
        hook(SetKeyMappingToMenu_Addr, &hook_SetKeyMappingToMenu, &orig_SetKeyMappingToMenu);

        //    bbscript::BBSInitializeFunctions();
        keybindings.loadButtons();
    }
};

extern "C" {
STRIVEFRAMEDATA_API CppUserModBase* start_mod()
{
    return new StriveFrameData();
}

STRIVEFRAMEDATA_API void uninstall_mod(CppUserModBase* mod)
{
    delete mod;
}
}
