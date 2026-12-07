/* Byte signatures in AceCombat8.exe, found with tools/re/mksig.py against the game build of 2026-11-02
 * (551,201,904 bytes). Each one must match exactly once in the game's code; mask 0 = wildcard (a rel32 or RIP
 * displacement). The VAs in the comments are that build's; docs/re/DEATHMATCH_NATIVE.md explains each function.
 *
 * A hook's prologue list ("lens") gives the instruction lengths the inline hook moves into its trampoline, at least
 * 14 bytes (the jump RVNG writes). A 'c' marks an E8 call whose rel32 the trampoline rewrites as an absolute call.
 * None of these prologues holds a RIP-relative operand or a jump target.
 * tools/re/sigcheck.py checks every kSig array here against the exe (each must match exactly once). */
#ifndef RVNG_SIGS_H
#define RVNG_SIGS_H
#include <stdint.h>

/* LiveWebAPI gate A (0x147926ce0). Its body has a twin elsewhere in the exe, so it is found through a call site
 * (0x1474e0e71: call gate A; test al, al; je ...) and the call's target is checked against kGateAHead. */
static const uint8_t kSigWebGateACall[23] = {
    0xE8, 0x6A, 0x5E, 0x44, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0x2C, 0x01, 0x00,
    0x00, 0x48, 0x89, 0x7C, 0x24, 0x60, 0x48, 0x8D, 0x4C, 0x24, 0x38,
};
static const uint8_t kSigWebGateACallMask[23] = {
    1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
/* mov [rsp+8], rbx | push rdi | sub rsp, 0x20 | cmp qword ptr [rcx+0x40], 0 | mov rdi, rcx */
static const uint8_t kGateAHead[18] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x40, 0x00, 0x48, 0x8B, 0xF9,
};
#define LENS_WEB_GATE_A "5,1,4,5"

/* LiveWebAPI gate B (0x147959480) */
static const uint8_t kSigWebGateB[27] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
    0x83, 0xEC, 0x20, 0x33, 0xDB, 0x48, 0x8B, 0xF9, 0x48, 0x39, 0x99, 0x08,
    0x01, 0x00, 0x00,
};
#define LENS_WEB_GATE_B "5,5,1,4"

/* SyncStartMatch's phaseIndex gate (0x1471c1050): push rbx | sub rsp, 0x50 | call ... | mov rcx, rax | mov rbx, rax |
 * call <mode type> | cmp al, 0xa */
static const uint8_t kSigPhaseGate[24] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x50, 0xE8, 0xC5, 0x43, 0xDF, 0xFC, 0x48,
    0x8B, 0xC8, 0x48, 0x8B, 0xD8, 0xE8, 0xBA, 0x8C, 0xD0, 0x00, 0x3C, 0x0A,
};
static const uint8_t kSigPhaseGateMask[24] = {
    1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1,
};
#define LENS_PHASE_GATE "2,4,c5,3"

/* ALiveOnlineGameMode SetState(gm, state): writes the state byte (GM+0x760), then tail-jumps to the state's Enter.
 * (Game update of 2026-12-01: the game mode grew by 8 bytes between +0x521 and +0x538, so the state byte moved from
 * +0x758 to +0x760 and +0x57c to +0x584; 0x1471d6e70 in that build, 0x1471c6020 before. Both displacements are
 * wildcarded: rvng_rt.c reads the state byte's offset back from the hit (GmLayoutRead) and moves the other game-mode
 * fields with it.) */
static const uint8_t kSigSetState[30] = {
    0x33, 0xC0, 0x88, 0x91, 0x60, 0x07, 0x00, 0x00, 0x48, 0x89, 0x81, 0x84,
    0x05, 0x00, 0x00, 0x80, 0xFA, 0x02, 0x75, 0x0A, 0x48, 0x8B, 0x01, 0x48,
    0xFF, 0xA0, 0x70, 0x0C, 0x00, 0x00,
};
static const uint8_t kSigSetStateMask[30] = {
    1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
#define SET_STATE_DISP 4                      /* the state byte's displacement (int32) in kSigSetState */
#define LENS_SET_STATE "2,6,7"

/* ALiveOnlineGameMode NextState(gm): increments the state byte, then calls SetState with the new state (seen in game,
 * 2026-11-18: every NextState logs a SetState(n) inside it). (2026-12-01 build: 0x1471d6fa0, the state byte +0x760;
 * before: 0x1471c6150, +0x758. Its displacement is wildcarded, as in kSigSetState.) */
static const uint8_t kSigNextState[27] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0xB9, 0x60, 0x07, 0x00, 0x00,
    0x14, 0x48, 0x8B, 0xD9, 0x0F, 0x84, 0xC2, 0x00, 0x00, 0x00, 0x48, 0x89,
    0x6C, 0x24, 0x30,
};
static const uint8_t kSigNextStateMask[27] = {
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1,
};
#define LENS_NEXT_STATE "2,4,7,3"

/* The menu transition that travels by UDM+0xf38 / +0xf3c (0x147570da0) */
static const uint8_t kSigTransition[37] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89,
    0x7C, 0x24, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x60, 0x48, 0x8B, 0xD9, 0x48, 0x8B,
    0x09,
};
#define LENS_TRANSITION "5,5,5"

/* ULiveMapChangeManager RequestChangeMap(mcm, const FSoftObjectPath*, FString* options, ...) (0x147901bf0) */
static const uint8_t kSigChangeMap[40] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x57, 0x41, 0x54, 0x41,
    0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x44, 0x8B, 0xA9,
    0x7C, 0x01, 0x00, 0x00,
};
#define LENS_CHANGE_MAP "5,5,5"

/* Send (0x1474a2190). Not hooked by the test logger: only read for the Strix client global it loads first
 * (mov rax, [rip+disp32] at +0x12; the global is fn + 0x19 + disp, 0x14e4c5818 in that build). */
static const uint8_t kSigSend[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
    0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x6F, 0x36, 0x02,
    0x07, 0x48, 0x8B, 0xF2, 0xBF, 0xFF, 0xFF, 0xFF, 0xFF,
};
static const uint8_t kSigSendMask[33] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1,
};
#define SEND_GLOBAL_DISP 0x15

/* InformationManager level-table lookup (0x14734d370): row (FLiveLevelTable*, MapReference at +0x48) for a MissionID,
 * or a static empty row when there is none (its lea at +0x6c: 48 8D 05 disp32). The transition's mission-by-ID branch
 * calls it with InformationManager = GI+0x878, then RequestChangeMap(GI+0x888, &row+0x48, empty FString), then
 * jumps to the NetworkManager prepare step. Not hooked: RVNG_TravelDM calls it. */
static const uint8_t kSigLevelRow[24] = {
    0x8B, 0x81, 0xD0, 0x00, 0x00, 0x00, 0x4C, 0x8B, 0xC9, 0x3B, 0x81, 0xFC,
    0x00, 0x00, 0x00, 0x74, 0x5B, 0x4C, 0x8B, 0x81, 0x08, 0x01, 0x00, 0x00,
};
#define LEVEL_ROW_DEFAULT_LEA 0x6C

/* ULiveNetworkManager prepare step (0x1474ae080, the transition's tail call): offline it clears NM+0x4d0 and runs the
 * MissionRoomMemberManager's bot preparation. Not hooked: RVNG_TravelDM calls it. */
static const uint8_t kSigNmPrepare[21] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57,
    0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0xD9,
};

/* D7, the boot login gate B refuses (docs/re/DEATHMATCH_NATIVE.md 9.2). At boot the main menu's Authenticate page
 * waits in SigninCheck for a platform light login: authenticator step 1 -> OnlineLightLogin -> task 7 ->
 * GeneralAPIController StartLogin (0x1479559e0), which stores the waiting callback at GAC+0xd8 and asks gate B; on
 * RVNG's false it returns and the callback never runs. FinishLogin(GAC, code) (0x1479638e0) is the game's own exit
 * that runs it; with code 1 (Failed) it reports ok = false, the ending the shipped game reaches on a network-down
 * boot. Not hooked: RVNG calls it from the game-thread watch. */
static const uint8_t kSigFinishLogin[18] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x48, 0x83, 0xEC, 0x30, 0x85, 0xD2,
    0x89, 0x91, 0x94, 0x01, 0x00, 0x00,
};
/* StartLogin's gate-B call (0x147955aa1: ...; lea rax, [rip+x]; mov [r14+0x20], rax; call gate B; test al, al).
 * The call returns to hit + 0x17 (0x147955ab8); its target is checked against gate B. */
static const uint8_t kSigStartLoginGate[25] = {
    0x41, 0x89, 0x46, 0x1C, 0x48, 0x8B, 0xCF, 0x48, 0x8D, 0x05, 0x00, 0x00,
    0x00, 0x00, 0x49, 0x89, 0x46, 0x20, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x84,
    0xC0,
};
static const uint8_t kSigStartLoginGateMask[25] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1,
};
#define START_LOGIN_GATE_CALL 0x12
#define START_LOGIN_GATE_RET  0x17
/* The task-7 lambda builds the callback StartLogin keeps (0x147921939; its lea at +0xd loads vtable 0x14cbb7968:
 * the vtable is hit + 0x14 + disp32 at hit + 0x10). Only a callback with this vtable is ended by D7. */
static const uint8_t kSigTask7CbLea[20] = {
    0xF2, 0x0F, 0x10, 0x4C, 0x24, 0x40, 0x48, 0x8B, 0xCD, 0x48, 0x89, 0x46,
    0x10, 0x48, 0x8D, 0x05, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigTask7CbLeaMask[20] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define TASK7_CB_DISP 0x10
/* The startup part manager's login callback (path A, 0x1477f6485: lea rax, vtable 0x14cb68558). D7 never ends it (its
 * false branch travels back to the title); only logged. */
static const uint8_t kSigPathACbLea[17] = {
    0x48, 0x8D, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x89, 0x03, 0x48, 0x89,
    0x6B, 0x18, 0x8B, 0x56, 0x0C,
};
static const uint8_t kSigPathACbLeaMask[17] = {
    1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
#define PATH_A_CB_DISP 0x3

/* Test 6, factions (docs/re/DEATHMATCH_NATIVE.md 6.3 step 4 and 9.3). NM+0x4d0 is a TMap<FString userId, {u8 faction;
 * FString name; i32 number}>. These find the game's own map functions through call sites (each matches once):
 * the online faction builder's FindOrAdd call (0x1474b60c1: E8 at +0x0A = FCrc::Strihash 0x1416e0640, E8 at +0x18 =
 * FindOrAddImpl 0x1474bc580), the map's lookup 0x1474b6700 (E8 at +0xF1 = FString operator= 0x1416e0b60, the game's
 * own allocating copy) and the DM faction assigner 0x1471e0230 (E8 at +0x32 = GetWorld 0x143fb5420, E8 at +0x4A9 =
 * the online world subsystem 0x147208fc0, used only to log the planes and start points). */
static const uint8_t kSigFactionFindOrAddCall[29] = {
    0x48, 0x8D, 0x15, 0x00, 0x00, 0x00, 0x00, 0x41, 0x8B, 0xCC, 0xE8, 0x00,
    0x00, 0x00, 0x00, 0x4C, 0x8D, 0x45, 0x28, 0x8B, 0xD0, 0x48, 0x8B, 0xCE,
    0xE8, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigFactionFindOrAddCallMask[29] = {
    1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define FAC_CALL_STRIHASH  0x0A
#define FAC_CALL_FINDORADD 0x18
static const uint8_t kSigFactionLookup[32] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x83, 0xEC, 0x20, 0x44, 0x8B, 0x72, 0x08,
};
#define FAC_LOOKUP_FSTR_ASSIGN 0xF1
static const uint8_t kSigDmFactionAssigner[55] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89,
    0x7C, 0x24, 0x20, 0x55, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8D, 0x6C, 0x24, 0xE0, 0x48, 0x81, 0xEC, 0x20, 0x01, 0x00, 0x00,
    0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x33, 0xC4, 0x48, 0x89,
    0x45, 0x10, 0xE8, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigDmFactionAssignerMask[55] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define FAC_ASSIGN_GETWORLD 0x32
#define FAC_ASSIGN_WORLDSUB 0x4A9

/* Test 3, the opponent's copy through the game's own remote spawn (docs/re/DEATHMATCH_NATIVE.md 6.3 step 3, 9.4).
 * SetConfirmed 0x1474b2310(NM, const FChronicleMatchmakerConfirmedResult*) fills NM+0x3d8 / NM+0x410; the MRMM's
 * confirm handler 0x14748e610 is only an anchor for TerminateAircraftSelector (E8 at +0x24, 0x14748d870) and the
 * selector build (E8 at +0x54, 0x147490bc0, both (MRMM)); FillFromUdm 0x147491460(MRMM, const FString* userId, u8)
 * copies the UDM airset into a selector; TArray<int32> operator= 0x1416d9f10 through its call site 0x1471b8ed7 (E8 at
 * +0xB); NM ResetMatchedInfo 0x1474b1af0(NM, u8 kind) is the cleanup; the remote spawn 0x1471b84f0(GM, slot, class)
 * gets a log-only pass-through hook. */
static const uint8_t kSigSetConfirmed[40] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48,
    0x8D, 0x6C, 0x24, 0x80, 0x48, 0x81, 0xEC, 0x80, 0x01, 0x00, 0x00, 0x48,
    0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x45,
    0x70, 0x0F, 0x57, 0xC0,
};
static const uint8_t kSigSetConfirmedMask[40] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
static const uint8_t kSigMrmmConfirm[28] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x01, 0x0F, 0xB6, 0xFA, 0x48, 0x8B, 0xD9, 0xFF, 0x90, 0x88, 0x01, 0x00,
    0x00, 0x48, 0x8B, 0xCB,
};
#define MRMM_CONFIRM_TERMINATE 0x24
#define MRMM_CONFIRM_BUILD     0x54
static const uint8_t kSigFillFromUdm[31] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89,
    0x74, 0x24, 0x20, 0x57, 0x41, 0x54, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x20,
    0x8B, 0x42, 0x08, 0x48, 0x8D, 0x69, 0x40,
};
static const uint8_t kSigRemoteSpawn[41] = {
    0x4C, 0x8B, 0xDC, 0x55, 0x49, 0x8D, 0xAB, 0xF8, 0xFD, 0xFF, 0xFF, 0x48,
    0x81, 0xEC, 0x00, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x00, 0x00, 0x00,
    0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x85, 0xC0, 0x01, 0x00, 0x00, 0x49,
    0x89, 0x5B, 0x20,
};
static const uint8_t kSigRemoteSpawnMask[41] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
#define LENS_REMOTE_SPAWN "3,1,7,7"
static const uint8_t kSigTArrCopyCall[16] = {
    0x48, 0x8D, 0x8E, 0xB8, 0x0F, 0x00, 0x00, 0x48, 0x8D, 0x55, 0xB0, 0xE8, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigTArrCopyCallMask[16] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0 };
#define TARR_COPY_CALL 0x0B
/* ResetMatchedInfo's prologue differs in memory from the file (0 matches in game, 2026-11-19 00:41), so it is found
 * through the session teardown's call (0x147eca7ea: mov [rbx+0x720], bp; call ...; mov dl, -1; mov rcx, rbx; call
 * ResetMatchedInfo): its E8 at +0x11. */
static const uint8_t kSigNmResetCall[22] = {
    0x66, 0x89, 0xAB, 0x20, 0x07, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x00,
    0xB2, 0xFF, 0x48, 0x8B, 0xCB, 0xE8, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigNmResetCallMask[22] = {
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define NM_RESET_CALL 0x11

/* Test 4, the one-PC loopback mirror (docs/re/DEATHMATCH_NATIVE.md 9.5): the local plane's Physics messages are taken
 * at Send (replaced, D1), serialized and deserialized with the game's own MessagePack code, re-keyed to the opponent's
 * copy and injected through the game's router, so the copy flies the local plane's path.
 * - The encode anchor is the game's channel (0x14a3f5d3c: mov ecx, 0x28; call alloc; ... mov edx, 0x800; call
 *   MsCtor): E8 at +0x1C = MsCtor 0x14a402db0(ms, cap), +0x4F = EncInit 0x14a403250(enc), +0x94 = Serialize
 *   0x14a3b13f0(&err, &enc, metaclass, obj) -> al.
 * - The decode anchor is its receive path (0x14a3f3816): E8 at +0x17 = DecCtor 0x14a404570(dec).
 * - DeserSp 0x1453bb4d0(_, dec, &sp) decodes into a new shared_ptr {obj, ctl}.
 * - Router 0x1474ef630(StrixManager, &sender, &sp) delivers a message to the object registered under its key.
 * - The slot pump 0x1474efd50(StrixManager) (the GameInstance ticker's, every frame) gets a pre/post hook. */
static const uint8_t kSigEncAnchor[33] = {
    0xB9, 0x28, 0x00, 0x00, 0x00, 0xE8, 0x00, 0x00, 0x00, 0x00, 0x48, 0x89,
    0x44, 0x24, 0x30, 0x48, 0x85, 0xC0, 0x74, 0x10, 0xBA, 0x00, 0x08, 0x00,
    0x00, 0x48, 0x8B, 0xC8, 0xE8, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigEncAnchorMask[33] = {
    1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define ENC_MSCTOR    0x1C
#define ENC_INIT      0x4F
#define ENC_SERIALIZE 0x94
static const uint8_t kSigDecAnchor[28] = {
    0x4C, 0x8B, 0xE0, 0x8B, 0x4C, 0x24, 0x24, 0x48, 0x3B, 0xC1, 0x0F, 0x82,
    0x00, 0x00, 0x00, 0x00, 0x48, 0x8D, 0x8D, 0xA8, 0x02, 0x00, 0x00, 0xE8,
    0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigDecAnchorMask[28] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0,
};
#define DEC_CTOR 0x17
static const uint8_t kSigDeserSp[22] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x49, 0x8B,
    0xF8, 0x48, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigRouter[20] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x83, 0xEC, 0x50, 0x48, 0x8B, 0x01,
};
static const uint8_t kSigPump[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57,
    0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC, 0x90, 0x00,
    0x00, 0x00, 0x48, 0x8D, 0xB1, 0xE0, 0x02, 0x00, 0x00,
};
#define LENS_PUMP "5,5,1,1,2,5"
#define LENS_SEND "5,5,1,7"
/* ALivePlayerPlane vf+0xc60 (create the network object) and vf+0xc68 (register it); vf+0xc68 + 0x45 is a jmp to the
 * Physics fill 0x1474c4380(N, plane+0x2268) (role != 2). Checked byte for byte before use. */
static const uint8_t kPlaneC60Head[9]  = { 0x40, 0x57, 0x48, 0x81, 0xEC, 0xC0, 0x00, 0x00, 0x00 };
static const uint8_t kPlaneC68Head[16] = { 0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x89, 0xD0, 0x0E, 0x00, 0x00 };
static const uint8_t kPlaneC68Tail[6]  = { 0x48, 0x83, 0xC4, 0x20, 0x5B, 0xE9 };   /* at vf+0xc68 + 0x40 */

/* The main-menu row "COMPETITIVE 1V1" (Scripts/rvng_menu.lua repurposes the ONLINE row: its StringArgs "RVNG_1v1", its
 * texts RVNG_Menu_Title / RVNG_Menu_Help). Found the way Survival Mode finds its own row's hooks (the user's other mod):
 * - kSigMenuBase: slot 0xE0 of the menu page vtables; kSigMainDecide: the main menu's decide (slot 0xEF, 0x147b5a380).
 *   (Game update of 2026-12-01: a virtual was added to the menu widgets' base class below these slots, so every menu
 *   slot moved up by one: 0xDF -> 0xE0, 0xEE -> 0xEF, ... The decide's `call [rax+0x7a8]` (the selected command, slot
 *   0xF5; 0x7a0 before) is wildcarded below and rvng_rt.c reads it back (VtShiftRead): g_vtShift is how far the slots
 *   are from that build's, so a later move of the same kind is followed without a new runtime. Survival Mode's runtime
 *   found the same move the same day.)
 *   RVNG swaps that vtable slot, so a press on its row is taken and every other press goes on down the chain.
 * - kSigText: the game's text lookup by key (15-byte prologue: mov r11, rsp; 3 x mov [r11+n], reg), hooked inline for
 *   RVNG_ keys. When another mod (Survival) hooked it first, its prologue is a 14-byte jump + NOP followed by
 *   kSigTextTail, and RVNG chains on top of that. */
static const uint8_t kSigMenuBase[24] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48,
    0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49, 0x20, 0x48, 0x8B,
};
static const uint8_t kSigMainDecide[48] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x8D, 0x6C, 0x24, 0xC9, 0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x33, 0xC4, 0x48, 0x89,
    0x45, 0x27, 0x48, 0x8B, 0x01, 0x4C, 0x8B, 0xF1, 0xFF, 0x90, 0xA8, 0x07,
};
static const uint8_t kSigMainDecideMask[48] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0,
};
#define MAIN_DECIDE_SEL_CALL 44   /* call [rax+disp32] (FF 90): the selected-command getter, VF_SELECTED_CMD * 8 */
/* (2026-11-02: the cookie load's displacement wildcarded; 2026-12-01: the selected-command call's displacement too (bytes
 * 46-47: 0x7a0, then 0x7a8)). The menu slots below are those of the build of 2026-12-01; g_vtShift (rvng_rt.c) adds any
 * later move, read from that call (-1 on the builds before it). */
extern int32_t g_vtShift;
#define VT_BASE_SLOT    (0xE0 + g_vtShift)
#define VT_DECIDE_SLOT  (0xEF + g_vtShift)
#define VT_NEXT_SLOT    (0x112 + g_vtShift)
/* B / Esc: the menu base's cancel input (slot 0xE1, 0x147a939d0) ends in jmp [rax+0x780], slot 0xF0, the cancel itself, as
 * its confirm input (0xE0) ends in the decide (0xEF). 51 of the 106 menu page vtables override the cancel (a page's goes
 * back a page and answers handled); the main menu keeps the base's "not handled" (0x1416ba140: xor al, al; ret) (menu RE
 * 2026-11-19, slots as of 2026-12-01) */
#define VT_CANCEL_INPUT_SLOT (0xE1 + g_vtShift)
#define VT_CANCEL_SLOT       (0xF0 + g_vtShift)
/* ...but the menu's tick runs that cancel input only when slot 0xE6 ("can cancel") answers yes, and the main menu's is
 * the base's "no", so on the main menu the cancel path never runs. While a page is up RVNG answers yes there too; then
 * the tick runs it as on any page: the cancel input (pressed this frame, or the menu's pending-cancel byte,
 * cmp byte [rbx+0x6c4], 0 in the cancel input), the cancel, the row notification, the menu's cancel event and its sound,
 * as the confirm path does after a decide */
#define VT_CAN_CANCEL_SLOT   (0xE6 + g_vtShift)
/* jmp qword ptr [rax + VT_CANCEL_SLOT * 8]: FF A0 disp32, the displacement filled in by CancelJmpOf */
#define VF_SELECTED_CMD (0xF5 + g_vtShift)     /* widget -> the selected command row */
/* The menu's own SetSelectedIndex (0x147a7ab50; bool (widget, int16 index)): clamps to the row count, moves the highlight
 * and refreshes, as the game's mouse hover does (0x147a7978f). RVNG's pages put the cursor on their first row with it.
 * push rbx | sub rsp,20h | mov rbx,rcx | movsx ecx, word [rcx+idx] | movzx eax, word [rbx+count] | cmp dx,ax | cmovl ax,dx |
 * mov word [rbx+idx], ax | cmp cx,ax (the offsets masked; menu RE 2026-11-19) */
static const uint8_t kSigSetCmdIndex[40] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x0F, 0xBF, 0x89,
    0x00, 0x00, 0x00, 0x00, 0x0F, 0xB7, 0x83, 0x00, 0x00, 0x00, 0x00, 0x66,
    0x3B, 0xD0, 0x66, 0x0F, 0x4C, 0xC2, 0x66, 0x89, 0x83, 0x00, 0x00, 0x00,
    0x00, 0x66, 0x3B, 0xC8,
};
static const uint8_t kSigSetCmdIndexMask[40] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 0, 0, 0, 0, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1,
};
/* The menu tick's mouse-hover sync (0x147a79766): in mouse mode, when the hovered row (int16, +0x6d8) differs from the
 * selected one (+0x688), the game selects the hovered row. RVNG's cursor moves set both (the offsets are read from here):
 * movzx eax, word [rdi+hover] | test ax,ax | js | cmp ax, word [rdi+sel] | je | mov dl,6 | mov rcx,rdi */
static const uint8_t kSigMenuHover[26] = {
    0x0F, 0xB7, 0x87, 0x00, 0x00, 0x00, 0x00, 0x66, 0x85, 0xC0, 0x78, 0x00, 0x66, 0x3B, 0x87, 0x00,
    0x00, 0x00, 0x00, 0x74, 0x00, 0xB2, 0x06, 0x48, 0x8B, 0xCF,
};
static const uint8_t kSigMenuHoverMask[26] = {
    1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0, 0, 1, 0, 1, 1, 1, 1, 1,
};
#define MENU_HOVER_OFF 3
#define MENU_HOVER_SEL 15
#define VF_SELECTED_IDX (0xF4 + g_vtShift)     /* widget -> the selected row's index: movzx eax, word [rcx+<off>]; ret
                                  * (0x146e8a120 in the build of 2026-12-01; the index is an int16 at +0x688, 0 = the top
                                  * visible row; menu RE 2026-11-19) */
#define CMD_STRING_ARGS 0x130    /* FString StringArgs in the command row */
static const uint8_t kSigText[42] = {
    0x4C, 0x8B, 0xDC, 0x49, 0x89, 0x5B, 0x08, 0x49, 0x89, 0x6B, 0x10, 0x49,
    0x89, 0x73, 0x18, 0x49, 0x89, 0x7B, 0x20, 0x41, 0x54, 0x41, 0x56, 0x41,
    0x57, 0x48, 0x83, 0xEC, 0x30, 0x84, 0xD2, 0xB8, 0x50, 0x00, 0x00, 0x00,
    0x41, 0xBE, 0xA0, 0x00, 0x00, 0x00,
};
static const uint8_t kSigTextTail[24] = {
    0x49, 0x8B, 0xF9, 0x44, 0x0F, 0x44, 0xF0, 0x4D, 0x8B, 0xF8, 0x4C, 0x03,
    0xF1, 0x41, 0x8B, 0x46, 0x34, 0x41, 0x39, 0x46, 0x08, 0x0F, 0x84, 0x15,
};
#define LENS_TEXT         "3,4,4,4"
#define LENS_TEXT_CHAINED "14,1"

/* Test 7 on one PC (docs/re/DEATHMATCH_NATIVE.md 9.6): TotalScore 0x147d19600(plane) -> float, the proof the score
 * function ran for the attacker. (TakeDamage is the plane vtable's slot 0xa38, respawn slot 0xbf8: no signature.) */
static const uint8_t kSigTotalScore[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57,
    0x41, 0x56, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC, 0x90, 0x00,
    0x00, 0x00, 0x48, 0x8D, 0xB1, 0x08, 0x0E, 0x00, 0x00,
};

/* Test 7b (DAMAGE_PATH.md B, the host half): the DamageClient handler 0x1474aaae0; its E8 at +0x34 is the DamageClient
 * metaclass getter 0x1452b4150 (the message's Create is that metaclass's vtable slot 3). */
static const uint8_t kSigDCHandler[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x4C, 0x89, 0x74, 0x24, 0x20, 0x41, 0x57, 0x48, 0x83,
    0xEC, 0x40, 0x48, 0x8B, 0x42, 0x08, 0x4C, 0x8B, 0xF2,
};
#define DC_HANDLER_GETTER 0x34

/* D3 / D4, the guest's half of the referee (docs/re/DAMAGE_PATH.md B):
 * - AuthoritativeApply 0x147d104a0(victim, FLiveDamageInfo by value) gets a detour on the guest; TakeDamage's local branch
 *   is the call at kSigTdLocalAuthCall + 0x14, returning to + 0x19 (0x147d103e6);
 * - the score function 0x147d10f70(victim, float, attacker, u8, u8) returns at once on the guest (D4);
 * - the FLiveDamageInfo destructor 0x147053630 is the jmp at kSigAaDtorTail + 0x1b (the callee owns the info). */
static const uint8_t kSigAuthApply[17] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x50, 0x10, 0x48, 0x89, 0x48, 0x08, 0x55, 0x53, 0x56, 0x57, 0x41, 0x56,
};
#define LENS_AUTH_APPLY "3,4,4,1,1,1,1"
static const uint8_t kSigTdLocalAuthCall[30] = {
    0x48, 0x8D, 0x54, 0x24, 0x40, 0x48, 0x8D, 0x4D, 0xD0, 0xE8, 0x00, 0x00,
    0x00, 0x00, 0x48, 0x8B, 0xD0, 0x48, 0x8B, 0xCF, 0xE8, 0x00, 0x00, 0x00,
    0x00, 0x80, 0x7C, 0x24, 0x60, 0x00,
};
static const uint8_t kSigTdLocalAuthCallMask[30] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1,
};
#define TD_LOCAL_AUTH_CALL 0x14
#define TD_LOCAL_AUTH_RET  0x19
static const uint8_t kSigScoreFn[29] = {
    0x4C, 0x8B, 0xDC, 0x55, 0x49, 0x8D, 0x6B, 0x98, 0x48, 0x81, 0xEC, 0x60,
    0x01, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x33,
    0xC4, 0x48, 0x89, 0x45, 0x00,
};
static const uint8_t kSigScoreFnMask[29] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1,
};
#define LENS_SCORE_FN "3,1,4,7"
static const uint8_t kSigAaDtorTail[19] = {
    0x49, 0x8B, 0xCE, 0x44, 0x0F, 0x28, 0x84, 0x24, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x81, 0xC4, 0xE8, 0x00, 0x00, 0x00,
};
#define AA_DTOR_JMP 0x1b

/* The host's ScoreUpdate (DEATHMATCH_NATIVE.md 6.6): the ScoreUpdate handler 0x1474abca0 (its E8 at +0x33 is the
 * ScoreUpdate metaclass getter 0x1452b2cd0; its lea at +0x101 loads the ScoreData element vtable 0x14bfd7bf0). The
 * message: +0x20 TArray of ScoreData (stride 0x10: vtable, u8 type +8, i32 value +0xc); the handler hands {type, value}
 * pairs to the plane's SetScore (vf+0xc18). */
static const uint8_t kSigScoreUpdateHandler[51] = {
    0x40, 0x53, 0x55, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x42, 0x08, 0x48,
    0x89, 0xBC, 0x24, 0x80, 0x00, 0x00, 0x00, 0x4C, 0x89, 0x74, 0x24, 0x48,
    0x4C, 0x8B, 0xF2, 0x4C, 0x89, 0x7C, 0x24, 0x40, 0x4C, 0x8B, 0xF9, 0x48,
    0x85, 0xC0, 0x74, 0x04, 0xF0, 0xFF, 0x40, 0x08, 0x48, 0x8B, 0x1A, 0x48,
    0x8B, 0x7A, 0x08,
};
#define SU_HANDLER_GETTER 0x33
#define SU_HANDLER_ELEM_LEA 0x101

/* D8, the game's own cheat reports (DEATHMATCH_NATIVE.md 9.9): ReportCheat 0x1474b8bb0(NM, i32 network id, u8 cheat
 * type, ptr). It returns nothing its 9 callers use, takes no reference from them, and (1) sends a Cheat message,
 * (2) votes through the NetworkCheatManager, (3) online only, records the type for the match-end web report.
 * mov [rsp+10h],rbx; mov [rsp+18h],rbp; push rsi; push rdi; push r12; push r14; push r15; sub rsp,50h; mov r14,[rcx+4C0h]
 * (unique in the 2026-11-02 exe, no wildcards). */
static const uint8_t kSigReportCheat[29] = {
    0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57,
    0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x50, 0x4C, 0x8B,
    0xB1, 0xC0, 0x04, 0x00, 0x00,
};
#define LENS_REPORT_CHEAT "5,5,1,1,2,2"

/* The Physics fill (0x1474c4380), for the game's synced clock (D1_FILTER.md finding 5): its calls at +0x61 (the clock
 * singleton) and +0x69 (now()). Found at start, so the two-PC link can align the guest's clock at the start gate.
 * mov rax,rsp | mov [rax+8],rbx | push rbp | push rsi | push rdi | push r12 | push r13 | push r14 | push r15 | sub rsp,1A0h */
static const uint8_t kSigPhysFill[25] = {
    0x48, 0x8B, 0xC4, 0x48, 0x89, 0x58, 0x08, 0x55, 0x56, 0x57, 0x41, 0x54,
    0x41, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x81, 0xEC, 0xA0, 0x01, 0x00,
    0x00,
};
#define PHYS_FILL_CLOCK_OBJ 0x61
#define PHYS_FILL_CLOCK_NOW 0x69

/* ---- D9, the network wall (docs/re/ONLINE_UI.md 5, DEATHMATCH_NATIVE.md 9.10) ------------------------------------- */

/* The LiveWebAPI queue's element Start (0x148088980; uint32 Start(elem, double now in xmm1)). Every queued LiveWebAPI
 * request (all 111 endpoints, behind a gate or not) is built and sent from here. 4 = "no request": the queue processor
 * drops the element with no callback, dialog or retry. Element: +0x10 FString name, +0x20 int type, +0x28 the HTTP
 * request, +0x38 started, +0x39 done.
 * mov [rsp+20h],rsi | push rdi | sub rsp,30h | xor esi,esi | movsd [rcx+40h],xmm1 | mov rdi,rcx | cmp [rcx+8],esi */
static const uint8_t kSigLwaStart[23] = {
    0x48, 0x89, 0x74, 0x24, 0x20, 0x57, 0x48, 0x83, 0xEC, 0x30, 0x33, 0xF6,
    0xF2, 0x0F, 0x11, 0x49, 0x40, 0x48, 0x8B, 0xF9, 0x39, 0x71, 0x08,
};
#define LENS_LWA_START "5,1,4,2,5"
#define LWA_ELEM_NAME    0x10
#define LWA_ELEM_TYPE    0x20
#define LWA_ELEM_STARTED 0x38
#define LWA_ELEM_DONE    0x39
#define LWA_NO_REQUEST   4

/* ULiveWebAPI::AddRequest (0x147f82d00; elem* (lwa, sender, const FString* name, int flag)): the queue's enqueue, for
 * the test logger only (it calls the game's own and logs the name).
 * mov [rsp+8],rbx | mov [rsp+10h],rbp | mov [rsp+18h],rsi | mov [rsp+20h],rdi | push r14 | sub rsp,40h | mov rbx,rcx |
 * movaps [rsp+30h],xmm6 */
static const uint8_t kSigLwaAddRequest[34] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89,
    0x74, 0x24, 0x18, 0x48, 0x89, 0x7C, 0x24, 0x20, 0x41, 0x56, 0x48, 0x83,
    0xEC, 0x40, 0x48, 0x8B, 0xD9, 0x0F, 0x29, 0x74, 0x24, 0x30,
};
#define LENS_LWA_ADD "5,5,5"

/* Cosmos (UWebApiConnect) SendRequest (0x145449cc0; bool (self, const FString* url, const TArray* msgpack body)): the
 * one sender of all 20 Cosmos web APIs (SysGetEnv, UserAuth, UserLogin, SysKpi, NG-word checks, purchases, Bnid). 0 is
 * its callers' own "not sent" answer.
 * mov [rsp+8],rbx | mov [rsp+10h],rsi | mov [rsp+18h],rdi | push rbp | push r14 | push r15 | mov rbp,rsp |
 * sub rsp,70h | mov rsi,rdx | mov r14,rcx */
static const uint8_t kSigCosmosSend[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x48, 0x89,
    0x7C, 0x24, 0x18, 0x55, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8B, 0xEC, 0x48,
    0x83, 0xEC, 0x70, 0x48, 0x8B, 0xF2, 0x4C, 0x8B, 0xF1,
};
#define LENS_COSMOS_SEND "5,5,5"

/* FCurlHttpRequest::ProcessRequest (0x141ef0c50; bool (this)), vtable slot 26: the one place every engine HTTP
 * request (libcurl, the build's only HTTP library) starts. Its PreProcess fails a request whose URL (FString at +0x268)
 * is empty, through the engine's own FinishRequestNotInHttpManager (a failure callback), before anything is queued.
 * mov [rsp+18h],rbp | push rsi | push rdi | push r14 | sub rsp,40h | lea rdi,[rcx+200h] */
static const uint8_t kSigCurlProcess[20] = {
    0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC,
    0x40, 0x48, 0x8D, 0xB9, 0x00, 0x02, 0x00, 0x00,
};
#define LENS_CURL_PROCESS "5,1,1,2,4,7"
#define CURL_URL          0x268
#define CURL_VT_PROCESS   26

/* libwebsockets lws_client_connect_via_info (0x14a38cba0; struct lws* (const info*)): every WebSocket client connect.
 * Its only caller (the UE WebSockets module, used by Chronicle's matchmaker) takes its "Could not initialize
 * connection" path on NULL. info: +0x08 address (char*), +0x10 port, +0x18 path (char*).
 * mov [rsp+10h],rsi | push rdi | sub rsp,20h | mov rsi,[rcx+30h] | mov rdi,rcx */
static const uint8_t kSigLwsConnect[17] = {
    0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B,
    0x71, 0x30, 0x48, 0x8B, 0xF9,
};
#define LENS_LWS_CONNECT "5,1,4,4"
#define LWS_INFO_ADDRESS 0x08
#define LWS_INFO_PORT    0x10
#define LWS_INFO_PATH    0x18

/* The game's Strix start (0x1474ec7e0; void (StrixManager, GI+0x910)): sets up the Strix client and its master
 * server. Only the online lobby part's task calls it; it ignores the result.
 * push rbp | push rsi | lea rbp,[rsp-1C8h] | sub rsp,2C8h | mov rax,[rip+cookie] | xor rax,rsp | mov [rbp+1A0h],rax */
static const uint8_t kSigStrixInit[35] = {
    0x40, 0x55, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0x38, 0xFE, 0xFF, 0xFF, 0x48,
    0x81, 0xEC, 0xC8, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x07, 0xA4, 0x72,
    0x06, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x85, 0xA0, 0x01, 0x00, 0x00,
};
static const uint8_t kSigStrixInitMask[35] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
};
#define LENS_STRIX_INIT "2,1,8,7"

/* The game's Strix Messenger set-up (0x1474f0200; void (messenger, GI+0x920)): makes the Messenger client (+0xf8).
 * Without one, its connect (0x1474f0740) returns at once.
 * push rbp | push rbx | mov rbp,rsp | sub rsp,38h | cmp qword ptr [rcx+0F8h],0 */
static const uint8_t kSigMessengerInit[18] = {
    0x40, 0x55, 0x53, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x38, 0x48, 0x83,
    0xB9, 0xF8, 0x00, 0x00, 0x00, 0x00,
};
#define LENS_MESSENGER_INIT "2,1,3,4,8"

/* The other LiveWebAPI gates (D9's half of D5). Each caches GI+0x970 in its controller and answers whether the
 * controller's web API is set up; false is the "skip" its callers already have. Two templates have byte-identical
 * copies, so those copies are found through a call site (the call's target is then checked against the template's
 * head): gate A's template (kGateAHead: cmp [rcx+40h]) and this one (cmp [rcx+38h]). */
static const uint8_t kGateCHead[18] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x38, 0x00, 0x48, 0x8B, 0xF9,
};
#define LENS_WEB_GATE_TPL "5,1,4,5"
/* 0x1474d34e2: call 0x1479297c0 (Aircrafts, Airsets, BoostTickets, Notifications, Rankings ...) | test al,al | je | mov rbx,[rdi+38h] */
static const uint8_t kSigGateUserCall[17] = {
    0xE8, 0x00, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x0F, 0x84, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x5F, 0x38,
};
static const uint8_t kSigGateUserCallMask[17] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1 };
/* 0x14794bf8e: call 0x14794c290 (Lobbies, Mails, Gashas, DisplaysSchedules ...) | mov rax,[rdi+38h] | mov rbx,[rax+238h] */
static const uint8_t kSigGateLobbyCall[16] = {
    0xE8, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x47, 0x38, 0x48, 0x8B, 0x98, 0x38, 0x02, 0x00, 0x00,
};
static const uint8_t kSigGateLobbyCallMask[16] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
/* 0x14797c190: call 0x14797c390 (Items) | test al,al | je +20h | cmp byte ptr [rbx+48h],0 | je +1Ah | mov rax,[rbx+50h] */
static const uint8_t kSigGateItemCall[19] = {
    0xE8, 0x00, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x20, 0x80, 0x7B, 0x48, 0x00, 0x74, 0x1A, 0x48, 0x8B, 0x43, 0x50,
};
static const uint8_t kSigGateItemCallMask[19] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
/* 0x14777713b: call 0x147972270 (Guilds, InstantRadiosets) | test al,al | je +50h | xor edx,edx | mov [rsp+30h],rbp */
static const uint8_t kSigGateGuildCall[16] = {
    0xE8, 0x00, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x50, 0x33, 0xD2, 0x48, 0x89, 0x6C, 0x24, 0x30,
};
static const uint8_t kSigGateGuildCallMask[16] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
/* 0x1479a0f40: call 0x1479a16e0 (ApiVersion, MasterIndex, MasterFile) | test al,al | je +75h | cmp byte ptr [rsi+89h],0 */
static const uint8_t kSigGateMasterCall[16] = {
    0xE8, 0x00, 0x00, 0x00, 0x00, 0x84, 0xC0, 0x74, 0x75, 0x80, 0xBE, 0x89, 0x00, 0x00, 0x00, 0x00,
};
static const uint8_t kSigGateMasterCallMask[16] = { 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
/* 0x147951270, Friends: mov [rsp+8],rbx | push rdi | sub rsp,20h | cmp qword ptr [rcx+48h],0 | mov rdi,rcx */
static const uint8_t kSigGateFriends[18] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x48, 0x00, 0x48, 0x8B, 0xF9,
};
/* 0x1479c55b0, Settings: the same with cmp qword ptr [rcx+68h],0 */
static const uint8_t kSigGateSettings[18] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x68, 0x00, 0x48, 0x8B, 0xF9,
};
/* 0x147940b70, Blocks: push rdi | sub rsp,20h | cmp qword ptr [rcx+40h],0 | mov rdi,rcx | je rel32 */
static const uint8_t kSigGateBlocks[20] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x40, 0x00, 0x48, 0x8B, 0xF9, 0x0F, 0x84, 0x90, 0x00, 0x00, 0x00,
};
static const uint8_t kSigGateBlocksMask[20] = { 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0 };
#define LENS_WEB_GATE_BLOCKS "2,4,5,3"
/* 0x147942010, Currencies: mov [rsp+8],rbx | push rdi | sub rsp,20h | cmp qword ptr [rcx+28h],0 | mov rdi,rcx | jne +6Dh
 * (the jne's distance tells it from its neighbour 0x147945bc0, which only reads cached data and is left alone) */
static const uint8_t kSigGateCurrencies[20] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0x79, 0x28, 0x00, 0x48, 0x8B, 0xF9, 0x75, 0x6D,
};

/* ---- the stock pre-sortie hangar (2026-11-21; docs/re/hangar/; native/hangar.h, test-only: rvng_test.ini hangar=1) ----
 * GoToLevel 0x147a76cc0 (menu page, int32 levelId, u8): the page's level-travel request, the call the main menu's decide
 * makes for a row with a LevelId (0x147b3ff28): mov [rsp+8],rbx | push rdi | sub rsp,20h | mov rdi,rcx | mov ebx,edx |
 * add rcx,3D0h */
static const uint8_t kSigGoToLevel[22] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xF9, 0x8B, 0xDA, 0x48, 0x81, 0xC1, 0xD0, 0x03,
    0x00, 0x00,
};
/* GoToMission 0x147a76d00 (menu page, int32 missionId, u8): the Sortie page's travel to the context mission (its tick,
 * 0x147ae8647). Hooked in the hangar test as a safety net: no campaign or free mission starts from RVNG's hangar */
static const uint8_t kSigGoToMission[31] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20,
    0x48, 0x8B, 0xF9, 0x41, 0x0F, 0xB6, 0xF0, 0x48, 0x8B, 0x49, 0x20,
};
#define LENS_GO_MISSION "5,5,5"
/* LiveHangarManager::ApplyGroupDisplay 0x1472019a0 (mgr, int32 slot, spec*, u8 force): a display group's aircraft, skin,
 * paint and emblems through the hangar game mode's interface (mgr+0x78 object / +0x80 interface, not null-checked) */
static const uint8_t kSigApplyGroup[29] = {
    0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x55, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x00, 0x00, 0x00,
    0x00, 0x48, 0x33, 0xC4, 0x48, 0x89, 0x44, 0x24, 0x68,
};
static const uint8_t kSigApplyGroupMask[29] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1,
};
/* the display spec's constructor 0x147201240: planeId/skin -1, the emblems TArray with 8 zeros (the game's allocator),
 * the flag bytes 0 */
static const uint8_t kSigSpecCtor[29] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x48, 0x83, 0xEC, 0x20,
    0x33, 0xED, 0x48, 0xC7, 0x01, 0xFF, 0xFF, 0xFF, 0xFF,
};
/* the menu base (kSigMenuBase, slot 0xDF: the confirm input) is hooked in the hangar test: the active page is the one whose
 * tick asks it, and a press the self-test asks for runs that page's own decide inside its own tick (posted keys don't
 * reach an unfocused game). mov [rsp+8],rbx | mov [rsp+10h],rsi | push rdi | sub rsp,20h */
#define LENS_CONFIRM_INPUT "5,5,1,4"
/* The FName entry resolver 0x141870360 (FName::ToString's first call): lea rdx, [rip + FNamePool] at +0x11 (disp32 at
 * +0x14, next instruction +0x18); the pool's blocks at +0x10, an id's block = id >> 16, its entry at (id & 0xffff) * 2.
 * It checks nothing: an id from a non-FName field reads a missing block (the hangar run of 2026-11-21 10:17 crashed so,
 * an FString's data pointer read as a name: access violation at 0xcc20, exe+0x1870c08). RVNG checks an id against the
 * pool before it asks for the text (SafeNameText). push rbx | sub rsp,20h | cmp byte [rip+?],0 | mov ebx,ecx | je +9 |
 * lea rdx,[rip+?] */
static const uint8_t kSigNameEntry[20] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x80, 0x3D, 0x00, 0x00, 0x00, 0x00, 0x00, 0x8B, 0xD9, 0x74, 0x09, 0x48, 0x8D, 0x15,
};
static const uint8_t kSigNameEntryMask[20] = { 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1 };
#define NAME_ENTRY_POOL_DISP 0x14
#define NAME_POOL_BLOCKS     0x10
/* RVNG's lobby in the hangar (0.4.3): STANDBY's decide (vtable 0x14c800e98 slot 0xEE, 0x147aeaf50): SORTIE = the launch
 * (refused until both pilots are ready), SELECT WINGMEN AIRCRAFT = READY UP, LEAVE THE HANGAR = leave the lobby.
 * mov [rsp+18h],rbx | mov [rsp+20h],rsi | push rbp | push rdi | push r12 | push r14 | push r15 | lea rbp,[rsp-37h] |
 * sub rsp,0D0h | mov rax,[rip+?] | xor rax,rsp | mov [rbp+27h],rax | mov rax,[rcx] */
static const uint8_t kSigStandbyDecide[47] = {
    0x48, 0x89, 0x5C, 0x24, 0x18, 0x48, 0x89, 0x74, 0x24, 0x20, 0x55, 0x57, 0x41, 0x54, 0x41, 0x56, 0x41, 0x57, 0x48, 0x8D,
    0x6C, 0x24, 0xC9, 0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x33, 0xC4,
    0x48, 0x89, 0x45, 0x27, 0x48, 0x8B, 0x01,
};
static const uint8_t kSigStandbyDecideMask[47] = {
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1,
};
#define LENS_STANDBY_DECIDE "5,5,1,1,2"
/* the HANGAR MENU's decide (vtable 0x14c800490 slot 0xEE, 0x147aec740): BRIEFING (a map travel), SELECT DIFFICULTY and
 * TRAINING refused during RVNG's session, QUIT MISSION = leave the lobby. push rbp | push rbx | push r12 |
 * lea rbp,[rsp-47h] | sub rsp,0B0h */
static const uint8_t kSigTopDecide[17] = {
    0x40, 0x55, 0x53, 0x41, 0x54, 0x48, 0x8D, 0x6C, 0x24, 0xB9, 0x48, 0x81, 0xEC, 0xB0, 0x00, 0x00, 0x00,
};
#define LENS_TOP_DECIDE "2,1,2,5,7"
/* the menu's PlaySound(page, id) 0x147b8c6b0 (4 = Reject, as the menu tick plays for an invalid row) */
static const uint8_t kSigMenuSound[27] = {
    0x40, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x8B, 0x05, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xF9, 0x3B, 0x05, 0x00, 0x00, 0x00,
    0x00, 0x44, 0x0F, 0xB6, 0xCA, 0x74, 0x4C,
};
static const uint8_t kSigMenuSoundMask[27] = {
    1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1,
};
#define MENU_SOUND_REJECT 4
/* ApplyGroupDisplay detoured (the opponent's plane on the wingman's spot whenever the game itself sets that spot):
 * push rbx | push rbp | push rsi | push rdi | push r13 | sub rsp,80h (14 bytes; the rip-relative load after them stays) */
#define LENS_APPLY_GROUP "2,1,1,1,2,7"
/* The display group actor's SetPlane 0x1471e42c0 (DG, planeId, pattern*) and SetSkin 0x1471e44a0 (DG, skin): every page's
 * plane on a spot ends here (SetGroupAircraft 0x1471ef910 resolves the spot's actor and calls it; its own prologue starts
 * with a js rel32, so it can't be detoured). The lobby run of 11:21 showed why: RVNG's ApplyGroupDisplay detour fired once,
 * then the aircraft / squad / STANDBY pages put the wingman's ADF-X02 back on the spot without it.
 * mov [rsp+8],rbx | mov [rsp+10h],rbp | mov [rsp+18h],rsi | push rdi | push r14 | push r15 | sub rsp,20h |
 * mov word [rcx+38Ch],0 */
static const uint8_t kSigDgSetPlane[33] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41, 0x56, 0x41, 0x57,
    0x48, 0x83, 0xEC, 0x20, 0x66, 0xC7, 0x81, 0x8C, 0x03, 0x00, 0x00, 0x00, 0x00,
};
#define LENS_DG_SET_PLANE "5,5,5"
/* mov rax,[rcx+328h] | mov [rcx+34Ch],edx | test rax,rax (0x1471e8e00 in the build of 2026-12-01, which made it a leaf
 * that tail-jumps on; before: sub rsp,28h first, 0x1471e44a0) */
static const uint8_t kSigDgSetSkin[16] = {
    0x48, 0x8B, 0x81, 0x28, 0x03, 0x00, 0x00, 0x89, 0x91, 0x4C, 0x03, 0x00, 0x00, 0x48, 0x85, 0xC0,
};
#define LENS_DG_SET_SKIN "7,6,3"
/* The hangar's quit 0x147aed870 (QUIT MISSION's decide, and B on the HANGAR MENU: its cancel 0x147aed790 calls it and
 * answers handled itself). During RVNG's session it is RVNG's leave (the opponent told, the main menu's top page), not
 * the game's travel to FREE MISSION around the lobby (found 2026-11-21 12:5x: B, B from SELECT AIRCRAFT got there).
 * push rbp | push rbx | push rsi | push rdi | mov rbp,rsp | sub rsp,58h | mov rax,[rcx] | mov rdi,rcx */
static const uint8_t kSigHangarQuit[18] = {
    0x40, 0x55, 0x53, 0x56, 0x57, 0x48, 0x8B, 0xEC, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x8B, 0x01, 0x48, 0x8B, 0xF9,
};
#define LENS_HANGAR_QUIT "2,1,1,1,3,4,3"
/* (0.5.7) the menu base's cancel input (slot 0xE1 of every menu page since 2026-12-01, 0x147a939d0; found through the main menu's vtable,
 * not scanned): push rbx; sub rsp, 0x20; mov rbx, rcx; mov rcx, [rcx+0x20]; mov rax, [rcx]. Hooked inline only when its
 * first 16 bytes are these (RVNG's cover over the hangar walk holds B / Esc off) */
static const uint8_t kCancelInputHead[16] = {
    0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x8B, 0x49, 0x20, 0x48, 0x8B, 0x01,
};
#define LENS_CANCEL_INPUT "2,4,3,4,3"
#define DG_PLANE_NOW     0x348                /* the display group's plane (int32); +0x330 a pending one */
/* FMemory::Free 0x1417258e0, called by the remote spawn (kSigRemoteSpawn) at +0x351 after its weapons getter */
#define REMOTE_SPAWN_FREE_CALL 0x351
static const uint8_t kFreeHead[4] = { 0x48, 0x85, 0xC9, 0x74 };   /* test rcx,rcx | je */

#endif
